#include "zoal_atc/gui/gui_bridge.hpp"
#include "zoal_atc/models/model_provisioner.hpp"
#include "zoal_atc/gui/panel_paths.hpp"
#include "zoal_atc/gui/panel_theme.hpp"
#include "zoal_atc/ptt/miniaudio_audio_recorder.hpp"
#include "zoal_atc/ptt/push_to_talk_controller.hpp"
#include "zoal_atc/stt/transcriber.hpp"
#include "zoal_atc/stt/whisper_transcriber.hpp"
#include "zoal_atc/telemetry/telemetry_frame.hpp"
#include "zoal_atc/tts/synthesis.hpp"
#include "zoal_atc/tts/kokoro_synthesizer.hpp"
#include "zoal_atc/tts/voice_catalogue.hpp"
#include "zoal_atc/transport/async_websocket_ptt_sink.hpp"
#include "zoal_atc/transport/endpoint_config.hpp"
#include "zoal_atc/transport/json_util.hpp"
#include "zoal_atc/transport/speech_text.hpp"
#include "zoal_atc/gui/i18n.hpp"
#include "zoal_atc/gui/hud_layout.hpp"
#include "zoal_atc/gui/hud_model.hpp"
#include "zoal_atc/gui/logbook.hpp"
#include "zoal_atc/transport/websocket_client.hpp"
#include "zoal_atc/weather/metar.hpp"
#include "hud_window.hpp"
#include "panel_window.hpp"
#include "taxi_lights.hpp"
#include "zoal_atc/taxi/lead_on_lights.hpp"
#include "zoal_atc/taxi/taxi_route.hpp"
#include "traffic_layer.hpp"

#include <XPLMDataAccess.h>
#include <XPLMNavigation.h>
#include <XPLMPlugin.h>
#include <XPLMProcessing.h>
#include <XPLMScenery.h>
#include <XPLMSound.h>
#include <XPLMUtilities.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <limits>
#include <condition_variable>
#include <cstdio>
#include <random>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <map>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

using zoal_atc::ptt::MiniaudioAudioRecorder;
using zoal_atc::ptt::PttEvent;
using zoal_atc::ptt::PttEventSink;
using zoal_atc::ptt::PttEventType;
using zoal_atc::ptt::PushToTalkConfig;
using zoal_atc::ptt::PushToTalkController;
using zoal_atc::telemetry::TelemetryRateController;
using zoal_atc::telemetry::TelemetrySnapshot;
using zoal_atc::transport::AsyncWebSocketPttSink;
using zoal_atc::transport::WebSocketClient;
using zoal_atc::transport::WebSocketEndpoint;
using zoal_atc::transport::apply_config_text;
using zoal_atc::transport::host_header;
using zoal_atc::transport::parse_websocket_url;
using zoal_atc::transport::json_bool_field;
using zoal_atc::transport::json_string_field;
using zoal_atc::transport::json_uint_field;

namespace {

constexpr const char *kCommandName = "zoal_atc/ptt";
constexpr const char *kLogPrefix = "[zoal-atc] ";

// Phase 22 M1: what used to be a compile-time constant here made every plugin
// ever built claim to be the same aircraft, so two connected pilots merged into
// one flight. The console now attributes frames to the socket they arrived on
// and treats this field as advisory, but it still carries the installation's
// own identity so logs on both ends name the same aircraft.
//
// Empty until resolve_console_endpoint runs; the legacy value is the fallback
// so a frame emitted before then still reads as the single legacy flight.
std::string g_client_id;

std::string frame_session_id() {
  return g_client_id.empty() ? std::string("xplane-user") : g_client_id;
}
constexpr const char *kNativePathsFeature = "XPLM_USE_NATIVE_PATHS";

XPLMCommandRef g_ptt_command = nullptr;
XPLMFlightLoopID g_flight_loop = nullptr;
std::unique_ptr<MiniaudioAudioRecorder> g_recorder;
std::unique_ptr<WebSocketClient> g_websocket;
std::unique_ptr<AsyncWebSocketPttSink> g_transport_sink;
std::unique_ptr<PttEventSink> g_sink;
std::unique_ptr<PushToTalkController> g_ptt;
// The prompt the console sent for transcribing this flight's push-to-talk, and
// the transcriber that uses it when the plugin was built with one and the model
// loaded. Without it every push-to-talk turn is cancelled.
zoal_atc::stt::PromptHolder g_stt_prompt;
std::unique_ptr<zoal_atc::stt::Transcriber> g_transcriber;
// g_transcriber as whisper, so the panel can move it between GPU and CPU.
zoal_atc::stt::WhisperTranscriber *g_whisper = nullptr;
// The pilot's whisper (x-z7a/zoal-atc#66): stt_model and stt_device in
// zoal_atc.cfg. The size is chosen at startup and used for the whole session;
// the device can be changed in flight.
std::string g_stt_size = "small";
bool g_stt_on_cpu = false;
// The manifest's whisper model hearing the pilot this session. It is the
// chosen size's once that is on disk; until then it is the small model the
// release ships, and the chosen one is fetched for the next start.
std::string g_stt_model = zoal_atc::models::kSttModel;
// The controllers' voices. Without them nothing in the cockpit speaks, and
// every reply is acknowledged as not delivered.
std::unique_ptr<zoal_atc::tts::SynthesisQueue> g_synthesis;
// g_synthesis as the reply-receiver thread reads it. The voices can now
// arrive after that thread has started, made on the main thread, so it is
// published here once they exist; it outlives the receiver, which stops first.
std::atomic<zoal_atc::tts::SynthesisQueue *> g_synthesis_for_replies{nullptr};
// The models this build pins, made present off the main thread when they are
// missing or out of date, so X-Plane goes on loading while they download.
std::unique_ptr<zoal_atc::models::ModelProvisioner> g_models;
std::map<std::string, int> g_model_progress_logged;
// The models g_models was given, in its order.
std::vector<std::string> g_provisioned_models;
std::string g_models_dir;
// The voices ship inside the plugin folder, under models/, beside whisper's
// model, whose file is the manifest's for the size the pilot chose.
constexpr const char *kTtsModelName = "kokoro-multi-lang-v1_0";
// The capability that tells the console this cockpit speaks the voice
// catalogue, so it may name any voice in it. A console never sends a number
// past the stock English voices to a client that did not declare it.
constexpr const char *kVoiceCatalogueCapability = "voice_catalogue_2";
// The capability that tells the console this cockpit says when it has finished
// playing something overheard that carries a heard_id, so the console's own AI
// aircraft wait for the pilot here to hear it before they act on it
// (x-z7a/atc#1135).
constexpr const char *kHeardAckCapability = "heard_ack_v1";
// How long a reply waits for its first sentence before it is given up as not
// delivered. Synthesis is a second or two; this is for a model that hung.
constexpr std::uint64_t kSynthesisDeadlineMs = 12000;
// The breath between two sentences of one transmission.
constexpr std::uint64_t kSentenceGapMs = 120;
std::atomic_bool g_reply_receiver_stopping{false};
std::thread g_reply_receiver_thread;
std::mutex g_reply_mutex;

// The panel's and the HUD's proxy to the console. It outlives every connection
// and is safe to hand to them before the socket exists, because it is only
// ever a queue: the receiver thread feeds it, the flight loop drains it, and neither
// waits on the other.
zoal_atc::gui::GuiBridge g_gui_bridge;

// The console commands the sampling rate/subscription (P2-M4); the controller
// honors a commanded interval and falls back to the local policy when none is
// set (no command yet, or cleared on disconnect). Declared here (ahead of the
// reply-receiver loop that applies commands) and guarded by g_rate_mutex since
// that thread writes while the flight loop reads.
TelemetryRateController g_rate_controller;
std::mutex g_rate_mutex;

struct AutoNewFlightActions {
  bool end_flight_pending = false;
  bool reload_plan_pending = false;
  bool was_paused = false;
  bool airport_changed_while_paused = false;
  std::uint64_t unpaused_at_ms = 0;
  std::uint64_t last_queued_ms = 0;
};
AutoNewFlightActions g_auto_new_flight_actions;
constexpr std::uint64_t kAutoNewFlightCooldownMs = 30'000;
constexpr std::uint64_t kAirportChangeAfterUnpauseWindowMs = 15'000;

// One-off telemetry pull queries (P2-M4 T4): the reply-receiver thread parses a
// telemetry_query and enqueues it here; the flight loop drains and services it on
// the main thread (XPLM dataref reads must not happen off the main thread).
std::vector<zoal_atc::telemetry::TelemetryQuery> g_pending_queries;
std::mutex g_query_mutex;

// Radio tune commands are parsed on the receiver thread but applied on the
// flight loop thread because XPLM dataref writes are main-thread-only.
std::vector<zoal_atc::telemetry::RadioTuneCommand> g_pending_radio_tunes;
std::mutex g_radio_tune_mutex;

struct ATCReplyMessage {
  std::string session_id;
  std::string category;
  std::string text;
  bool speak = false;
  std::uint64_t generation = 0;
  // voice is the console's voice for the station sending this, numbered from
  // one; zero is the default.
  std::uint64_t voice = 0;
  // frequency_hz is the channel the controller said it on; zero from a
  // console that does not name one.
  std::uint64_t frequency_hz = 0;
  // language is the language text is in, an ISO 639-1 code; empty from a
  // console that does not name one, which is English.
  std::string language;
  // pilot is another aircraft's call, overheard (speaker "pilot"): said
  // through a cockpit transmitter rather than a ground station's.
  bool pilot = false;
  // heard_id names something overheard the console is waiting on this cockpit
  // to have heard; it is answered with a speak_ack carrying it. Empty for a
  // reply with a generation, and from a console that does not wait.
  std::string heard_id;
  std::uint64_t queued_at_ms = 0;
  bool own_call = false;
  // speech is the reply being synthesised in that voice, started the moment
  // it arrived so it is ready by the time the frequency is free. Empty only
  // when the voices could not be loaded, and the reply is then reported
  // undelivered rather than spoken by anything else.
  std::shared_ptr<zoal_atc::tts::Speech> speech;
};

std::deque<ATCReplyMessage> g_reply_queue;
// Only the main thread queues and plays the pilot's transmissions.
std::deque<ATCReplyMessage> g_own_calls;

// SpeechDeliveryInfo is what the speak_ack reports about how a reply went out:
// whether it was played at all, why the acknowledgement was sent when it was,
// and how long the audio was and took.
struct SpeechDeliveryInfo {
  bool api_called = false;
  std::string ack_basis = "speech_not_started";
  std::uint64_t plugin_queue_ms = 0;
  std::uint64_t audio_duration_ms = 0;
  std::uint64_t speech_elapsed_ms = 0;
};

struct SentencePlayback {
  std::shared_ptr<const zoal_atc::tts::Audio> audio;
  FMOD_CHANNEL *channel = nullptr;
  bool complete = false;
  FMOD_RESULT status = FMOD_OK;
};

struct ActiveSpeech {
  ATCReplyMessage reply;
  SpeechDeliveryInfo delivery;
  std::uint64_t started_at_ms = 0;
  std::uint64_t synthesis_deadline_ms = 0;
  // A synthesised reply plays a sentence at a time on the COM radio: the next
  // one to play, when the one on the air ends, and its channel.
  std::size_t next_sentence = 0;
  std::uint64_t next_sentence_at_ms = 0;
  std::shared_ptr<SentencePlayback> playing = nullptr;
  // The radio it comes out of, chosen as the first sentence starts so one
  // transmission is never split between two receivers.
  XPLMAudioBus bus = xplm_AudioRadioCom1;
};

std::optional<ActiveSpeech> g_active_speech;

// --- calls made by button (atc docs/architecture/pilot-menu.md) ------------
//
// A call the console took is spoken in the cockpit in the pilot's own voice, so
// the pilot hears themselves call as on a real radio. It uses the same audio
// scheduler as ATC speech and takes precedence over replies still queued.

// The pilot's voice, numbered as the console numbers a station's (entry n-1 of
// the catalogue); zero until the config names one.
std::uint64_t g_my_voice = 0;
// Read back a transmission the moment it has played, by pressing the readback
// the position offers. Off unless the pilot turns it on.
bool g_auto_readback = false;
// The HUD's line to type a call in. Shown unless the pilot turns it off.
bool g_hud_typing = true;
// The HUD's last few transmissions. Shown unless the pilot turns them off.
bool g_hud_transcript = true;
// Whether the HUD shows what other aircraft and their controllers said; off,
// it shows only this pilot's own exchanges. The panel's radio log keeps
// everyone's either way (x-z7a/atc#1135).
bool g_hud_overheard = true;
// The HUD fixed or minimized, and the corner it hangs from, as margins off the
// screen's top right; the defaults until the pilot drags it.
std::string g_hud_mode = "fixed";
unsigned long long g_hud_right = zoal_atc::gui::kDefaultMarginRight;
unsigned long long g_hud_top = zoal_atc::gui::kDefaultMarginTop;
// The radio log on disk, under the plugin folder (gui/logbook.hpp), and how
// many files each of its folders keeps.
std::unique_ptr<zoal_atc::gui::Logbook> g_logbook;
std::uint64_t g_logbook_keep = zoal_atc::gui::Logbook::kDefaultKeep;
// am_adam: a voice no station is given by default, so a pilot who never picks
// one does not sound like their controller.
constexpr std::uint64_t kDefaultPilotVoice = 12;
// The voice each channel's station last spoke in, so the pilot's never matches.
std::map<std::uint64_t, std::uint64_t> g_station_voice;

std::uint64_t now_ms() {
  return static_cast<std::uint64_t>(XPLMGetElapsedTime() * 1000.0f);
}

std::uint64_t monotonic_ms() {
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
}

void log_line(const std::string &message) {
  XPLMDebugString((std::string(kLogPrefix) + message + "\n").c_str());
}

// Where the console lives. Resolution order, last wins:
//   1. the loopback default (a console running on this machine, unchanged behaviour)
//   2. <X-Plane>/Output/preferences/zoal_atc.cfg
//   3. ZOAL_ATC_CONSOLE_URL / ZOAL_ATC_CONSOLE_TOKEN
//
// X-Plane is usually launched from Finder or Steam, where exported environment
// variables do not reach it, so the file is the path a user can actually rely
// on; the variables exist for a terminal-launched dev run.
constexpr const char *kConfigRelativePath = "Output/preferences/zoal_atc.cfg";

// Nullopt distinguishes "no such file" from "the file is empty": the first is
// a config we should offer to create, the second is one the user emptied on
// purpose and must not be written over.
std::optional<std::string> read_file(const std::string &path) {
  std::FILE *file = std::fopen(path.c_str(), "rb");
  if (file == nullptr) {
    return std::nullopt;
  }
  std::string contents;
  char buffer[4096];
  while (const std::size_t n = std::fread(buffer, 1, sizeof(buffer), file)) {
    contents.append(buffer, n);
  }
  std::fclose(file);
  return contents;
}

// Drops the commented template at `path` so the file is discoverable where it
// is read, not only in the README. Best effort in every direction: an existing
// file is never touched, and a read-only or otherwise unwritable X-Plane
// install is logged and flown past. The template is fully commented, so its
// appearance cannot move the console.
void write_config_template_if_missing(const std::string &path) {
  // "wx" fails if the path already exists, so a config written between the
  // read above and this call is still safe from being clobbered.
  std::FILE *file = std::fopen(path.c_str(), "wbx");
  if (file == nullptr) {
    log_line("could not create " + path +
             "; set the console URL via ZOAL_ATC_CONSOLE_URL instead");
    return;
  }
  const std::string contents =
      zoal_atc::transport::default_config_template();
  const std::size_t written =
      std::fwrite(contents.data(), 1, contents.size(), file);
  const bool complete = written == contents.size();
  if (std::fclose(file) != 0 || !complete) {
    log_line("could not finish writing " + path);
    return;
  }
  log_line("wrote a starter console config to " + path);
}

// Phase 22 M1. The console tells two connected aircraft apart by an identity
// the plugin carries, not by anything in the frames — so it has to be stable
// across restarts, which means it lives in the config file.
//
// It identifies the installation, the way a Mode S address identifies an
// airframe. It is an identifier, not a credential: anyone who learns it can
// claim it, which is what the JWT step (phase22 A2) exists to fix.
std::string generate_client_id() {
  std::random_device rd;
  std::uniform_int_distribution<int> hex(0, 15);
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string id;
  id.reserve(16);
  for (int i = 0; i < 16; ++i) {
    id.push_back(kDigits[hex(rd)]);
  }
  return id;
}

// Appends the generated identity rather than rewriting the file, so a config
// the pilot has edited keeps its comments and its ordering. Failure is logged
// and flown past: an identity that cannot be persisted still works for this
// session, it just will not survive a restart.
void append_client_id(const std::string &path, const std::string &client_id) {
  std::FILE *file = std::fopen(path.c_str(), "ab");
  if (file == nullptr) {
    log_line("could not record client_id in " + path +
             "; this aircraft will get a new identity next start");
    return;
  }
  const std::string block =
      "\n# Identity for this plugin installation, generated on first run.\n"
      "# The console uses it to tell connected aircraft apart. Copying it to\n"
      "# another machine makes both look like the same aircraft.\n"
      "client_id = " +
      client_id + "\n";
  const std::size_t written = std::fwrite(block.data(), 1, block.size(), file);
  const bool complete = written == block.size();
  if (std::fclose(file) != 0 || !complete) {
    log_line("could not finish recording client_id in " + path);
    return;
  }
  log_line("recorded a new client_id in " + path);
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

std::string g_config_path;
std::string g_console_label;

std::string connection_settings_json() {
  const std::string token =
      g_websocket ? g_websocket->auth_token() : std::string();
  return std::string(R"({"token":")") +
         zoal_atc::transport::json_escape(token) + R"(","url":")" +
         zoal_atc::transport::json_escape(g_console_label) + R"("})";
}

