#ifndef ZOAL_ATC_XPLANE_PLUGIN_PTT_HPP
#define ZOAL_ATC_XPLANE_PLUGIN_PTT_HPP

#include "zoal_atc/ptt/push_to_talk_controller.hpp"

// The push-to-talk command, the microphone, and the rule that nobody keys up
// over a voice in their headset.
namespace zoal_atc::xplane::plugin {

void create_recorder();
// Wraps `transport` with the cockpit's channel and a log line, and registers
// the zoal_atc/ptt command.
void start_ptt(zoal_atc::ptt::PttEventSink &transport);
void stop_ptt();
void release_recorder();

// Flight loop.
void tick_ptt();
// Whether the radio the pilot transmits on is clear in this cockpit.
bool pilot_may_key_up();

} // namespace zoal_atc::xplane::plugin

#endif
