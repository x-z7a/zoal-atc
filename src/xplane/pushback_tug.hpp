#ifndef ZOAL_ATC_XPLANE_PUSHBACK_TUG_HPP
#define ZOAL_ATC_XPLANE_PUSHBACK_TUG_HPP

#include "zoal_atc/traffic/push_tug.hpp"

#include "XPLMInstance.h"
#include "XPLMScenery.h"

namespace zoal_atc::xplane {

// The tug drawn at one aircraft while it is pushed back. It is scenery drawn
// beside the aircraft, not part of it, and needs nothing from XPMP2. Whether it
// is there at all, its moves and the panel's switch are all its own business.
class PushbackTug {
public:
  // What it needs to know of its aircraft, each frame.
  struct Aircraft {
    double x, z;             // local coordinates
    double ground_y;         // used where the terrain probe misses
    double heading_deg;
    const char *icao_type;
    bool on_ground, beacon;
  };

  PushbackTug() = default;
  PushbackTug(const PushbackTug &) = delete;
  PushbackTug &operator=(const PushbackTug &) = delete;
  ~PushbackTug() { hide(); }

  void update(const Aircraft &aircraft, XPLMProbeRef probe, double dt_s);
  // Forgets the push under way, for an aircraft no longer drawn.
  void reset();

  // Releases what all tugs share. Only after every tug is gone.
  static void unload_shared();

private:
  void show(const traffic::PushTug::Pose &pose, XPLMProbeRef probe, float ground_y);
  void hide();

  traffic::PushTug motion_;
  XPLMInstanceRef instance_ = nullptr;
};

} // namespace zoal_atc::xplane

#endif // ZOAL_ATC_XPLANE_PUSHBACK_TUG_HPP
