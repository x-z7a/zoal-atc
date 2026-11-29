#ifndef ZOAL_ATC_TAXI_CENTERLINES_HPP
#define ZOAL_ATC_TAXI_CENTERLINES_HPP

#include "zoal_atc/taxi/taxi_route.hpp"

#include <istream>
#include <string>
#include <vector>

// Where the painted taxiway centrelines are, so the lights sit on them.
//
// The console's route follows the airport's taxi network (apt.dat rows 1201
// and 1202), which an author draws for ATC and which need not lie on the
// paint: at KORD the network edge from the terminal stands runs 20 m north of
// the painted, lit centreline the aircraft actually taxis on. The paint and
// the centreline lights are apt.dat's linear features (rows 110, 120 and 130
// with their 111-116 nodes), and the route is moved sideways onto them.
//
// Pure geometry, no SDK: latitude and longitude, distances in metres.
namespace zoal_atc::taxi {

struct CenterlineSegment {
  double lat1_deg = 0.0;
  double lon1_deg = 0.0;
  double lat2_deg = 0.0;
  double lon2_deg = 0.0;
};

struct Centerlines {
  std::vector<CenterlineSegment> segments;
  bool empty() const { return segments.empty(); }
};

// Whether a line or light code on an apt.dat node marks a taxiway centreline.
//
// The lights: 101 green centreline, 105 green/amber centreline in an ILS
// critical area. The paint: 1 and 7 (and 51 and 57 with a black border), and
// 10, 11, 60 and 61, which across KORD, CYYZ, KDEN, EGLL, KSFO and CYOW share
// a node with the green centreline lights thousands of times, where the edge
// lines (3, 53) almost never do.
bool is_centerline_code(int code);

// The centrelines of one airport from an apt.dat stream: every stretch of a
// linear feature or pavement boundary whose starting node carries a
// centreline code, with Bézier nodes (112, 114, 116) followed as curves.
// The airport is the block after the header row (1, 16 or 17) whose fifth
// field is icao; reading stops at the next header.
Centerlines parse_centerlines(std::istream &apt_dat, const std::string &icao);

struct SnapOptions {
  // The farthest a route point is moved onto a centreline.
  double max_offset_m = 25.0;
  // A centreline is taken only when it runs within this of the route's
  // direction there, so a route is not pulled onto a taxiway crossing it.
  double max_angle_deg = 30.0;
  // The route is followed in steps of this, so a curve in the paint between
  // two network nodes is followed too.
  double step_m = 2.0;
  // The snapped line is then thinned to the points it needs to stay within
  // this of itself, so a straight is one leg again and a corner can be
  // rounded as wide as before.
  double simplify_m = 0.3;
};

// The route moved onto the centrelines: followed every step_m, and each
// point moved to the nearest centreline running its way within
// max_offset_m, or left where it is when none does, then thinned to within
// simplify_m. A point's hold_short stays on the point it was given on. Fewer than two points, or no
// centrelines: the route as it is.
std::vector<RoutePoint> snap_to_centerlines(const std::vector<RoutePoint> &route,
                                            const Centerlines &lines,
                                            SnapOptions options = {});

} // namespace zoal_atc::taxi

#endif // ZOAL_ATC_TAXI_CENTERLINES_HPP