// Writes through a temporary and renames, so a crash or a full disk cannot
// leave the pilot with a truncated config and no way to reach a console. The
// file holds their hand-written comments and their client_id, not just our key.
bool write_config_atomically(const std::string &path,
                             const std::string &contents) {
  const std::string temp = path + ".tmp";
  std::FILE *file = std::fopen(temp.c_str(), "wb");
  if (file == nullptr) {
    return false;
  }
  const std::size_t written =
      std::fwrite(contents.data(), 1, contents.size(), file);
  const bool complete = written == contents.size();
  if (std::fclose(file) != 0 || !complete) {
    std::remove(temp.c_str());
    return false;
  }
  // POSIX renames over an existing file atomically; Windows refuses, so the
  // target goes first there and the window is accepted.
#if defined(_WIN32)
  std::remove(path.c_str());
#endif
  if (std::rename(temp.c_str(), path.c_str()) != 0) {
    std::remove(temp.c_str());
    return false;
  }
  return true;
}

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

// config_value reads one key out of the config text, applying the same
// last-one-wins rule the config parser does.
std::optional<std::string> config_value(const std::string &text,
                                        const std::string &key) {
  std::optional<std::string> found;
  std::size_t pos = 0;
  while (pos <= text.size()) {
    const std::size_t end = text.find('\n', pos);
    std::string line = text.substr(pos, end == std::string::npos
                                            ? std::string::npos
                                            : end - pos);
    pos = (end == std::string::npos) ? text.size() + 1 : end + 1;

    const std::size_t hash = line.find('#');
    if (hash != std::string::npos) {
      line = line.substr(0, hash);
    }
    const std::size_t equals = line.find('=');
    if (equals == std::string::npos) {
      continue;
    }
    std::string name = line.substr(0, equals);
    std::string value = line.substr(equals + 1);
    const auto trim = [](std::string &text) {
      const std::size_t first = text.find_first_not_of(" \t\r");
      const std::size_t last = text.find_last_not_of(" \t\r");
      text = (first == std::string::npos) ? std::string()
                                          : text.substr(first, last - first + 1);
    };
    trim(name);
    trim(value);
    if (name == key) {
      found = value;
    }
  }
  return found;
}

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

