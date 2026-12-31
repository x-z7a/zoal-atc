// The plugin's entry points, its flight loop and the order things start and
// stop in. What each part does lives beside it:
//
//   plugin_runtime    the log, the clocks, the console connection
//   plugin_config     zoal_atc.cfg: the endpoint, identity and preferences
//   plugin_settings   the panel's local actions (settings, token, radio tune)
//   plugin_models     whisper and the controllers' voices, fetched and loaded
//   plugin_update     the plugin's own releases, announced and installed
//   plugin_receiver   the thread reading the console's frames
//   plugin_ptt        the push-to-talk command
//   plugin_new_flight a new flight noticed in the sim
//   plugin_flight_log the flight's hours, timed for the logbook
//   atc_speech        replies and own calls played on the COM radio
//   sim_datarefs      the datarefs and the radios
//   sim_telemetry     the telemetry stream, queries and tunes
//   sim_weather       the nearest airport and its METAR

#include "atc_speech.hpp"
#include "hud_window.hpp"
#include "panel_window.hpp"
#include "plugin_config.hpp"
#include "plugin_flight_log.hpp"
#include "plugin_models.hpp"
#include "plugin_new_flight.hpp"
#include "plugin_ptt.hpp"
#include "plugin_receiver.hpp"
#include "plugin_runtime.hpp"
#include "plugin_settings.hpp"
#include "plugin_update.hpp"
#include "sim_datarefs.hpp"
#include "sim_telemetry.hpp"
#include "sim_weather.hpp"
#include "taxi_lights.hpp"
#include "traffic_layer.hpp"
#include "zoal_atc/gui/i18n.hpp"
#include "zoal_atc/gui/panel_paths.hpp"
#include "zoal_atc/taxi/lead_on_lights.hpp"
#include "zoal_atc/taxi/taxi_route.hpp"

#include <XPLMDataAccess.h>
#include <XPLMPlugin.h>
#include <XPLMProcessing.h>
#include <XPLMUtilities.h>

#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>

using zoal_atc::transport::AsyncWebSocketPttSink;
using zoal_atc::transport::host_header;
using zoal_atc::transport::WebSocketClient;
using namespace zoal_atc::xplane::plugin;

