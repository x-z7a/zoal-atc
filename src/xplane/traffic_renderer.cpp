#include "traffic_renderer.hpp"

#include "pushback_tug.hpp"

#include "zoal_atc/traffic/clock_sync.hpp"
#include "zoal_atc/traffic/config_slew.hpp"
#include "zoal_atc/traffic/draw_range.hpp"
#include "zoal_atc/traffic/ground_fit.hpp"
#include "zoal_atc/traffic/terrain_cache.hpp"

#include "XPLMScenery.h"
#include "XPMPAircraft.h"
#include "XPMPMultiplayer.h"

#include <cstring>
#include <optional>

namespace zoal_atc::xplane {

namespace {

void copy_text(char *dst, std::size_t size, const std::string &src) {
  std::strncpy(dst, src.c_str(), size - 1);
  dst[size - 1] = '\0';
}

} // namespace

// One console track drawn by XPMP2. It holds no state of its own beyond what
// XPMP2 needs: where it is comes from the registry every frame.
class ConsoleAircraft : public XPMP2::Aircraft {
public:
  ConsoleAircraft(const traffic::Identity &who, const traffic::TrafficRegistry &registry)
      : XPMP2::Aircraft(who.icao_type, who.airline, who.livery, who.mode_s, "", who.callsign),
        id_(who.id), registry_(registry) {
    relabel(who);
    // Participants first for TCAS slots: a real pilot outranks an AI one.
    aiPrio = who.kind == traffic::TrafficKind::Participant ? 0 : 1;
    SetVisible(false); // until the first state is known
  }

  void relabel(const traffic::Identity &who) {
    label = who.callsign.empty() ? who.id : who.callsign;
    copy_text(acInfoTexts.icaoAcType, sizeof(acInfoTexts.icaoAcType), who.icao_type);
    copy_text(acInfoTexts.icaoAirline, sizeof(acInfoTexts.icaoAirline), who.airline);
    copy_text(acInfoTexts.flightNum, sizeof(acInfoTexts.flightNum), who.callsign);
    pilot_ = who.kind == traffic::TrafficKind::Participant;
    colour_label();
  }

  // Metres above the model's origin for its tag, by wake category as XPMP2
  // places its own labels: the model's height without reading its .obj.
  // Cached, since the model info is a copy; a remodel asks again.
  float label_height() {
    if (label_height_ < 0.0f) {
      if (GetModel() == nullptr) {
        return 7.0f; // no model matched yet: ask again next frame
      }
      const std::string wtc = GetModelInfo().doc8643WTC;
      label_height_ = wtc.empty() ? 7.0f : (wtc[0] == 'L' ? 3.0f : (wtc[0] == 'H' ? 8.0f : 7.0f));
    }
    return label_height_;
  }
  void forget_label_height() { label_height_ = -1.0f; }

  // The state drawn this frame, for the tag: nullptr before the first.
  [[nodiscard]] const traffic::Sample *drawn() const { return drawn_ ? &*drawn_ : nullptr; }

  void set_tracked(bool tracked) {
    tracked_ = tracked;
    colour_label();
  }

  void UpdatePosition(float elapsed, int) override {
    auto s = registry_.state(id_, traffic::monotonic_seconds());
    if (!s) {
      drawn_.reset();
      tug_.reset();
      SetVisible(false);
      return;
    }
    // Gear, flaps and spoilers at their real travel speeds (#52).
    s = slew_.update(*s, elapsed);
    drawn_ = s;
    if (!IsVisible()) {
      SetVisible(true);
    }
    // Our own ground fit, not XPMP2's clamp, which only ever lifts.
    bClampToGround = false;
    SetLocation(s->lat_deg, s->lon_deg, s->alt_ft_msl, s->on_ground);
    // A model only near the camera (traffic::DrawRange). Farther off it stays
    // on TCAS, which XPMP2 feeds from the position either way, and needs
    // neither the terrain under it nor a tug.
    const bool in_range = range_.update(GetCameraDist(), tracked_);
    SetRender(in_range);
    if (in_range) {
      fit_to_ground(s->on_ground, elapsed);
    }
    SetHeading(static_cast<float>(s->heading_deg));
    if (!in_range) {
      tug_.reset();
    } else if (!pilot_) { // a real pilot's own sim has whatever tug it has
      tug_.update({drawInfo.x, drawInfo.z, drawInfo.y - GetVertOfs(), s->heading_deg,
                   acInfoTexts.icaoAcType, s->on_ground, (s->lights & traffic::kLightBeacon) != 0},
                  probe_, elapsed);
    }
    SetPitch(static_cast<float>(s->pitch_deg));
    SetRoll(static_cast<float>(s->roll_deg));
    SetGearRatio(static_cast<float>(s->gear));
    SetFlapRatio(static_cast<float>(s->flaps));
    SetSpeedbrakeRatio(static_cast<float>(s->speedbrake));
    SetThrustRatio(static_cast<float>(s->thrust));
    SetLightsNav(s->lights & traffic::kLightNav);
    SetLightsBeacon(s->lights & traffic::kLightBeacon);
    SetLightsStrobe(s->lights & traffic::kLightStrobe);
    SetLightsTaxi(s->lights & traffic::kLightTaxi);
    SetLightsLanding(s->lights & traffic::kLightLanding);
    // Rough engine/prop animation from thrust; a real value can come later.
    SetEngineRotRpm(static_cast<float>(600.0 + 2000.0 * s->thrust));
    SetPropRotRpm(static_cast<float>(600.0 + 1800.0 * s->thrust));
    SetTireRotRpm(static_cast<float>(s->on_ground ? s->groundspeed_kts * 30.0 : 0.0));
  }