std::string settings_json() {
  const auto text = read_file(g_config_path).value_or(std::string());
  std::ostringstream out;
  out << R"({"simbriefPilotId":")"
      << zoal_atc::transport::json_escape(
             config_value(text, "simbrief_id").value_or(std::string()))
      << R"(","theme":")"
      << zoal_atc::gui::panel_theme_or_default(
             config_value(text, "panel_theme").value_or(std::string()))
      << R"(","language":")"
      << zoal_atc::transport::reply_language(
             config_value(text, "language").value_or("en"))
      << R"(","myVoice":)" << g_my_voice
      << R"(,"autoReadback":)" << (g_auto_readback ? "true" : "false")
      << R"(,"hudTyping":)" << (g_hud_typing ? "true" : "false")
      << R"(,"hudTranscript":)" << (g_hud_transcript ? "true" : "false")
      << R"(,"hudOverheard":)" << (g_hud_overheard ? "true" : "false")
      << R"(,"hudMode":")" << g_hud_mode << R"(")"
      << R"(,"hudRight":)" << g_hud_right
      << R"(,"hudTop":)" << g_hud_top
      << R"(,"logbookKeep":)" << g_logbook_keep
      << R"(,"sttModel":")"
      << zoal_atc::models::stt_size_or_default(
             config_value(text, "stt_model").value_or(std::string()))
      << R"(","sttModelInUse":")" << stt_size_of(g_stt_model)
      << R"(","sttDevice":")" << (g_stt_on_cpu ? "cpu" : "gpu")
      << R"(","sttGpu":)"
      << (zoal_atc::stt::WhisperTranscriber::gpu_available() ? "true" : "false")
      << "}";
  return out.str();
}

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
  g_hud_transcript = config_value(text, "hud_transcript").value_or("true") != "false";
  g_hud_overheard = config_value(text, "hud_overheard").value_or("true") != "false";
  g_hud_mode = zoal_atc::gui::hud_mode_name(
      zoal_atc::gui::hud_mode_from_name(config_value(text, "hud_mode").value_or("")));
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
  if (g_logbook) {
    g_logbook->set_keep(static_cast<std::size_t>(g_logbook_keep));
    g_logbook->set_language(zoal_atc::gui::ui_language());
  }
}

// Defined with the datarefs below. Writes the COM dataref a tune names and
// reports whether there was one to write.
bool apply_radio_tune(const zoal_atc::telemetry::RadioTuneCommand &cmd);

std::optional<zoal_atc::gui::LocalAnswer>
handle_local_gui_action(const std::string &action,
                        const std::string &payload_json) {
  if (action == "open_panel") {
    // The HUD's way into the full panel. Local because it is a window on this
    // computer, and because the moment a pilot reaches for the panel may well
    // be the moment the console has gone quiet.
    zoal_atc::xplane::show_panel();
    return zoal_atc::gui::LocalAnswer{true, R"({"opened":true})", ""};
  }
  if (action == "tune_radio") {
    // The pilot's own radio, so the plugin turns the knob itself. The bridge
    // runs local actions on the main thread, where datarefs may be written, and
    // answering here means tuning works with the console unreachable too.
    const auto tune = zoal_atc::telemetry::parse_panel_tune_request(payload_json);
    if (!tune.command.valid) {
      return zoal_atc::gui::LocalAnswer{false, "null", tune.error};
    }
    if (!apply_radio_tune(tune.command)) {
      return zoal_atc::gui::LocalAnswer{
          false, "null", "this aircraft has no COM frequency dataref"};
    }
    return zoal_atc::gui::LocalAnswer{
        true, zoal_atc::telemetry::build_panel_tune_answer(tune.command), ""};
  }
  if (action == "connection_settings") {
    return zoal_atc::gui::LocalAnswer{true, connection_settings_json(), ""};
  }
  if (action == "settings") {
    return zoal_atc::gui::LocalAnswer{true, settings_json(), ""};
  }
  if (action == "save_settings") {
    if (g_config_path.empty()) {
      return zoal_atc::gui::LocalAnswer{false, "null",
                                        "no config file path is known"};
    }
    // Either field may come alone: a save names only what it changes.
    const auto theme_field =
        zoal_atc::transport::json_string_field(payload_json, "theme");
    std::optional<std::string> theme;
    if (theme_field.has_value()) {
      theme = zoal_atc::gui::known_panel_theme(*theme_field);
      if (!theme.has_value()) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "unknown theme: " + *theme_field};
      }
    }
    const auto pilot_id =
        zoal_atc::transport::json_string_field(payload_json, "simbriefPilotId");
    if (pilot_id.has_value()) {
      if (!zoal_atc::transport::token_is_safe(*pilot_id)) {
        return zoal_atc::gui::LocalAnswer{
            false, "null", "a pilot ID cannot contain a control character"};
      }
      const auto existing = read_file(g_config_path);
      const std::string updated = zoal_atc::transport::upsert_config_value(
          existing.value_or(std::string()), "simbrief_id", *pilot_id);
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      // Present-or-absent, never the value, like the token above: the log is
      // the artifact a pilot pastes into a bug report.
      log_line(pilot_id->empty() ? "simbrief pilot id cleared from the panel"
                                 : "simbrief pilot id set from the panel");
      // The socket is deliberately left alone. The hello carries the ID, so a
      // console learns the new one on the next connection; until then the panel
      // sends it with an import explicitly. Dropping a live connection the way
      // a token change does would take a pilot off the air to change a
      // preference that is not about being on the air.
    }
    const auto language_field =
        zoal_atc::transport::json_string_field(payload_json, "language");
    if (language_field.has_value()) {
      const std::string language = zoal_atc::transport::reply_language(*language_field);
      if (language != *language_field) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "unknown language: " + *language_field};
      }
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "language", language);
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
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
    const auto logbook_keep = zoal_atc::transport::json_uint_field(payload_json, "logbookKeep");
    if (logbook_keep.has_value()) {
      if (*logbook_keep > 1000) {
        return zoal_atc::gui::LocalAnswer{false, "null", "keep at most 1000 logs"};
      }
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "logbook_keep",
          std::to_string(*logbook_keep));
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      g_logbook_keep = *logbook_keep;
      if (g_logbook) {
        g_logbook->set_keep(static_cast<std::size_t>(g_logbook_keep));
      }
    }
    const auto my_voice = zoal_atc::transport::json_uint_field(payload_json, "myVoice");
    if (my_voice.has_value()) {
      if (*my_voice > zoal_atc::tts::voice_catalogue().size()) {
        return zoal_atc::gui::LocalAnswer{false, "null", "there is no such voice"};
      }
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "my_voice",
          std::to_string(*my_voice));
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      g_my_voice = *my_voice;
    }
    const auto auto_readback =
        zoal_atc::transport::json_bool_field(payload_json, "autoReadback");
    if (auto_readback.has_value()) {
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "auto_readback",
          *auto_readback ? "true" : "false");
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      g_auto_readback = *auto_readback;
      const std::string changed =
          std::string(R"({"autoReadback":)") + (*auto_readback ? "true" : "false") + "}";
      zoal_atc::xplane::hud_settings_changed(changed);
    }
    const auto hud_typing =
        zoal_atc::transport::json_bool_field(payload_json, "hudTyping");
    if (hud_typing.has_value()) {
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "hud_typing",
          *hud_typing ? "true" : "false");
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      g_hud_typing = *hud_typing;
      zoal_atc::xplane::hud_settings_changed(
          std::string(R"({"hudTyping":)") + (*hud_typing ? "true" : "false") + "}");
    }
    const auto hud_transcript =
        zoal_atc::transport::json_bool_field(payload_json, "hudTranscript");
    if (hud_transcript.has_value()) {
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "hud_transcript",
          *hud_transcript ? "true" : "false");
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      g_hud_transcript = *hud_transcript;
      zoal_atc::xplane::hud_settings_changed(
          std::string(R"({"hudTranscript":)") + (*hud_transcript ? "true" : "false") + "}");
    }
    const auto hud_overheard =
        zoal_atc::transport::json_bool_field(payload_json, "hudOverheard");
    if (hud_overheard.has_value()) {
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "hud_overheard",
          *hud_overheard ? "true" : "false");
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      g_hud_overheard = *hud_overheard;
      zoal_atc::xplane::hud_settings_changed(
          std::string(R"({"hudOverheard":)") + (*hud_overheard ? "true" : "false") + "}");
    }
    const auto hud_mode = zoal_atc::transport::json_string_field(payload_json, "hudMode");
    if (hud_mode.has_value()) {
      const std::string mode =
          zoal_atc::gui::hud_mode_name(zoal_atc::gui::hud_mode_from_name(*hud_mode));
      if (mode != *hud_mode) {
        return zoal_atc::gui::LocalAnswer{false, "null", "unknown HUD mode: " + *hud_mode};
      }
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "hud_mode", mode);
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      g_hud_mode = mode;
      zoal_atc::xplane::hud_settings_changed(R"({"hudMode":")" + mode + R"("})");
    }
    // Where the HUD was dragged to, saved by the HUD when it is let go, or put
    // back by the panel. Either may come alone.
    const auto hud_right = zoal_atc::transport::json_uint_field(payload_json, "hudRight");
    const auto hud_top = zoal_atc::transport::json_uint_field(payload_json, "hudTop");
    if (hud_right.has_value() || hud_top.has_value()) {
      if (hud_right.value_or(0) > 100000 || hud_top.value_or(0) > 100000) {
        return zoal_atc::gui::LocalAnswer{false, "null", "the HUD is not that far off the screen"};
      }
      std::string updated = read_file(g_config_path).value_or(std::string());
      if (hud_right.has_value()) {
        updated = zoal_atc::transport::upsert_config_value(updated, "hud_right",
                                                           std::to_string(*hud_right));
      }
      if (hud_top.has_value()) {
        updated = zoal_atc::transport::upsert_config_value(updated, "hud_top",
                                                           std::to_string(*hud_top));
      }
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      g_hud_right = hud_right.value_or(g_hud_right);
      g_hud_top = hud_top.value_or(g_hud_top);
      zoal_atc::xplane::hud_settings_changed(R"({"hudRight":)" + std::to_string(g_hud_right) +
                                             R"(,"hudTop":)" + std::to_string(g_hud_top) + "}");
    }
    // Whisper's size is saved for the next start: the model hearing the pilot
    // is not changed under a flight, and a larger one may first have to be
    // downloaded.
    const auto stt_model = zoal_atc::transport::json_string_field(payload_json, "sttModel");
    if (stt_model.has_value()) {
      if (zoal_atc::models::stt_size_or_default(*stt_model) != *stt_model) {
        return zoal_atc::gui::LocalAnswer{false, "null", "unknown whisper size: " + *stt_model};
      }
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "stt_model", *stt_model);
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      log_line("whisper " + *stt_model + " chosen from the panel; it hears you from the next start");
    }
    // The device is changed at once: the next turn is transcribed on it.
    const auto stt_device = zoal_atc::transport::json_string_field(payload_json, "sttDevice");
    if (stt_device.has_value()) {
      if (*stt_device != "gpu" && *stt_device != "cpu") {
        return zoal_atc::gui::LocalAnswer{false, "null", "unknown device: " + *stt_device};
      }
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "stt_device", *stt_device);
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      g_stt_on_cpu = *stt_device == "cpu";
      if (g_whisper != nullptr) {
        g_whisper->set_use_gpu(!g_stt_on_cpu);
      }
      log_line(std::string("whisper moved to the ") + (g_stt_on_cpu ? "CPU" : "GPU") +
               " from the panel");
    }
    if (theme.has_value()) {
      const auto existing = read_file(g_config_path);
      const std::string updated = zoal_atc::transport::upsert_config_value(
          existing.value_or(std::string()), "panel_theme", *theme);
      if (!write_config_atomically(g_config_path, updated)) {
        return zoal_atc::gui::LocalAnswer{false, "null",
                                          "could not write " + g_config_path};
      }
      // The panel saved it and knows from this answer; the HUD learns here.
      const std::string changed = R"({"theme":")" + *theme + R"("})";
      zoal_atc::xplane::panel_settings_changed(changed);
      zoal_atc::xplane::hud_settings_changed(changed);
    }

    return zoal_atc::gui::LocalAnswer{true, settings_json(), ""};
  }
  if (action != "save_connection_settings") {
    // Not ours: the bridge proxies it to the console as usual.
    return std::nullopt;
  }

  const auto token =
      zoal_atc::transport::json_string_field(payload_json, "token");
  if (!token.has_value()) {
    return zoal_atc::gui::LocalAnswer{false, "null",
                                      "the request carried no token"};
  }
  // The same fence the config parser applies, refused here so the pilot is told
  // rather than finding the value silently dropped on the next start.
  if (!zoal_atc::transport::token_is_safe(*token)) {
    return zoal_atc::gui::LocalAnswer{
        false, "null", "a token cannot contain a control character"};
  }
  if (g_config_path.empty()) {
    return zoal_atc::gui::LocalAnswer{false, "null",
                                      "no config file path is known"};
  }

  const auto existing = read_file(g_config_path);
  const std::string updated = zoal_atc::transport::upsert_config_value(
      existing.value_or(std::string()), "token", *token);
  if (!write_config_atomically(g_config_path, updated)) {
    return zoal_atc::gui::LocalAnswer{false, "null",
                                      "could not write " + g_config_path};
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
  return zoal_atc::gui::LocalAnswer{true, connection_settings_json(), ""};
}

