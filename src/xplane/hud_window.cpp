#include "hud_window.hpp"

#include "imgui_window.hpp"
#include "plugin_config.hpp"
#include "zoal_atc/gui/hud_layout.hpp"
#include "zoal_atc/gui/hud_session.hpp"
#include "zoal_atc/gui/panel_paths.hpp"
#include "../imgui_views/hud_view.hpp"
#include "../imgui_views/kit.hpp"

#include <XPLMDataAccess.h>
#include <XPLMDisplay.h>
#include <XPLMPlugin.h>
#include <XPLMUtilities.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "imgui.h"

namespace zoal_atc::xplane {

namespace {

using gui::HudAction;
using gui::HudLine;
using gui::HudSession;
using gui::HudTheme;
using gui::HudTone;

// How big the HUD is drawn, against its design size: `hud_scale` in
// zoal_atc.cfg, a quarter bigger when it is not there.
constexpr float kHudZoomDefault = 1.25f;
constexpr float kHudZoomMin = 0.5f;
constexpr float kHudZoomMax = 3.0f;

// --- state -------------------------------------------------------------------

struct Hud {
  std::unique_ptr<ImguiWindow> window;
  std::unique_ptr<HudSession> session;
  std::function<std::uint64_t()> steady_ms;
  // Inter, or Roboto without it; the panel is set in the same.
  ui::Typeface face;
  XPLMCommandRef command = nullptr;
  // The call menu's four commands, and what each does (its refcon).
  struct MenuCommand {
    XPLMCommandRef ref = nullptr;
    std::intptr_t what = 0;
  };
  std::vector<MenuCommand> menu_commands;
  // X-Plane's own hat and view commands, taken over while the menu button is
  // held. Boxed so the address handed to X-Plane as the refcon never moves.
  struct HatTap {
    XPLMCommandRef ref = nullptr;
    // -1 up, +1 down, 0 a direction the menu has no use for (left, right).
    int step = 0;
    // Whether the press that is going on was let through to X-Plane, so its
    // repeats and its release are let through too, and a view that began
    // to pan before the menu was held is not left panning.
    bool passed = true;
  };
  std::vector<std::unique_ptr<HatTap>> hat_taps;
  XPLMDataRef ui_scale = nullptr;
  float zoom = kHudZoomDefault;
  // What the drawing remembers between frames and the presses it recorded.
  ui::HudViewState view;
  HudCockpit cockpit;
  // Whether a minimized HUD is showing only its bar this frame.
  gui::HudReveal reveal;
  bool collapsed = false;
  // The bar being dragged: where the mouse and the HUD were when it was
  // pressed, and where the HUD is now. Saved when it is let go.
  struct Drag {
    bool active = false;
    int mouse_x = 0;
    int mouse_y = 0;
    gui::HudPlacement from;
    gui::HudPlacement now;
  } drag;
};

std::unique_ptr<Hud> g_hud;


void hud_log(const std::string &message) {
  XPLMDebugString(("[zoal-atc hud] " + message + "\n").c_str());
}

std::uint64_t steady_now() { return g_hud->steady_ms ? g_hud->steady_ms() : 0; }

std::int64_t wall_now() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}

// --- window ------------------------------------------------------------------

void build() {
  ui::draw_hud(*g_hud->session, g_hud->view, g_hud->face,
               ui::HudFrame{wall_now(), g_hud->collapsed});
}

gui::ScreenRect screen_bounds() {
  gui::ScreenRect screen;
  XPLMGetScreenBoundsGlobal(&screen.left, &screen.top, &screen.right,
                            &screen.bottom);
  return screen;
}

// `hud_scale` from zoal_atc.cfg. The plugin's own config is not resolved yet
// when the HUD starts, so the file is read here; a missing or unreadable value
// is the default, and a silly one is kept within reason.
float read_hud_zoom() {
  char system_path[1024] = {};
  XPLMGetSystemPath(system_path);
  const std::string text =
      plugin::read_file(std::string(system_path) + plugin::kConfigRelativePath)
          .value_or(std::string());
  const std::optional<std::string> value = plugin::config_value(text, "hud_scale");
  if (!value || value->empty()) {
    return kHudZoomDefault;
  }
  char *end = nullptr;
  const float parsed = std::strtof(value->c_str(), &end);
  if (end == value->c_str() || *end != '\0' || !std::isfinite(parsed)) {
    hud_log("hud_scale in zoal_atc.cfg is not a number; using the default");
    return kHudZoomDefault;
  }
  return std::clamp(parsed, kHudZoomMin, kHudZoomMax);
}

void place() {
  const gui::ScreenRect screen = screen_bounds();
  gui::HudPlacement placement =
      g_hud->drag.active ? g_hud->drag.now : g_hud->session->placement();
  const float layout_width = std::clamp(g_hud->view.content_width, 1.0f,
                                        static_cast<float>(placement.width));
  placement.width = static_cast<int>(std::ceil(layout_width * g_hud->zoom));
  const gui::ScreenRect rect = gui::hud_rect(
      screen, static_cast<int>(std::ceil(g_hud->view.content_height * g_hud->zoom)),
      placement);
  g_hud->window->set_geometry(rect.left, rect.top, rect.right, rect.bottom);
}

// Follows the mouse while the bar is held, from where it was pressed, and
// saves where the HUD was let go. Global coordinates: the HUD's own move with
// the window being dragged.
void drag(std::uint64_t steady) {
  Hud::Drag &drag = g_hud->drag;
  if (g_hud->view.dragging) {
    int mx = 0, my = 0;
    XPLMGetMouseLocationGlobal(&mx, &my);
    if (!drag.active) {
      drag.active = true;
      drag.mouse_x = mx;
      drag.mouse_y = my;
      drag.from = g_hud->session->placement();
      drag.now = drag.from;
      return;
    }
    int left = 0, top = 0, right = 0, bottom = 0;
    g_hud->window->geometry(&left, &top, &right, &bottom);
    drag.now = gui::hud_dragged(drag.from, mx - drag.mouse_x, my - drag.mouse_y,
                                screen_bounds(), right - left);
    return;
  }
  if (!drag.active) {
    return;
  }
  drag.active = false;
  if (drag.now.margin_right != drag.from.margin_right ||
      drag.now.margin_top != drag.from.margin_top) {
    g_hud->session->save_placement(drag.now, steady);
  }
}

void set_shown(bool shown) {
  if (shown) {
    place();
  } else {
    // A menu nobody can see is not left open to be selected from blind.
    g_hud->session->pick_cancel();
  }
  g_hud->window->set_visible(shown);
  g_hud->session->set_visible(shown, steady_now());
}

int toggle_handler(XPLMCommandRef, XPLMCommandPhase phase, void *) {
  if (phase == xplm_CommandBegin && g_hud) {
    set_shown(!g_hud->window->visible());
  }
  return 1;
}

// --- the call menu -----------------------------------------------------------

// What a menu command does, carried in its refcon: the steps of up and down,
// and the button that is held.
constexpr std::intptr_t kMenuUp = -1;
constexpr std::intptr_t kMenuDown = 1;
constexpr std::intptr_t kMenuHold = 2;

// The menu button works like push-to-talk: down opens the menu with "No action"
// lit, up makes whatever is lit. Up and down take one step a press: the key
// repeat (xplm_CommandContinue) is not a second press, so a held button does
// not run the light off the end of the menu. All three do nothing while the HUD
// is hidden, so a call is never made from a menu nobody sees.
int menu_handler(XPLMCommandRef, XPLMCommandPhase phase, void *refcon) {
  if (!g_hud || !g_hud->window->visible()) {
    return 1;
  }
  HudSession &session = *g_hud->session;
  const std::intptr_t what = reinterpret_cast<std::intptr_t>(refcon);
  if (what == kMenuHold) {
    if (phase == xplm_CommandBegin) {
      session.pick_open(steady_now());
    } else if (phase == xplm_CommandEnd) {
      session.pick_select(steady_now(), wall_now());
    }
  } else if (phase == xplm_CommandBegin) {
    session.pick_move(static_cast<int>(what), steady_now());
  }
  return 1;
}

void create_menu_command(const char *name, const char *description, std::intptr_t what) {
  XPLMCommandRef ref = XPLMCreateCommand(name, description);
  XPLMRegisterCommandHandler(ref, menu_handler, 1, reinterpret_cast<void *>(what));
  g_hud->menu_commands.push_back(Hud::MenuCommand{ref, what});
}

// The hat switch. While the menu button is held, the hat's up and down move the
// light and X-Plane does not see them, so the view stays where it is; left and
// right are swallowed too, so the view does not wander sideways. With the
// button up, every one of them goes straight on to X-Plane. A hat can be set to
// any of several commands, so all the usual ones are taken; those the sim does
// not have are skipped.
int hat_handler(XPLMCommandRef, XPLMCommandPhase phase, void *refcon) {
  Hud::HatTap &tap = *static_cast<Hud::HatTap *>(refcon);
  if (phase == xplm_CommandBegin) {
    const bool menu_held = g_hud && g_hud->window->visible() &&
                           g_hud->session->picking() && g_hud->session->pick_held();
    tap.passed = !menu_held;
    if (menu_held && tap.step != 0) {
      g_hud->session->pick_move(tap.step, steady_now());
    }
  }
  return tap.passed ? 1 : 0;
}

void tap_hat_commands() {
  struct Wanted {
    const char *name;
    int step;
  };
  static const Wanted wanted[] = {
      {"sim/general/hat_switch_up", -1},
      {"sim/general/hat_switch_down", 1},
      {"sim/general/hat_switch_left", 0},
      {"sim/general/hat_switch_right", 0},
      {"sim/general/hat_switch_up_left", -1},
      {"sim/general/hat_switch_up_right", -1},
      {"sim/general/hat_switch_down_left", 1},
      {"sim/general/hat_switch_down_right", 1},
      {"sim/general/up", -1},
      {"sim/general/down", 1},
      {"sim/general/left", 0},
      {"sim/general/right", 0},
      {"sim/general/rot_up", -1},
      {"sim/general/rot_down", 1},
      {"sim/general/rot_left", 0},
      {"sim/general/rot_right", 0},
      {"sim/general/rot_up_fast", -1},
      {"sim/general/rot_down_fast", 1},
      {"sim/general/rot_left_fast", 0},
      {"sim/general/rot_right_fast", 0},
      {"sim/general/tilt_up", -1},
      {"sim/general/tilt_down", 1},
      {"sim/general/tilt_up_fast", -1},
      {"sim/general/tilt_down_fast", 1},
      {"sim/general/pan_left", 0},
      {"sim/general/pan_right", 0},
      {"sim/general/pan_left_fast", 0},
      {"sim/general/pan_right_fast", 0},
      {"sim/view/chase_up", -1},
      {"sim/view/chase_down", 1},
  };
  for (const Wanted &item : wanted) {
    XPLMCommandRef ref = XPLMFindCommand(item.name);
    if (!ref) {
      continue;
    }
    auto tap = std::make_unique<Hud::HatTap>();
    tap->ref = ref;
    tap->step = item.step;
    XPLMRegisterCommandHandler(ref, hat_handler, 1, tap.get());
    g_hud->hat_taps.push_back(std::move(tap));
  }
}

std::filesystem::path plugin_fonts_dir() {
  char binary[1024] = {};
  XPLMGetPluginInfo(XPLMGetMyID(), nullptr, binary, nullptr, nullptr);
  return std::filesystem::path(gui::plugin_root_from_binary_path(binary)) /
         "fonts";
}

// Inter, shipped in the plugin's fonts/ folder; without it, X-Plane's own UI
// face, Roboto, which every install has.
void load_fonts() {
  char system_path[1024] = {};
  XPLMGetSystemPath(system_path);
  g_hud->face = ui::load_typeface(
      plugin_fonts_dir(),
      std::filesystem::path(system_path) / "Resources" / "fonts", hud_log);
}

} // namespace

