#include "zoal_atc/traffic/track_smoother.hpp"

#include <algorithm>
#include <cmath>

namespace zoal_atc::traffic {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;
constexpr double kKtsToMps = 0.514444;
constexpr double kFpmToFtps = 1.0 / 60.0;
// Under this an aircraft on the ground is standing still.
constexpr double kStoppedKts = 1.0;
// Local flat-earth scale. Good to well under a metre over the few kilometres
// two consecutive reports can be apart.
constexpr double kMetresPerDegLat = 111132.0;

double metres_per_deg_lon(double lat_deg) {
  return 111320.0 * std::cos(lat_deg * kDegToRad);
}

double wrap_360(double deg) {
  double wrapped = std::fmod(deg, 360.0);
  return wrapped < 0.0 ? wrapped + 360.0 : wrapped;
}

double lerp(double a, double b, double f) { return a + (b - a) * f; }

// Cubic Hermite on one axis: positions p0, p1, velocities v0, v1 (per second),
// over an interval of dt seconds, at fraction f.
double hermite(double p0, double v0, double p1, double v1, double dt,
               double f) {
  const double f2 = f * f;
  const double f3 = f2 * f;
  const double h00 = 2 * f3 - 3 * f2 + 1;
  const double h10 = f3 - 2 * f2 + f;
  const double h01 = -2 * f3 + 3 * f2;
  const double h11 = f3 - f2;
  return h00 * p0 + h10 * dt * v0 + h01 * p1 + h11 * dt * v1;
}

struct Velocity {
  double east_mps;
  double north_mps;
};

Velocity velocity_of(const Sample &s) {
  const double speed = s.groundspeed_kts * kKtsToMps;
  const double track = s.track_deg * kDegToRad;
  return {speed * std::sin(track), speed * std::cos(track)};
}

// The vertical tangents at both ends of a segment, in feet per second,
// limited so the altitude curve cannot overshoot or wiggle between the two
// reports (Fritsch-Carlson). A reported vertical speed that agrees with the
// climb between the reports passes untouched; one that does not -- a feed
// that flips between 1,500 fpm and level each second, a pilot's VSI lagging
// a level-off -- would otherwise bow the curve up and down at every report.
void monotone_tangents(double rise_ft, double dt_s, double *v0, double *v1) {
  const double chord = rise_ft / dt_s;
  if (std::abs(rise_ft) < 0.5) {
    *v0 = 0.0; // level: any tangent would bump it
    *v1 = 0.0;
    return;
  }
  if (*v0 * chord < 0.0) {
    *v0 = 0.0;
  }
  if (*v1 * chord < 0.0) {
    *v1 = 0.0;
  }
  const double alpha = *v0 / chord;
  const double beta = *v1 / chord;
  const double sum = alpha * alpha + beta * beta;
  if (sum > 9.0) {
    const double tau = 3.0 / std::sqrt(sum);
    *v0 = tau * alpha * chord;
    *v1 = tau * beta * chord;
  }
}

// The shortest signed turn from one angle to another, in (-180, 180].
double turn_deg(double from, double to) {
  return std::fmod(to - from + 540.0, 360.0) - 180.0;
}

// An angle drawn between two reports as a curve rather than a straight line.
// Blended in a straight line, a nose rotating or a bank rolling in changes its
// rate all at once at every report, which a cockpit sees as a staircase of
// constant-rate pieces (#52). Here the rate at each report is the rate over
// the interval that ended there: at a, the chord from the report before it;
// at b, the chord from a. The next interval starts with the same rate at b, so
// the rate is continuous across every report, and the curve uses no report
// later than b: one taken from the report after b changed the curve already
// being drawn when that report landed mid-interval, which drew as a pop of
// 100 degrees a second at a 1 Hz feed.
//
// Nothing limits the curve, because both its rates are already fixed by
// continuity, and changing either steps the drawn rate at a report. A monotone
// limit did exactly that where a turn stopped or reversed within an interval:
// up to 8.7 degrees a second in one frame on an AI aircraft's taxi at 1 Hz
// (#58). Unlimited, the curve carries the rate it arrived with a little past
// the next report and comes back, as a nose does: by at most that rate times
// the interval times 4/27, which measured as 0.2 degrees more heading error at
// worst. Returns the change from a's value at fraction f.
double angle_curve(double before_delta, double before_dt, double delta, double dt, double f, bool stopping) {
  double v0 = before_dt > 0.0 ? before_delta / before_dt : delta / dt;
  const double v1 = delta / dt;
  if (stopping) {
    // Coming to rest on the ground, the rate carried in is limited so the curve
    // ends where the report says without passing it and coming back.
    v0 = std::clamp(v0, std::min(0.0, 3.0 * v1), std::max(0.0, 3.0 * v1));
  }
  return hermite(0.0, v0, delta, v1, dt, f);
}

} // namespace

