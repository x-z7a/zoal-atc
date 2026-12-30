#include "plugin_settings.hpp"

#include "hud_window.hpp"
#include "panel_window.hpp"
#include "plugin_config.hpp"
#include "plugin_flight_log.hpp"
#include "plugin_models.hpp"
#include "plugin_runtime.hpp"
#include "sim_datarefs.hpp"
#include "sim_telemetry.hpp"
#include "traffic_layer.hpp"
#include "zoal_atc/gui/hud_layout.hpp"
#include "zoal_atc/gui/hud_model.hpp"
#include "zoal_atc/gui/i18n.hpp"
#include "zoal_atc/gui/panel_theme.hpp"
#include "zoal_atc/gui/traffic_label.hpp"
#include "zoal_atc/models/model_provisioner.hpp"
#include "zoal_atc/telemetry/ownship_identity.hpp"
#include "zoal_atc/transport/endpoint_config.hpp"
#include "zoal_atc/transport/json_util.hpp"
#include "zoal_atc/transport/speech_text.hpp"
#include "zoal_atc/tts/voice_catalogue.hpp"

#include <cmath>
#include <cstdlib>
#include <sstream>
#include <utility>

namespace zoal_atc::xplane::plugin {

// The pilot's own preferences, answered here rather than proxied.
//
// A SimBrief pilot ID and how somebody wants to be told ATC spoke belong to the
// person in the cockpit, not to whichever facility they are talking to today.
// The config file already holds the SimBrief ID and already sends it on the
// hello, so a copy on a console would be a second answer to a question that has
// one, and the two would drift the first time the pilot flew somewhere else.
//
// Answering locally has a second effect worth having: these keep working while
// the console is unreachable, which is when a pilot is most likely to be
// fiddling with settings.

std::uint64_t g_my_voice = 0;
bool g_auto_readback = false;
std::uint64_t g_logbook_keep = zoal_atc::gui::Logbook::kDefaultKeep;
bool g_group_flight = false;
std::string g_own_callsign;
bool g_pushback_tug = true;

namespace {

using zoal_atc::gui::LocalAnswer;

// Fuel in pounds on the Logbook tab and in the logs; kilograms until chosen.
bool g_fuel_in_lb = false;

// The HUD's line to type a call in. Shown unless the pilot turns it off.
bool g_hud_typing = true;
// The HUD's last few transmissions. Shown unless the pilot turns them off.
bool g_hud_transcript = true;
// Whether the HUD shows what other aircraft and their controllers said; off,
// it shows only this pilot's own exchanges. The panel's radio log keeps
// everyone's either way (x-z7a/atc#1135).
bool g_hud_overheard = true;
// Home's radio log shows only this pilot's exchanges with ATC.
bool g_radio_own_only = false;
// The HUD fixed or minimized, and the corner it hangs from, as margins off the
// screen's top right; the defaults until the pilot drags it.
std::string g_hud_mode = "fixed";
// Which way the HUD lays its own widgets out: vertical, or the older horizontal.
std::string g_hud_layout = "vertical";
// When the tags over the traffic are drawn: all, no cockpit, or off.
std::string g_traffic_label_mode = "all";
unsigned long long g_hud_right = zoal_atc::gui::kDefaultMarginRight;
unsigned long long g_hud_top = zoal_atc::gui::kDefaultMarginTop;

const char *bool_text(bool value) { return value ? "true" : "false"; }

LocalAnswer refused(std::string why) { return LocalAnswer{false, "null", std::move(why)}; }

// Saves one key of zoal_atc.cfg, or the answer that says why it was not.
std::optional<LocalAnswer> save(const std::string &key, const std::string &value) {
  std::string why;
  if (!save_config_value(key, value, &why)) {
    return refused(why);
  }
  return std::nullopt;
}

// --- the panel's connection settings ----------------------------------------
//
// The one thing the panel changes without the console, because it is how a
// console that refuses the connection becomes reachable at all. Everything else
// the Settings tab offers is stored console-side and needs a live socket; a
// token gated the same way could only be fixed by hand-editing zoal_atc.cfg,
// which is the file the panel exists to spare the pilot.
//
// The URL travels with it read-only. It is deliberately not editable: a mistyped
// endpoint takes the pilot off the air with no way back inside the sim, and the
// hosted console's address does not change.

std::string connection_settings_json() {
  const std::string token = g_websocket ? g_websocket->auth_token() : std::string();
  return std::string(R"({"token":")") + zoal_atc::transport::json_escape(token) + R"(","url":")" +
         zoal_atc::transport::json_escape(g_console_label) + R"("})";
}

} // namespace