std::optional<std::string> env_value(const char *name) {
  const char *value = std::getenv(name);
  if (value == nullptr || *value == '\0') {
    return std::nullopt;
  }
  return std::string(value);
}

WebSocketEndpoint resolve_console_endpoint(const std::string &system_path) {
  WebSocketEndpoint endpoint;  // loopback default

  const std::string config_path = system_path + kConfigRelativePath;
  // Remembered so the panel can write the token back to the same file this
  // resolution read it from.
  g_config_path = config_path;
  load_call_settings(read_file(config_path).value_or(std::string()));
  const auto config_text = read_file(config_path);
  if (!config_text.has_value()) {
    // First run on this install: leave a documented file at the path that
    // reads it. It changes nothing by itself -- every key ships commented.
    write_config_template_if_missing(config_path);
  } else if (!config_text->empty()) {
    auto configured = apply_config_text(*config_text, endpoint);
    if (configured.ok) {
      endpoint = std::move(configured.endpoint);
      log_line("console config loaded from " + config_path);
    } else {
      // Keep flying against the previous endpoint rather than not at all, but
      // say plainly that the file was ignored.
      log_line("console config " + config_path + " ignored: " +
               configured.error);
    }
  }

  // Generated after the file is read so an existing identity is reused, and
  // before the env overrides so a URL override does not decide whether this
  // aircraft has one.
  if (endpoint.client_id.empty()) {
    endpoint.client_id = generate_client_id();
    append_client_id(config_path, endpoint.client_id);
  }

  if (const auto url = env_value("ZOAL_ATC_CONSOLE_URL")) {
    auto parsed = parse_websocket_url(*url);
    if (parsed.ok) {
      parsed.endpoint.auth_token = endpoint.auth_token;
      parsed.endpoint.client_id = endpoint.client_id;
      endpoint = std::move(parsed.endpoint);
      log_line("console URL overridden by ZOAL_ATC_CONSOLE_URL");
    } else {
      log_line("ZOAL_ATC_CONSOLE_URL ignored: " + parsed.error);
    }
  }
  if (const auto token = env_value("ZOAL_ATC_CONSOLE_TOKEN")) {
    endpoint.auth_token = *token;
    log_line("console token overridden by ZOAL_ATC_CONSOLE_TOKEN");
  }

  return endpoint;
}

std::optional<ATCReplyMessage> parse_atc_reply(const std::string &payload) {
  const auto type = json_string_field(payload, "type");
  if (!type.has_value() || *type != "atc_reply") {
    return std::nullopt;
  }
  const auto text = json_string_field(payload, "text");
  if (!text.has_value()) {
    return std::nullopt;
  }

  ATCReplyMessage reply;
  reply.session_id =
      json_string_field(payload, "session_id").value_or(frame_session_id());
  reply.category = json_string_field(payload, "category").value_or("");
  reply.text = *text;
  reply.speak = json_bool_field(payload, "speak").value_or(false);
  reply.generation = json_uint_field(payload, "generation").value_or(0);
  reply.voice = json_uint_field(payload, "voice").value_or(0);
  reply.frequency_hz = json_uint_field(payload, "frequency_hz").value_or(0);
  reply.language = zoal_atc::transport::reply_language(
      json_string_field(payload, "language").value_or("en"));
  reply.pilot = json_string_field(payload, "speaker").value_or("") == "pilot";
  if (reply.generation == 0) {
    reply.heard_id = json_string_field(payload, "heard_id").value_or("");
  }
  return reply;
}

using zoal_atc::transport::json_escape;

bool urgent_speech(const ATCReplyMessage &reply);
void send_speak_ack(const ATCReplyMessage &reply, bool ok,
                    const SpeechDeliveryInfo &speech);

void queue_atc_reply(ATCReplyMessage reply) {
  reply.queued_at_ms = monotonic_ms();
  zoal_atc::tts::SynthesisQueue *synthesis = g_synthesis_for_replies.load();
  if (synthesis != nullptr && reply.speak && !reply.text.empty()) {
    // radio_text reads a frequency's digits out in English; a reply in
    // another language arrives with its numbers already in words.
    const std::string said = reply.language == "en"
                                 ? zoal_atc::transport::radio_text(reply.text)
                                 : reply.text;
    reply.speech = synthesis->submit(
        said, reply.voice, urgent_speech(reply), reply.language,
        reply.pilot ? zoal_atc::tts::kCockpitTransmitter : zoal_atc::tts::kReceiver);
  }
  std::optional<ATCReplyMessage> dropped;
  {
    std::lock_guard<std::mutex> lock(g_reply_mutex);
    if (reply.generation != 0 && reply.voice != 0 && reply.frequency_hz != 0) {
      g_station_voice[reply.frequency_hz] = reply.voice;
    }
    constexpr std::size_t kMaxQueuedReplies = 16;
    if (g_reply_queue.size() >= kMaxQueuedReplies) {
      dropped = std::move(g_reply_queue.front());
      g_reply_queue.pop_front();
    }
    g_reply_queue.push_back(std::move(reply));
  }
  if (dropped.has_value() && !dropped->heard_id.empty()) {
    // Never to be played: whoever waits on it waits no longer.
    SpeechDeliveryInfo speech;
    speech.ack_basis = "dropped_from_full_queue";
    send_speak_ack(*dropped, false, speech);
  }
}

bool urgent_speech(const ATCReplyMessage &reply) {
  return reply.category == "safety_alert" ||
         reply.category == "emergency_assistance";
}

// The pilot's voice on a channel: the one they picked, or the default, and
// never the voice the station on that channel speaks in.
std::uint64_t pilot_voice_on(std::uint64_t frequency_hz) {
  const std::uint64_t voices = zoal_atc::tts::voice_catalogue().size();
  std::uint64_t voice = g_my_voice != 0 ? g_my_voice : kDefaultPilotVoice;
  std::lock_guard<std::mutex> lock(g_reply_mutex);
  const auto station = g_station_voice.find(frequency_hz);
  if (station != g_station_voice.end() && station->second == voice && voices > 1) {
    voice = voice % voices + 1;
  }
  return voice;
}

// speak_own_call says a call the console took, in the pilot's voice.
void speak_own_call(const std::string &sentence, std::uint64_t frequency_hz,
                    const std::string &language) {
  if (sentence.empty() || !g_synthesis) {
    return;
  }
  ATCReplyMessage call;
  call.category = "own_call";
  call.own_call = true;
  call.text = sentence;
  call.speak = true;
  call.voice = pilot_voice_on(frequency_hz);
  call.frequency_hz = frequency_hz;
  call.queued_at_ms = monotonic_ms();
  call.language = zoal_atc::transport::reply_language(language.empty() ? "en" : language);
  call.speech = g_synthesis->submit(
      call.language == "en" ? zoal_atc::transport::radio_text(call.text) : call.text,
      call.voice, true, call.language == "en" ? "" : call.language);
  g_own_calls.push_back(std::move(call));
}

// controller_speech_pending is whether a controller's transmission on a channel
// is still to be heard: waiting in the queue, or on the air now. A transmission
// another aircraft was given, overheard on the party line, carries no
// generation and is not one the pilot reads back.
bool controller_speech_pending(std::uint64_t frequency_hz) {
  const auto ours = [frequency_hz](const ATCReplyMessage &reply) {
    return reply.generation != 0 && !reply.own_call && reply.speak && !reply.text.empty() &&
           (frequency_hz == 0 || reply.frequency_hz == 0 || reply.frequency_hz == frequency_hz);
  };
  if (g_active_speech.has_value() && ours(g_active_speech->reply)) {
    return true;
  }
  std::lock_guard<std::mutex> lock(g_reply_mutex);
  return std::any_of(g_reply_queue.begin(), g_reply_queue.end(), ours);
}

bool pilot_has_the_radio() {
  return g_synthesis && (zoal_atc::xplane::hud_awaiting_own_call() ||
                         !g_own_calls.empty() ||
                         (g_active_speech && g_active_speech->reply.own_call));
}

std::optional<ATCReplyMessage> take_atc_reply(bool urgent_only) {
  std::lock_guard<std::mutex> lock(g_reply_mutex);
  if (g_reply_queue.empty()) {
    return std::nullopt;
  }
  auto selected = g_reply_queue.begin();
  if (urgent_only) {
    while (selected != g_reply_queue.end() && !urgent_speech(*selected)) {
      ++selected;
    }
    if (selected == g_reply_queue.end()) {
      return std::nullopt;
    }
  }
  ATCReplyMessage reply = std::move(*selected);
  g_reply_queue.erase(selected);
  return reply;
}