double blend_angle_deg(double from, double to, double fraction) {
  double delta = std::fmod(to - from + 540.0, 360.0) - 180.0;
  return wrap_360(from + delta * fraction);
}

Sample interpolate(const Sample &a, const Sample &b, double t_s) {
  return interpolate(nullptr, a, b, t_s);
}

Sample interpolate(const Sample *before, const Sample &a, const Sample &b, double t_s) {
  const double dt = b.t_s - a.t_s;
  if (dt <= 0.0) {
    return b;
  }
  const double f = std::clamp((t_s - a.t_s) / dt, 0.0, 1.0);

  // Work in metres east/north of `a`.
  const double m_lon = metres_per_deg_lon(a.lat_deg);
  const double bx = (b.lon_deg - a.lon_deg) * m_lon;
  const double by = (b.lat_deg - a.lat_deg) * kMetresPerDegLat;
  Velocity va = velocity_of(a);
  Velocity vb = velocity_of(b);
  if (a.on_ground && b.on_ground && std::min(a.groundspeed_kts, b.groundspeed_kts) < kStoppedKts) {
    // Coming to a stop, or leaving one: a tangent longer than three times the
    // distance between the reports carries the curve past the stop and brings
    // it back, which is seen as an aircraft that slides backwards.
    const double limit = 3.0 * std::hypot(bx, by) / dt;
    auto bound = [limit](Velocity *v) {
      const double speed = std::hypot(v->east_mps, v->north_mps);
      if (speed > limit) {
        v->east_mps *= limit / speed;
        v->north_mps *= limit / speed;
      }
    };
    bound(&va);
    bound(&vb);
  }

  Sample out = f < 0.5 ? a : b;
  out.t_s = t_s;
  const double x = hermite(0.0, va.east_mps, bx, vb.east_mps, dt, f);
  const double y = hermite(0.0, va.north_mps, by, vb.north_mps, dt, f);
  out.lat_deg = a.lat_deg + y / kMetresPerDegLat;
  out.lon_deg = a.lon_deg + (m_lon != 0.0 ? x / m_lon : 0.0);
  if (a.on_ground && b.on_ground) {
    // Rolling: the ground is whatever the two reports say, in a straight line.
    out.alt_ft_msl = lerp(a.alt_ft_msl, b.alt_ft_msl, f);
  } else {
    double v0 = a.vertical_speed_fpm * kFpmToFtps;
    double v1 = b.vertical_speed_fpm * kFpmToFtps;
    monotone_tangents(b.alt_ft_msl - a.alt_ft_msl, dt, &v0, &v1);
    out.alt_ft_msl = hermite(a.alt_ft_msl, v0, b.alt_ft_msl, v1, dt, f);
  }

  // A nose standing still on the ground carries no rate into the next interval:
  // the turn it stopped in would swing it on past where it stands, and back.
  if (a.on_ground && a.groundspeed_kts < kStoppedKts) {
    before = nullptr;
  }
  const double before_dt = before != nullptr ? a.t_s - before->t_s : 0.0;
  const bool stopping = b.on_ground && b.groundspeed_kts < kStoppedKts;
  auto curve = [&](double before_delta, double delta) {
    return angle_curve(before_delta, before_dt, delta, dt, f, stopping);
  };
  out.heading_deg = wrap_360(a.heading_deg + curve(before ? turn_deg(before->heading_deg, a.heading_deg) : 0.0,
                                                   turn_deg(a.heading_deg, b.heading_deg)));
  out.track_deg = blend_angle_deg(a.track_deg, b.track_deg, f);
  out.pitch_deg = a.pitch_deg + curve(before ? a.pitch_deg - before->pitch_deg : 0.0, b.pitch_deg - a.pitch_deg);
  out.roll_deg = a.roll_deg + curve(before ? a.roll_deg - before->roll_deg : 0.0, b.roll_deg - a.roll_deg);
  out.groundspeed_kts = lerp(a.groundspeed_kts, b.groundspeed_kts, f);
  out.vertical_speed_fpm = lerp(a.vertical_speed_fpm, b.vertical_speed_fpm, f);
  out.gear = lerp(a.gear, b.gear, f);
  out.flaps = lerp(a.flaps, b.flaps, f);
  out.speedbrake = lerp(a.speedbrake, b.speedbrake, f);
  out.thrust = lerp(a.thrust, b.thrust, f);
  // Discrete state (on_ground, lights) switches at the midpoint, from the
  // copy above.
  return out;
}

