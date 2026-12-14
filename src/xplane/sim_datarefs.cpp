#include "sim_datarefs.hpp"

#include "plugin_runtime.hpp"

namespace zoal_atc::xplane::plugin {

TelemetryDatarefs g_datarefs;

void TelemetryDatarefs::resolve() {
  latitude = XPLMFindDataRef("sim/flightmodel/position/latitude");
  longitude = XPLMFindDataRef("sim/flightmodel/position/longitude");
  elevation_m = XPLMFindDataRef("sim/flightmodel/position/elevation");
  y_agl_m = XPLMFindDataRef("sim/flightmodel/position/y_agl");
  groundspeed_mps = XPLMFindDataRef("sim/flightmodel/position/groundspeed");
  indicated_airspeed_kias =
      XPLMFindDataRef("sim/flightmodel/position/indicated_airspeed");
  vh_ind_fpm = XPLMFindDataRef("sim/flightmodel/position/vh_ind_fpm");
  pressure_altitude_ft =
      XPLMFindDataRef("sim/flightmodel2/position/pressure_altitude");
  true_psi = XPLMFindDataRef("sim/flightmodel/position/true_psi");
  onground_any = XPLMFindDataRef("sim/flightmodel/failures/onground_any");
  com1_khz =
      XPLMFindDataRef("sim/cockpit2/radios/actuators/com1_frequency_hz_833");
  com2_khz =
      XPLMFindDataRef("sim/cockpit2/radios/actuators/com2_frequency_hz_833");
  com1_stby_khz = XPLMFindDataRef(
      "sim/cockpit2/radios/actuators/com1_standby_frequency_hz_833");
  com2_stby_khz = XPLMFindDataRef(
      "sim/cockpit2/radios/actuators/com2_standby_frequency_hz_833");
  audio_com_selection =
      XPLMFindDataRef("sim/cockpit2/radios/actuators/audio_com_selection");
  // The wind at the aircraft. Without "now" the direction is an array, one for
  // each wind layer, which reads as zero, and the speed does not exist.
  wind_dir_degt =
      XPLMFindDataRef("sim/weather/aircraft/wind_now_direction_degt");
  wind_speed_msc =
      XPLMFindDataRef("sim/weather/aircraft/wind_now_speed_msc");
  visibility_sm =
      XPLMFindDataRef("sim/weather/aircraft/visibility_reported_sm");
  cloud_type = XPLMFindDataRef("sim/weather/aircraft/cloud_type");
  cloud_base_msl_m =
      XPLMFindDataRef("sim/weather/aircraft/cloud_base_msl_m");
  temperature_c =
      XPLMFindDataRef("sim/weather/aircraft/temperature_ambient_deg_c");
  dewpoint_c = XPLMFindDataRef("sim/weather/aircraft/dewpoint_deg_c");
  qnh_pas = XPLMFindDataRef("sim/weather/aircraft/qnh_pas");
  transponder_code =
      XPLMFindDataRef("sim/cockpit2/radios/actuators/transponder_code");
  transponder_mode =
      XPLMFindDataRef("sim/cockpit2/radios/actuators/transponder_mode");
  // The Mode S downlinked parameters. The pilot's side, because that is the
  // side the captain flies and the one Mode S reports.
  selected_altitude_ft =
      XPLMFindDataRef("sim/cockpit2/autopilot/altitude_dial_ft");
  baro_setting_inhg = XPLMFindDataRef(
      "sim/cockpit2/gauges/actuators/barometer_setting_in_hg_pilot");
  selected_heading_deg =
      XPLMFindDataRef("sim/cockpit2/autopilot/heading_dial_deg_mag_pilot");
  paused = XPLMFindDataRef("sim/time/paused");
  total_running_time_sec =
      XPLMFindDataRef("sim/time/total_running_time_sec");

  tcas_modeS_id = XPLMFindDataRef("sim/cockpit2/tcas/targets/modeS_id");
  tcas_flight_id = XPLMFindDataRef("sim/cockpit2/tcas/targets/flight_id");
  tcas_icao_type = XPLMFindDataRef("sim/cockpit2/tcas/targets/icao_type");
}

double read_d(XPLMDataRef ref) { return ref ? XPLMGetDatad(ref) : 0.0; }
double read_f(XPLMDataRef ref) {
  return ref ? static_cast<double>(XPLMGetDataf(ref)) : 0.0;
}
int read_i(XPLMDataRef ref) { return ref ? XPLMGetDatai(ref) : 0; }
void write_i(XPLMDataRef ref, int value) {
  if (ref) {
    XPLMSetDatai(ref, value);
  }
}

// read_scalar_dataref looks up a dataref by path and reads it as a double,
// choosing the read by the dataref's declared type (double > float > int). Array
// and data (byte) datarefs, and unknown/absent paths, return nullopt so the
// caller omits them from the query result (graceful degradation). Main-thread
// only (XPLM constraint).
std::optional<double> read_scalar_dataref(const std::string &path) {
  XPLMDataRef ref = XPLMFindDataRef(path.c_str());
  if (ref == nullptr) {
    return std::nullopt;
  }
  const int types = XPLMGetDataRefTypes(ref);
  if (types & xplmType_Double) {
    return XPLMGetDatad(ref);
  }
  if (types & xplmType_Float) {
    return static_cast<double>(XPLMGetDataf(ref));
  }
  if (types & xplmType_Int) {
    return static_cast<double>(XPLMGetDatai(ref));
  }
  return std::nullopt; // array / data / unknown — unsupported in the first pass
}

// active_com maps the audio_com_selection dataref (6 = COM1, 7 = COM2 in
// X-Plane 11+) to the wire contract's 1 | 2 (0 = unknown).
int active_com_from_selection(int selection) {
  switch (selection) {
  case 6:
    return 1;
  case 7:
    return 2;
  default:
    return 0;
  }
}

std::uint64_t tuned_com_hz(int com) {
  const int khz = read_i(com == 2 ? g_datarefs.com2_khz : g_datarefs.com1_khz);
  return khz > 0 ? static_cast<std::uint64_t>(khz) * 1000U : 0U;
}

int selected_com() {
  return active_com_from_selection(read_i(g_datarefs.audio_com_selection));
}

XPLMDataRef radio_tune_dataref(const zoal_atc::telemetry::RadioTuneCommand &cmd) {
  int com = cmd.com;
  if (com != 1 && com != 2) {
    com = active_com_from_selection(read_i(g_datarefs.audio_com_selection));
  }
  if (cmd.target == "active") {
    return com == 2 ? g_datarefs.com2_khz : g_datarefs.com1_khz;
  }
  return com == 2 ? g_datarefs.com2_stby_khz : g_datarefs.com1_stby_khz;
}

bool apply_radio_tune(const zoal_atc::telemetry::RadioTuneCommand &cmd) {
  const XPLMDataRef ref = radio_tune_dataref(cmd);
  if (ref == nullptr) {
    return false;
  }
  write_i(ref, zoal_atc::telemetry::com_mhz_to_hz833(cmd.frequency_mhz));
  log_line("radio_tune: COM" + std::to_string(cmd.com) + " " + cmd.target +
           " " + std::to_string(cmd.frequency_mhz));
  return true;
}

// --- Slot 0 of the TCAS arrays: who this aircraft is ----------------------

// Bulk array reads: one XPLM call per dataref per sample, never a lookup per
// target. A null dataref yields an empty vector, read as "field absent".
std::vector<std::int32_t> read_array_i(XPLMDataRef ref, int count) {
  if (ref == nullptr) {
    return {};
  }
  std::vector<int> raw(static_cast<std::size_t>(count), 0);
  const int got = XPLMGetDatavi(ref, raw.data(), 0, count);
  const int n = got < 0 ? 0 : got;
  return std::vector<std::int32_t>(raw.begin(), raw.begin() + n);
}

std::vector<char> read_array_b(XPLMDataRef ref, int count) {
  if (ref == nullptr) {
    return {};
  }
  std::vector<char> out(static_cast<std::size_t>(count), '\0');
  const int got = XPLMGetDatab(ref, out.data(), 0, count);
  out.resize(static_cast<std::size_t>(got < 0 ? 0 : got));
  return out;
}

} // namespace zoal_atc::xplane::plugin
