#ifndef ZOAL_ATC_XPLANE_PLUGIN_NEW_FLIGHT_HPP
#define ZOAL_ATC_XPLANE_PLUGIN_NEW_FLIGHT_HPP

#include <cstdint>
#include <string_view>

// A new flight noticed in the sim (a plane loaded, or the airport moved across
// a pause) ends the console's session and reloads the SimBrief plan.
namespace zoal_atc::xplane::plugin {

void queue_auto_new_flight(std::string_view reason, std::uint64_t now_ms);
// The nearest airport changed.
void note_airport_changed(std::uint64_t now_ms);
// Flight loop.
void detect_airport_change_new_flight(std::uint64_t now_ms);
void run_auto_new_flight_actions(std::uint64_t now_ms);

} // namespace zoal_atc::xplane::plugin

#endif
