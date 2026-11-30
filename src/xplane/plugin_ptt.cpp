#include "plugin_ptt.hpp"

#include "atc_speech.hpp"
#include "hud_window.hpp"
#include "plugin_runtime.hpp"
#include "sim_datarefs.hpp"
#include "zoal_atc/ptt/miniaudio_audio_recorder.hpp"
#include "zoal_atc/tts/synthesis.hpp"

#include <XPLMUtilities.h>

#include <cstdio>
#include <memory>
#include <utility>

using zoal_atc::ptt::MiniaudioAudioRecorder;
using zoal_atc::ptt::PttEvent;
using zoal_atc::ptt::PttEventSink;
using zoal_atc::ptt::PttEventType;
using zoal_atc::ptt::PushToTalkConfig;
using zoal_atc::ptt::PushToTalkController;

namespace zoal_atc::xplane::plugin {

namespace {

constexpr const char *kCommandName = "zoal_atc/ptt";

XPLMCommandRef g_ptt_command = nullptr;
std::unique_ptr<MiniaudioAudioRecorder> g_recorder;
std::unique_ptr<PttEventSink> g_sink;
std::unique_ptr<PushToTalkController> g_ptt;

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

} // namespace

// pilot_may_key_up is whether the radio the pilot transmits on is clear in
// this cockpit (tts::may_key_up).
bool pilot_may_key_up() {
  const int com = selected_com() == 2 ? 2 : 1;
  return zoal_atc::tts::may_key_up(tuned_com_hz(com), on_the_air());
}

// tick_ptt opens the microphone of a button held over a voice the moment the
// channel clears, as a pilot keys up the instant the voice stops.
void tick_ptt() {
  if (!g_ptt) {
    return;
  }
  if (g_ptt_state == PttState::held && pilot_may_key_up()) {
    log_line("PTT held over a voice: the channel is clear");
    open_microphone();
  }
  g_ptt->tick(now_ms());
}

void create_recorder() { g_recorder = std::make_unique<MiniaudioAudioRecorder>(); }

void start_ptt(PttEventSink &transport) {
  g_sink = std::make_unique<XPlanePttSink>(transport);
  PushToTalkConfig config;
  config.min_transmission_ms = 250;
  config.max_transmission_ms = 30000;
  g_ptt = std::make_unique<PushToTalkController>(*g_recorder, *g_sink, config);

  g_ptt_command = XPLMCreateCommand(kCommandName, "zoal-atc: Push-to-Talk");
  XPLMRegisterCommandHandler(g_ptt_command, ptt_command_handler, 1, nullptr);
}

void stop_ptt() {
  if (g_ptt_command) {
    XPLMUnregisterCommandHandler(g_ptt_command, ptt_command_handler, 1,
                                 nullptr);
    g_ptt_command = nullptr;
  }
  g_ptt.reset();
  g_sink.reset();
}

void release_recorder() { g_recorder.reset(); }

} // namespace zoal_atc::xplane::plugin