namespace {

constexpr const char *kNativePathsFeature = "XPLM_USE_NATIVE_PATHS";
// The capability that tells the console this cockpit says when it has finished
// playing something overheard that carries a heard_id, so the console's own AI
// aircraft wait for the pilot here to hear it before they act on it
// (x-z7a/atc#1135).
constexpr const char *kHeardAckCapability = "heard_ack_v1";

// Declared with traffic_v1: this plugin draws only the aircraft near the
// camera and keeps the rest on TCAS, so the console may send every aircraft
// flown around this one, the ones only heard on the radio included
// (docs/traffic-protocol.md).
constexpr const char *kTrafficFarCapability = "traffic_far_v1";

// The release tag this build was made from (CMakeLists.txt); "dev" when it was
// built from a tree git could not describe.
#ifdef ZOAL_ATC_VERSION
constexpr const char *kVersion = ZOAL_ATC_VERSION;
#else
constexpr const char *kVersion = "dev";
#endif

XPLMFlightLoopID g_flight_loop = nullptr;

// sync_gui_connection tells the GUI bridge whether the socket is up, from the
// socket itself and every frame.
//
// It used to be told only when a frame arrived from the console, so after a
// reconnect the panel stayed "unreachable" until the console happened to send
// something: requests were refused as disconnected and the subscribe that would
// have prompted an answer was never sent.
void sync_gui_connection(std::uint64_t now_ms) {
  static std::uint64_t seen_generation = 0;
  const bool up = websocket_connected();
  if (up) {
    const std::uint64_t generation = g_websocket->connection_generation();
    if (generation != seen_generation) {
      // A different connection from the one the bridge subscribed on, even if
      // the bridge never saw the old one drop. Drop it here so everything owed
      // to the dead socket fails and the new one is subscribed afresh.
      seen_generation = generation;
      g_gui_bridge.set_connected(false, now_ms);
    }
  }
  g_gui_bridge.set_connected(up, now_ms);
}

// process_gui_bridge is the main-thread half of the GUI proxy: it expires stale
// panel requests, publishes whatever the panel asked for, and lets the panel
// and the HUD drain the results. Everything they see passes through here.
void process_gui_bridge() {
  const std::uint64_t now = monotonic_ms();
  sync_gui_connection(now);
  detect_airport_change_new_flight(now);
  run_auto_new_flight_actions(now);
  g_gui_bridge.tick(now);
  zoal_atc::xplane::tick_hud();
  // Arm the transcript gate before a new call is forwarded to the console.
  g_gui_bridge.hold_controller_log(pilot_has_the_radio());
  if (g_transport_sink) {
    const auto frames = g_gui_bridge.take_socket_frames();
    for (const auto &frame : frames) {
      g_transport_sink->publish_text(frame);
    }
  }
  for (const auto &line : g_gui_bridge.take_log_lines()) {
    log_line(line);
  }
  zoal_atc::xplane::tick_panel();
}

float flight_loop_callback(float, float, int, void *) {
  service_models();
  service_update();
  tick_ptt();
  process_gui_bridge();
  process_atc_replies();
  zoal_atc::xplane::traffic_layer::tick();
  zoal_atc::xplane::taxi_lights::tick();

  const double now_secs = read_f(g_datarefs.total_running_time_sec);
  check_nearest_airport(now_secs);
  tick_flight_log();
  process_pending_radio_tunes();
  sample_and_send_telemetry(now_secs);
  process_pending_queries();
  resend_metar_after_websocket_reconnect(now_secs);
  tick_metar(now_secs);
  return -1.0f;
}

// The HUD first: the panel's menu finds the HUD's toggle command by name.
void start_windows() {
  zoal_atc::xplane::PanelConfig panel_config;
  panel_config.plugin_version = kVersion;
  panel_config.bridge = &g_gui_bridge;
  panel_config.steady_ms = monotonic_ms;
  zoal_atc::xplane::HudCockpit cockpit;
  cockpit.radio = [] {
    const int com = selected_com() == 2 ? 2 : 1;
    return std::make_pair(com, tuned_com_hz(com));
  };
  cockpit.airborne = [] { return read_i(g_datarefs.onground_any) == 0; };
  cockpit.speak_own_call = speak_own_call;
  cockpit.controller_speech_pending = controller_speech_pending;
  // A pressed or typed call is keying up (x-z7a/atc#1143).
  const auto may_key_up = [] { return pilot_may_key_up(); };
  cockpit.may_key_up = may_key_up;
  panel_config.may_key_up = may_key_up;
  // Only where there are voices to wait for.
  cockpit.speaks_replies = [] { return g_synthesis != nullptr; };
  zoal_atc::xplane::start_hud(g_gui_bridge, monotonic_ms, std::move(cockpit));
  zoal_atc::xplane::start_panel(panel_config);
}

// The radio log on the pilot's disk, beside the models.
void start_logbook(const std::string &plugin_root) {
  g_logbook =
      std::make_unique<zoal_atc::gui::Logbook>(zoal_atc::gui::join_path(plugin_root, "logbook"));
  if (const std::size_t removed = g_logbook->remove_daily_logs(); removed > 0) {
    log_line("logbook: removed " + std::to_string(removed) + " logs in the old one-a-day format");
  }
  g_logbook->set_keep(static_cast<std::size_t>(g_logbook_keep));
  g_logbook->set_language(zoal_atc::gui::ui_language());
  g_gui_bridge.set_event_observer([](const zoal_atc::gui::GuiEvent &event) {
    if (event.event == "comm_log" && g_logbook) {
      g_logbook->record(event.payload_json);
    } else if (event.event == "flight_plan") {
      queue_flight_plan(event.payload_json);
    }
  });
}

// Other pilots and the console's AI aircraft, drawn with XPMP2. Declared only
// when there are CSL models to draw them with; a folder chosen later in the
// panel declares it then, and is kept as csl_path.
bool start_traffic(const std::string &plugin_root, const std::string &system_path) {
  zoal_atc::xplane::traffic_layer::Hooks traffic_hooks;
  traffic_hooks.save_csl = [](const std::string &folder, std::string *why) {
    if (!save_config_value("csl_path", folder, why)) {
      return false;
    }
    log_line("csl_path set from the panel: " + folder);
    return true;
  };
  traffic_hooks.started = [] {
    if (g_websocket) {
      g_websocket->add_capability("traffic_v1");
      g_websocket->add_capability(kTrafficFarCapability);
    }
  };
  return zoal_atc::xplane::traffic_layer::start(
      plugin_root, system_path,
      config_value(read_file(g_config_path).value_or(std::string()), "csl_path")
          .value_or(std::string()),
      std::move(traffic_hooks));
}

// Follow the greens: Ground's read-back taxi route, lit ahead of the aircraft.
// taxi_lights in zoal_atc.cfg is the pilot's: always (the default, whatever
// scenery the console drew the route from), matching (only when this sim draws
// the field from the same scenery), or off. taxi_lights_pulse is how fast the
// pulse runs along them, in lights a second, or off.
bool start_taxi_lights(const std::string &plugin_root, const std::string &system_path) {
  const std::string taxi_config = read_file(g_config_path).value_or(std::string());
  return zoal_atc::xplane::taxi_lights::start(
      plugin_root, system_path,
      zoal_atc::taxi::parse_lights_mode(
          config_value(taxi_config, "taxi_lights").value_or(std::string())),
      zoal_atc::taxi::parse_pulse_rate(
          config_value(taxi_config, "taxi_lights_pulse").value_or(std::string())));
}

} // namespace

