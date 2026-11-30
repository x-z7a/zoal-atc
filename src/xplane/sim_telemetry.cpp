#include "sim_telemetry.hpp"

#include "plugin_runtime.hpp"
#include "sim_datarefs.hpp"
#include "sim_weather.hpp"
#include "traffic_layer.hpp"

#include <cstdint>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

using zoal_atc::telemetry::TelemetryRateController;
using zoal_atc::telemetry::TelemetrySnapshot;

namespace zoal_atc::xplane::plugin {

namespace {

// The console commands the sampling rate/subscription (P2-M4); the controller
// honors a commanded interval and falls back to the local policy when none is
// set (no command yet, or cleared on disconnect). Declared here (ahead of the
// reply-receiver loop that applies commands) and guarded by g_rate_mutex since
// that thread writes while the flight loop reads.
TelemetryRateController g_rate_controller;
std::mutex g_rate_mutex;

// One-off telemetry pull queries (P2-M4 T4): the reply-receiver thread parses a
// telemetry_query and enqueues it here; the flight loop drains and services it on
// the main thread (XPLM dataref reads must not happen off the main thread).
std::vector<zoal_atc::telemetry::TelemetryQuery> g_pending_queries;
std::mutex g_query_mutex;

// Radio tune commands are parsed on the receiver thread but applied on the
// flight loop thread because XPLM dataref writes are main-thread-only.
std::vector<zoal_atc::telemetry::RadioTuneCommand> g_pending_radio_tunes;
std::mutex g_radio_tune_mutex;

double g_last_telemetry_sent_secs = 0;
bool g_has_last_pause_sent = false;
bool g_last_pause_sent = false;

// lowest_cloud_layer picks the lowest reported layer with a non-clear type
// from the 3-layer cloud arrays.
void lowest_cloud_layer(int &type_out, double &base_ft_out) {
  type_out = 0;
  base_ft_out = 0;
  if (!g_datarefs.cloud_type || !g_datarefs.cloud_base_msl_m) {
    return;
  }
  int types[3] = {};
  float bases[3] = {};
  XPLMGetDatavi(g_datarefs.cloud_type, types, 0, 3);
  XPLMGetDatavf(g_datarefs.cloud_base_msl_m, bases, 0, 3);
  for (int layer = 0; layer < 3; ++layer) {
    if (types[layer] <= 0) {
      continue;
    }
    const double base_ft =
        zoal_atc::telemetry::meters_to_feet(static_cast<double>(bases[layer]));
    if (type_out == 0 || base_ft < base_ft_out) {
      type_out = types[layer];
      base_ft_out = base_ft;
    }
  }
}

// The traffic picture changes far more slowly than ownship kinematics, so on
// the 5 Hz surface profile it is decimated to ~2 Hz (docs/data-sources.md's
// separate traffic column) and the previous extract is reused in between.
//
TelemetrySnapshot sample_telemetry() {
  namespace tel = zoal_atc::telemetry;
  TelemetrySnapshot s;
  s.latitude_deg = read_d(g_datarefs.latitude);
  s.longitude_deg = read_d(g_datarefs.longitude);
  s.altitude_ft_msl = tel::meters_to_feet(read_d(g_datarefs.elevation_m));
  // Already in feet: the altitude a Mode C transponder reports.
  if (g_datarefs.pressure_altitude_ft != nullptr) {
    s.has_pressure_altitude = true;
    s.pressure_altitude_ft = read_f(g_datarefs.pressure_altitude_ft);
  }
  s.height_agl_ft = tel::meters_to_feet(read_f(g_datarefs.y_agl_m));
  s.groundspeed_kts = tel::mps_to_knots(read_f(g_datarefs.groundspeed_mps));
  // indicated_airspeed is already in knots (KIAS) — no conversion.
  s.indicated_airspeed_kts = read_f(g_datarefs.indicated_airspeed_kias);
  // vh_ind_fpm is already in feet per minute — no conversion.
  s.vertical_speed_fpm = read_f(g_datarefs.vh_ind_fpm);
  s.heading_true_deg = read_f(g_datarefs.true_psi);
  s.on_ground = read_i(g_datarefs.onground_any) != 0;

  s.com1_freq_mhz = tel::com_hz833_to_mhz(read_i(g_datarefs.com1_khz));
  s.com2_freq_mhz = tel::com_hz833_to_mhz(read_i(g_datarefs.com2_khz));
  s.com1_standby_mhz =
      tel::com_hz833_to_mhz(read_i(g_datarefs.com1_stby_khz));
  s.com2_standby_mhz =
      tel::com_hz833_to_mhz(read_i(g_datarefs.com2_stby_khz));
  s.active_com =
      active_com_from_selection(read_i(g_datarefs.audio_com_selection));

  s.airport_id = airport_id();
  s.airport_name = airport_name();

  s.wind_direction_deg = read_f(g_datarefs.wind_dir_degt);
  s.wind_speed_kt = tel::mps_to_knots(read_f(g_datarefs.wind_speed_msc));
  s.visibility_m = tel::sm_to_meters(read_f(g_datarefs.visibility_sm));
  lowest_cloud_layer(s.cloud_type, s.cloud_base_ft_msl);
  s.temperature_c = read_f(g_datarefs.temperature_c);
  s.dewpoint_c = read_f(g_datarefs.dewpoint_c);
  const double qnh_pa = read_f(g_datarefs.qnh_pas);
  s.qnh_inhg = tel::pascals_to_inhg(qnh_pa);
  s.qnh_hpa = tel::pascals_to_hpa(qnh_pa);

  s.transponder_code = read_i(g_datarefs.transponder_code);
  s.transponder_mode = read_i(g_datarefs.transponder_mode);
  // Each sent only where the simulator has the dataref; all three are float
  // and already in the unit the wire uses.
  if (g_datarefs.selected_altitude_ft != nullptr) {
    s.has_selected_altitude = true;
    s.selected_altitude_ft = read_f(g_datarefs.selected_altitude_ft);
  }
  if (g_datarefs.baro_setting_inhg != nullptr) {
    s.has_baro_setting = true;
    s.baro_setting_inhg = read_f(g_datarefs.baro_setting_inhg);
  }
  if (g_datarefs.selected_heading_deg != nullptr) {
    s.has_selected_heading = true;
    s.selected_heading_deg = read_f(g_datarefs.selected_heading_deg);
  }
  s.paused = read_i(g_datarefs.paused) != 0;
  s.now_secs = read_f(g_datarefs.total_running_time_sec);

  const std::vector<std::int32_t> mode_s = read_array_i(g_datarefs.tcas_modeS_id, 1);
  const tel::AircraftIdentity ownship = tel::ownship_identity(
      mode_s.empty() ? 0 : mode_s[0],
      read_array_b(g_datarefs.tcas_flight_id, tel::kTcasStringSlotWidth),
      read_array_b(g_datarefs.tcas_icao_type, tel::kTcasStringSlotWidth));
  // The last callsign slot 0 held, while it holds none (held_callsign).
  static std::string last_callsign;
  s.callsign = tel::held_callsign(ownship.callsign, last_callsign);
  if (g_logbook) {
    g_logbook->set_callsign(s.callsign);
  }
  s.icao_type = ownship.icao_type;
  s.mode_s_id = ownship.mode_s_id;
  zoal_atc::xplane::traffic_layer::decorate(s);
  return s;
}

} // namespace

void apply_telemetry_control(const zoal_atc::telemetry::TelemetryControl &control) {
  std::lock_guard<std::mutex> lock(g_rate_mutex);
  g_rate_controller.apply(control);
}

void reset_telemetry_rate() {
  std::lock_guard<std::mutex> lock(g_rate_mutex);
  g_rate_controller.reset();
}

void queue_telemetry_query(zoal_atc::telemetry::TelemetryQuery query) {
  std::lock_guard<std::mutex> lock(g_query_mutex);
  g_pending_queries.push_back(std::move(query));
}

void queue_radio_tune(zoal_atc::telemetry::RadioTuneCommand command) {
  std::lock_guard<std::mutex> lock(g_radio_tune_mutex);
  g_pending_radio_tunes.push_back(std::move(command));
}

void force_next_telemetry_frame() { g_has_last_pause_sent = false; }

// process_pending_queries services any queued one-off pull queries on the main
// (flight-loop) thread: read each requested dataref and send a
// telemetry_query_result correlated by query_id (P2-M4 T4).
void process_pending_queries() {
  std::vector<zoal_atc::telemetry::TelemetryQuery> queries;
  {
    std::lock_guard<std::mutex> lock(g_query_mutex);
    if (g_pending_queries.empty()) {
      return;
    }
    queries.swap(g_pending_queries);
  }
  if (!g_transport_sink) {
    return;
  }
  for (const auto &query : queries) {
    std::vector<std::pair<std::string, double>> values;
    values.reserve(query.datarefs.size());
    for (const auto &path : query.datarefs) {
      if (const auto value = read_scalar_dataref(path)) {
        values.emplace_back(path, *value);
      }
    }
    g_transport_sink->publish_text(
        zoal_atc::telemetry::build_telemetry_query_result(query.query_id, values));
  }
}

void process_pending_radio_tunes() {
  std::vector<zoal_atc::telemetry::RadioTuneCommand> commands;
  {
    std::lock_guard<std::mutex> lock(g_radio_tune_mutex);
    if (g_pending_radio_tunes.empty()) {
      return;
    }
    commands.swap(g_pending_radio_tunes);
  }
  for (const auto &cmd : commands) {
    apply_radio_tune(cmd);
  }
}

void sample_and_send_telemetry(double now_secs) {
  if (!g_transport_sink) {
    return;
  }
  const bool on_ground = read_i(g_datarefs.onground_any) != 0;
  const double agl_ft =
      zoal_atc::telemetry::meters_to_feet(read_f(g_datarefs.y_agl_m));
  const bool paused = read_i(g_datarefs.paused) != 0;
  bool due = false;
  {
    std::lock_guard<std::mutex> lock(g_rate_mutex);
    due = !g_has_last_pause_sent || paused != g_last_pause_sent ||
          g_rate_controller.due(now_secs, g_last_telemetry_sent_secs, on_ground,
                                agl_ft);
  }
  if (!due) {
    return;
  }
  g_last_telemetry_sent_secs = now_secs;
  g_has_last_pause_sent = true;
  g_last_pause_sent = paused;
  g_transport_sink->publish_text(
      zoal_atc::telemetry::build_telemetry_frame(sample_telemetry(),
                                                 frame_session_id()));
}

} // namespace zoal_atc::xplane::plugin
