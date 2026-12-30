#include "zoal_atc/traffic/push_tug.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

using zoal_atc::traffic::PushTug;

namespace {

constexpr double kFrameS = 1.0 / 60.0;

void require(bool condition, const std::string &message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << "\n";
    std::exit(1);
  }
}

// An aircraft facing north, moving at speed_mps (negative is backwards).
struct Rig {
  PushTug tug;
  double z = 0.0;

  bool run(double seconds, double speed_mps, bool beacon) {
    bool shown = false;
    for (int i = 0; i < static_cast<int>(seconds / kFrameS); ++i) {
      z -= speed_mps * kFrameS;
      shown = tug.update(0.0, z, 0.0, true, 11.4, kFrameS, beacon).has_value();
    }
    return shown;
  }
};

void the_beacon_brings_the_tug_before_the_push() {
  Rig rig;
  require(!rig.run(3.0, 0.0, false), "a tug at a parked aircraft");
  require(rig.run(3.0, 0.0, true), "no tug after the beacon came on");
}

void a_jitter_does_not_call_the_tug_off() {
  Rig rig;
  rig.run(3.0, 0.0, false);
  rig.run(1.0, 0.0, true);
  rig.run(0.2, -0.2, true);
  require(rig.run(5.0, 0.0, true), "one jitter lost the tug for good");
}

void a_taxi_straight_out_gets_no_tug() {
  Rig rig;
  rig.run(3.0, 0.0, false);
  require(!rig.run(5.0, 3.0, true), "a tug for an aircraft taxiing forward");
  require(!rig.run(10.0, 0.0, true), "a tug at a stop after taxiing");
}

void an_aircraft_first_seen_with_its_beacon_on_gets_none_while_still() {
  Rig rig;
  require(!rig.run(10.0, 0.0, true), "a tug with no beacon transition");
}

void a_push_that_began_at_the_beacon_ends_when_it_stops() {
  Rig rig;
  rig.run(3.0, 0.0, false);
  rig.run(10.0, 0.0, true);
  require(rig.run(10.0, -1.5, true), "no tug while pushing");
  // 10 s standing, then the drive back and the pause there.
  require(!rig.run(40.0, 0.0, true), "the tug stayed after the push");
}

void a_push_that_never_starts_is_given_up() {
  Rig rig;
  rig.run(3.0, 0.0, false);
  require(rig.run(30.0, 0.0, true), "given up too soon");
  require(!rig.run(45.0, 0.0, true), "waited for ever");
}

} // namespace

int main() {
  the_beacon_brings_the_tug_before_the_push();
  a_jitter_does_not_call_the_tug_off();
  a_taxi_straight_out_gets_no_tug();
  an_aircraft_first_seen_with_its_beacon_on_gets_none_while_still();
  a_push_that_began_at_the_beacon_ends_when_it_stops();
  a_push_that_never_starts_is_given_up();
  std::cout << "OK\n";
}