PLUGIN_API int XPluginStart(char *name, char *sig, char *desc) {
  // Opt in before asking XPLM for any paths. On macOS this makes
  // XPLMGetSystemPath return POSIX paths instead of legacy HFS paths.
  XPLMEnableFeature(kNativePathsFeature, 1);

  std::snprintf(name, 256, "zoal-atc %s", kVersion);
  std::snprintf(sig, 256, "ai.zoal.atc");
  std::snprintf(desc, 256, "Audio-driven ATC AI edge plugin");

  start_windows();

  char system_path[1024] = {};
  XPLMGetSystemPath(system_path);

  create_recorder();
  auto endpoint = resolve_console_endpoint(std::string(system_path));
  if (!zoal_atc::transport::token_is_safe(endpoint.auth_token)) {
    log_line("console token contains a control character; dropping it");
    endpoint.auth_token.clear();
  }
  // Publish the resolved identity before anything builds a frame, so the
  // session_id every frame carries names this installation rather than the old
  // shared constant (phase22 M1).
  g_client_id = endpoint.client_id;
  // The panel shows this beside the token so the pilot can see which console
  // the credential is for. Read-only there, and built before the move.
  g_console_label = "ws://" + host_header(endpoint) + endpoint.path;
  const std::string endpoint_description =
      g_console_label + (endpoint.auth_token.empty() ? " (no token)" : " (token set)");
  {
    // Both models ship in the plugin folder, beside the .xpl's own directory.
    char binary[1024] = {};
    XPLMGetPluginInfo(XPLMGetMyID(), nullptr, binary, nullptr, nullptr);
    const std::string plugin_root = zoal_atc::gui::plugin_root_from_binary_path(binary);

    start_logbook(plugin_root);
    start_update(plugin_root, kVersion);
    // A model is loaded now when it is already here and this build's, so its
    // capability goes in the first hello.
    prepare_models(zoal_atc::gui::join_path(plugin_root, "models"), &endpoint.capabilities);
    if (start_traffic(plugin_root, system_path)) {
      endpoint.capabilities.push_back("traffic_v1");
      endpoint.capabilities.push_back(kTrafficFarCapability);
    }
    if (start_taxi_lights(plugin_root, system_path)) {
      endpoint.capabilities.push_back(zoal_atc::taxi::kTaxiRouteCapability);
    }
    // Every overheard transmission that asks is answered, played or not.
    endpoint.capabilities.push_back(kHeardAckCapability);
    finish_preparing_models(&endpoint.capabilities);
  }
  g_websocket = std::make_unique<WebSocketClient>(std::move(endpoint));
  // Installed once the socket exists, because saving a token re-dials it.
  g_gui_bridge.set_local_action(handle_local_gui_action);
  g_transport_sink = std::make_unique<AsyncWebSocketPttSink>(
      *g_websocket, frame_session_id(),
      [](const std::string &reason) { log_line("websocket send failed: " + reason); });
  if (g_transcriber) {
    g_transport_sink->set_transcriber(g_transcriber.get(), &g_stt_prompt);
  }

  // Dataref sampling + the sim's weather.
  g_datarefs.resolve();
  start_weather(std::string(system_path));

  start_reply_receiver();
  start_ptt(*g_transport_sink);

  XPLMCreateFlightLoop_t loop_params{};
  loop_params.structSize = sizeof(loop_params);
  loop_params.phase = xplm_FlightLoop_Phase_AfterFlightModel;
  loop_params.callbackFunc = flight_loop_callback;
  g_flight_loop = XPLMCreateFlightLoop(&loop_params);
  XPLMScheduleFlightLoop(g_flight_loop, -1.0f, true);

  log_line("plugin started; bind command zoal_atc/ptt for push-to-talk");
  log_line("enabled XPLM_USE_NATIVE_PATHS for POSIX SDK paths");
  log_line("console endpoint: " + endpoint_description);
  log_line("override with " + std::string(kConfigRelativePath) +
           " (url = ws://host[:port]/plugin, token = ...)");
  return 1;
}