void send_speak_ack(const ATCReplyMessage &reply, bool ok,
                    const SpeechDeliveryInfo &speech) {
  if (!g_transport_sink || (reply.generation == 0 && reply.heard_id.empty())) {
    return;
  }
  std::ostringstream message;
  message << "{\"type\":\"speak_ack\",\"session_id\":\""
          << json_escape(reply.session_id) << "\",\"generation\":"
          << reply.generation << ",\"ok\":" << (ok ? "true" : "false");
  if (!reply.heard_id.empty()) {
    message << ",\"heard_id\":\"" << json_escape(reply.heard_id) << "\"";
  }
  message
          << ",\"speech_api\":\"kokoro\""
          << ",\"speech_api_called\":"
          << (speech.api_called ? "true" : "false")
          << ",\"ack_basis\":\"" << json_escape(speech.ack_basis)
          << "\",\"plugin_queue_ms\":" << speech.plugin_queue_ms
          << ",\"estimated_duration_ms\":" << speech.audio_duration_ms
          << ",\"speech_elapsed_ms\":" << speech.speech_elapsed_ms
          << "}";
  g_transport_sink->publish_text(message.str());
}

void finish_active_speech(std::uint64_t now, bool ok,
                          const std::string &ack_basis) {
  if (!g_active_speech.has_value()) {
    return;
  }
  ActiveSpeech active = std::move(*g_active_speech);
  g_active_speech.reset();
  if (active.playing && !active.playing->complete) {
    XPLMStopAudio(active.playing->channel);
  }
  active.delivery.ack_basis = ack_basis;
  if (now >= active.started_at_ms) {
    active.delivery.speech_elapsed_ms = now - active.started_at_ms;
  }
  if (active.reply.generation != 0 && !active.delivery.api_called) {
    zoal_atc::xplane::hud_reply_spoken(active.reply.text);
  }
  if (ok && active.reply.generation != 0) {
    // A controller's transmission the pilot heard: what auto readback waits
    // for.
    zoal_atc::xplane::hud_reply_heard(active.reply.frequency_hz);
  }

  std::ostringstream log;
  log << "speech_ack gen=" << active.reply.generation
      << " ok=" << (ok ? "true" : "false")
      << " ack_basis=" << ack_basis
      << " speech_elapsed_ms=" << active.delivery.speech_elapsed_ms
      << " audio_duration_ms="
      << active.delivery.audio_duration_ms;
  log_line(log.str());
  send_speak_ack(active.reply, ok, active.delivery);
}

// play_sentence puts one synthesised sentence on a COM radio. The buffer
// is the mixer's until it says it is finished with it, so the audio is kept
// alive by a reference the completion callback lets go of.
std::shared_ptr<SentencePlayback> play_sentence(
    std::shared_ptr<const zoal_atc::tts::Audio> audio, XPLMAudioBus bus) {
  auto playback = std::make_shared<SentencePlayback>();
  playback->audio = audio;
  auto *held = new std::shared_ptr<SentencePlayback>(playback);
  playback->channel = XPLMPlayPCMOnBus(
      const_cast<std::int16_t *>(audio->pcm.data()),
      static_cast<std::uint32_t>(audio->pcm.size() * sizeof(std::int16_t)),
      FMOD_SOUND_FORMAT_PCM16, audio->sample_rate_hz, 1, 0,
      bus,
      [](void *refcon, FMOD_RESULT status) {
        std::unique_ptr<std::shared_ptr<SentencePlayback>> held(
            static_cast<std::shared_ptr<SentencePlayback> *>(refcon));
        (*held)->status = status;
        (*held)->complete = true;
      },
      held);
  return playback;
}

// Defined with the datarefs below: what each COM is tuned to, in Hz, and
// which one the pilot has selected (0 when unknown).
std::uint64_t tuned_com_hz(int com);
int selected_com();

// receiving_bus is the audio bus of the COM radio tuned to the channel a
// reply was said on, read now, on the main thread, from the radios as they
// are set.
XPLMAudioBus receiving_bus(std::uint64_t channel_hz) {
  const int com = zoal_atc::tts::receiving_com(
      channel_hz, tuned_com_hz(1), tuned_com_hz(2), selected_com());
  return com == 2 ? xplm_AudioRadioCom2 : xplm_AudioRadioCom1;
}

// advance_synthesized_speech moves the reply on the air along: the next
// sentence when the last one ends, and the acknowledgement when the whole
// transmission has been heard. A reply that could not be synthesised, was not
// ready in time, or that the radio would not play is acknowledged as not
// delivered: nothing else in the cockpit speaks, and the console must not
// believe a pilot heard what they did not.
void advance_synthesized_speech(std::uint64_t now) {
  if (!g_active_speech.has_value()) {
    return;
  }
  ActiveSpeech &active = *g_active_speech;
  if (!zoal_atc::tts::still_receiving(active.reply.frequency_hz, tuned_com_hz(1),
                                      tuned_com_hz(2))) {
    // The pilot retuned off the channel this was said on: the old frequency
    // goes quiet at once, and the console is told it was not heard (#1091).
    finish_active_speech(now, false, "radio_retuned");
    return;
  }
  if (active.playing) {
    if (!active.playing->complete) {
      return;
    }
    if (active.playing->status != FMOD_OK) {
      finish_active_speech(now, false, "radio_playback_failed");
      return;
    }
    active.playing.reset();
    active.next_sentence_at_ms = now + kSentenceGapMs;
    active.synthesis_deadline_ms = now + kSynthesisDeadlineMs;
  }
  if (now < active.next_sentence_at_ms) {
    return;
  }
  const auto &speech = *active.reply.speech;
  if (auto audio = zoal_atc::tts::SynthesisQueue::shared(speech, active.next_sentence)) {
    if (active.next_sentence == 0) {
      active.bus = receiving_bus(active.reply.frequency_hz);
    }
    auto playing = play_sentence(audio, active.bus);
    if (playing->channel == nullptr) {
      finish_active_speech(now, false, "radio_refused_audio");
      return;
    }
    if (active.next_sentence == 0 && active.reply.generation != 0) {
      // The controller starts talking: their words go up on the HUD now.
      zoal_atc::xplane::hud_reply_spoken(active.reply.text);
    }
    active.delivery.api_called = true;
    active.playing = std::move(playing);
    active.delivery.audio_duration_ms += audio->duration_ms();
    ++active.next_sentence;
    return;
  }
  if (speech.finished()) {
    if (active.next_sentence == 0) {
      finish_active_speech(now, false, "synthesis_failed");
      return;
    }
    // Every available sentence finished playing.
    const bool ok = !speech.failed();
    finish_active_speech(now, ok,
                         ok ? "synthesized_playback_elapsed"
                            : "synthesis_failed_partway");
    return;
  }
  if (now >= active.synthesis_deadline_ms) {
    finish_active_speech(now, false, "synthesis_timed_out");
  }
}

void start_atc_reply(ATCReplyMessage reply, std::uint64_t process_at_ms) {
  std::ostringstream log;
  log << "ATC reply";
  if (!reply.category.empty()) {
    log << " category=" << reply.category;
  }
  log << " gen=" << reply.generation << ": " << reply.text;
  log_line(log.str());

  const bool ok = !reply.text.empty();
  SpeechDeliveryInfo speech;
  if (reply.queued_at_ms > 0 && process_at_ms >= reply.queued_at_ms) {
    speech.plugin_queue_ms = process_at_ms - reply.queued_at_ms;
  }
  if (reply.generation != 0 && (!ok || !reply.speak || !reply.speech)) {
    // Nothing will say it: its words are shown now.
    zoal_atc::xplane::hud_reply_spoken(reply.text);
  }
  if (!ok || !reply.speak) {
    speech.ack_basis = ok ? "speech_not_requested" : "empty_text";
    send_speak_ack(reply, ok, speech);
    return;
  }
  if (!reply.speech) {
    log_line("speech gen=" + std::to_string(reply.generation) +
             " not delivered: the controller voices are not loaded");
    speech.ack_basis = "voices_unavailable";
    send_speak_ack(reply, false, speech);
    return;
  }
  speech.ack_basis = "synthesis_pending";
  g_active_speech = ActiveSpeech{std::move(reply), speech, process_at_ms,
                                 process_at_ms + kSynthesisDeadlineMs};
  advance_synthesized_speech(process_at_ms);
}

void process_atc_replies() {
  const std::uint64_t now = monotonic_ms();

  if (g_active_speech.has_value()) {
    // Preserve the arbiter's class-A behavior: an immediate safety/emergency
    // transmission may preempt routine speech. The interrupted generation is
    // explicitly failed and logged before the urgent call begins.
    if (!pilot_has_the_radio()) {
      if (auto urgent = take_atc_reply(true); urgent.has_value()) {
        finish_active_speech(now, false, "preempted_by_urgent_speech");
        start_atc_reply(std::move(*urgent), now);
        return;
      }
    }
    advance_synthesized_speech(now);
    if (g_active_speech.has_value()) {
      return;
    }
  }

  if (!g_own_calls.empty()) {
    ATCReplyMessage call = std::move(g_own_calls.front());
    g_own_calls.pop_front();
    start_atc_reply(std::move(call), now);
    return;
  }
  if (pilot_has_the_radio()) {
    return;
  }

  // Non-speech and invalid frames acknowledge immediately and do not occupy the
  // gate. Bound the loop so a malformed burst cannot monopolize a flight frame.
  constexpr int kMaxImmediateRepliesPerFrame = 16;
  for (int i = 0; i < kMaxImmediateRepliesPerFrame; ++i) {
    auto reply = take_atc_reply(false);
    if (!reply.has_value()) {
      return;
    }
    start_atc_reply(std::move(*reply), now);
    if (g_active_speech.has_value()) {
      return;
    }
  }
}

