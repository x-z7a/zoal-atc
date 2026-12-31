#ifndef ZOAL_ATC_TRAFFIC_TERRAIN_CACHE_HPP
#define ZOAL_ATC_TRAFFIC_TERRAIN_CACHE_HPP

#include <algorithm>
#include <cmath>
#include <optional>

namespace zoal_atc::traffic {

// TerrainCache keeps the terrain height last probed under one aircraft, so the
// simulator is not asked again every frame for a height that cannot have
// changed: a parked aircraft stands on the same ground, and one too far from
// the camera to be seen moves a metre between the frames that probe.
//
// A kept height is good for a while only. The simulator moves its local frame
// as the pilot flies, which moves every aircraft's coordinates and so misses
// the cache by itself; scenery loading under an aircraft that did not move does
// not, and the age limit is what catches that.
//
// Pure: no simulator. Coordinates are the simulator's local metres.
class TerrainCache {
public:
  struct Config {
    // Nearer than this to where it was probed, an aircraft has not moved.
    double still_m = 0.05;
    // How long a standing aircraft's height is kept.
    double still_keep_s = 2.0;
    // Farther than this from the camera, a moving aircraft is probed only
    // every far_keep_s.
    double far_m = 10'000.0;
    double far_keep_s = 0.25;
  };

  TerrainCache() = default;
  explicit TerrainCache(Config config) : config_(config) {}

  // Time passing, once a frame.
  void age(double dt_s) {
    if (std::isfinite(dt_s)) {
      age_s_ += std::max(0.0, dt_s);
    }
  }

  // The height kept for an aircraft now at (x, z), or nullopt when the terrain
  // is to be probed again.
  [[nodiscard]] std::optional<double> lookup(double x, double z, double camera_distance_m) const {
    if (!held_) {
      return std::nullopt;
    }
    const bool still = std::hypot(x - x_, z - z_) < config_.still_m;
    const double keep_s = still ? config_.still_keep_s
                                : (camera_distance_m > config_.far_m ? config_.far_keep_s : 0.0);
    if (age_s_ >= keep_s) {
      return std::nullopt;
    }
    return terrain_y_;
  }

  // What a probe at (x, z) found.
  void store(double x, double z, double terrain_y) {
    x_ = x;
    z_ = z;
    terrain_y_ = terrain_y;
    age_s_ = 0.0;
    held_ = true;
  }

  void forget() { held_ = false; }

private:
  Config config_;
  bool held_ = false;
  double x_ = 0.0, z_ = 0.0, terrain_y_ = 0.0;
  double age_s_ = 0.0;
};

} // namespace zoal_atc::traffic

#endif // ZOAL_ATC_TRAFFIC_TERRAIN_CACHE_HPP
