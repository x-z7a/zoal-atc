#include "atc_speech.hpp"

#include "hud_window.hpp"
#include "plugin_models.hpp"
#include "plugin_runtime.hpp"
#include "plugin_settings.hpp"
#include "sim_datarefs.hpp"
#include "zoal_atc/transport/json_util.hpp"
#include "zoal_atc/transport/speech_text.hpp"
#include "zoal_atc/tts/voice_catalogue.hpp"

#include <XPLMSound.h>

#include <algorithm>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>

using zoal_atc::transport::json_bool_field;
using zoal_atc::transport::json_string_field;
using zoal_atc::transport::json_uint_field;

namespace zoal_atc::xplane::plugin {

namespace {

// How long a reply waits for its first sentence before it is given up as not
// delivered. Synthesis is a second or two; this is for a model that hung.
constexpr std::uint64_t kSynthesisDeadlineMs = 12000;
// The breath between two sentences of one transmission.
constexpr std::uint64_t kSentenceGapMs = 120;
std::mutex g_reply_mutex;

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

// am_adam: a voice no station is given by default, so a pilot who never picks
// one does not sound like their controller.
constexpr std::uint64_t kDefaultPilotVoice = 12;
// The voice each channel's station last spoke in, so the pilot's never matches.
std::map<std::uint64_t, std::uint64_t> g_station_voice;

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


} // namespace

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

namespace {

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

} // namespace

bool offer_atc_reply_frame(const std::string &payload) {
  auto reply = parse_atc_reply(payload);
  if (!reply.has_value()) {
    return false;
  }
  queue_atc_reply(std::move(*reply));
  return true;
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

void stop_speech() {
  if (g_active_speech && g_active_speech->playing &&
      !g_active_speech->playing->complete) {
    XPLMStopAudio(g_active_speech->playing->channel);
  }
  g_active_speech.reset();
  g_own_calls.clear();
}

void clear_reply_queue() {
  std::lock_guard<std::mutex> lock(g_reply_mutex);
  g_reply_queue.clear();
}

} // namespace zoal_atc::xplane::plugin