void reply_receiver_loop() {
  // The last failure reported, so a console that stays away fills Log.txt with
  // one line rather than one per second. A *changed* reason is still news --
  // "connection refused" becoming "401" is the difference between a console
  // that is down and a token that is wrong.
  std::string last_failure;
  while (!g_reply_receiver_stopping.load()) {
    if (!g_websocket) {
      break;
    }
    std::string payload;
    const auto status = g_websocket->receive_text(payload);
    if (g_reply_receiver_stopping.load()) {
      break;
    }
    if (!status.ok) {
      if (status.message != last_failure) {
        last_failure = status.message;
        log_line("websocket receive failed: " + status.message);
      }
      // Connection lost: drop any console-commanded rate so sampling reverts to
      // the local policy until the console reconnects and re-commands (P2-M4).
      {
        std::lock_guard<std::mutex> lock(g_rate_mutex);
        g_rate_controller.reset();
      }
      // Settle whatever the panel was waiting on rather than leave it spinning
      // on a link that is gone.
      g_gui_bridge.set_connected(false, monotonic_ms());
      zoal_atc::xplane::traffic_layer::disconnected();
      std::this_thread::sleep_for(std::chrono::seconds(1));
      continue;
    }
    // A frame arriving is the only evidence this thread gets that the socket is
    // up; receive_text reconnects underneath us.
    if (!last_failure.empty()) {
      log_line("websocket reconnected");
      last_failure.clear();
    }
    // Connected is not decided here. This thread only hears the socket when
    // the console speaks, and after a reconnect the console may have nothing
    // to say until it is asked -- which the panel would not do while it
    // believed the socket was down. sync_gui_connection reads the socket.
    // GUI frames are queued, never delivered from here: the panel and the HUD
    // are drawn on the main thread and this is not it.
    if (g_gui_bridge.on_socket_frame(payload, monotonic_ms())) {
      continue;
    }
    if (zoal_atc::xplane::traffic_layer::offer_frame(payload)) {
      continue;
    }
    if (zoal_atc::xplane::taxi_lights::offer_frame(payload)) {
      continue;
    }
    if (auto context = zoal_atc::stt::parse_stt_context(payload)) {
      g_stt_prompt.set(std::move(*context));
      continue;
    }
    auto reply = parse_atc_reply(payload);
    if (reply.has_value()) {
      queue_atc_reply(std::move(*reply));
      continue;
    }
    // Console-commanded sampling profile/rate (P2-M4): apply it to the controller
    // so the flight loop samples at the commanded interval.
    auto control = zoal_atc::telemetry::parse_telemetry_control(payload);
    if (control.valid) {
      {
        std::lock_guard<std::mutex> lock(g_rate_mutex);
        g_rate_controller.apply(control);
      }
      log_line("telemetry_control: profile=" + control.profile);
      continue;
    }
    // Console one-off pull query (P2-M4 T4): enqueue for the flight loop to
    // service on the main thread (dataref reads are main-thread-only).
    auto query = zoal_atc::telemetry::parse_telemetry_query(payload);
    if (query.valid) {
      {
        std::lock_guard<std::mutex> lock(g_query_mutex);
        g_pending_queries.push_back(std::move(query));
      }
      continue;
    }
    auto radio_tune = zoal_atc::telemetry::parse_radio_tune_command(payload);
    if (radio_tune.valid) {
      {
        std::lock_guard<std::mutex> lock(g_radio_tune_mutex);
        g_pending_radio_tunes.push_back(std::move(radio_tune));
      }
      continue;
    }
  }
}

void start_reply_receiver() {
  g_reply_receiver_stopping.store(false);
  g_reply_receiver_thread = std::thread(reply_receiver_loop);
}

void stop_reply_receiver() {
  g_reply_receiver_stopping.store(true);
  if (g_websocket) {
    g_websocket->close();
  }
  if (g_reply_receiver_thread.joinable()) {
    g_reply_receiver_thread.join();
  }
  std::lock_guard<std::mutex> lock(g_reply_mutex);
  g_reply_queue.clear();
}

// --- Telemetry sampling (dataref half of docs/data-sources.md) --------------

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

  void resolve() {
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
    wind_dir_degt =
        XPLMFindDataRef("sim/weather/aircraft/wind_direction_degt");
    wind_speed_msc = XPLMFindDataRef("sim/weather/aircraft/wind_speed_msc");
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
};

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

TelemetryDatarefs g_datarefs;
double g_last_telemetry_sent_secs = 0;
double g_last_airport_check_secs = 0;
double g_last_metar_sent_secs = 0;
bool g_has_last_pause_sent = false;
bool g_last_pause_sent = false;
std::string g_airport_id;
std::string g_airport_name;
bool g_metar_retry_pending = false;
bool g_last_websocket_connected = false;

constexpr double kAirportCheckIntervalSecs = 3.0;
constexpr double kMetarIntervalSecs = 600.0;

void queue_auto_new_flight(std::string_view reason, std::uint64_t now_ms);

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

  s.airport_id = g_airport_id;
  s.airport_name = g_airport_name;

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

// --- METAR worker ------------------------------------------------------------
//
// Reading the sim's real-weather file never runs on the flight loop: a
// dedicated worker reads the newest METAR and queues the frame on the async
// sink. Requests coalesce, since only the newest file ever matters.
class MetarWorker {
public:
  explicit MetarWorker(const std::string &xplane_root)
      : metar_dir_(zoal_atc::weather::metar_dir(xplane_root)),
        thread_([this] { run(); }) {}

  ~MetarWorker() { stop(); }

  void enqueue() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (stopping_) {
        return;
      }
      pending_ = true;
    }
    cv_.notify_one();
  }

  void stop() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (stopping_) {
        return;
      }
      stopping_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) {
      thread_.join();
    }
  }

private:
  void run() {
    for (;;) {
      {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return stopping_ || pending_; });
        if (stopping_) {
          return;
        }
        pending_ = false;
      }
      send_metar();
    }
  }

  void send_metar() {
    namespace wx = zoal_atc::weather;
    const auto newest = wx::newest_metar_file(metar_dir_);
    if (!newest.has_value()) {
      return;
    }
    const auto text = wx::read_file_text(*newest);
    if (!text.has_value() || text->empty()) {
      return;
    }
    if (g_transport_sink) {
      const auto frame = wx::build_metar_frame(*text);
      log_line("queue weather_metar frame bytes=" +
               std::to_string(frame.size()));
      g_transport_sink->publish_text(frame);
    }
  }

  std::string metar_dir_;
  std::mutex mutex_;
  std::condition_variable cv_;
  bool pending_ = false;
  bool stopping_ = false;
  std::thread thread_;
};

std::unique_ptr<MetarWorker> g_metar_worker;

bool websocket_connected() {
  return g_websocket && g_websocket->connected();
}

void send_metar_now(double now_secs) {
  if (!g_metar_worker) {
    return;
  }
  g_metar_worker->enqueue();
  g_last_metar_sent_secs = now_secs;
  g_metar_retry_pending = !websocket_connected();
}

// resend_metar_after_websocket_reconnect re-sends the weather once the socket
// comes back, so a console that reconnects mid-flight is not left without it.
void resend_metar_after_websocket_reconnect(double now_secs) {
  const bool connected = websocket_connected();
  if (!connected) {
    // Force the first frame after reconnect even when X-Plane is paused and its
    // monotonic clock cannot make the normal rate controller due.
    g_has_last_pause_sent = false;
    if (g_last_websocket_connected) {
      g_metar_retry_pending = true;
    }
    g_last_websocket_connected = false;
    return;
  }

  const bool reconnected = !g_last_websocket_connected;
  g_last_websocket_connected = true;
  if (!g_metar_retry_pending) {
    return;
  }
  log_line(reconnected ? "websocket connected; re-sending METAR"
                       : "websocket ready; sending pending METAR");
  send_metar_now(now_secs);
}