  ~ConsoleAircraft() override {
    if (probe_ != nullptr) {
      XPLMDestroyProbe(probe_);
    }
  }

private:
  // Wheels on X-Plane's terrain rather than the console's field elevation
  // (traffic::GroundFit). Far above the ground the terrain is probed only now
  // and then: a cruising aircraft has nothing to fit.
  void fit_to_ground(bool on_ground, float elapsed) {
    terrain_.age(elapsed);
    const bool near_ground = on_ground || clearance_m_ < 1500.0 || fit_.offset() != 0.0;
    if (!near_ground && ++skipped_ < 30) {
      return;
    }
    skipped_ = 0;
    const auto under = terrain_under();
    if (!under) {
      return;
    }
    const double terrain = *under + GetVertOfs();
    clearance_m_ = drawInfo.y - terrain;
    drawInfo.y = static_cast<float>(fit_.update(drawInfo.y, terrain, on_ground, elapsed));
  }

  // The terrain under the aircraft: the height last probed while it still
  // holds (traffic::TerrainCache: a parked aircraft, or one too far off to
  // see), else a probe. Nothing where the probe misses.
  std::optional<double> terrain_under() {
    if (const auto kept = terrain_.lookup(drawInfo.x, drawInfo.z, GetCameraDist())) {
      return kept;
    }
    if (probe_ == nullptr) {
      probe_ = XPLMCreateProbe(xplm_ProbeY);
    }
    XPLMProbeInfo_t info{};
    info.structSize = sizeof(info);
    if (probe_ == nullptr || XPLMProbeTerrainXYZ(probe_, drawInfo.x, drawInfo.y, drawInfo.z,
                                                 &info) != xplm_ProbeHitTerrain) {
      terrain_.forget();
      return std::nullopt;
    }
    terrain_.store(drawInfo.x, drawInfo.z, info.locationY);
    return static_cast<double>(info.locationY);
  }

  // Cyan while the pilot tracks it from the panel's Traffic tab, green for a
  // person, XPMP2's yellow for the console's AI.
  void colour_label() {
    if (tracked_) {
      colLabel[0] = 0.3f;
      colLabel[1] = 0.85f;
      colLabel[2] = 1.0f;
    } else if (pilot_) {
      colLabel[0] = 0.4f;
      colLabel[1] = 1.0f;
      colLabel[2] = 0.4f;
    } else {
      colLabel[0] = 1.0f;
      colLabel[1] = 1.0f;
      colLabel[2] = 0.0f;
    }
  }

  std::string id_;
  bool pilot_ = false;
  bool tracked_ = false;
  float label_height_ = -1.0f;
  traffic::GroundFit fit_;
  traffic::TerrainCache terrain_;
  traffic::DrawRange range_;
  std::optional<traffic::Sample> drawn_;
  traffic::ConfigSlew slew_;
  PushbackTug tug_;
  XPLMProbeRef probe_ = nullptr;
  double clearance_m_ = 0.0; // 0 until probed: probe from the start
  int skipped_ = 0;
  const traffic::TrafficRegistry &registry_;
};

TrafficRenderer::TrafficRenderer(const traffic::TrafficRegistry &registry) : registry_(registry) {}

TrafficRenderer::~TrafficRenderer() {
  remove_all();
  PushbackTug::unload_shared();
}

void TrafficRenderer::apply(const traffic::TrafficRegistry::Changes &changes) {
  for (const auto &id : changes.removed) {
    aircraft_.erase(id);
  }
  for (const auto &who : changes.added) {
    auto aircraft = std::make_unique<ConsoleAircraft>(who, registry_);
    aircraft->set_tracked(who.id == tracked_);
    aircraft_[who.id] = std::move(aircraft);
  }
  for (const auto &who : changes.remodelled) {
    if (auto found = aircraft_.find(who.id); found != aircraft_.end()) {
      found->second->ChangeModel(who.icao_type, who.airline, who.livery);
      found->second->forget_label_height();
      found->second->relabel(who);
    }
  }
  for (const auto &who : changes.relabelled) {
    if (auto found = aircraft_.find(who.id); found != aircraft_.end()) {
      found->second->relabel(who);
    }
  }
}

void TrafficRenderer::remove_all() { aircraft_.clear(); }

void TrafficRenderer::set_tracked(const std::string &id) {
  if (id == tracked_) {
    return;
  }
  if (auto found = aircraft_.find(tracked_); found != aircraft_.end()) {
    found->second->set_tracked(false);
  }
  tracked_ = id;
  if (auto found = aircraft_.find(tracked_); found != aircraft_.end()) {
    found->second->set_tracked(true);
  }
}

std::vector<TrafficRenderer::Anchor> TrafficRenderer::anchors() const {
  std::vector<Anchor> out;
  out.reserve(aircraft_.size());
  for (const auto &[id, aircraft] : aircraft_) {
    if (!aircraft->IsRendered()) {
      continue;
    }
    const traffic::Sample *drawn = aircraft->drawn();
    if (drawn == nullptr) {
      continue;
    }
    const XPLMDrawInfo_t &at = aircraft->drawInfo;
    out.push_back(
        Anchor{id, at.x, at.y + aircraft->label_height(), at.z, aircraft->GetCameraDist(), *drawn});
  }
  return out;
}

std::set<std::uint32_t> TrafficRenderer::mode_s_ids() const {
  std::set<std::uint32_t> ids;
  for (const auto &[id, aircraft] : aircraft_) {
    ids.insert(static_cast<std::uint32_t>(aircraft->GetModeS_ID()));
  }
  return ids;
}

} // namespace zoal_atc::xplane
