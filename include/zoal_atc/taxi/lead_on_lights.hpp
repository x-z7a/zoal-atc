#ifndef ZOAL_ATC_TAXI_LEAD_ON_LIGHTS_HPP
#define ZOAL_ATC_TAXI_LEAD_ON_LIGHTS_HPP

#include "zoal_atc/taxi/taxi_route.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// Where the lights of a taxi route go, and which of them to light.
//
// apt.dat joins its nodes with straight lines, so a route turning at a node
// would cut across the grass. The corners are rounded first, then lights are
// spaced along the rounded line: closer together in the turns, as real
// centreline lights are. Only the stretch just ahead of the aircraft is lit.
//
// Pure geometry, no SDK: positions are latitude and longitude, distances
// metres, headings degrees true (0 north, clockwise).
namespace zoal_atc::taxi {

struct Spacing {
  double straight_m = 15.0;
  double turn_m = 7.5;
  // The largest radius a corner is rounded with. A corner between two short
  // legs gets a smaller one, never cutting more than half of either leg.
  double max_corner_radius_m = 40.0;
};

struct Light {
  double lat_deg = 0.0;
  double lon_deg = 0.0;
  double heading_deg = 0.0;
  // Distance along the rounded route from its first point.
  double along_m = 0.0;
};

// One vertex of the rounded route.
struct PathPoint {
  double lat_deg = 0.0;
  double lon_deg = 0.0;
  double along_m = 0.0;
};

struct LightPlan {
  // The rounded route, densely enough that straight lines between
  // consecutive points stay on the arc (about every 2 m in a turn).
  std::vector<PathPoint> path;
  // Green lights in order along the route.
  std::vector<Light> lights;
  // The red stop bar where the route ends at a hold short, across the route
  // (heading is the route's direction there).
  std::optional<Light> stop_bar;
  double length_m = 0.0;
};

// The lights for a route. Fewer than two points: an empty plan.
LightPlan plan_lights(const std::vector<RoutePoint> &points, Spacing spacing = {});

// How far along the route the aircraft is: the along-distance of the nearest
// point on the path, searching only path segments that end at or beyond
// `previous_along_m - 30` so a route that passes near itself does not jump
// back. nullopt when the aircraft is more than max_off_route_m from every
// searched segment, or the plan has no path.
std::optional<double> along_route(const LightPlan &plan, double lat_deg, double lon_deg,
                                  double previous_along_m, double max_off_route_m = 60.0);

// Indices into plan.lights of the lights ahead: along_m in (along, along + ahead_m].
std::vector<std::size_t> lights_ahead(const LightPlan &plan, double along_m, double ahead_m);

// Whether the stop bar is within reach: there is one and its along_m is at
// most along + ahead_m.
bool stop_bar_ahead(const LightPlan &plan, double along_m, double ahead_m);

// The pulse that runs away from the aircraft along the lit lights, so the
// route can be told from the airport's own centreline lights, which never
// move. Like an approach rabbit: a wave flashes each light in turn from the
// nearest lit light to the farthest, quickly, then the lights stay steady for
// kPulseGapS and the next wave starts.
inline constexpr double kDefaultPulseRate = 20.0; // lights a second
inline constexpr double kMinPulseRate = 0.5;
inline constexpr double kMaxPulseRate = 60.0;
inline constexpr double kPulseGapS = 1.0;

// Which of the `lit` lights ahead the pulse is on wave_s seconds into a wave,
// by rank (0 the nearest the aircraft), or nullopt once the wave has passed
// the farthest, with no lights, or with the pulse off (rate not above zero).
std::optional<std::size_t> pulse_rank(std::size_t lit, double wave_s, double lights_per_s);

// True when a wave wave_s seconds old has run over `lit` lights and its pause:
// time to start the next. Waves are timed from their own start, not from a
// clock, so a light passing behind the aircraft never makes one jump.
bool pulse_wave_over(std::size_t lit, double wave_s, double lights_per_s);

// The pilot's taxi_lights_pulse: lights a second, clamped to
// [kMinPulseRate, kMaxPulseRate]; "off" or 0 is 0 (no pulse); empty or
// unreadable is kDefaultPulseRate.
double parse_pulse_rate(const std::string &text);

} // namespace zoal_atc::taxi

#endif // ZOAL_ATC_TAXI_LEAD_ON_LIGHTS_HPP