// check_nearest_airport refreshes the active field from the nav database for
// telemetry, and re-sends the weather when it changes. Runs at a slow cadence off the flight
// loop (the lookup is cheap but not free).
void check_nearest_airport(double now_secs) {
  if (now_secs - g_last_airport_check_secs < kAirportCheckIntervalSecs &&
      g_last_airport_check_secs != 0) {
    return;
  }
  g_last_airport_check_secs = now_secs;

  float lat = static_cast<float>(read_d(g_datarefs.latitude));
  float lon = static_cast<float>(read_d(g_datarefs.longitude));
  const XPLMNavRef ref =
      XPLMFindNavAid(nullptr, nullptr, &lat, &lon, nullptr, xplm_Nav_Airport);
  if (ref == XPLM_NAV_NOT_FOUND) {
    return;
  }
  char id[32] = {};
  char name[256] = {};
  XPLMGetNavAidInfo(ref, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                    id, name, nullptr);
  if (id[0] == '\0' || g_airport_id == id) {
    return;
  }
  g_airport_id = id;
  g_airport_name = name;
  log_line("active airport changed to " + g_airport_id);
  const std::uint64_t now_ms = monotonic_ms();
  if (g_auto_new_flight_actions.was_paused) {
    g_auto_new_flight_actions.airport_changed_while_paused = true;
  } else if (g_auto_new_flight_actions.unpaused_at_ms != 0 &&
             now_ms - g_auto_new_flight_actions.unpaused_at_ms <=
                 kAirportChangeAfterUnpauseWindowMs) {
    queue_auto_new_flight("airport changed just after unpause", now_ms);
  }
  send_metar_now(now_secs);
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

class XPlanePttSink final : public PttEventSink {
public:
  explicit XPlanePttSink(PttEventSink &delegate) : delegate_(delegate) {}

  void publish(PttEvent event) override {
    if (event.type == PttEventType::Started) {
      // Read here, on the main thread, the instant the button went down: the
      // channel the pilot is talking to is this one, whatever they retune to
      // before the console has heard them.
      const int com =
          active_com_from_selection(read_i(g_datarefs.audio_com_selection));
      const int khz =
          read_i(com == 2 ? g_datarefs.com2_khz : g_datarefs.com1_khz);
      if (com != 0 && khz > 0) {
        event.transmit_com = com;
        event.frequency_hz = static_cast<std::uint64_t>(khz) * 1000U;
      }
    }
    char buffer[512] = {};
    switch (event.type) {
    case PttEventType::Started:
      std::snprintf(buffer, sizeof(buffer), "PTT started seq=%llu",
                    static_cast<unsigned long long>(event.sequence));
      break;
    case PttEventType::TransmissionReady:
      std::snprintf(buffer, sizeof(buffer),
                    "PTT transmission ready seq=%llu duration_ms=%llu "
                    "reason=%s samples=%zu",
                    static_cast<unsigned long long>(event.sequence),
                    static_cast<unsigned long long>(event.duration_ms),
                    to_string(event.end_reason), event.audio.pcm16.size());
      break;
    case PttEventType::Cancelled:
      std::snprintf(buffer, sizeof(buffer),
                    "PTT cancelled seq=%llu duration_ms=%llu reason=%s",
                    static_cast<unsigned long long>(event.sequence),
                    static_cast<unsigned long long>(event.duration_ms),
                    to_string(event.cancel_reason));
      break;
    case PttEventType::Ignored:
      std::snprintf(buffer, sizeof(buffer), "PTT ignored reason=%s",
                    to_string(event.ignore_reason));
      break;
    case PttEventType::Error:
      std::snprintf(buffer, sizeof(buffer), "PTT error seq=%llu message=%s",
                    static_cast<unsigned long long>(event.sequence),
                    event.message.c_str());
      break;
    }
    log_line(buffer);
    delegate_.publish(std::move(event));
  }

private:
  PttEventSink &delegate_;
};

// on_the_air is the channel of every transmission this cockpit is saying or
// has waiting to say: the one playing, the replies queued behind it and the
// pilot's own calls still to be said.
std::vector<std::uint64_t> on_the_air() {
  std::vector<std::uint64_t> channels;
  const auto said = [](const ATCReplyMessage &reply) {
    return reply.speak && !reply.text.empty();
  };
  if (g_active_speech.has_value() && said(g_active_speech->reply)) {
    channels.push_back(g_active_speech->reply.frequency_hz);
  }
  for (const auto &call : g_own_calls) {
    channels.push_back(call.frequency_hz);
  }
  std::lock_guard<std::mutex> lock(g_reply_mutex);
  for (const auto &reply : g_reply_queue) {
    if (said(reply)) {
      channels.push_back(reply.frequency_hz);
    }
  }
  return channels;
}

// pilot_may_key_up is whether the radio the pilot transmits on is clear in
// this cockpit (tts::may_key_up).
bool pilot_may_key_up() {
  const int com = selected_com() == 2 ? 2 : 1;
  return zoal_atc::tts::may_key_up(tuned_com_hz(com), on_the_air());
}

// The push-to-talk button as the pilot holds it: up, held over a voice with
// the microphone still closed, or transmitting.
enum class PttState { up, held, open };
PttState g_ptt_state = PttState::up;

void open_microphone() {
  g_ptt_state = PttState::open;
  zoal_atc::xplane::hud_transmitting(true);
  log_line("PTT command begin");
  g_ptt->command_begin(now_ms());
}

// tick_ptt opens the microphone of a button held over a voice the moment the
// channel clears, as a pilot keys up the instant the voice stops.
void tick_ptt() {
  if (g_ptt && g_ptt_state == PttState::held && pilot_may_key_up()) {
    log_line("PTT held over a voice: the channel is clear");
    open_microphone();
  }
}

int ptt_command_handler(XPLMCommandRef, XPLMCommandPhase phase, void *) {
  if (!g_ptt) {
    return 0;
  }

  if (phase == xplm_CommandBegin) {
    if (!pilot_may_key_up()) {
      // Nobody keys up over a voice in their headset (x-z7a/atc#1138): the
      // microphone stays closed while the HUD's RX is lit, and opens if the
      // button is still held when it goes out (x-z7a/atc#1143).
      log_line("PTT held: the frequency is busy in this cockpit");
      g_ptt_state = PttState::held;
      return 0;
    }
    open_microphone();
  } else if (phase == xplm_CommandEnd) {
    const PttState was = std::exchange(g_ptt_state, PttState::up);
    if (was != PttState::open) {
      return 0;
    }
    zoal_atc::xplane::hud_transmitting(false);
    log_line("PTT command end");
    g_ptt->command_end(now_ms());
  }
  return 0;
}

// process_gui_bridge is the main-thread half of the GUI proxy: it expires stale
// panel requests, publishes whatever the panel asked for, and lets the panel
// and the HUD drain the results. Everything they see passes through here.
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

void queue_auto_new_flight(std::string_view reason, std::uint64_t now_ms) {
  if (g_auto_new_flight_actions.last_queued_ms != 0 &&
      now_ms - g_auto_new_flight_actions.last_queued_ms <
          kAutoNewFlightCooldownMs) {
    return;
  }
  g_auto_new_flight_actions.end_flight_pending = true;
  g_auto_new_flight_actions.reload_plan_pending = true;
  g_auto_new_flight_actions.last_queued_ms = now_ms;
  log_line("new flight detected (" + std::string(reason) +
           "): auto reset and SimBrief reload queued");
}

void detect_airport_change_new_flight(std::uint64_t now_ms) {
  const bool paused = read_i(g_datarefs.paused) != 0;
  if (g_auto_new_flight_actions.was_paused && !paused) {
    g_auto_new_flight_actions.unpaused_at_ms = now_ms;
    if (g_auto_new_flight_actions.airport_changed_while_paused) {
      queue_auto_new_flight("airport changed while paused", now_ms);
      g_auto_new_flight_actions.airport_changed_while_paused = false;
    }
  }
  g_auto_new_flight_actions.was_paused = paused;
}

void run_auto_new_flight_actions(std::uint64_t now_ms) {
  if (!g_auto_new_flight_actions.end_flight_pending &&
      !g_auto_new_flight_actions.reload_plan_pending) {
    return;
  }
  if (g_auto_new_flight_actions.end_flight_pending) {
    const auto accepted = g_gui_bridge.submit(
        R"({"action":"end_flight_session"})", now_ms, zoal_atc::gui::GuiView::panel);
    if (accepted.accepted) {
      g_auto_new_flight_actions.end_flight_pending = false;
    }
  }
  if (g_auto_new_flight_actions.reload_plan_pending) {
    const auto accepted = g_gui_bridge.submit(
        R"({"action":"refresh_flight_plan","payload":{"pilotId":""}})", now_ms,
        zoal_atc::gui::GuiView::panel);
    if (accepted.accepted) {
      g_auto_new_flight_actions.reload_plan_pending = false;
    }
  }
}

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

// load_stt makes the transcriber from whisper's model under `models`. The
// console learns the cockpit transcribes from local_stt in the hello.
void load_stt(const std::string &models, std::vector<std::string> *capabilities) {
  if (g_transcriber) {
    return;
  }
  const auto files = zoal_atc::models::files_of(zoal_atc::models::manifest(), g_stt_model);
  if (files.empty()) {
    log_line("the manifest has no whisper model " + g_stt_model);
    return;
  }
  const std::string model = zoal_atc::gui::join_path(models, files.front().path);
  const bool gpu = !g_stt_on_cpu;
  auto whisper = std::make_unique<zoal_atc::stt::WhisperTranscriber>(model, gpu);
  g_whisper = whisper.get();
  g_transcriber = std::move(whisper);
  if (g_transport_sink) {
    g_transport_sink->set_transcriber(g_transcriber.get(), &g_stt_prompt);
  }
  capabilities->push_back("local_stt");
  const std::string &device = zoal_atc::stt::WhisperTranscriber::gpu_name();
  log_line("push-to-talk is transcribed in the cockpit with " + model + " on " +
           (!gpu             ? std::string("the CPU, as chosen")
            : device.empty() ? std::string("the CPU: no GPU was found")
                             : "the GPU, " + device));
}

// load_tts makes the controllers' voices from Kokoro's model under `models`.
// The catalogue is made before the hello that declares it, because the hello
// is where the console learns it may ask for it. A folder it cannot be made
// in keeps the stock English voices, and says so.
void load_tts(const std::string &models, std::vector<std::string> *capabilities) {
  if (g_synthesis) {
    return;
  }
  const std::string voices = zoal_atc::gui::join_path(models, kTtsModelName);
  std::string why;
  const bool catalogue = zoal_atc::tts::prepare_catalogue(voices, &why);
  if (catalogue) {
    capabilities->push_back(kVoiceCatalogueCapability);
  } else {
    log_line("the voice catalogue could not be prepared (" + why +
             "); controllers speak in the stock English voices");
  }
  g_synthesis = std::make_unique<zoal_atc::tts::SynthesisQueue>(
      std::make_unique<zoal_atc::tts::KokoroSynthesizer>(voices, catalogue),
      zoal_atc::tts::KokoroSynthesizer::kDefaultSpeaker);
  g_synthesis_for_replies.store(g_synthesis.get());
  log_line("controllers speak in their own voices from " + voices);
}

// service_models is the main-thread half of the provisioner: it logs what the
// worker did, loads each model the moment it is ready, and declares it to the
// console, which re-dials with the new hello.
void service_models() {
  if (!g_models) {
    return;
  }
  // Read before anything is drained: the worker says done only after its
  // last model and message, so everything it did is drained below.
  const bool finished = g_models->done();
  for (const std::string &message : g_models->take_messages()) {
    log_line("models: " + message);
  }
  for (const std::string &model : g_provisioned_models) {
    const auto status = g_models->status(model);
    if (status.state != zoal_atc::models::ModelStatus::State::Downloading || status.need_bytes == 0) {
      continue;
    }
    const int quarter = static_cast<int>(4 * status.have_bytes / status.need_bytes);
    auto &logged = g_model_progress_logged[model];
    if (quarter > logged) {
      logged = quarter;
      log_line("models: " + model + " " + zoal_atc::models::progress_text(status));
    }
  }
  const std::string models = g_models_dir;
  for (const std::string &model : g_models->take_ready()) {
    std::vector<std::string> capabilities;
    if (model == g_stt_model) {
      load_stt(models, &capabilities);
    } else if (model == zoal_atc::models::kTtsModel) {
      load_tts(models, &capabilities);
    } else {
      // The size the pilot chose, fetched while the small model hears them.
      log_line("models: whisper " + stt_size_of(model) +
               " is here and hears you from the next start");
    }
    for (std::string &capability : capabilities) {
      if (g_websocket) {
        g_websocket->add_capability(std::move(capability));
      }
    }
  }
  if (finished) {
    for (const std::string &model : g_provisioned_models) {
      const auto status = g_models->status(model);
      if (status.state == zoal_atc::models::ModelStatus::State::Failed) {
        log_line("models: " + model + " is not available (" + status.detail + "); " +
                 (model == g_stt_model                       ? "the console cannot hear this aircraft"
                  : model == zoal_atc::models::kTtsModel ? "no reply can be spoken"
                                                         : "the small whisper goes on hearing you") +
                 ". It is tried again at the next start.");
      }
    }
    g_models.reset();
  }
}

float flight_loop_callback(float, float, int, void *) {
  service_models();
  if (g_ptt) {
    tick_ptt();
    g_ptt->tick(now_ms());
  }
  process_gui_bridge();
  process_atc_replies();
  zoal_atc::xplane::traffic_layer::tick();
  zoal_atc::xplane::taxi_lights::tick();

  const double now_secs = read_f(g_datarefs.total_running_time_sec);
  check_nearest_airport(now_secs);
  process_pending_radio_tunes();
  sample_and_send_telemetry(now_secs);
  process_pending_queries();
  resend_metar_after_websocket_reconnect(now_secs);
  // Real weather refreshes periodically; re-send the newest METAR file on a
  // slow cadence (also sent immediately on airport change).
  if (g_metar_worker && g_last_metar_sent_secs != 0 &&
      now_secs - g_last_metar_sent_secs >= kMetarIntervalSecs) {
    g_last_metar_sent_secs = now_secs;
    g_metar_worker->enqueue();
  }
  return -1.0f;
}

} // namespace

