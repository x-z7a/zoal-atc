#include "test_support.hpp"
#include "zoal_atc/traffic/draw_range.hpp"
#include <iostream>

using test::require;
using zoal_atc::traffic::DrawRange;
using zoal_atc::traffic::kMetresPerNm;

namespace {

void a_new_aircraft_is_not_drawn_until_it_is_known_to_be_near() {
  DrawRange range;
  require(!range.drawn(), "a new aircraft is drawn");
  require(!range.update(0.0), "an aircraft whose distance is not known yet is drawn");
  require(range.update(5.0 * kMetresPerNm), "5 NM is not drawn");
  require(range.update(0.0), "a distance not measured let go of a drawn aircraft");
}

void near_is_drawn_and_far_is_not() {
  DrawRange range;
  require(range.update(5.0 * kMetresPerNm), "5 NM is not drawn");
  require(!range.update(40.0 * kMetresPerNm), "40 NM is drawn");
}

void the_edge_does_not_flicker() {
  DrawRange range;
  require(range.update(19.0 * kMetresPerNm), "19 NM is not drawn");
  require(range.update(21.0 * kMetresPerNm), "let go at 21 NM, going out");
  require(!range.update(23.0 * kMetresPerNm), "still drawn at 23 NM");
  require(!range.update(21.0 * kMetresPerNm), "taken back at 21 NM, coming in");
  require(range.update(19.5 * kMetresPerNm), "not drawn at 19.5 NM, coming in");
}

void a_singled_out_aircraft_is_drawn_anywhere() {
  DrawRange range;
  require(range.update(80.0 * kMetresPerNm, true), "a tracked aircraft at 80 NM is not drawn");
  require(!range.update(80.0 * kMetresPerNm, false), "still drawn at 80 NM once let go");
}

void the_distances_are_the_configs() {
  DrawRange::Config config;
  config.draw_m = 100.0;
  config.drop_m = 200.0;
  DrawRange range(config);
  require(!range.update(150.0), "drawn outside draw_m");
  require(range.update(50.0), "not drawn inside draw_m");
  require(range.update(150.0), "let go inside drop_m");
  require(!range.update(250.0), "drawn past drop_m");
}

} // namespace

int main() {
  a_new_aircraft_is_not_drawn_until_it_is_known_to_be_near();
  near_is_drawn_and_far_is_not();
  the_edge_does_not_flicker();
  a_singled_out_aircraft_is_drawn_anywhere();
  the_distances_are_the_configs();
  std::cout << "draw_range tests passed\n";
  return 0;
}
