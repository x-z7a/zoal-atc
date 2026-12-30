#include "hud/menu_panel.hpp"

#include "zoal_atc/gui/i18n.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace zoal_atc::ui::hud {

using gui::HudAction;
using gui::HudSession;
using gui::tr;

namespace {

constexpr float kActionHeight = 26.0f;

struct ActionButton {
  const char *id;
  Icon icon;
  std::string label;
  bool enabled;
  bool armed;
  bool done;
  float width = 0.0f;
};

std::vector<ActionButton> action_buttons(const Canvas &c, const HudSession &session) {
  const auto &menu = session.menu();
  std::vector<ActionButton> buttons;
  const bool reloaded = menu.done() == HudAction::reload_plan;
  buttons.push_back({"reload", reloaded ? Icon::check : Icon::reload,
                     reloaded ? tr("Plan loaded") : tr("Reload plan"), menu.reload_enabled(), false,
                     reloaded});
  const bool started = menu.done() == HudAction::end_flight;
  buttons.push_back({"new_flight",
                     menu.armed() ? Icon::warn : (started ? Icon::check : Icon::plane),
                     menu.armed() ? tr(gui::confirm_new_flight_label(menu.airborne())) : (started ? tr("Started") : tr("New flight")),
                     menu.new_flight_enabled(), menu.armed(), started});
  buttons.push_back(
      {"open_panel", Icon::panel, tr("Open panel"), menu.open_panel_enabled(), false, false});
  for (ActionButton &button : buttons) {
    button.width =
        8.0f + kIcon + 5.0f + measure(c.face.semibold, c.css(kActionPx), button.label).x + 10.0f;
  }
  return buttons;
}

} // namespace

MenuPanel draw_menu_panel(const Canvas &c, HudSession &session, float panel_right, float min_y,
                          bool stacked) {
  ImDrawList *draw = c.draw;
  const Palette &p = c.p;
  const auto &menu = session.menu();
  MenuPanel out{min_y, 0.0f};
  if (!menu.open()) {
    return out;
  }
  ImFont *semibold = c.face.semibold;
  if (!menu.error().empty()) {
    const float mid = min_y + kBarHeight * 0.5f;
    const float text_room = kErrorMaxWidth - 10.0f - kIcon - 6.0f - 6.0f - kHandle - 3.0f;
    const std::string shown = fit(semibold, c.css(kActionPx), menu.error(), text_room);
    const float width =
        10.0f + kIcon + 6.0f + measure(semibold, c.css(kActionPx), shown).x + 6.0f + kHandle + 3.0f;
    const ImVec2 min(panel_right - width, min_y);
    const ImVec2 max(panel_right, min_y + kBarHeight);
    glass_panel(c, min, max, kBarRadius, rgba(p.danger, 0.5f));
    float ex = min.x + 10.0f;
    icon(draw, Icon::warn, ImVec2(ex, mid - kIcon * 0.5f), kIcon, rgba(p.danger));
    ex += kIcon + 6.0f;
    text(c, semibold, c.css(kActionPx), ImVec2(ex, mid - c.css(kActionPx) * 0.5f), rgba(p.danger),
         shown);
    const ImVec2 dismiss_min(max.x - 3.0f - kHandle, mid - kHandle * 0.5f);
    bool hovered = false;
    if (hit("dismiss", dismiss_min, ImVec2(kHandle, kHandle), &hovered)) {
      session.dismiss_error();
    }
    if (hovered) {
      draw->AddCircleFilled(ImVec2(dismiss_min.x + kHandle * 0.5f, mid), kHandle * 0.5f,
                            rgba(p.danger, 0.16f));
    }
    const float size = 13.0f;
    icon(draw, Icon::close, ImVec2(dismiss_min.x + (kHandle - size) * 0.5f, mid - size * 0.5f),
         size, rgba(p.danger));
    return MenuPanel{max.y, width};
  }

  std::vector<ActionButton> buttons = action_buttons(c, session);
  // One width for every button when they stack, so the column lines up; each
  // its own width when they run across a row.
  float button_w = 0.0f;
  for (const ActionButton &button : buttons) {
    button_w = std::max(button_w, button.width);
  }
  const float count = static_cast<float>(buttons.size());
  float width = button_w + 2.0f * 2.0f;
  if (!stacked) {
    width = 2.0f * 2.0f;
    for (const ActionButton &button : buttons) {
      width += button.width;
    }
    width += 2.0f * (count - 1.0f);
  }
  const float height =
      stacked ? kActionHeight * count + 2.0f * (count - 1.0f) + 2.0f * 2.0f : kBarHeight;
  const ImVec2 min(panel_right - width, min_y);
  const ImVec2 max(panel_right, min_y + height);
  glass_panel(c, min, max, kBarRadius);
  float bx = min.x + 2.0f;
  float by = min.y + 2.0f;
  for (const ActionButton &button : buttons) {
    const ImVec2 bmin(bx, stacked ? by : min.y + (kBarHeight - kActionHeight) * 0.5f);
    const ImVec2 bmax(bmin.x + (stacked ? button_w : button.width), bmin.y + kActionHeight);
    const float mid = bmin.y + kActionHeight * 0.5f;
    bool hovered = false;
    const bool clicked = hit(button.id, bmin, ImVec2(bmax.x - bmin.x, kActionHeight), &hovered);
    if (clicked && button.enabled) {
      const std::string id = button.id;
      c.state.pressed = id == "reload"       ? HudAction::reload_plan
                        : id == "new_flight" ? HudAction::end_flight
                                             : HudAction::open_panel;
    }
    const float alpha = button.enabled ? 1.0f : 0.45f;
    ImU32 fg = rgba(p.text);
    ImU32 icon_colour = rgba(p.accent);
    if (button.armed) {
      // Armed is a warning colour: the next press throws a clearance away.
      draw->AddRectFilled(bmin, bmax, rgba(p.warn, 0.85f), kActionHeight * 0.5f);
      fg = rgba(p.on_warn);
      icon_colour = fg;
    } else if (hovered && button.enabled) {
      draw->AddRectFilled(bmin, bmax, rgba(p.accent, 0.16f), kActionHeight * 0.5f);
      draw->AddRect(bmin, bmax, edge(p), kActionHeight * 0.5f, 1.0f);
    }
    if (button.done) {
      fg = rgba(p.active);
      icon_colour = fg;
    }
    icon(draw, button.icon, ImVec2(bmin.x + 8.0f, mid - kIcon * 0.5f), kIcon,
         faded(icon_colour, alpha));
    const float tx = bmin.x + 8.0f + kIcon + 5.0f;
    if (button.armed) {
      draw->AddText(semibold, c.css(kActionPx), ImVec2(tx, mid - c.css(kActionPx) * 0.5f),
                    faded(fg, alpha), gui::tr(button.label).c_str());
    } else {
      text(c, semibold, c.css(kActionPx), ImVec2(tx, mid - c.css(kActionPx) * 0.5f), fg,
           button.label, alpha);
    }
    if (stacked) {
      by += kActionHeight + 2.0f;
    } else {
      bx += button.width + 2.0f;
    }
  }
  return MenuPanel{max.y, width};
}

} // namespace zoal_atc::ui::hud
