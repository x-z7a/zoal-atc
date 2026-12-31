#ifndef ZOAL_ATC_TRAFFIC_DRAW_RANGE_HPP
#define ZOAL_ATC_TRAFFIC_DRAW_RANGE_HPP

namespace zoal_atc::traffic {

inline constexpr double kMetresPerNm = 1852.0;

// DrawRange says whether an aircraft is near enough to the camera to be worth
// a model. The console sends every aircraft flown around this one, out to the
// ones only heard on the radio (traffic_far_v1, docs/traffic-protocol.md);
// all of them are on TCAS and in the panel's Traffic tab, and only the near
// ones are drawn. An airliner twenty miles off is a pixel or two.
//
// It lets go a little farther out than it takes hold, so an aircraft holding
// at the edge is not made and destroyed over and over.
//
// Pure: no simulator. The distance is the camera's, so an aircraft the pilot
// follows from outside is drawn wherever it is.
class DrawRange {
public:
  struct Config {
    double draw_m = 20.0 * kMetresPerNm; // nearer than this: drawn
    double drop_m = 22.0 * kMetresPerNm; // farther than this: not drawn
  };

  DrawRange() = default;
  explicit DrawRange(Config config) : config_(config) {}

  // Whether to draw an aircraft this far from the camera. `always` is one the
  // pilot singled out (tracked in the panel), drawn at any distance. A
  // distance of zero or less is one not measured yet, and changes nothing.
  bool update(double camera_distance_m, bool always = false) {
    if (always) {
      drawn_ = true;
    } else if (!(camera_distance_m > 0.0)) {
      return drawn_;
    } else if (drawn_) {
      drawn_ = !(camera_distance_m > config_.drop_m);
    } else {
      drawn_ = camera_distance_m < config_.draw_m;
    }
    return drawn_;
  }

  [[nodiscard]] bool drawn() const { return drawn_; }

private:
  Config config_;
  // Not drawn until known to be near: the distance is measured a frame after
  // the aircraft appears, and a model made for that one frame is one loaded
  // for nothing.
  bool drawn_ = false;
};

} // namespace zoal_atc::traffic

#endif // ZOAL_ATC_TRAFFIC_DRAW_RANGE_HPP