// stt_size_of is the size a whisper model in the manifest is.
std::string stt_size_of(const std::string &model) {
  if (model == zoal_atc::models::kSttMediumModel) {
    return "medium";
  }
  if (model == zoal_atc::models::kSttLargeModel) {
    return "large";
  }
  return "small";
}

namespace {

// The HUD's size and the taxi lights' pulse, as zoal_atc.cfg bounds them. The
// HUD's are the same limits hud_window.cpp clamps to when it reads the file at
// start; the pulse is taxi's own range.
constexpr double kHudScaleMin = 0.5;
constexpr double kHudScaleMax = 3.0;
constexpr double kTaxiPulseMin = 0.5;
constexpr double kTaxiPulseMax = 60.0;

// A number as zoal_atc.cfg holds it: whole numbers without a decimal point, so
// saving 1.0 writes "1" and not "1.000000".
std::string trim_number(double value) {
  std::ostringstream out;
  out << value;
  return out.str();
}

// A number out of the config text, or `fallback` when it is missing or is not
// one. settings_json has to emit a JSON number whatever the file holds, and a
// hand-edited "hud_scale = big" must not produce a frame the panel cannot read.
double config_number(const std::string &text, const char *key, double fallback) {
  const auto value = config_value(text, key);
  if (!value.has_value() || value->empty()) {
    return fallback;
  }
  char *end = nullptr;
  const double parsed = std::strtod(value->c_str(), &end);
  if (end == value->c_str() || *end != '\0' || !std::isfinite(parsed)) {
    return fallback;
  }
  return parsed;
}

// The taxi lights mode as zoal_atc.cfg names it, and the default for anything
// the file does not say or the plugin does not know.
std::string taxi_lights_name(const std::string &value) {
  if (value == "matching" || value == "off") {
    return value;
  }
  return "always";
}

} // namespace

