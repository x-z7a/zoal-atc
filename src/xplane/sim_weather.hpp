#ifndef ZOAL_ATC_XPLANE_SIM_WEATHER_HPP
#define ZOAL_ATC_XPLANE_SIM_WEATHER_HPP

#include <string>

// The nearest airport and the sim's METAR, sent to the console when the
// airport changes, on a slow cadence, and after a reconnect.
namespace zoal_atc::xplane::plugin {

void start_weather(const std::string &xplane_root);
void stop_weather();

// The active field, from the nav database.
const std::string &airport_id();
const std::string &airport_name();

// Flight loop.
void check_nearest_airport(double now_secs);
void resend_metar_after_websocket_reconnect(double now_secs);
void tick_metar(double now_secs);

} // namespace zoal_atc::xplane::plugin

#endif