PLUGIN_API int XPluginStart(char *name, char *sig, char *desc) {
  // Opt in before asking XPLM for any paths. On macOS this makes
  // XPLMGetSystemPath return POSIX paths instead of legacy HFS paths.
  XPLMEnableFeature(kNativePathsFeature, 1);

#ifdef ZOAL_ATC_VERSION
  std::snprintf(name, 256, "zoal-atc v%s", ZOAL_ATC_VERSION);
#else
  std::snprintf(name, 256, "zoal-atc");
#endif
  std::snprintf(sig, 256, "ai.zoal.atc");
  std::snprintf(desc, 256, "Audio-driven ATC AI edge plugin");

  zoal_atc::xplane::PanelConfig panel_config;
#ifdef ZOAL_ATC_VERSION
  panel_config.plugin_version = ZOAL_ATC_VERSION;
#else
  panel_config.plugin_version = "dev";
#endif
  panel_config.bridge = &g_gui_bridge;
  panel_config.steady_ms = monotonic_ms;
  // The HUD first: the panel's menu finds the HUD's toggle command by name.
  zoal_atc::xplane::HudCockpit cockpit;
  cockpit.radio = [] {
    const int com = selected_com() == 2 ? 2 : 1;
    return std::make_pair(com, tuned_com_hz(com));
  };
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

  char system_path[1024] = {};
  XPLMGetSystemPath(system_path);

  g_recorder = std::make_unique<MiniaudioAudioRecorder>();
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
      g_console_label +
      (endpoint.auth_token.empty() ? " (no token)" : " (token set)");
  {
    // Both models ship in the plugin folder, beside the .xpl's own directory.
    char binary[1024] = {};
    XPLMGetPluginInfo(XPLMGetMyID(), nullptr, binary, nullptr, nullptr);
    const std::string models = zoal_atc::gui::join_path(
        zoal_atc::gui::plugin_root_from_binary_path(binary), "models");
    g_models_dir = models;

    // The radio log on the pilot's disk, beside the models.
    g_logbook = std::make_unique<zoal_atc::gui::Logbook>(zoal_atc::gui::join_path(
        zoal_atc::gui::plugin_root_from_binary_path(binary), "logbook"));
    g_logbook->set_keep(static_cast<std::size_t>(g_logbook_keep));
    g_logbook->set_language(zoal_atc::gui::ui_language());
    g_gui_bridge.set_event_observer([](const zoal_atc::gui::GuiEvent &event) {
      if (event.event == "comm_log" && g_logbook) {
        g_logbook->record(event.payload_json);
      }
    });

    // A model is loaded now when it is already here and this build's, which
    // is a stat of each file, so its capability goes in the first hello.
    // Anything else is checked and fetched by the provisioner, off the main
    // thread, and loaded by the flight loop once it is ready.
    namespace models_ns = zoal_atc::models;
    const auto ready = [&](const std::string &model) {
      return models_ns::quick_ready(models, models_ns::files_of(models_ns::manifest(), model));
    };
    // A larger whisper the pilot chose is used once it is on disk. Until then
    // the small one the release ships hears them, and the chosen one is
    // fetched last, behind both models a flight needs, for the next start.
    const std::string chosen_stt = models_ns::stt_model_for(g_stt_size);
    g_stt_model = ready(chosen_stt) ? chosen_stt : std::string(models_ns::kSttModel);
    std::vector<std::string> pending_models;
    for (const std::string &model : {g_stt_model, std::string(models_ns::kTtsModel), chosen_stt}) {
      if (!ready(model) &&
          std::find(pending_models.begin(), pending_models.end(), model) == pending_models.end()) {
        pending_models.push_back(model);
      }
    }
    if (chosen_stt != g_stt_model) {
      log_line("whisper " + g_stt_size + " is not in " + models +
               " yet: it is downloaded in the background, and the small model hears you until "
               "the next start");
    }
    const auto pending = [&](const std::string &model) {
      return std::find(pending_models.begin(), pending_models.end(), model) != pending_models.end();
    };
    if (!pending(g_stt_model)) {
      load_stt(models, &endpoint.capabilities);
    }

    // Other pilots and the console's AI aircraft, drawn with XPMP2. Declared
    // only when there are CSL models to draw them with; a folder chosen later
    // in the panel declares it then, and is kept as csl_path.
    zoal_atc::xplane::traffic_layer::Hooks traffic_hooks;
    traffic_hooks.save_csl = [](const std::string &folder, std::string *why) {
      if (g_config_path.empty()) {
        *why = "no config file path is known";
        return false;
      }
      const std::string updated = zoal_atc::transport::upsert_config_value(
          read_file(g_config_path).value_or(std::string()), "csl_path", folder);
      if (!write_config_atomically(g_config_path, updated)) {
        *why = "could not write " + g_config_path;
        return false;
      }
      log_line("csl_path set from the panel: " + folder);
      return true;
    };
    traffic_hooks.started = [] {
      if (g_websocket) {
        g_websocket->add_capability("traffic_v1");
      }
    };
    if (zoal_atc::xplane::traffic_layer::start(
            zoal_atc::gui::plugin_root_from_binary_path(binary), std::string(system_path),
            config_value(read_file(g_config_path).value_or(std::string()), "csl_path")
                .value_or(std::string()),
            std::move(traffic_hooks))) {
      endpoint.capabilities.push_back("traffic_v1");
    }

    // Follow the greens: Ground's read-back taxi route, lit ahead of the
    // aircraft. taxi_lights in zoal_atc.cfg is the pilot's: always (the
    // default, whatever scenery the console drew the route from), matching
    // (only when this sim draws the field from the same scenery), or off.
    // taxi_lights_pulse is how fast the pulse runs along them, in lights a
    // second, or off.
    const std::string taxi_config = read_file(g_config_path).value_or(std::string());
    if (zoal_atc::xplane::taxi_lights::start(
            zoal_atc::gui::plugin_root_from_binary_path(binary), std::string(system_path),
            zoal_atc::taxi::parse_lights_mode(
                config_value(taxi_config, "taxi_lights").value_or(std::string())),
            zoal_atc::taxi::parse_pulse_rate(
                config_value(taxi_config, "taxi_lights_pulse").value_or(std::string())))) {
      endpoint.capabilities.push_back(zoal_atc::taxi::kTaxiRouteCapability);
    }

    // Every overheard transmission that asks is answered, played or not.
    endpoint.capabilities.push_back(kHeardAckCapability);

    if (!pending(models_ns::kTtsModel)) {
      load_tts(models, &endpoint.capabilities);
    }
    if (!pending_models.empty()) {
      g_provisioned_models = pending_models;
      g_models = std::make_unique<models_ns::ModelProvisioner>(
          models, models_ns::manifest(), pending_models, models_ns::make_curl_fetcher());
      g_models->start();
      log_line("checking the models in " + models +
               " in the background; each is loaded once it is here and current");
    }
  }
  g_websocket = std::make_unique<WebSocketClient>(std::move(endpoint));
  // Installed once the socket exists, because saving a token re-dials it.
  g_gui_bridge.set_local_action(handle_local_gui_action);
  g_transport_sink =
      std::make_unique<AsyncWebSocketPttSink>(
          *g_websocket, frame_session_id(), [](const std::string &reason) {
            log_line("websocket send failed: " + reason);
          });
  if (g_transcriber) {
    g_transport_sink->set_transcriber(g_transcriber.get(), &g_stt_prompt);
  }
  g_sink = std::make_unique<XPlanePttSink>(*g_transport_sink);

  // Dataref sampling + the sim's weather.
  g_datarefs.resolve();
  g_metar_worker = std::make_unique<MetarWorker>(std::string(system_path));

  start_reply_receiver();

  PushToTalkConfig config;
  config.min_transmission_ms = 250;
  config.max_transmission_ms = 30000;
  g_ptt = std::make_unique<PushToTalkController>(*g_recorder, *g_sink, config);

  g_ptt_command = XPLMCreateCommand(kCommandName, "zoal-atc: Push-to-Talk");
  XPLMRegisterCommandHandler(g_ptt_command, ptt_command_handler, 1, nullptr);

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

  if (g_ptt_command) {
    XPLMUnregisterCommandHandler(g_ptt_command, ptt_command_handler, 1,
                                 nullptr);
    g_ptt_command = nullptr;
  }

  g_ptt.reset();
  g_sink.reset();
  g_metar_worker.reset(); // joins the worker before the sink goes away
  if (g_active_speech && g_active_speech->playing &&
      !g_active_speech->playing->complete) {
    XPLMStopAudio(g_active_speech->playing->channel);
  }
  g_active_speech.reset();
  g_own_calls.clear();
  g_gui_bridge.hold_controller_log(false);
  stop_reply_receiver();
  zoal_atc::xplane::traffic_layer::stop(); // after the receiver: nothing offers frames now
  zoal_atc::xplane::taxi_lights::stop();
  g_synthesis_for_replies.store(nullptr);
  g_synthesis.reset(); // joins the synthesis thread
  g_transport_sink.reset(); // joins the transcription thread first
  g_whisper = nullptr;
  g_transcriber.reset();
  g_websocket.reset();
  // The receiver thread is gone, so nothing can be writing a line.
  g_gui_bridge.set_event_observer(nullptr);
  g_logbook.reset();
  g_recorder.reset();
  log_line("plugin stopped");
}

PLUGIN_API int XPluginEnable() {
  zoal_atc::xplane::traffic_layer::enable();
  return 1;
}

PLUGIN_API void XPluginDisable() { zoal_atc::xplane::traffic_layer::disable(); }

PLUGIN_API void XPluginReceiveMessage(XPLMPluginID in_from, int message,
                                      void *param) {
  if (in_from != XPLM_PLUGIN_XPLANE) {
    return;
  }
  if (message == XPLM_MSG_PLANE_LOADED &&
      reinterpret_cast<std::intptr_t>(param) == 0) {
    queue_auto_new_flight("XPLM_MSG_PLANE_LOADED", monotonic_ms());
  }
}