std::string settings_json() {
  const auto text = read_file(g_config_path).value_or(std::string());
  std::ostringstream out;
  out << R"({"simbriefPilotId":")"
      << zoal_atc::transport::json_escape(config_value(text, "simbrief_id").value_or(std::string()))
      << R"(","theme":")"
      << zoal_atc::gui::panel_theme_or_default(
             config_value(text, "panel_theme").value_or(std::string()))
      << R"(","language":")"
      << zoal_atc::transport::reply_language(config_value(text, "language").value_or("en"))
      << R"(","myVoice":)" << g_my_voice << R"(,"autoReadback":)"
      << (g_auto_readback ? "true" : "false") << R"(,"hudTyping":)"
      << (g_hud_typing ? "true" : "false") << R"(,"pushbackTug":)"
      << (g_pushback_tug ? "true" : "false") << R"(,"hudTranscript":)"
      << (g_hud_transcript ? "true" : "false") << R"(,"hudOverheard":)"
      << (g_hud_overheard ? "true" : "false") << R"(,"radioOwnOnly":)"
      << (g_radio_own_only ? "true" : "false") << R"(,"groupFlight":)"
      << (g_group_flight ? "true" : "false") << R"(,"ownCallsign":")"
      << zoal_atc::transport::json_escape(g_own_callsign) << R"(")" << R"(,"hudMode":")"
      << g_hud_mode << R"(")" << R"(,"hudLayout":")" << g_hud_layout << R"(")"
      << R"(,"labelMode":")" << g_traffic_label_mode << R"(")" << R"(,"hudRight":)" << g_hud_right
      << R"(,"hudTop":)" << g_hud_top << R"(,"logbookKeep":)" << g_logbook_keep
      << R"(,"fuelUnit":")" << (g_fuel_in_lb ? "lb" : "kg") << R"(")" << R"(,"sttModel":")"
      << zoal_atc::models::stt_size_or_default(
             config_value(text, "stt_model").value_or(std::string()))
      << R"(","sttModelInUse":")" << stt_size_of(g_stt_model) << R"(","sttDevice":")"
      << (g_stt_on_cpu ? "cpu" : "gpu") << R"(","sttGpu":)"
      << (zoal_atc::stt::WhisperTranscriber::gpu_available() ? "true" : "false")
      // The four that were only ever lines in the file. All four are read when
      // X-Plane starts, so the panel says so rather than letting a pilot think
      // a change did nothing.
      << R"(,"hudScale":)" << config_number(text, "hud_scale", 1.0) << R"(,"taxiLights":")"
      << taxi_lights_name(config_value(text, "taxi_lights").value_or(std::string()))
      << R"(","taxiPulse":)" << config_number(text, "taxi_lights_pulse", 20.0) << R"(,"clientId":")"
      << zoal_atc::transport::json_escape(config_value(text, "client_id").value_or(std::string()))
      << R"(")" << "}";
  return out.str();
}

namespace {

// Tells the traffic layer when the tags are drawn, from g_traffic_label_mode.
// Before the traffic layer has started this only sets what it will use; the
// labels themselves do not exist until it does.
void push_label_mode() {
  traffic_layer::label_mode(zoal_atc::gui::label_mode_from_name(g_traffic_label_mode));
}

} // namespace

// Reads the two call settings from the config text.
void load_call_settings(const std::string &text) {
  // The panel and the HUD are drawn in the language replies are spoken in.
  zoal_atc::gui::set_ui_language(
      zoal_atc::transport::reply_language(config_value(text, "language").value_or("en")));
  g_my_voice = 0;
  if (const auto voice = config_value(text, "my_voice")) {
    char *end = nullptr;
    const unsigned long long n = std::strtoull(voice->c_str(), &end, 10);
    if (end != voice->c_str() && n <= zoal_atc::tts::voice_catalogue().size()) {
      g_my_voice = n;
    }
  }
  g_auto_readback = config_value(text, "auto_readback").value_or("") == "true";
  g_stt_size = zoal_atc::models::stt_size_or_default(
      config_value(text, "stt_model").value_or(std::string()));
  g_stt_on_cpu = config_value(text, "stt_device").value_or("") == "cpu";
  g_hud_typing = config_value(text, "hud_typing").value_or("true") != "false";
  g_pushback_tug = config_value(text, "pushback_tug").value_or("true") != "false";
  g_hud_transcript = config_value(text, "hud_transcript").value_or("true") != "false";
  g_hud_overheard = config_value(text, "hud_overheard").value_or("true") != "false";
  g_radio_own_only = config_value(text, "radio_own_only").value_or("false") == "true";
  g_group_flight = config_value(text, "group_flight").value_or("false") == "true";
  // Cleaned here as well as on the way in through the panel, so a callsign
  // hand-edited into the file is reported in the shape the rest of the code
  // expects, and one too long for a label is shortened rather than flooding it.
  g_own_callsign = zoal_atc::telemetry::normalise_callsign(
      config_value(text, "own_callsign").value_or(std::string()));
  if (g_own_callsign.size() > zoal_atc::telemetry::kCallsignMaxLength) {
    g_own_callsign.resize(zoal_atc::telemetry::kCallsignMaxLength);
  }
  g_hud_mode = zoal_atc::gui::hud_mode_name(
      zoal_atc::gui::hud_mode_from_name(config_value(text, "hud_mode").value_or("")));
  g_hud_layout = zoal_atc::gui::hud_layout_name(
      zoal_atc::gui::hud_layout_from_name(config_value(text, "hud_layout").value_or("")));
  g_traffic_label_mode = zoal_atc::gui::label_mode_name(
      zoal_atc::gui::label_mode_from_name(config_value(text, "traffic_label_mode").value_or("")));
  const auto margin = [&](const char *key, unsigned long long fallback) {
    if (const auto value = config_value(text, key)) {
      char *end = nullptr;
      const unsigned long long n = std::strtoull(value->c_str(), &end, 10);
      if (end != value->c_str() && n <= 100000) {
        return n;
      }
    }
    return fallback;
  };
  g_hud_right = margin("hud_right", zoal_atc::gui::kDefaultMarginRight);
  g_hud_top = margin("hud_top", zoal_atc::gui::kDefaultMarginTop);
  g_logbook_keep = zoal_atc::gui::Logbook::kDefaultKeep;
  if (const auto keep = config_value(text, "logbook_keep")) {
    char *end = nullptr;
    const unsigned long long n = std::strtoull(keep->c_str(), &end, 10);
    if (end != keep->c_str() && n <= 1000) {
      g_logbook_keep = n;
    }
  }
  g_fuel_in_lb = config_value(text, "fuel_unit").value_or("") == "lb";
  if (g_logbook) {
    g_logbook->set_keep(static_cast<std::size_t>(g_logbook_keep));
    g_logbook->set_fuel_in_lb(g_fuel_in_lb);
    g_logbook->set_language(zoal_atc::gui::ui_language());
  }
  push_label_mode();
}

