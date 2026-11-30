#ifndef ZOAL_ATC_XPLANE_ATC_SPEECH_HPP
#define ZOAL_ATC_XPLANE_ATC_SPEECH_HPP

#include <cstdint>
#include <string>
#include <vector>

// The controllers' replies, overheard transmissions and the pilot's own calls,
// synthesised and played a sentence at a time on the COM radio, each answered
// to the console with a speak_ack.
namespace zoal_atc::xplane::plugin {

// Receiver thread: queues an atc_reply frame (and starts synthesising it).
// False when the frame is not one.
bool offer_atc_reply_frame(const std::string &payload);

// Main thread, each flight loop: plays what is due and acknowledges what ended.
void process_atc_replies();

// speak_own_call says a call the console took, in the pilot's voice.
void speak_own_call(const std::string &sentence, std::uint64_t frequency_hz,
                    const std::string &language);
// Whether a controller's transmission on a channel is still to be heard.
bool controller_speech_pending(std::uint64_t frequency_hz);
// Whether the pilot is calling or about to: replies wait while they are.
bool pilot_has_the_radio();
// The channel of every transmission this cockpit is saying or has waiting.
std::vector<std::uint64_t> on_the_air();

// Shutdown: stops what is playing and drops the pilot's calls.
void stop_speech();
// Shutdown, once the receiver has stopped: drops the queued replies.
void clear_reply_queue();

} // namespace zoal_atc::xplane::plugin

#endif
