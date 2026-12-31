#include "test_support.hpp"
#include "zoal_atc/traffic/terrain_cache.hpp"
#include <iostream>

using test::near;
using test::require;
using zoal_atc::traffic::TerrainCache;

namespace {

void nothing_is_kept_before_a_probe() {
  TerrainCache cache;
  require(!cache.lookup(0.0, 0.0, 100.0), "nothing_is_kept_before_a_probe");
}

void a_standing_aircraft_keeps_its_height() {
  TerrainCache cache;
  cache.store(10.0, 20.0, 123.0);
  cache.age(1.0);
  const auto kept = cache.lookup(10.01, 20.01, 100.0);
  require(kept.has_value(), "a_standing_aircraft_keeps_its_height: kept");
  near(*kept, 123.0, 1e-9, "a_standing_aircraft_keeps_its_height: height");
}

void a_standing_aircraft_is_probed_again_in_time() {
  TerrainCache cache;
  cache.store(10.0, 20.0, 123.0);
  cache.age(2.0);
  require(!cache.lookup(10.0, 20.0, 100.0), "a_standing_aircraft_is_probed_again_in_time");
}

void a_near_aircraft_that_moved_is_probed() {
  TerrainCache cache;
  cache.store(10.0, 20.0, 123.0);
  cache.age(0.016);
  require(!cache.lookup(10.3, 20.0, 500.0), "a_near_aircraft_that_moved_is_probed");
}

// Slower than still_m a frame is still moving: the distance is from the probe.
void a_creeping_aircraft_is_probed_once_it_has_gone_far_enough() {
  TerrainCache cache;
  cache.store(0.0, 0.0, 5.0);
  cache.age(0.016);
  require(cache.lookup(0.03, 0.0, 500.0).has_value(), "creeping: first frame kept");
  cache.age(0.016);
  require(!cache.lookup(0.06, 0.0, 500.0), "creeping: probed past still_m");
}

void a_far_aircraft_that_moved_is_probed_now_and_then() {
  TerrainCache cache;
  cache.store(10.0, 20.0, 123.0);
  cache.age(0.1);
  require(cache.lookup(12.0, 20.0, 20'000.0).has_value(), "far: kept inside far_keep_s");
  cache.age(0.2);
  require(!cache.lookup(14.0, 20.0, 20'000.0), "far: probed after far_keep_s");
}

void a_probe_starts_the_age_again() {
  TerrainCache cache;
  cache.store(10.0, 20.0, 123.0);
  cache.age(5.0);
  cache.store(10.0, 20.0, 124.0);
  const auto kept = cache.lookup(10.0, 20.0, 100.0);
  require(kept.has_value(), "a_probe_starts_the_age_again: kept");
  near(*kept, 124.0, 1e-9, "a_probe_starts_the_age_again: height");
}

void forgotten_is_probed() {
  TerrainCache cache;
  cache.store(10.0, 20.0, 123.0);
  cache.forget();
  require(!cache.lookup(10.0, 20.0, 100.0), "forgotten_is_probed");
}

} // namespace

int main() {
  nothing_is_kept_before_a_probe();
  a_standing_aircraft_keeps_its_height();
  a_standing_aircraft_is_probed_again_in_time();
  a_near_aircraft_that_moved_is_probed();
  a_creeping_aircraft_is_probed_once_it_has_gone_far_enough();
  a_far_aircraft_that_moved_is_probed_now_and_then();
  a_probe_starts_the_age_again();
  forgotten_is_probed();
  std::cout << "terrain_cache tests passed\n";
  return 0;
}
