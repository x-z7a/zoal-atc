#ifndef ZOAL_ATC_XPLANE_SIM_DATAREFS_HPP
#define ZOAL_ATC_XPLANE_SIM_DATAREFS_HPP

#include "zoal_atc/telemetry/telemetry_frame.hpp"

#include <XPLMDataAccess.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// The datarefs the plugin reads and writes, and the radios as they are set.
// Main thread only (XPLM constraint).
namespace zoal_atc::xplane::plugin {

// TelemetryDatarefs resolves the starter dataref catalog once at startup.
// Missing datarefs stay null and their fields degrade to zero.
struct TelemetryDatarefs {
  XPLMDataRef latitude = nullptr;
  XPLMDataRef longitude = nullptr;
  XPLMDataRef elevation_m = nullptr;
  XPLMDataRef y_agl_m = nullptr;
  XPLMDataRef groundspeed_mps = nullptr;
  XPLMDataRef indicated_airspeed_kias = nullptr;
  XPLMDataRef vh_ind_fpm = nullptr;
  XPLMDataRef pressure_altitude_ft = nullptr;
  XPLMDataRef true_psi = nullptr;
  XPLMDataRef onground_any = nullptr;
  XPLMDataRef com1_khz = nullptr;
  XPLMDataRef com2_khz = nullptr;
  XPLMDataRef com1_stby_khz = nullptr;
  XPLMDataRef com2_stby_khz = nullptr;
  XPLMDataRef audio_com_selection = nullptr;
  XPLMDataRef wind_dir_degt = nullptr;
  XPLMDataRef wind_speed_msc = nullptr;
  XPLMDataRef visibility_sm = nullptr;
  XPLMDataRef cloud_type = nullptr;
  XPLMDataRef cloud_base_msl_m = nullptr;
  XPLMDataRef temperature_c = nullptr;
  XPLMDataRef dewpoint_c = nullptr;
  XPLMDataRef qnh_pas = nullptr;
  XPLMDataRef transponder_code = nullptr;
  XPLMDataRef transponder_mode = nullptr;
  XPLMDataRef selected_altitude_ft = nullptr;
  XPLMDataRef baro_setting_inhg = nullptr;
  XPLMDataRef selected_heading_deg = nullptr;
  XPLMDataRef paused = nullptr;
  XPLMDataRef total_running_time_sec = nullptr;

  // Slot 0 of the TCAS arrays: this aircraft's own Mode S id, callsign and
  // type (ownship_identity.hpp). No other slot is read.
  XPLMDataRef tcas_modeS_id = nullptr;
  XPLMDataRef tcas_flight_id = nullptr;
  XPLMDataRef tcas_icao_type = nullptr;

  void resolve();
};

extern TelemetryDatarefs g_datarefs;

// Null-safe reads: a missing dataref reads as zero.
double read_d(XPLMDataRef ref);
double read_f(XPLMDataRef ref);
int read_i(XPLMDataRef ref);
void write_i(XPLMDataRef ref, int value);
// Bulk array reads; a null dataref yields an empty vector.
std::vector<std::int32_t> read_array_i(XPLMDataRef ref, int count);
std::vector<char> read_array_b(XPLMDataRef ref, int count);
// A dataref by path as a double; nullopt for arrays, data and unknown paths.
std::optional<double> read_scalar_dataref(const std::string &path);

// The audio_com_selection dataref as the wire's 1 | 2 (0 = unknown).
int active_com_from_selection(int selection);
// What a COM is tuned to, in Hz (0 when unknown).
std::uint64_t tuned_com_hz(int com);
// The COM the pilot has selected, 1 or 2 (0 when unknown).
int selected_com();
// Writes the COM dataref a tune names; false when there is none.
bool apply_radio_tune(const zoal_atc::telemetry::RadioTuneCommand &cmd);

} // namespace zoal_atc::xplane::plugin

#endif
