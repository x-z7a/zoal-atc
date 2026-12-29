#ifndef ZOAL_ATC_TRAFFIC_PUSH_TUG_HPP
#define ZOAL_ATC_TRAFFIC_PUSH_TUG_HPP

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

namespace zoal_atc::traffic {

// PushTug works out where the pushback tug is, and what its moving parts do,
// from how the aircraft moves. The console says nothing about tugs: an
// aircraft going backwards on the ground is being pushed, and one whose beacon
// comes on while it stands still is about to be, so the tug is there first.
//
// The tug is X-Plane's own Tug_GT110, which carries its towbar. It faces the
// aircraft, the bar's eye stays on the nose gear and points the way the nose
// gear is moving, and the tug follows the other end of the bar without sliding.
// All four wheels steer, the rear pair against the front, about its middle.
//
// Coordinates are X-Plane's local ones on the ground plane: x east, z south,
// metres. Headings are degrees true, clockwise. Pure: no simulator.
class PushTug {
public:
  // The object's own measures from its middle, towards its front: the pivot
  // of the towbar, the steering axle and the wheels; and the bar, from its
  // pivot to the eye on the nose gear.
  static constexpr double kCouplingM = 4.25;
  static constexpr double kAxleM = 1.575;
  static constexpr double kWheelRadiusM = 0.756;
  static constexpr double kTowbarM = 3.6;

  struct Pose {
    // The tug object's origin, and the way its front faces.
    double x = 0.0, z = 0.0, heading_deg = 0.0;
    // The towbar from straight ahead, positive to the right.
    double towbar_deg = 0.0;
    // The front wheels' steering, positive to the right.
    double steer_deg = 0.0;
    // How far the wheels have turned.
    double wheel_deg = 0.0;
  };

  // Metres from the model's origin forward to the nose gear. Approximate: a
  // CSL model does not say where its wheels are.
  static double nose_gear_ahead_m(const std::string &icao) {
    struct Entry {
      const char *prefix;
      double metres;
    };
    static constexpr Entry kTable[] = {
        {"A318", 9.3},  {"A319", 10.0}, {"A19N", 10.0}, {"A320", 11.4}, {"A20N", 11.4},
        {"A321", 15.2}, {"A21N", 15.2}, {"BCS1", 11.5}, {"BCS3", 13.5}, {"B736", 10.2},
        {"B737", 11.3}, {"B37M", 11.3}, {"B738", 14.0}, {"B38M", 14.0}, {"B739", 15.5},
        {"B39M", 15.5}, {"B75", 16.5},  {"B76", 19.5},  {"B772", 23.3}, {"B77L", 23.3},
        {"B773", 28.1}, {"B77W", 28.1}, {"B788", 20.5}, {"B789", 23.2}, {"B78X", 26.0},
        {"B74", 23.0},  {"A30", 17.0},  {"A33", 22.0},  {"A34", 24.0},  {"A359", 25.8},
        {"A35K", 29.2}, {"A388", 26.8}, {"E17", 10.3},  {"E75", 10.3},  {"E19", 12.6},
        {"E29", 13.2},  {"CRJ2", 10.3}, {"CRJ7", 13.5}, {"CRJ9", 15.6}, {"AT4", 7.9},
        {"AT7", 9.7},   {"DH8D", 12.5}};
    for (const auto &entry : kTable) {
      if (icao.rfind(entry.prefix, 0) == 0) {
        return entry.metres;
      }
    }
    return 11.0;
  }

