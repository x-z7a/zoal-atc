#include "pushback_tug.hpp"

#include "plugin_settings.hpp"

#include "zoal_atc/gui/panel_paths.hpp"

#include "XPLMDataAccess.h"
#include "XPLMPlugin.h"
#include "XPLMUtilities.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

namespace zoal_atc::xplane {

namespace {

// The pushback tug: X-Plane's own Tug_GT110, shared by every aircraft and
// loaded the first time one is needed. It is copied, with its datarefs renamed,
// from the simulator's scenery into <plugin_root>/objects.
XPLMObjectRef g_tug_object = nullptr;
bool g_tug_objects_tried = false;

// Its animations, one value per instance, in this order. X-Plane feeds an
// instance's values only to datarefs that exist, so they are registered,
// reading zero.
const char *kTugDatarefs[] = {"zoal_atc/gt110/engine_running",
                              "zoal_atc/gt110/running_misc",
                              "zoal_atc/gt110/tire_rotation_angle_deg0",
                              "zoal_atc/gt110/tire_rotation_angle_deg1",
                              "zoal_atc/gt110/tire_rotation_angle_deg2",
                              "zoal_atc/gt110/tire_rotation_angle_deg3",
                              "zoal_atc/gt110/tire_rotation_angle_deg4",
                              "zoal_atc/gt110/tire_steer_deg",
                              "zoal_atc/gt110/towbar_heading_deg",
                              "zoal_atc/gt110/towbar_pitch_deg",
                              "zoal_atc/gt110/wiper_angle_deg0",
                              "zoal_atc/gt110/wiper_angle_deg1",
                              nullptr};
constexpr int kTugValues = 12;
XPLMDataRef g_tug_datarefs[kTugValues] = {};

float read_zero(void *) { return 0.0f; }

void tug_log(const std::string &text) {
  XPLMDebugString(("zoal-atc: traffic: pushback tug: " + text + "\n").c_str());
}

// Writes the adapted copy of the tug and copies its textures beside it. The
// path of the copy, or nothing where the simulator's tug cannot be read.
std::string prepare_tug_object() {
  namespace fs = std::filesystem;
  char system[1024] = {};
  XPLMGetSystemPath(system);
  char binary[1024] = {};
  XPLMGetPluginInfo(XPLMGetMyID(), nullptr, binary, nullptr, nullptr);
  const fs::path source =
      fs::u8path(system) / "Resources" / "default scenery" / "airport scenery" / "Dynamic_Vehicles";
  const fs::path target = fs::u8path(gui::plugin_root_from_binary_path(binary)) / "objects";
  std::ifstream in(source / "Tug_GT110.obj", std::ios::binary);
  if (!in) {
    tug_log("cannot read " + (source / "Tug_GT110.obj").u8string());
    return {};
  }
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  std::error_code error;
  fs::create_directories(target, error);
  if (error) {
    tug_log("cannot create " + target.u8string() + ": " + error.message());
    return {};
  }
  const fs::path copy = target / "push_tug_gt110.obj";
  std::ofstream out(copy, std::ios::binary | std::ios::trunc);
  out << traffic::adapt_gt110(text);
  out.close();
  if (!out) {
    tug_log("cannot write " + copy.u8string());
    return {};
  }
  // X-Plane takes the .dds beside a .png the object names, so both.
  for (const char *name : {"GT110albedo", "GT110_LIT", "GT110_NML"}) {
    for (const char *extension : {".png", ".dds"}) {
      const fs::path file = source / (std::string(name) + extension);
      if (fs::exists(file, error)) {
        fs::copy_file(file, target / file.filename(), fs::copy_options::overwrite_existing, error);
        if (error) {
          tug_log("cannot copy " + file.u8string() + ": " + error.message());
        }
      }
    }
  }
  return copy.u8string();
}

bool load_tug_objects() {
  if (!g_tug_objects_tried) {
    g_tug_objects_tried = true;
    // Before the object is loaded, which is when it looks the names up.
    for (int i = 0; i < kTugValues; ++i) {
      g_tug_datarefs[i] = XPLMRegisterDataAccessor(
          kTugDatarefs[i], xplmType_Float, 0, nullptr, nullptr, read_zero, nullptr, nullptr,
          nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
    }
    const std::string path = prepare_tug_object();
    if (!path.empty()) {
      g_tug_object = XPLMLoadObject(path.c_str());
      if (g_tug_object == nullptr) {
        tug_log("X-Plane could not load " + path);
      }
    }
  }
  return g_tug_object != nullptr;
}

void unload_tug_objects() {
  if (g_tug_object != nullptr) {
    XPLMUnloadObject(g_tug_object);
    g_tug_object = nullptr;
  }
  for (auto &dataref : g_tug_datarefs) {
    if (dataref != nullptr) {
      XPLMUnregisterDataAccessor(dataref);
      dataref = nullptr;
    }
  }
  g_tug_objects_tried = false;
}

} // namespace

void PushbackTug::update(const Aircraft &aircraft, XPLMProbeRef probe, double dt_s) {
  if (!plugin::g_pushback_tug) { // switched off in the panel
    reset();
    return;
  }
  const auto pose = motion_.update(aircraft.x, aircraft.z, aircraft.heading_deg, aircraft.on_ground,
                                   traffic::PushTug::nose_gear_ahead_m(aircraft.icao_type), dt_s,
                                   aircraft.beacon);
  if (pose) {
    show(*pose, probe, static_cast<float>(aircraft.ground_y));
  } else {
    hide();
  }
}

void PushbackTug::reset() {
  motion_.reset();
  hide();
}

void PushbackTug::unload_shared() { unload_tug_objects(); }

// On the terrain under it; the aircraft's height only if the probe misses.
void PushbackTug::show(const traffic::PushTug::Pose &pose, XPLMProbeRef probe, float ground_y) {
  if (!load_tug_objects()) {
    return;
  }
  if (instance_ == nullptr) {
    instance_ = XPLMCreateInstance(g_tug_object, kTugDatarefs);
    if (instance_ == nullptr) {
      // Asked again every frame: said once.
      static bool said = false;
      if (!said) {
        said = true;
        tug_log("could not be created");
      }
      return;
    }
  }
  XPLMDrawInfo_t where{};
  where.structSize = sizeof(where);
  where.x = static_cast<float>(pose.x);
  where.y = ground_y;
  where.z = static_cast<float>(pose.z);
  where.heading = static_cast<float>(pose.heading_deg);
  XPLMProbeInfo_t info{};
  info.structSize = sizeof(info);
  if (probe != nullptr &&
      XPLMProbeTerrainXYZ(probe, where.x, where.y, where.z, &info) == xplm_ProbeHitTerrain) {
    where.y = info.locationY;
  }
  const float wheels = static_cast<float>(pose.wheel_deg);
  const float values[kTugValues] = {1.0f, // engine running: its lights
                                    1.0f, // the towbar and the beacon shown
                                    wheels,
                                    wheels,
                                    wheels,
                                    wheels,
                                    wheels, // the towbar's own wheels
                                    static_cast<float>(pose.steer_deg),
                                    static_cast<float>(pose.towbar_deg),
                                    0.0f, // the bar level with a nose gear
                                    0.0f,
                                    0.0f};
  XPLMInstanceSetPosition(instance_, &where, values);
}

void PushbackTug::hide() {
  if (instance_ != nullptr) {
    XPLMDestroyInstance(instance_);
    instance_ = nullptr;
  }
}

} // namespace zoal_atc::xplane
