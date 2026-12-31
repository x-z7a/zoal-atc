#include "traffic_labels.hpp"

#include "../imgui_views/kit.hpp"
#include "../imgui_views/traffic_labels_view.hpp"
#include "hud_window.hpp"
#include "imgui_window.hpp"
#include "panel_window.hpp"
#include "plugin_typeface.hpp"
#include "zoal_atc/gui/hud_layout.hpp"
#include "zoal_atc/traffic/screen_projection.hpp"

#include <XPLMDataAccess.h>
#include <XPLMDisplay.h>
#include <XPLMPlugin.h>
#include <XPLMProcessing.h>
#include <XPLMUtilities.h>

#include <algorithm>
#include <map>
#include <memory>
#include <utility>

#include "imgui.h"

namespace zoal_atc::xplane::traffic_labels {

namespace {

// How far past the screen's edge a tag's point may be and still be drawn: a
// tag is wider than its point, so it slides in rather than popping.
constexpr float kMarginBoxels = 120.0f;

// The SDK enumerates full-screen simulator windows only. A negative key
// represents the single simulator window in windowed mode.
constexpr int kWindowedView = -1;

// How often the monitor layout is read while the tags are up.
constexpr float kSyncEveryS = 0.25f;

struct Overlay {
  std::unique_ptr<ImguiWindow> window;
  ui::Typeface face;
};

struct Labels {
  std::map<int, std::unique_ptr<Overlay>> overlays;
  std::function<std::vector<Target>()> targets;
  bool enabled = false;
  bool populated = false;                    // there is an aircraft to tag
  float synced_at = 0.0f;                    // when the monitors were last read
  bool shown = true;                         // the pilot's toggle
  gui::LabelMode mode = gui::LabelMode::all; // the pilot's setting
  XPLMCommandRef command = nullptr;
  XPLMDataRef world = nullptr;
  XPLMDataRef projection = nullptr;
  XPLMDataRef modern = nullptr;
  XPLMDataRef ui_scale = nullptr;
  XPLMDataRef external = nullptr;
};

std::unique_ptr<Labels> g_labels;

void log(const std::string &line) {
  XPLMDebugString(("zoal-atc: traffic labels: " + line + "\n").c_str());
}

// Is this the view from outside the aircraft? Read in a draw callback, so like
// the camera matrices below it is that view's, not the desktop's. A sim with no
// such dataref is taken to be outside, and tags as it did before the setting.
bool view_is_external() { return !g_labels->external || XPLMGetDatai(g_labels->external) != 0; }

// Read the camera matrices during each monitor's draw callback. They belong
// to that 3-D view, so the normalised point must be mapped onto that monitor's
// boxel dimensions, not the combined global desktop.
void build(const ui::Typeface &face) {
  if (!g_labels || !g_labels->targets) {
    return;
  }
  if (g_labels->mode == gui::LabelMode::no_cockpit && !view_is_external()) {
    return;
  }
  float world[16] = {};
  float projection[16] = {};
  if (!g_labels->world || !g_labels->projection ||
      XPLMGetDatavf(g_labels->world, world, 0, 16) != 16 ||
      XPLMGetDatavf(g_labels->projection, projection, 0, 16) != 16) {
    return;
  }
  // Vulkan and Metal keep depth in [0, 1]; OpenGL in [-1, 1].
  const bool zero_to_one = !g_labels->modern || XPLMGetDatai(g_labels->modern) != 0;
  const ImVec2 display = ImGui::GetIO().DisplaySize;

  std::vector<ui::PlacedLabel> placed;
  for (Target &target : g_labels->targets()) {
    const auto at =
        traffic::project_to_screen(world, projection, target.x, target.y, target.z, zero_to_one);
    if (!at) {
      continue;
    }
    const ImVec2 anchor(static_cast<float>(at->x) * display.x,
                        static_cast<float>(1.0 - at->y) * display.y);
    if (anchor.x < -kMarginBoxels || anchor.x > display.x + kMarginBoxels ||
        anchor.y < -kMarginBoxels || anchor.y > display.y + kMarginBoxels) {
      continue;
    }
    placed.push_back(ui::PlacedLabel{std::move(target.label), anchor, at->depth});
  }
  ui::draw_traffic_labels(std::move(placed), hud_theme(), face);
}

using Views = std::map<int, gui::ScreenRect>;

void receive_monitor(int monitor, int left, int top, int right, int bottom, void *refcon) {
  if (right > left && top > bottom) {
    static_cast<Views *>(refcon)->emplace(monitor, gui::ScreenRect{left, top, right, bottom});
  }
}

Views active_views() {
  Views views;
  XPLMGetAllMonitorBoundsGlobal(receive_monitor, &views);
  if (views.empty()) {
    gui::ScreenRect screen;
    XPLMGetScreenBoundsGlobal(&screen.left, &screen.top, &screen.right, &screen.bottom);
    // The plugin may start before the sim has established its window bounds.
    // Probe support with a small window and resize it when the view is ready.
    if (screen.right <= screen.left || screen.top <= screen.bottom) {
      screen = {0, 100, 100, 0};
    }
    views.emplace(kWindowedView, screen);
  }
  return views;
}

std::unique_ptr<Overlay> create_overlay(int monitor, const gui::ScreenRect &screen) {
  auto overlay = std::make_unique<Overlay>();
  ImguiWindow::Options options;
  options.overlay = true;
  if (monitor != kWindowedView) {
    options.fullscreen_monitor = monitor;
  }
  overlay->window = std::make_unique<ImguiWindow>(
      screen.left, screen.top, screen.right, screen.bottom,
      [view = overlay.get()] { build(view->face); }, options);
  if (!overlay->window->valid()) {
    return nullptr;
  }
  ImGuiContext *previous = ImGui::GetCurrentContext();
  ImGui::SetCurrentContext(overlay->window->context());
  overlay->face = load_plugin_typeface(log);
  ImGui::SetCurrentContext(previous);
  return overlay;
}

// Monitor configuration can change while traffic is enabled. Keep the
// windows and their font atlases for views that are still present.
bool sync_overlays() {
  const Views views = active_views();
  auto &overlays = g_labels->overlays;
  for (auto it = overlays.begin(); it != overlays.end();) {
    if (views.count(it->first) == 0) {
      it = overlays.erase(it);
    } else {
      ++it;
    }
  }
  float scale = 1.0f;
  if (g_labels->ui_scale) {
    scale = std::max(1.0f, XPLMGetDataf(g_labels->ui_scale));
  }
  for (const auto &[monitor, screen] : views) {
    auto it = overlays.find(monitor);
    if (it == overlays.end()) {
      auto overlay = create_overlay(monitor, screen);
      if (!overlay) {
        continue;
      }
      it = overlays.emplace(monitor, std::move(overlay)).first;
      it->second->window->set_visible(g_labels->enabled && g_labels->populated && g_labels->shown &&
                                      g_labels->mode != gui::LabelMode::off);
    }
    auto &window = *it->second->window;
    // Full-screen windows are kept on their own monitor by X-Plane.
    if (monitor == kWindowedView) {
      window.set_geometry(screen.left, screen.top, screen.right, screen.bottom);
    }
    // Sharp on a Retina screen and a scaled UI alike, as the HUD does.
    window.set_framebuffer_scale(2.0f * scale);
  }
  return overlays.size() == views.size();
}

void apply_visibility() {
  const bool visible = g_labels->enabled && g_labels->populated && g_labels->shown &&
                       g_labels->mode != gui::LabelMode::off;
  if (visible) {
    sync_overlays();
  }
  for (auto &entry : g_labels->overlays) {
    entry.second->window->set_visible(visible);
  }
}

int toggle_handler(XPLMCommandRef, XPLMCommandPhase phase, void *) {
  if (phase == xplm_CommandBegin && g_labels) {
    g_labels->shown = !g_labels->shown;
    apply_visibility();
  }
  return 1;
}

} // namespace

bool start(std::function<std::vector<Target>()> targets) {
  if (g_labels) {
    return true;
  }
  g_labels = std::make_unique<Labels>();
  g_labels->targets = std::move(targets);
  g_labels->world = XPLMFindDataRef("sim/graphics/view/world_matrix");
  g_labels->projection = XPLMFindDataRef("sim/graphics/view/projection_matrix_3d");
  g_labels->modern = XPLMFindDataRef("sim/graphics/view/using_modern_driver");
  g_labels->ui_scale = XPLMFindDataRef("sim/graphics/misc/user_interface_scale");
  g_labels->external = XPLMFindDataRef("sim/graphics/view/view_is_external");
  if (!sync_overlays()) {
    log("X-Plane did not create the overlay (it needs X-Plane 12.4.4 or newer); "
        "XPMP2's labels are used instead");
    g_labels.reset();
    return false;
  }
  g_labels->command = XPLMCreateCommand(kCommandName, "zoal-atc: Show or hide the traffic tags");
  XPLMRegisterCommandHandler(g_labels->command, toggle_handler, 1, nullptr);
  add_to_menu("Toggle Traffic Tags", kCommandName);
  return true;
}

void stop() {
  if (!g_labels) {
    return;
  }
  if (g_labels->command) {
    XPLMUnregisterCommandHandler(g_labels->command, toggle_handler, 1, nullptr);
  }
  g_labels.reset();
}

void set_enabled(bool enabled) {
  if (g_labels) {
    g_labels->enabled = enabled;
    apply_visibility();
  }
}

void set_mode(gui::LabelMode mode) {
  if (g_labels) {
    g_labels->mode = mode;
    apply_visibility();
  }
}

void set_populated(bool populated) {
  if (g_labels && g_labels->populated != populated) {
    g_labels->populated = populated;
    apply_visibility();
  }
}

void tick() {
  if (!g_labels || !g_labels->enabled || !g_labels->populated || !g_labels->shown ||
      g_labels->mode == gui::LabelMode::off) {
    return;
  }
  // Monitors come and go, and a window is resized, rarely: not asked about
  // every frame.
  const float now = XPLMGetElapsedTime();
  if (now >= g_labels->synced_at && now - g_labels->synced_at < kSyncEveryS) {
    return;
  }
  g_labels->synced_at = now;
  sync_overlays();
}

} // namespace zoal_atc::xplane::traffic_labels