PLUGIN_API void XPluginStop() {
  zoal_atc::xplane::stop_hud();
  zoal_atc::xplane::stop_panel();

  if (g_flight_loop) {
    XPLMDestroyFlightLoop(g_flight_loop);
    g_flight_loop = nullptr;
  }
  g_models.reset(); // stops a download in progress and joins its thread
  stop_update();    // the same for a release being fetched

  stop_ptt();
  stop_weather(); // joins the worker before the sink goes away
  stop_speech();
  g_gui_bridge.hold_controller_log(false);
  stop_reply_receiver();
  zoal_atc::xplane::traffic_layer::stop(); // after the receiver: nothing offers frames now
  zoal_atc::xplane::taxi_lights::stop();
  g_synthesis_for_replies.store(nullptr);
  g_synthesis.reset();      // joins the synthesis thread
  g_transport_sink.reset(); // joins the transcription thread first
  g_whisper = nullptr;
  g_transcriber.reset();
  g_websocket.reset();
  // The receiver thread is gone, so nothing can be writing a line.
  g_gui_bridge.set_event_observer(nullptr);
  end_flight_log();
  g_logbook.reset();
  release_recorder();
  log_line("plugin stopped");
}

PLUGIN_API int XPluginEnable() {
  zoal_atc::xplane::traffic_layer::enable();
  return 1;
}

PLUGIN_API void XPluginDisable() { zoal_atc::xplane::traffic_layer::disable(); }

PLUGIN_API void XPluginReceiveMessage(XPLMPluginID in_from, int message, void *param) {
  if (in_from != XPLM_PLUGIN_XPLANE) {
    return;
  }
  // Another aircraft, or this one put at another airport: either way the flight
  // being timed is over.
  if (message == XPLM_MSG_AIRPORT_LOADED ||
      (message == XPLM_MSG_PLANE_LOADED && reinterpret_cast<std::intptr_t>(param) == 0)) {
    end_flight_log();
  }
  if (message == XPLM_MSG_PLANE_LOADED && reinterpret_cast<std::intptr_t>(param) == 0) {
    queue_auto_new_flight("XPLM_MSG_PLANE_LOADED", monotonic_ms());
  }
}