void start_hud(gui::GuiBridge &bridge,
               std::function<std::uint64_t()> steady_ms, HudCockpit cockpit) {
  if (g_hud) {
    return;
  }
  g_hud = std::make_unique<Hud>();
  g_hud->zoom = read_hud_zoom();
  g_hud->steady_ms = std::move(steady_ms);
  g_hud->cockpit = std::move(cockpit);
  // The typing line takes the sim's keyboard while it is being typed into,
  // and gives it back the moment it is not: without this the cursor showed
  // and every key still went to X-Plane's commands.
  ImguiWindow::Options options;
  options.keyboard = true;
  g_hud->window = std::make_unique<ImguiWindow>(0, 40, 440, 0, build, options);
  if (!g_hud->window->valid()) {
    hud_log("X-Plane did not create the HUD window (it needs X-Plane 12.4.4 "
            "or newer); the panel still works");
    g_hud.reset();
    return;
  }
  {
    ImGuiContext *previous = ImGui::GetCurrentContext();
    ImGui::SetCurrentContext(g_hud->window->context());
    load_fonts();
    ImGuiStyle &style = ImGui::GetStyle();
    style.ItemSpacing = ImVec2(0.0f, 0.0f);
    ImGui::SetCurrentContext(previous);
  }
  g_hud->ui_scale = XPLMFindDataRef("sim/graphics/misc/user_interface_scale");
  g_hud->window->set_zoom(g_hud->zoom);
  g_hud->session = std::make_unique<HudSession>(bridge);
  if (g_hud->cockpit.speak_own_call) {
    g_hud->session->set_own_call_speaker(g_hud->cockpit.speak_own_call);
  }
  if (g_hud->cockpit.controller_speech_pending) {
    g_hud->session->set_controller_speech_pending(g_hud->cockpit.controller_speech_pending);
  }
  if (g_hud->cockpit.may_key_up) {
    g_hud->session->set_may_key_up(g_hud->cockpit.may_key_up);
  }
  g_hud->session->attach(steady_now());

  g_hud->command =
      XPLMCreateCommand(kHudCommandName, "zoal-atc: Toggle the radio HUD");
  XPLMRegisterCommandHandler(g_hud->command, toggle_handler, 1, nullptr);
  create_menu_command(kHudMenuCommand, "zoal-atc: Call menu (hold, release to select)",
                      kMenuHold);
  create_menu_command(kHudMenuUpCommand, "zoal-atc: Call menu, up", kMenuUp);
  create_menu_command(kHudMenuDownCommand, "zoal-atc: Call menu, down", kMenuDown);
  tap_hat_commands();
  // Up from the start: the HUD is how ATC is heard with the panel closed,
  // which is most of a flight.
  set_shown(true);
  hud_log("up; toggle with Plugins > zoal-atc > Toggle HUD or " +
          std::string(kHudCommandName));
}

