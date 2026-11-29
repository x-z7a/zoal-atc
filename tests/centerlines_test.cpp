#include "test_support.hpp"
#include "zoal_atc/taxi/centerlines.hpp"

#include <cmath>
#include <iostream>
#include <sstream>

using namespace zoal_atc::taxi;
using test::near;
using test::require;

namespace {

constexpr double kLat0 = 41.976;
constexpr double kLon0 = -87.899;
constexpr double kRadius = 6371008.8;
constexpr double kPi = 3.14159265358979323846;

double lat_at(double north_m) { return kLat0 + north_m / kRadius * 180.0 / kPi; }
double lon_at(double east_m) {
  return kLon0 + east_m / (kRadius * std::cos(kLat0 * kPi / 180.0)) * 180.0 / kPi;
}
double north_of(double lat) { return (lat - kLat0) * kPi / 180.0 * kRadius; }
double east_of(double lon) {
  return (lon - kLon0) * kPi / 180.0 * kRadius * std::cos(kLat0 * kPi / 180.0);
}

RoutePoint at(double east_m, double north_m, std::string hold = {}) {
  RoutePoint p;
  p.lat_deg = lat_at(north_m);
  p.lon_deg = lon_at(east_m);
  p.hold_short = std::move(hold);
  return p;
}

std::string node(const char *code, double east_m, double north_m, const char *attrs) {
  std::ostringstream s;
  s.precision(10);
  s << code << " " << lat_at(north_m) << " " << lon_at(east_m) << " " << attrs << "\n";
  return s.str();
}

Centerlines line_from(double e1, double n1, double e2, double n2) {
  Centerlines lines;
  lines.segments.push_back({lat_at(n1), lon_at(e1), lat_at(n2), lon_at(e2)});
  return lines;
}

void only_the_airport_asked_for_and_only_its_centrelines_are_read() {
  std::string apt = "I\n1100 Version\n\n1 668 0 0 KMDW Midway\n120 other\n" +
                    node("111", 0, 0, "60 101") + node("115", 100, 0, "") +
                    "1 668 0 0 KORD O'Hare\n120 centre\n" + node("111", 0, 0, "60 101") +
                    node("111", 100, 0, "60") + node("115", 200, 0, "") + "120 edge\n" +
                    node("111", 0, 10, "3 102") + node("115", 100, 10, "") +
                    "1 600 0 0 KDPA Dupage\n120 after\n" + node("111", 0, 0, "1") +
                    node("115", 50, 0, "");
  std::istringstream in(apt);
  const auto lines = parse_centerlines(in, "kord");
  require(lines.segments.size() == 2,
          "KORD's two centreline stretches, not its edge line or another field's, got " +
              std::to_string(lines.segments.size()));
}

void a_curved_node_is_followed_as_a_curve() {
  // A quarter turn: from (0,0) to (50,50), going on north from there, so the
  // control point is north of the end (the curve arrives from its mirror,
  // (50,25), south of it).
  std::ostringstream s;
  s.precision(10);
  s << "1 668 0 0 KORD O'Hare\n120 turn\n"
    << "111 " << lat_at(0) << " " << lon_at(0) << " 60\n"
    << "116 " << lat_at(50) << " " << lon_at(50) << " " << lat_at(75) << " " << lon_at(50) << "\n";
  std::istringstream in(s.str());
  const auto lines = parse_centerlines(in, "KORD");
  require(lines.segments.size() == 8, "a curved stretch in eight pieces, got " +
                                          std::to_string(lines.segments.size()));
  const auto &mid = lines.segments[3];
  // Off the straight chord from (0,0) to (50,50), towards the south-east.
  require(east_of(mid.lon2_deg) - north_of(mid.lat2_deg) > 5.0,
          "the curve bows away from the chord");
}

void a_route_beside_the_paint_is_moved_onto_it() {
  // KORD: the network edge 20 m north of the painted line.
  const auto lines = line_from(-50, 0, 400, 0);
  const auto snapped = snap_to_centerlines({at(0, 20), at(300, 20, "27L")}, lines);
  require(snapped.size() == 2, "a straight is one leg again, got " +
                                   std::to_string(snapped.size()) + " points");
  for (const auto &p : snapped) {
    near(north_of(p.lat_deg), 0.0, 0.05, "on the paint");
  }
  require(snapped.back().hold_short == "27L", "the hold short stays at the end");
  near(east_of(snapped.back().lon_deg), 300.0, 0.05, "the end stays opposite where it was");
}

void a_taxiway_crossing_the_route_does_not_pull_it() {
  const auto lines = line_from(100, -50, 100, 50);
  const auto snapped = snap_to_centerlines({at(0, 10), at(200, 10)}, lines);
  for (const auto &p : snapped) {
    near(north_of(p.lat_deg), 10.0, 0.05, "left where it was");
  }
}

void paint_too_far_away_is_not_used() {
  const auto lines = line_from(0, 40, 200, 40);
  const auto snapped = snap_to_centerlines({at(0, 0), at(200, 0)}, lines);
  for (const auto &p : snapped) {
    near(north_of(p.lat_deg), 0.0, 0.05, "left where it was");
  }
}

void a_corner_is_moved_onto_both_legs() {
  // East along y = 5 then north along x = 105; the route's corner at (100, 0).
  Centerlines lines = line_from(-20, 5, 105, 5);
  lines.segments.push_back(line_from(105, 5, 105, 200).segments.front());
  const auto snapped = snap_to_centerlines({at(0, 0), at(100, 0), at(100, 150)}, lines);
  for (const auto &p : snapped) {
    const double e = east_of(p.lon_deg), n = north_of(p.lat_deg);
    const bool on_first = std::fabs(n - 5.0) < 0.05;
    const bool on_second = std::fabs(e - 105.0) < 0.05;
    require(on_first || on_second, "every point on one of the two painted legs, got (" +
                                       std::to_string(e) + ", " + std::to_string(n) + ")");
  }
}

void no_paint_leaves_the_route_alone() {
  const std::vector<RoutePoint> route{at(0, 0), at(100, 0)};
  const auto snapped = snap_to_centerlines(route, Centerlines{});
  require(snapped.size() == 2, "unchanged");
}

} // namespace

int main() {
  only_the_airport_asked_for_and_only_its_centrelines_are_read();
  a_curved_node_is_followed_as_a_curve();
  a_route_beside_the_paint_is_moved_onto_it();
  a_taxiway_crossing_the_route_does_not_pull_it();
  paint_too_far_away_is_not_used();
  a_corner_is_moved_onto_both_legs();
  no_paint_leaves_the_route_alone();
  std::cout << "centerlines tests passed\n";
  return 0;
}