namespace {

// Each step below saves the fields of one kind that a save names, and answers
// only when it refuses one.

// The SimBrief pilot ID.
std::optional<LocalAnswer> save_pilot_id(const std::string &payload_json) {
  namespace json = zoal_atc::transport;
  if (const auto pilot_id = json::json_string_field(payload_json, "simbriefPilotId")) {
    if (!json::token_is_safe(*pilot_id)) {
      return refused("a pilot ID cannot contain a control character");
    }
    if (auto failed = save("simbrief_id", *pilot_id)) {
      return *failed;
    }
    // Present-or-absent, never the value, like the token: the log is the
    // artifact a pilot pastes into a bug report.
    log_line(pilot_id->empty() ? "simbrief pilot id cleared from the panel"
                               : "simbrief pilot id set from the panel");
    // The socket is deliberately left alone. The hello carries the ID, so a
    // console learns the new one on the next connection; until then the panel
    // sends it with an import explicitly. Dropping a live connection the way
    // a token change does would take a pilot off the air to change a
    // preference that is not about being on the air.
  }
  return std::nullopt;
}

// The callsign the pilot reports and whether it is used.
std::optional<LocalAnswer> save_callsign(const std::string &payload_json) {
  namespace json = zoal_atc::transport;
  // Group flight mode (x-z7a/zoal-atc#95): pilots flying together for the fun
  // of it type the callsign they want, and the one a dispatcher plugin put in
  // the simulator's TCAS array from a SimBrief plan they may not be flying is
  // not what gets reported. The callsign is interpolated into a telemetry
  // frame, so it is cleaned before it is stored; normalise_callsign leaves only
  // letters, digits and spaces, which fences it by construction and needs no
  // fence of its own the way client_id and the token do.
  std::optional<std::string> callsign;
  if (const auto own = json::json_string_field(payload_json, "ownCallsign")) {
    const std::string cleaned = zoal_atc::telemetry::normalise_callsign(*own);
    if (cleaned.size() > zoal_atc::telemetry::kCallsignMaxLength) {
      return refused("a callsign is at most " +
                     std::to_string(zoal_atc::telemetry::kCallsignMaxLength) + " characters");
    }
    // Nothing usable in it is not a refusal, it is the way to clear the field:
    // with nothing stored the simulator's callsign is reported whatever the
    // mode says.
    if (auto failed = save("own_callsign", cleaned)) {
      return *failed;
    }
    callsign = cleaned;
    g_own_callsign = cleaned;
    // The value itself, unlike the token's and the pilot ID's: it is not a
    // secret -- it is said out loud on the frequency and drawn on every other
    // pilot's screen -- and "ATC calls me the wrong thing" is the report this
    // setting will generate.
    log_line(callsign->empty() ? "own callsign cleared from the panel"
                               : "own callsign set to " + *callsign + " from the panel");
  }
  const auto group_flight_field = json::json_bool_field(payload_json, "groupFlight");
  if (group_flight_field.has_value()) {
    if (auto failed = save("group_flight", bool_text(*group_flight_field))) {
      return *failed;
    }
    g_group_flight = *group_flight_field;
    log_line(std::string("group flight mode turned ") + (*group_flight_field ? "on" : "off") +
             " from the panel");
  }
  if (callsign.has_value() || group_flight_field.has_value()) {
    // The callsign rides on every telemetry frame, so put one out now rather
    // than wait for the rate policy to allow the next.
    force_next_telemetry_frame();
  }
  return std::nullopt;
}

// The language the controllers reply in.
std::optional<LocalAnswer> save_language(const std::string &payload_json) {
  namespace json = zoal_atc::transport;
  if (const auto language_field = json::json_string_field(payload_json, "language")) {
    const std::string language = json::reply_language(*language_field);
    if (language != *language_field) {
      return refused("unknown language: " + *language_field);
    }
    if (auto failed = save("language", language)) {
      return *failed;
    }
    log_line("reply language set to " + language + " from the panel");
    zoal_atc::gui::set_ui_language(language);
    if (g_logbook) {
      g_logbook->set_language(language);
    }
    // Unlike the pilot ID, this re-dials: the hello is how the console
    // learns it, and a pilot who just chose French expects the next reply
    // in French. Push-to-talk and typing are unaffected and stay English.
    if (g_websocket) {
      g_websocket->relanguage(language);
    }
  }
  return std::nullopt;
}

// How many logs the logbook keeps and the unit it shows fuel in.
std::optional<LocalAnswer> save_logbook_preferences(const std::string &payload_json) {
  namespace json = zoal_atc::transport;
  if (const auto keep = json::json_uint_field(payload_json, "logbookKeep")) {
    if (*keep > 1000) {
      return refused("keep at most 1000 logs");
    }
    if (auto failed = save("logbook_keep", std::to_string(*keep))) {
      return *failed;
    }
    g_logbook_keep = *keep;
    if (g_logbook) {
      g_logbook->set_keep(static_cast<std::size_t>(g_logbook_keep));
    }
  }
  if (const auto unit = json::json_string_field(payload_json, "fuelUnit")) {
    if (*unit != "kg" && *unit != "lb") {
      return refused("unknown fuel unit: " + *unit);
    }
    if (auto failed = save("fuel_unit", *unit)) {
      return *failed;
    }
    g_fuel_in_lb = *unit == "lb";
    if (g_logbook) {
      g_logbook->set_fuel_in_lb(g_fuel_in_lb);
    }
  }
  return std::nullopt;
}

// The voice the pilot's own calls are read back in.
std::optional<LocalAnswer> save_own_voice(const std::string &payload_json) {
  namespace json = zoal_atc::transport;
  if (const auto my_voice = json::json_uint_field(payload_json, "myVoice")) {
    if (*my_voice > zoal_atc::tts::voice_catalogue().size()) {
      return refused("there is no such voice");
    }
    if (auto failed = save("my_voice", std::to_string(*my_voice))) {
      return *failed;
    }
    g_my_voice = *my_voice;
  }
  return std::nullopt;
}

// The HUD's switches, its mode and layout, and the traffic labels.
std::optional<LocalAnswer> save_hud_choices(const std::string &payload_json) {
  namespace json = zoal_atc::transport;
  // The switches, each kept here and told to the HUD.
  struct Switch {
    const char *field;
    const char *key;
    bool *value;
  };
  for (const Switch &s : {Switch{"autoReadback", "auto_readback", &g_auto_readback},
                          Switch{"hudTyping", "hud_typing", &g_hud_typing},
                          Switch{"pushbackTug", "pushback_tug", &g_pushback_tug},
                          Switch{"hudTranscript", "hud_transcript", &g_hud_transcript},
                          Switch{"hudOverheard", "hud_overheard", &g_hud_overheard},
                          Switch{"radioOwnOnly", "radio_own_only", &g_radio_own_only}}) {
    const auto on = json::json_bool_field(payload_json, s.field);
    if (!on.has_value()) {
      continue;
    }
    if (auto failed = save(s.key, bool_text(*on))) {
      return *failed;
    }
    *s.value = *on;
    zoal_atc::xplane::hud_settings_changed(std::string(R"({")") + s.field + R"(":)" +
                                           bool_text(*on) + "}");
  }
  if (const auto hud_mode = json::json_string_field(payload_json, "hudMode")) {
    const std::string mode =
        zoal_atc::gui::hud_mode_name(zoal_atc::gui::hud_mode_from_name(*hud_mode));
    if (mode != *hud_mode) {
      return refused("unknown HUD mode: " + *hud_mode);
    }
    if (auto failed = save("hud_mode", mode)) {
      return *failed;
    }
    g_hud_mode = mode;
    zoal_atc::xplane::hud_settings_changed(R"({"hudMode":")" + mode + R"("})");
  }
  if (const auto hud_layout = json::json_string_field(payload_json, "hudLayout")) {
    const std::string layout =
        zoal_atc::gui::hud_layout_name(zoal_atc::gui::hud_layout_from_name(*hud_layout));
    if (layout != *hud_layout) {
      return refused("unknown HUD layout: " + *hud_layout);
    }
    if (auto failed = save("hud_layout", layout)) {
      return *failed;
    }
    g_hud_layout = layout;
    zoal_atc::xplane::hud_settings_changed(R"({"hudLayout":")" + layout + R"("})");
  }
  if (const auto mode = json::json_string_field(payload_json, "labelMode")) {
    const std::string known =
        zoal_atc::gui::label_mode_name(zoal_atc::gui::label_mode_from_name(*mode));
    if (known != *mode) {
      return refused("unknown label mode: " + *mode);
    }
    if (auto failed = save("traffic_label_mode", known)) {
      return *failed;
    }
    g_traffic_label_mode = known;
    push_label_mode();
  }
  return std::nullopt;
}

// Where the HUD was dragged to, saved by the HUD when it is let go, or put
// back by the panel. Either may come alone; both go in one write.
std::optional<LocalAnswer> save_hud_position(const std::string &payload_json) {
  namespace json = zoal_atc::transport;
  const auto hud_right = json::json_uint_field(payload_json, "hudRight");
  const auto hud_top = json::json_uint_field(payload_json, "hudTop");
  if (hud_right.has_value() || hud_top.has_value()) {
    if (hud_right.value_or(0) > 100000 || hud_top.value_or(0) > 100000) {
      return refused("the HUD is not that far off the screen");
    }
    std::string updated = read_file(g_config_path).value_or(std::string());
    if (hud_right.has_value()) {
      updated = json::upsert_config_value(updated, "hud_right", std::to_string(*hud_right));
    }
    if (hud_top.has_value()) {
      updated = json::upsert_config_value(updated, "hud_top", std::to_string(*hud_top));
    }
    if (!write_config_atomically(g_config_path, updated)) {
      return refused("could not write " + g_config_path);
    }
    g_hud_right = hud_right.value_or(g_hud_right);
    g_hud_top = hud_top.value_or(g_hud_top);
    zoal_atc::xplane::hud_settings_changed(R"({"hudRight":)" + std::to_string(g_hud_right) +
                                           R"(,"hudTop":)" + std::to_string(g_hud_top) + "}");
  }
  return std::nullopt;
}

// Whisper's size is saved for the next start: the model hearing the pilot
// is not changed under a flight, and a larger one may first have to be
// downloaded.
std::optional<LocalAnswer> save_whisper(const std::string &payload_json) {
  namespace json = zoal_atc::transport;
  if (const auto stt_model = json::json_string_field(payload_json, "sttModel")) {
    if (zoal_atc::models::stt_size_or_default(*stt_model) != *stt_model) {
      return refused("unknown whisper size: " + *stt_model);
    }
    if (auto failed = save("stt_model", *stt_model)) {
      return *failed;
    }
    log_line("whisper " + *stt_model + " chosen from the panel; it hears you from the next start");
  }
  // The device is changed at once: the next turn is transcribed on it.
  if (const auto stt_device = json::json_string_field(payload_json, "sttDevice")) {
    if (*stt_device != "gpu" && *stt_device != "cpu") {
      return refused("unknown device: " + *stt_device);
    }
    if (auto failed = save("stt_device", *stt_device)) {
      return *failed;
    }
    g_stt_on_cpu = *stt_device == "cpu";
    if (g_whisper != nullptr) {
      g_whisper->set_use_gpu(!g_stt_on_cpu);
    }
    log_line(std::string("whisper moved to the ") + (g_stt_on_cpu ? "CPU" : "GPU") +
             " from the panel");
  }
  return std::nullopt;
}

// The HUD's size and the taxi lights are read when X-Plane starts, so saving
// one writes the line and says so in the log. Nothing changes under a
// flight, which is the same bargain whisper's model makes.
std::optional<LocalAnswer> save_next_start_settings(const std::string &payload_json) {
  namespace json = zoal_atc::transport;
  if (const auto scale = json::json_number_field(payload_json, "hudScale")) {
    if (*scale < kHudScaleMin || *scale > kHudScaleMax) {
      return refused("the HUD is drawn between " + std::to_string(kHudScaleMin) + " and " +
                     std::to_string(kHudScaleMax) + " times its size");
    }
    if (auto failed = save("hud_scale", trim_number(*scale))) {
      return *failed;
    }
    log_line("HUD scale set from the panel; it draws at that size from the next start");
  }
  if (const auto lights = json::json_string_field(payload_json, "taxiLights")) {
    if (*lights != "always" && *lights != "matching" && *lights != "off") {
      return refused("unknown taxi lights mode: " + *lights);
    }
    if (auto failed = save("taxi_lights", *lights)) {
      return *failed;
    }
    log_line("taxi lights set from the panel to " + *lights + "; they light from the next start");
  }
  if (const auto pulse = json::json_number_field(payload_json, "taxiPulse")) {
    if (*pulse != 0.0 && (*pulse < kTaxiPulseMin || *pulse > kTaxiPulseMax)) {
      return refused("the taxi lights pulse between " + std::to_string(kTaxiPulseMin) + " and " +
                     std::to_string(kTaxiPulseMax) +
                     " a second, or 0 to "
                     "leave them steady");
    }
    if (auto failed = save("taxi_lights_pulse", trim_number(*pulse))) {
      return *failed;
    }
    log_line("taxi lights pulse set from the panel; it runs at that rate from the "
             "next start");
  }
  return std::nullopt;
}

// save_settings: the preferences the panel and the HUD change. Each field may
// come alone, since a save names only what it changes, and the first one that
// is refused stops the rest.
LocalAnswer save_settings(const std::string &payload_json) {
  namespace json = zoal_atc::transport;
  if (g_config_path.empty()) {
    return refused("no config file path is known");
  }
  // An unknown theme is refused before anything else is saved.
  const auto theme_field = json::json_string_field(payload_json, "theme");
  std::optional<std::string> theme;
  if (theme_field.has_value()) {
    theme = zoal_atc::gui::known_panel_theme(*theme_field);
    if (!theme.has_value()) {
      return refused("unknown theme: " + *theme_field);
    }
  }
  for (const auto step : {save_pilot_id, save_callsign, save_language, save_logbook_preferences,
                          save_own_voice, save_hud_choices, save_hud_position, save_whisper}) {
    if (auto failed = step(payload_json)) {
      return *failed;
    }
  }
  if (theme.has_value()) {
    if (auto failed = save("panel_theme", *theme)) {
      return *failed;
    }
    // The panel saved it and knows from this answer; the HUD learns here.
    const std::string changed = R"({"theme":")" + *theme + R"("})";
    zoal_atc::xplane::panel_settings_changed(changed);
    zoal_atc::xplane::hud_settings_changed(changed);
  }
  if (auto failed = save_next_start_settings(payload_json)) {
    return *failed;
  }
  return LocalAnswer{true, settings_json(), ""};
}

// save_connection_settings: the console token.
LocalAnswer save_connection_settings(const std::string &payload_json) {
  const auto token = zoal_atc::transport::json_string_field(payload_json, "token");
  if (!token.has_value()) {
    return refused("the request carried no token");
  }
  // The same fence the config parser applies, refused here so the pilot is told
  // rather than finding the value silently dropped on the next start.
  if (!zoal_atc::transport::token_is_safe(*token)) {
    return refused("a token cannot contain a control character");
  }
  if (auto failed = save("token", *token)) {
    return *failed;
  }
  // Present-or-absent, never the value: the log is the one artifact a pilot
  // pastes into a bug report.
  log_line(token->empty() ? "console token cleared from the panel"
                          : "console token set from the panel");
  // Swap it on the live socket and drop the connection, so the status line
  // shows whether the new credential works instead of waiting for a restart.
  if (g_websocket) {
    g_websocket->reauthenticate(*token);
  }
  return LocalAnswer{true, connection_settings_json(), ""};
}

} // namespace

std::optional<LocalAnswer> handle_local_gui_action(const std::string &action,
                                                   const std::string &payload_json) {
  if (action == "open_panel") {
    // The HUD's way into the full panel. Local because it is a window on this
    // computer, and because the moment a pilot reaches for the panel may well
    // be the moment the console has gone quiet.
    zoal_atc::xplane::show_panel();
    return LocalAnswer{true, R"({"opened":true})", ""};
  }
  if (action == "end_flight_session") {
    // The console ends the session; here it ends the flight's log. Not in the
    // air, where the flight and its hours go on.
    if (read_i(g_datarefs.onground_any) != 0) {
      end_flight_log();
    }
    return std::nullopt;
  }
  if (action == "tune_radio") {
    // The pilot's own radio, so the plugin turns the knob itself. The bridge
    // runs local actions on the main thread, where datarefs may be written, and
    // answering here means tuning works with the console unreachable too.
    const auto tune = zoal_atc::telemetry::parse_panel_tune_request(payload_json);
    if (!tune.command.valid) {
      return refused(tune.error);
    }
    if (!apply_radio_tune(tune.command)) {
      return refused("this aircraft has no COM frequency dataref");
    }
    return LocalAnswer{true, zoal_atc::telemetry::build_panel_tune_answer(tune.command), ""};
  }
  if (action == "connection_settings") {
    return LocalAnswer{true, connection_settings_json(), ""};
  }
  if (action == "settings") {
    return LocalAnswer{true, settings_json(), ""};
  }
  if (action == "save_settings") {
    return save_settings(payload_json);
  }
  if (action == "save_connection_settings") {
    return save_connection_settings(payload_json);
  }
  // Not ours: the bridge proxies it to the console as usual.
  return std::nullopt;
}

} // namespace zoal_atc::xplane::plugin