  // One frame. nullopt while there is no tug to draw.
  std::optional<Pose> update(double x, double z, double heading_deg, bool on_ground,
                             double nose_ahead_m, double dt_s, bool beacon = false) {
    if (dt_s <= 0.0) {
      return pose_;
    }
    dt_s = std::min(dt_s, 0.25);
    const Point ahead = direction(heading_deg);
    const Point nose{x + ahead.x * nose_ahead_m, z + ahead.z * nose_ahead_m};
    // A first frame, a jump (the sim moved its origin) or no longer on the
    // ground: nothing to measure from.
    if (!seen_ || !on_ground || std::hypot(x - x_, z - z_) > 30.0) {
      reset();
      seen_ = on_ground;
      x_ = x;
      z_ = z;
      nose_ = nose;
      beacon_ = beacon;
      return std::nullopt;
    }
    const bool beacon_came_on = beacon && !beacon_;
    beacon_ = beacon;
    const double blend = 1.0 - std::exp(-dt_s / 0.4);
    vx_ += ((x - x_) / dt_s - vx_) * blend;
    vz_ += ((z - z_) / dt_s - vz_) * blend;
    nvx_ += ((nose.x - nose_.x) / dt_s - nvx_) * blend;
    nvz_ += ((nose.z - nose_.z) / dt_s - nvz_) * blend;
    x_ = x;
    z_ = z;
    nose_ = nose;
    const double forward = vx_ * ahead.x + vz_ * ahead.z;

    if (phase_ == Phase::Away) {
      backing_s_ = forward < -0.25 ? backing_s_ + dt_s : 0.0;
      // The beacon on and still standing a moment later: an aircraft that
      // taxis straight out is moving by then.
      if (beacon_came_on) {
        armed_s_ = 0.0;
      }
      // Only the beacon going off or a move forward calls it off: a jitter in
      // the position starts the standing time again, not the whole wait.
      if (armed_s_ >= 0.0) {
        if (!beacon || forward > 0.4) {
          armed_s_ = -1.0;
        } else {
          armed_s_ = std::hypot(vx_, vz_) < 0.1 ? armed_s_ + dt_s : 0.0;
        }
      }
      if (backing_s_ < 0.7 && armed_s_ < kBeforePushS) {
        return std::nullopt;
      }
      moved_ = backing_s_ >= 0.7;
      armed_s_ = -1.0;
      waited_s_ = 0.0;
      phase_ = Phase::Pushing;
      // Straight ahead of the nose, everything in line.
      still_s_ = wheel_deg_ = steer_ = swing_ = 0.0;
      middle_ = offset(nose, ahead, kTowbarM + kCouplingM);
      place(nose, heading_deg);
      trail_.assign(1, {middle_, facing_deg_, 0.0});
      return pose_ = make_pose();
    }
    if (phase_ == Phase::Pushing) {
      moved_ = moved_ || forward < -0.25;
      still_s_ = moved_ && std::hypot(vx_, vz_) < 0.1 ? still_s_ + dt_s : 0.0;
      // Standing still ends a push only once it has begun; one that never does
      // is given up when the beacon goes off, or after kGiveUpS.
      waited_s_ = moved_ ? 0.0 : waited_s_ + dt_s;
      if (forward > 0.4 || still_s_ > 10.0 || waited_s_ > kGiveUpS || (!moved_ && !beacon)) {
        phase_ = Phase::Leaving;
        leaving_s_ = parked_s_ = 0.0;
        remember(0.0);
        along_ = trail_.back().along_m;
      }
    }
    if (phase_ == Phase::Leaving) {
      return leave(dt_s);
    }

    // How far to one side of straight back the nose gear is going; held while
    // it is all but still.
    if (std::hypot(nvx_, nvz_) > 0.2) {
      const double moving = std::atan2(nvx_, -nvz_) / kRad;
      const double wanted =
          std::clamp(std::remainder(moving - heading_deg - 180.0, 360.0), -45.0, 45.0);
      swing_ += (wanted - swing_) * (1.0 - std::exp(-dt_s / 1.0));
    }
    const Point old_middle = middle_;
    const double old_facing = facing_deg_;
    place(nose, heading_deg);
    roll(old_middle, old_facing, dt_s);
    remember(0.25);
    return pose_ = make_pose();
  }

  void reset() {
    phase_ = Phase::Away;
    pose_.reset();
    seen_ = moved_ = beacon_ = false;
    armed_s_ = -1.0;
    waited_s_ = 0.0;
    vx_ = vz_ = nvx_ = nvz_ = backing_s_ = still_s_ = leaving_s_ = 0.0;
    parked_s_ = along_ = wheel_deg_ = steer_ = swing_ = bar_deg_ = 0.0;
    trail_.clear();
  }

private:
  enum class Phase { Away, Pushing, Leaving };
  // How long the aircraft stands with its beacon on before the tug is shown.
  static constexpr double kBeforePushS = 2.0;
  // How long a tug waits for a push that does not start.
  static constexpr double kGiveUpS = 60.0;
  struct Point {
    double x = 0.0, z = 0.0;
  };
  static constexpr double kRad = 3.14159265358979323846 / 180.0;
  static Point direction(double heading_deg) {
    return {std::sin(heading_deg * kRad), -std::cos(heading_deg * kRad)};
  }
  static Point offset(Point from, Point along, double metres) {
    return {from.x + along.x * metres, from.z + along.z * metres};
  }

  // The bar from the nose gear, and the tug on the end of it: its middle only
  // ever rolls along it, drawn after the pivot of the bar, which goes ahead.
  void place(Point nose, double heading_deg) {
    const Point coupling = offset(nose, direction(heading_deg + swing_), kTowbarM);
    const double dx = middle_.x - coupling.x, dz = middle_.z - coupling.z;
    const double d = std::hypot(dx, dz);
    if (d > 1e-6) {
      middle_ = {coupling.x + dx / d * kCouplingM, coupling.z + dz / d * kCouplingM};
    }
    facing_deg_ = std::atan2(coupling.x - middle_.x, middle_.z - coupling.z) / kRad;
    bar_deg_ = std::remainder(heading_deg + swing_ + 180.0 - facing_deg_, 360.0);
  }