Sample extrapolate(const Sample &from, double t_s) {
  Sample out = from;
  const double dt = t_s - from.t_s;
  out.t_s = t_s;
  if (dt <= 0.0) {
    return out;
  }
  const Velocity v = velocity_of(from);
  out.lat_deg += v.north_mps * dt / kMetresPerDegLat;
  const double m_lon = metres_per_deg_lon(from.lat_deg);
  if (m_lon != 0.0) {
    out.lon_deg += v.east_mps * dt / m_lon;
  }
  if (!from.on_ground) {
    out.alt_ft_msl += from.vertical_speed_fpm * kFpmToFtps * dt;
  }
  return out;
}

bool TrackSmoother::add(const Sample &sample) {
  if (!std::isfinite(sample.t_s)) {
    return false;
  }
  auto pos = std::upper_bound(
      samples_.begin(), samples_.end(), sample.t_s,
      [](double t, const Sample &s) { return t < s.t_s; });
  if (pos != samples_.begin() && std::prev(pos)->t_s == sample.t_s) {
    return false; // duplicate
  }
  if (pos == samples_.begin() && samples_.size() >= config_.max_samples) {
    return false; // older than everything we are keeping
  }
  samples_.insert(pos, sample);
  while (samples_.size() > config_.max_samples) {
    samples_.pop_front();
  }
  return true;
}

std::optional<Sample> TrackSmoother::evaluate(double t_s) const {
  if (samples_.empty()) {
    return std::nullopt;
  }
  if (t_s <= samples_.front().t_s) {
    Sample out = samples_.front();
    out.t_s = t_s;
    return out;
  }
  const Sample &last = samples_.back();
  if (t_s >= last.t_s) {
    const double ahead = std::min(t_s - last.t_s, config_.max_extrapolation_s);
    return extrapolate(last, last.t_s + ahead);
  }
  auto after = std::upper_bound(
      samples_.begin(), samples_.end(), t_s,
      [](double t, const Sample &s) { return t < s.t_s; });
  const Sample &b = *after;
  const Sample &a = *std::prev(after);
  const double gap = config_.max_interpolation_gap_s;
  if (b.t_s - a.t_s > gap) {
    // Bridge a long outage by holding the earlier report's extrapolation,
    // bounded like any other, until the later one is reached.
    const double ahead = std::min(t_s - a.t_s, config_.max_extrapolation_s);
    return extrapolate(a, a.t_s + ahead);
  }
  // The report before a, where it is near enough to say how a was arrived at.
  const Sample *before = std::prev(after) != samples_.begin() ? &*std::prev(after, 2) : nullptr;
  if (before != nullptr && a.t_s - before->t_s > gap) {
    before = nullptr;
  }
  return interpolate(before, a, b, t_s);
}

void TrackSmoother::prune_before(double t_s) {
  // Keep two reports at or before t_s: the left end of the interval t_s falls
  // in, and the one before it, which says how the angles arrived there.
  while (samples_.size() > 2 && samples_[2].t_s <= t_s) {
    samples_.pop_front();
  }
}

} // namespace zoal_atc::traffic