void stop_hud() {
  if (!g_hud) {
    return;
  }
  if (g_hud->command) {
    XPLMUnregisterCommandHandler(g_hud->command, toggle_handler, 1, nullptr);
  }
  for (const Hud::MenuCommand &command : g_hud->menu_commands) {
    XPLMUnregisterCommandHandler(command.ref, menu_handler, 1,
                                 reinterpret_cast<void *>(command.what));
  }
  for (const std::unique_ptr<Hud::HatTap> &tap : g_hud->hat_taps) {
    XPLMUnregisterCommandHandler(tap->ref, hat_handler, 1, tap.get());
  }
  g_hud->session->detach();
  g_hud->window.reset();
  g_hud.reset();
}

void tick_hud() {
  if (!g_hud) {
    return;
  }
  const std::uint64_t steady = steady_now();
  const std::int64_t wall = wall_now();
  HudSession &session = *g_hud->session;
  switch (std::exchange(g_hud->view.pressed, HudAction::none)) {
  case HudAction::reload_plan:
    session.press_reload(steady, wall);
    break;
  case HudAction::end_flight:
    session.press_new_flight(steady, wall);
    break;
  case HudAction::open_panel:
    session.press_open_panel(steady);
    break;
  case HudAction::none:
    break;
  }
  session.set_holds_until_spoken(g_hud->cockpit.speaks_replies &&
                                 g_hud->cockpit.speaks_replies());
  if (g_hud->cockpit.radio) {
    const auto [com, active_hz] = g_hud->cockpit.radio();
    session.set_radio(com, active_hz, steady);
  }
  if (const std::string key = std::exchange(g_hud->view.pressed_call, std::string()); !key.empty()) {
    session.press_call(key, steady, wall);
  }
  if (std::exchange(g_hud->view.pressed_next, false)) {
    session.press_next_frequency(steady);
  }
  if (const std::string typed = std::exchange(g_hud->view.pressed_text, std::string());
      !typed.empty()) {
    session.submit_text(typed, steady);
  }
  if (std::exchange(g_hud->view.pressed_dismiss_call, false)) {
    session.dismiss_call_error();
  }
  session.pump(steady, wall);
  drag(steady);
  // Minimized, the HUD is its bar until the pilot points at it or a
  // controller calls them; anything they are in the middle of keeps it open.
  const bool held = session.menu().open() || session.open_choice() != nullptr ||
                    session.picking() || g_hud->view.typing_active ||
                    g_hud->view.dragging;
  g_hud->collapsed = !g_hud->reveal.open(session.mode(), wall, g_hud->view.hovered,
                                         held, gui::hud_newest_call_ms(session.feed()));
  // Text is rasterized for the screen's real density: X-Plane reports its UI
  // scale but not the display's (a Retina screen draws two pixels a boxel and
  // says 1:1), so twice the UI scale keeps it sharp on both kinds of screen.
  float scale = 1.0f;
  if (g_hud->ui_scale) {
    scale = std::max(1.0f, XPLMGetDataf(g_hud->ui_scale));
  }
  g_hud->window->set_framebuffer_scale(2.0f * scale * g_hud->zoom);
  if (g_hud->window->visible()) {
    place();
  }
}

HudTheme hud_theme() {
  return g_hud && g_hud->session ? g_hud->session->theme() : HudTheme::graphite;
}

void hud_settings_changed(const std::string &payload_json) {
  if (g_hud) {
    g_hud->session->on_settings_changed(payload_json);
  }
}

bool hud_awaiting_own_call() {
  return g_hud && g_hud->session->awaiting_own_call();
}

void hud_reply_spoken(const std::string &text) {
  if (g_hud) {
    g_hud->session->reply_spoken(text, wall_now());
  }
}

void hud_transmitting(bool on) {
  if (g_hud) {
    g_hud->session->set_transmitting(on);
  }
}

void hud_reply_heard(std::uint64_t frequency_hz) {
  if (g_hud) {
    g_hud->session->reply_heard(frequency_hz, steady_now(), wall_now());
  }
}

} // namespace zoal_atc::xplane