  // Where the tug has been, to drive back over: added once it is `spacing`
  // metres from the last place kept.
  void remember(double spacing) {
    const Step &last = trail_.back();
    const double d = std::hypot(middle_.x - last.middle.x, middle_.z - last.middle.z);
    if (d > spacing) {
      trail_.push_back({middle_, facing_deg_, last.along_m + d});
    }
  }

  // Turns the wheels for how far the tug went and steers them for how much it
  // turned doing so.
  void roll(Point old_middle, double old_facing, double dt_s) {
    const Point face = direction(facing_deg_);
    const double travel =
        (middle_.x - old_middle.x) * face.x + (middle_.z - old_middle.z) * face.z;
    wheel_deg_ = std::fmod(wheel_deg_ + travel / kWheelRadiusM / kRad, 360.0);
    double wanted = 0.0;
    if (std::abs(travel) > 0.05 * dt_s) {
      const double turn_rad = std::remainder(facing_deg_ - old_facing, 360.0) * kRad;
      wanted = std::clamp(std::atan(kAxleM * turn_rad / travel) / kRad, -35.0, 35.0);
    }
    const double step = 45.0 * dt_s;
    steer_ += std::clamp(wanted - steer_, -step, step);
  }

  Pose make_pose() const {
    Pose p;
    p.x = middle_.x;
    p.z = middle_.z;
    p.heading_deg = facing_deg_;
    p.towbar_deg = bar_deg_;
    p.steer_deg = steer_;
    p.wheel_deg = wheel_deg_;
    return p;
  }

  // Disconnected: the tug straightens its bar, drives back in reverse over the
  // way it came, stops where it started and after a moment is gone, whatever
  // the aircraft does meanwhile.
  std::optional<Pose> leave(double dt_s) {
    leaving_s_ += dt_s;
    if (along_ <= 0.0) {
      parked_s_ += dt_s;
      if (parked_s_ > 3.0) {
        phase_ = Phase::Away;
        backing_s_ = 0.0;
        trail_.clear();
        pose_.reset();
        return std::nullopt;
      }
    }
    const Point old_middle = middle_;
    const double old_facing = facing_deg_;
    // Away gently, up to driving speed, and gently in at the end.
    const double speed = std::min({5.0, 1.5 * leaving_s_, 0.5 + 0.6 * along_});
    along_ = std::max(0.0, along_ - speed * dt_s);
    std::size_t next = 1;
    while (next + 1 < trail_.size() && trail_[next].along_m < along_) {
      ++next;
    }
    if (next < trail_.size()) {
      const Step &a = trail_[next - 1];
      const Step &b = trail_[next];
      const double t = std::clamp((along_ - a.along_m) / (b.along_m - a.along_m), 0.0, 1.0);
      middle_ = {a.middle.x + (b.middle.x - a.middle.x) * t,
                 a.middle.z + (b.middle.z - a.middle.z) * t};
      facing_deg_ = a.facing_deg + std::remainder(b.facing_deg - a.facing_deg, 360.0) * t;
    }
    bar_deg_ *= std::exp(-dt_s / 0.8);
    roll(old_middle, old_facing, dt_s);
    return pose_ = make_pose();
  }

  Phase phase_ = Phase::Away;
  std::optional<Pose> pose_;
  bool seen_ = false, moved_ = false, beacon_ = false;
  double armed_s_ = -1.0, waited_s_ = 0.0;
  double x_ = 0.0, z_ = 0.0;
  double vx_ = 0.0, vz_ = 0.0, nvx_ = 0.0, nvz_ = 0.0;
  double backing_s_ = 0.0, still_s_ = 0.0, leaving_s_ = 0.0, parked_s_ = 0.0;
  struct Step {
    Point middle;
    double facing_deg = 0.0;
    double along_m = 0.0;
  };
  std::vector<Step> trail_;
  double along_ = 0.0;
  Point nose_, middle_;
  double facing_deg_ = 0.0;
  double swing_ = 0.0, bar_deg_ = 0.0;
  double wheel_deg_ = 0.0, steer_ = 0.0;
};

// X-Plane's Tug_GT110 moves by the simulator's own ground-traffic datarefs,
// which a plugin cannot set for one object: its text with each renamed to
// zoal_atc/gt110/..., array brackets dropped.
inline std::string adapt_gt110(std::string obj) {
  const std::string from = "sim/graphics/animation/ground_traffic/";
  const std::string to = "zoal_atc/gt110/";
  for (std::size_t at = obj.find(from); at != std::string::npos; at = obj.find(from, at)) {
    obj.replace(at, from.size(), to);
    at += to.size();
    while (at < obj.size() && obj[at] != '\n' && obj[at] != '\r' && obj[at] != ' ' &&
           obj[at] != '\t') {
      if (obj[at] == '[' || obj[at] == ']') {
        obj.erase(at, 1);
      } else {
        ++at;
      }
    }
  }
  return obj;
}

} // namespace zoal_atc::traffic

#endif // ZOAL_ATC_TRAFFIC_PUSH_TUG_HPP
