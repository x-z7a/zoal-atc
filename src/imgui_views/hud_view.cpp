#include "hud_view.hpp"

#include "hud_palette.hpp"
#include "kit.hpp"
#include "zoal_atc/gui/display_numbers.hpp"
#include "zoal_atc/gui/i18n.hpp"
#include "zoal_atc/gui/hud_layout.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "imgui.h"

// The radio HUD's drawing, with no X-Plane in it: src/xplane/hud_window.cpp
// draws it in the sim, and tools/panel_preview draws it off-screen so a change
// to the HUD can be looked at without starting the sim.

namespace zoal_atc::ui {

namespace {

using gui::HudAction;
using gui::tr;
using gui::HudLine;
using gui::HudSession;
using gui::HudTheme;
using gui::HudTone;

// What one frame draws with: set by draw_hud for the length of the frame.
struct Frame {
  const Typeface *face = nullptr;
  HudViewState *state = nullptr;
};
Frame g;

// How big the HUD is drawn against its design: HudViewState::scale, taken at
// the top of every frame by apply_scale(). The sizes below are the design's,
// times it, so they are variables the frame sets rather than constants.
float kScale = 1.0f;

// A CSS px size as an ImGui font size, for the face the HUD is set in.
float css(float px) { return g.face->css(px * kScale); }

// --- sizes, in boxels: the React HUD's (hud.css), so the HUD looks the same --

float kPad = 0.0f;
float kGap = 0.0f;
float kBarHeight = 0.0f;
float kBarRadius = 0.0f;
float kBarPadX = 0.0f;
float kBarPadY = 0.0f;
float kBarRowGap = 0.0f;
float kTitleRow = 0.0f;
float kRadioRow = 0.0f;
float kRadioGap = 0.0f;
float kLed = 0.0f;
float kHandle = 0.0f;
float kActionHeight = 0.0f;
float kIcon = 0.0f;
float kErrorMaxWidth = 0.0f;
float kBubblePadX = 0.0f;
float kBubblePadY = 0.0f;
float kBubbleRadius = 0.0f;
float kSpeakerGap = 0.0f;

void apply_scale(float scale) {
  kScale = std::clamp(scale, 0.5f, 3.0f);
  kPad = 2.0f * kScale;;            // inside the window's edge
  kGap = 6.0f * kScale;;            // between the row and the lines
  kBarHeight = 32.0f * kScale;;
  kBarRadius = 16.0f * kScale;
  // The bar is a column: the flight number, the radio's annunciators and the
  // handle that opens the menu, one above the other.
  kBarPadX = 12.0f * kScale;
  kBarPadY = 8.0f * kScale;
  kBarRowGap = 4.0f * kScale;
  kTitleRow = 18.0f * kScale;
  kRadioRow = 14.0f * kScale;
  kRadioGap = 8.0f * kScale;
  kLed = 8.0f * kScale;
  kHandle = 24.0f * kScale;
  kActionHeight = 26.0f * kScale;
  kIcon = 15.0f * kScale;
  kErrorMaxWidth = 380.0f * kScale;
  kBubblePadX = 13.0f * kScale;
  kBubblePadY = 8.0f * kScale;
  kBubbleRadius = 12.0f * kScale;
  kSpeakerGap = 3.0f * kScale;
}

// Type sizes are the React HUD's CSS sizes, in CSS px; css() converts them
// (see ui::Typeface::em_to_line).
constexpr float kTitlePx = 13.0f;
constexpr float kWarnPx = 11.0f;
constexpr float kActionPx = 12.0f;
constexpr float kBubblePx = 14.0f;
constexpr float kSpeakerPx = 11.0f;
constexpr float kTagPx = 10.0f;
// The bubbles' CSS line-height (1.45): ImGui would set lines at the font's own
// 1.17, which reads cramped in a two-line clearance.
constexpr float kBubbleLine = 14.0f * 1.45f;
// CSS letter-spacing on the small uppercase labels, in em.
constexpr float kTitleTracking = 0.04f;
constexpr float kWarnTracking = 0.06f;
constexpr float kSpeakerTracking = 0.07f;

// --- colours ---------------------------------------------------------------

using ui::blend;
using ui::faded;
using ui::fit;
using ui::Icon;
using ui::icon;
using ui::measure;
using ui::rgba;
using ui::upper;
using ui::wrap_lines;

using hud_style::edge;
using hud_style::glass;
using hud_style::Palette;
using hud_style::palette;

unsigned seat_colour(const Palette &p, HudTone tone) {
  switch (tone) {
  case HudTone::pilot:
    return p.active;
  case HudTone::delivery:
    return p.delivery;
  case HudTone::surface:
    return p.seat;
  case HudTone::tower:
    return p.tower;
  case HudTone::radar:
    return p.accent;
  case HudTone::advisory:
  case HudTone::atc:
    break;
  }
  return p.text_dim;
}

// --- drawing helpers ---------------------------------------------------------

// The HUD sits over the sky with no glass behind some of its text, so text
// carries a shadow in the opposite tone.
ImU32 shadow_of(const Palette &p, float opacity) {
  return faded(rgba(p.shadow, p.shadow_alpha), opacity);
}

void text(ImDrawList *draw, ImFont *font, float size, ImVec2 pos, ImU32 colour,
          const std::string &value, const Palette &p, float opacity = 1.0f,
          float wrap = 0.0f) {
  ui::text(draw, font, size, pos, faded(colour, opacity), value,
           shadow_of(p, opacity), wrap);
}

float tracked_width(ImFont *font, float size, const std::string &value,
                    float tracking) {
  return ui::tracked_width((*g.face), font, size, value, tracking);
}

void tracked_text(ImDrawList *draw, ImFont *font, float size, ImVec2 pos,
                  ImU32 colour, const std::string &value, const Palette &p,
                  float tracking, float opacity = 1.0f) {
  ui::tracked_text(draw, (*g.face), font, size, pos, faded(colour, opacity),
                   value, tracking, shadow_of(p, opacity));
}

// A hit area at `min`, `size` big. Returns whether it was clicked, and says
// whether the mouse is over it.
bool hit(const char *id, ImVec2 min, ImVec2 size, bool *hovered) {
  ImGui::SetCursorScreenPos(min);
  const bool clicked = ImGui::InvisibleButton(id, size);
  *hovered = ImGui::IsItemHovered();
  return clicked;
}

// --- the menu ----------------------------------------------------------------

struct ActionButton {
  const char *id;
  Icon icon;
  std::string label;
  bool enabled;
  bool armed;
  bool done;
  float width = 0.0f;
};

std::vector<ActionButton> action_buttons(const HudSession &session) {
  const auto &menu = session.menu();
  std::vector<ActionButton> buttons;
  const bool reloaded = menu.done() == HudAction::reload_plan;
  buttons.push_back({"reload", reloaded ? Icon::check : Icon::reload,
                     reloaded ? tr("Plan loaded") : tr("Reload plan"),
                     menu.reload_enabled(), false, reloaded});
  const bool started = menu.done() == HudAction::end_flight;
  buttons.push_back({"new_flight",
                     menu.armed() ? Icon::warn
                                  : (started ? Icon::check : Icon::plane),
                     menu.armed() ? tr("Confirm")
                                  : (started ? tr("Started") : tr("New flight")),
                     menu.new_flight_enabled(), menu.armed(), started});
  buttons.push_back({"open_panel", Icon::panel, tr("Open panel"),
                     menu.open_panel_enabled(), false, false});
  for (ActionButton &button : buttons) {
    button.width = 8.0f + kIcon + 5.0f +
                   measure(g.face->semibold, css(kActionPx), button.label).x + 10.0f;
  }
  return buttons;
}

// --- the call strip ----------------------------------------------------------
//
// What the position on the tuned channel would take, as buttons, in the order
// it expects to hear them (atc docs/architecture/pilot-menu.md): the readback
// first and filled, then the calls. The pilot chooses how they are laid out --
// stacked down a column at the right of the screen, or running across it in
// rows -- and both ways the channel the pilot was sent to comes first and does
// not scroll.

constexpr float kCallHeight = 26.0f;
constexpr float kCallGap = 4.0f;
constexpr float kCallPadX = 11.0f;
constexpr float kCallPx = 12.0f;
// How many calls the strip shows at once when a transcript hangs under it.
constexpr int kStripCalls = 5;
constexpr float kArrowHeight = 18.0f;

struct CallButton {
  std::string key;
  std::string label;
  bool readback = false;
  bool in_flight = false;
  // A choice: pressing it shows its options rather than making a call.
  bool choice = false;
  bool open = false;
  // The entry the call menu's light is on, when it is being walked with
  // buttons; and "No action", which that menu ends with.
  bool lit = false;
  bool none = false;
  float width = 0.0f;
};

// One pill: hovered, filled for the readback, dimmed while it is in flight,
// ringed and tinted while the call menu's light is on it. Returns whether it
// was clicked. `clip` is the visible part of the strip, so a button scrolled
// out of sight cannot be pressed.
bool call_pill(ImDrawList *draw, const Palette &p, const char *id, ImVec2 min,
               float width, const std::string &english, Icon glyph, bool filled,
               bool enabled, ImVec4 clip, bool lit = false) {
  // A button's label in the pilot's language; what it says on the radio is
  // the console's and is not this.
  const std::string label = gui::tr(english);
  const ImVec2 max(min.x + width, min.y + kCallHeight);
  const ImVec2 hit_min(std::max(min.x, clip.x), std::max(min.y, clip.y));
  const ImVec2 hit_max(std::min(max.x, clip.z), std::min(max.y, clip.w));
  bool hovered = false;
  bool clicked = false;
  if (hit_max.x - hit_min.x > 1.0f && hit_max.y - hit_min.y > 1.0f) {
    clicked = hit(id, hit_min, ImVec2(hit_max.x - hit_min.x, hit_max.y - hit_min.y),
                  &hovered);
  }
  const float alpha = enabled ? 1.0f : 0.45f;
  ImU32 fg = rgba(p.text);
  ImU32 glyph_colour = rgba(p.accent);
  if (filled) {
    draw->AddRectFilled(min, max, faded(rgba(p.accent, 0.88f), alpha), kCallHeight * 0.5f);
    fg = rgba(p.sunken);
    glyph_colour = fg;
  } else {
    draw->AddRectFilled(min, max, faded(rgba(p.raised, 0.55f), alpha), kCallHeight * 0.5f);
    draw->AddRect(min, max, faded(edge(p), alpha), kCallHeight * 0.5f, 1.0f);
  }
  if (lit) {
    // The light is a ring in the accent, thicker than the open choice's, over
    // a tint that shows on the readback's fill as well as on the glass.
    if (!filled) {
      draw->AddRectFilled(min, max, rgba(p.accent, 0.30f), kCallHeight * 0.5f);
    }
    draw->AddRect(min, max, rgba(p.accent), kCallHeight * 0.5f, 0, 3.0f);
  }
  if (hovered && enabled) {
    draw->AddRect(min, max, rgba(p.accent, 0.9f), kCallHeight * 0.5f, 1.5f);
  }
  const float mid = min.y + kCallHeight * 0.5f;
  float tx = min.x + kCallPadX;
  if (glyph != Icon::menu) {
    icon(draw, glyph, ImVec2(tx, mid - kIcon * 0.5f), kIcon, faded(glyph_colour, alpha));
    tx += kIcon + 5.0f;
  }
  if (!label.empty()) {
    draw->AddText(g.face->semibold, css(kCallPx), ImVec2(tx, mid - css(kCallPx) * 0.5f),
                  faded(fg, alpha), label.c_str());
  }
  return clicked && enabled;
}

// One of the strip's calls: the glyph it takes, and the ring it wears while
// its options are open (ringed rather than filled, because filled is the
// readback's).
void call_button(ImDrawList *draw, const Palette &p, const CallButton &button, int index,
                 ImVec2 pos, float width, ImVec4 clip) {
  const std::string id = "call" + std::to_string(index);
  const Icon glyph = button.readback ? Icon::check
                     : button.choice ? Icon::arrow_down
                     : button.none   ? Icon::close
                                     : Icon::menu;
  if (call_pill(draw, p, id.c_str(), pos, width, button.label, glyph, button.readback,
                !button.in_flight, clip, button.lit)) {
    g.state->pressed_call = button.key;
  }
  if (button.open) {
    draw->AddRect(pos, ImVec2(pos.x + width, pos.y + kCallHeight), rgba(p.accent),
                  kCallHeight * 0.5f, 0, 2.0f);
  }
}

// A wide, flat button with a chevron, for scrolling the call strip. The
// chevron points the way the strip scrolls: down and up in the vertical strip,
// back and ahead in the horizontal one. Dimmed and unpressable when there is
// nothing further that way.
bool scroll_arrow(ImDrawList *draw, const Palette &p, const char *id, ImVec2 min,
                  float width, bool down, bool enabled, bool across = false) {
  bool hovered = false;
  const bool clicked = hit(id, min, ImVec2(width, kArrowHeight), &hovered);
  const ImVec2 max(min.x + width, min.y + kArrowHeight);
  const bool lit = hovered && enabled;
  const float alpha = enabled ? 1.0f : 0.3f;
  draw->AddRectFilled(min, max, faded(rgba(p.raised, lit ? 0.95f : 0.7f), alpha),
                      kArrowHeight * 0.5f);
  draw->AddRect(min, max, faded(lit ? rgba(p.accent, 0.9f) : edge(p), alpha),
                kArrowHeight * 0.5f, 0, 1.0f);
  const ImVec2 centre(min.x + width * 0.5f, min.y + kArrowHeight * 0.5f);
  // The unit vector towards the end the chevron points at; the chevron is
  // drawn square to it, three forward and five back across.
  const float dx = across ? (down ? -1.0f : 1.0f) : 0.0f;
  const float dy = across ? 0.0f : (down ? 1.0f : -1.0f);
  const ImVec2 points[] = {
      ImVec2(centre.x - dy * 5.0f - dx * 3.0f, centre.y - dx * 5.0f - dy * 3.0f),
      ImVec2(centre.x + dx * 3.0f, centre.y + dy * 3.0f),
      ImVec2(centre.x + dy * 5.0f - dx * 3.0f, centre.y + dx * 5.0f - dy * 3.0f)};
  draw->AddPolyline(points, 3, faded(rgba(p.accent), alpha), ImDrawFlags_None, 2.0f);
  return clicked && enabled;
}

float pill_width(const std::string &english, bool with_icon) {
  const std::string label = gui::tr(english);
  float width = kCallPadX * 2.0f;
  if (with_icon) {
    width += kIcon + (label.empty() ? 0.0f : 5.0f);
  }
  if (!label.empty()) {
    width += measure(g.face->semibold, css(kCallPx), label).x;
  }
  return width;
}

// strip_tail is what hangs under the strip: the open choice's options and
// the last press's error.
float strip_tail(ImDrawList *draw, HudSession &session, const Palette &p, float right,
                 float y, float strip_w, float *widest) {
  const float most = gui::HudPlacement{}.width - kPad * 2.0f;
  // The open choice's options, in a column under the strip: as wide as the
  // strip, or as its widest option when that is more. Eight at most.
  if (const gui::HudCallItem *open = session.open_choice()) {
    y += kGap;
    // The call menu walked with buttons ends its options with "No action".
    const bool picking = session.picking();
    const std::string lit = session.pick_lit();
    float option_w = strip_w;
    for (const gui::HudCallItem &option : open->options) {
      option_w = std::max(option_w, pill_width(option.label, false));
    }
    if (picking) {
      option_w = std::max(option_w, pill_width("No action", true));
    }
    option_w = std::min(option_w, most);
    *widest = std::max(*widest, option_w);
    const float left_edge = right - option_w;
    const ImVec4 all(left_edge, y, right, y + 400.0f);
    int index = 0;
    for (const gui::HudCallItem &option : open->options) {
      const std::string id = "option" + std::to_string(index++);
      if (call_pill(draw, p, id.c_str(), ImVec2(left_edge, y), option_w, option.label,
                    Icon::menu, false,
                    !session.call_in_flight(option.key) && session.may_key_up(), all,
                    picking && lit == option.key)) {
        g.state->pressed_call = option.key;
      }
      y += kCallHeight + kCallGap;
    }
    if (picking) {
      if (call_pill(draw, p, "option_none", ImVec2(left_edge, y), option_w, "No action",
                    Icon::close, false, true, all, lit == gui::kHudPickNone)) {
        g.state->pressed_call = gui::kHudPickNone;
      }
      y += kCallHeight + kCallGap;
    }
    if (!open->options.empty()) {
      y -= kCallGap;
    }
  }

  if (!session.call_error().empty()) {
    const std::string shown = fit(g.face->semibold, css(kActionPx), session.call_error(),
                                  most - 20.0f);
    const float w = measure(g.face->semibold, css(kActionPx), shown).x;
    y += 4.0f;
    bool hovered = false;
    if (hit("call_error", ImVec2(right - w - 4.0f, y), ImVec2(w + 4.0f, 18.0f), &hovered)) {
      g.state->pressed_dismiss_call = true;
    }
    text(draw, g.face->semibold, css(kActionPx), ImVec2(right - w - 2.0f, y + 2.0f),
         rgba(p.danger), shown, p);
    y += 18.0f;
    *widest = std::max(*widest, w + 4.0f);
  }
  return y;
}

// The vertical strip: a column as wide as its widest button, down the right of
// the screen. The channel the pilot was sent to sits at the top; the calls
// scroll up and down, by the arrows at the strip's ends or the wheel, when
// there are more than kStripCalls of them beside a transcript.
float call_strip_vertical(ImDrawList *draw, HudSession &session, const Palette &p,
                          float right, float y, float *widest) {
  const gui::HudCallMenu *menu = session.calls();
  const bool has_next = menu != nullptr && menu->next_frequency_hz != 0 &&
                        menu->next_frequency_hz != session.active_hz();
  if ((menu == nullptr || menu->items.empty()) && !has_next) {
    return y;
  }

  // The button that does not scroll.
  const std::string next_label = has_next ? gui::format_mhz(menu->next_frequency_hz) : "";
  float column_w = has_next ? pill_width(next_label, true) : 0.0f;

  // The call menu walked with buttons: which entry the light is on.
  const bool picking = session.picking();
  const std::string lit = session.pick_lit();

  std::vector<CallButton> calls;
  if (menu != nullptr) {
    for (const gui::HudCallItem &item : menu->items) {
      // Shut while another voice is on the channel (x-z7a/atc#1143).
      CallButton button{item.key, item.label, item.readback,
                        session.call_in_flight(item.key) || !session.may_key_up()};
      button.choice = !item.options.empty();
      button.open = button.choice && session.open_choice() != nullptr &&
                    session.open_choice()->key == item.key;
      button.lit = picking && lit == item.key;
      button.width = pill_width(button.label, button.readback || button.choice);
      column_w = std::max(column_w, button.width);
      calls.push_back(std::move(button));
    }
  }
  if (picking && session.open_choice() == nullptr) {
    // The menu ends with "No action", which leaves it without a call. With a
    // choice open it ends its options instead (strip_tail).
    CallButton none{gui::kHudPickNone, "No action", false, false};
    none.none = true;
    none.lit = lit == gui::kHudPickNone;
    none.width = pill_width(none.label, true);
    column_w = std::max(column_w, none.width);
    calls.push_back(std::move(none));
  }

  // Every button in the column is as wide as the widest, so they line up.
  const float most = gui::HudPlacement{}.width - kPad * 2.0f;
  const float pad = 3.0f;
  const float strip_w = std::min(most, column_w + pad * 2.0f);
  const float inner_w = strip_w - pad * 2.0f;
  const float count = static_cast<float>(calls.size());
  const float calls_h = calls.empty() ? 0.0f : count * kCallHeight + (count - 1.0f) * kCallGap;

  // With no transcript under it the room is the strip's: every call in the
  // column, with nothing to scroll. Beside a transcript the column is cut at
  // kStripCalls and scrolls, an arrow at each end.
  const float view_max =
      static_cast<float>(kStripCalls) * kCallHeight +
      static_cast<float>(kStripCalls - 1) * kCallGap;
  const bool overflowing = session.shows_transcript() && calls_h > view_max;
  const float view_h = overflowing ? view_max : calls_h;
  const float overflow = calls_h - view_h;

  float strip_h = pad * 2.0f + view_h;
  if (has_next) {
    strip_h += kCallHeight + (calls.empty() ? 0.0f : kCallGap);
  }
  if (overflowing) {
    strip_h += (kArrowHeight + kCallGap) * 2.0f;
  }

  y += kGap;
  const ImVec2 min(right - strip_w, y);
  const ImVec2 max(right, y + strip_h);
  const float radius = std::min(strip_h * 0.5f, 16.0f);
  draw->AddRectFilled(min, max, glass(p), radius);
  draw->AddRect(min, max, edge(p), radius, 1.0f);

  const float left = min.x + pad;
  const ImVec4 everything(min.x, min.y, max.x, max.y);
  float cy = y + pad;
  if (has_next) {
    if (call_pill(draw, p, "next_frequency", ImVec2(left, cy), inner_w, next_label,
                  Icon::arrow_down, false, true, everything,
                  picking && lit == gui::kHudPickNext)) {
      g.state->pressed_next = true;
    }
    cy += kCallHeight + kCallGap;
  }

  // The calls, scrolled and clipped to the part of the column that is shown.
  const float up_y = cy;
  const float view_top = overflowing ? up_y + kArrowHeight + kCallGap : cy;
  const float down_y = view_top + view_h + kCallGap;
  // The light moved since last frame: scroll to it, so a menu walked with
  // buttons never lights an entry that is out of sight.
  const bool lit_moved = g.state->lit_seen != lit;
  g.state->lit_seen = lit;
  if (overflowing) {
    // A button at each end that scrolls, because a wheel is not something every
    // pilot has (a trackpad in the sim sends none the HUD sees), and a column
    // that only scrolls under one is a column whose last calls cannot be reached.
    ImGuiIO &io = ImGui::GetIO();
    if (ImGui::IsMouseHoveringRect(min, max, false)) {
      g.state->strip_scroll -= io.MouseWheel * 40.0f;
    }
    if (lit_moved) {
      float top = 0.0f;
      for (const CallButton &button : calls) {
        if (button.lit) {
          if (top < g.state->strip_scroll) {
            g.state->strip_scroll = top;
          } else if (top + kCallHeight > g.state->strip_scroll + view_h) {
            g.state->strip_scroll = top + kCallHeight - view_h;
          }
          break;
        }
        top += kCallHeight + kCallGap;
      }
    }
    const float page = std::max(40.0f, view_h * 0.8f);
    const bool can_up = g.state->strip_scroll > 0.5f;
    const bool can_down = g.state->strip_scroll < overflow - 0.5f;
    if (scroll_arrow(draw, p, "strip_up", ImVec2(left, up_y), inner_w, false, can_up)) {
      g.state->strip_scroll -= page;
    }
    if (scroll_arrow(draw, p, "strip_down", ImVec2(left, down_y), inner_w, true, can_down)) {
      g.state->strip_scroll += page;
    }
  }
  g.state->strip_scroll = std::clamp(g.state->strip_scroll, 0.0f, overflow);

  const ImVec4 clip(left, view_top, left + inner_w, view_top + view_h);
  if (overflowing) {
    draw->PushClipRect(ImVec2(clip.x, clip.y), ImVec2(clip.z, clip.w), true);
  }
  float by = view_top - g.state->strip_scroll;
  int index = 0;
  for (const CallButton &button : calls) {
    call_button(draw, p, button, index++, ImVec2(left, by), inner_w, clip);
    by += kCallHeight + kCallGap;
  }
  if (overflowing) {
    draw->PopClipRect();
    // A fade at whichever end has more, so a column that scrolls says so.
    constexpr float kFade = 12.0f;
    const ImU32 solid = rgba(p.sunken, 0.6f);
    const ImU32 clear = rgba(p.sunken, 0.0f);
    if (g.state->strip_scroll < overflow) {
      draw->AddRectFilledMultiColor(ImVec2(clip.x, clip.w - kFade), ImVec2(clip.z, clip.w),
                                    clear, clear, solid, solid);
    }
    if (g.state->strip_scroll > 0.0f) {
      draw->AddRectFilledMultiColor(ImVec2(clip.x, clip.y), ImVec2(clip.z, clip.y + kFade),
                                    solid, solid, clear, clear);
    }
  }
  *widest = std::max(*widest, strip_w);
  g.state->strip_width = strip_w;

  return strip_tail(draw, session, p, right, max.y, strip_w, widest);
}

// The horizontal strip: the arrangement the HUD had before. With no transcript
// under it the room is the strip's, so every call gets a place and the rows
// take as many as they need. Beside one the strip is a single row that
// scrolls, an arrow at each end.
float call_strip_horizontal(ImDrawList *draw, HudSession &session, const Palette &p,
                            float right, float y, float *widest) {
  const gui::HudCallMenu *menu = session.calls();
  const bool has_next = menu != nullptr && menu->next_frequency_hz != 0 &&
                        menu->next_frequency_hz != session.active_hz();
  if ((menu == nullptr || menu->items.empty()) && !has_next) {
    return y;
  }

  // The button that does not scroll.
  const std::string next_label = has_next ? gui::format_mhz(menu->next_frequency_hz) : "";
  const float next_w = has_next ? pill_width(next_label, true) : 0.0f;

  // The call menu walked with buttons: which entry the light is on.
  const bool picking = session.picking();
  const std::string lit = session.pick_lit();

  std::vector<CallButton> calls;
  if (menu != nullptr) {
    for (const gui::HudCallItem &item : menu->items) {
      // Shut while another voice is on the channel (x-z7a/atc#1143).
      CallButton button{item.key, item.label, item.readback,
                        session.call_in_flight(item.key) || !session.may_key_up()};
      button.choice = !item.options.empty();
      button.open = button.choice && session.open_choice() != nullptr &&
                    session.open_choice()->key == item.key;
      button.lit = picking && lit == item.key;
      button.width = pill_width(button.label, button.readback || button.choice);
      calls.push_back(std::move(button));
    }
  }
  if (picking && session.open_choice() == nullptr) {
    // The menu ends with "No action", which leaves it without a call. With a
    // choice open it ends its options instead (strip_tail).
    CallButton none{gui::kHudPickNone, "No action", false, false};
    none.none = true;
    none.lit = lit == gui::kHudPickNone;
    none.width = pill_width(none.label, true);
    calls.push_back(std::move(none));
  }
  // What all of it takes in one row, the gaps between them counted.
  float calls_w = 0.0f;
  for (std::size_t i = 0; i < calls.size(); ++i) {
    calls_w += calls[i].width + (i == 0 ? 0.0f : kCallGap);
  }
  const float total_w = next_w + (calls.empty() ? 0.0f : kCallGap) + calls_w;

  const float most = gui::HudPlacement{}.width - kPad * 2.0f;
  const float pad = 3.0f;

  if (!session.shows_transcript()) {
    // No transcript under it, so the room is the strip's: every call in rows,
    // as many as it takes, with nothing to scroll.
    const float strip_w = std::min(most, total_w + pad * 2.0f);
    const float inner_left = right - strip_w + pad;
    const float inner_right = right - pad;
    std::vector<ImVec2> at;
    float cx = inner_left;
    float cy = y + kGap + pad;
    auto place = [&](float w) {
      if (cx > inner_left && cx + w > inner_right) {
        cx = inner_left;
        cy += kCallHeight + kCallGap;
      }
      at.push_back(ImVec2(cx, cy));
      cx += w + kCallGap;
    };
    if (has_next) {
      place(next_w);
    }
    for (const CallButton &button : calls) {
      place(button.width);
    }
    y += kGap;
    const float strip_h = cy + kCallHeight + pad - y;
    const ImVec2 min(right - strip_w, y);
    const ImVec2 max(right, y + strip_h);
    const float radius = std::min(strip_h * 0.5f, 16.0f);
    draw->AddRectFilled(min, max, glass(p), radius);
    draw->AddRect(min, max, edge(p), radius, 1.0f);
    const ImVec4 everything(min.x, min.y, max.x, max.y);
    std::size_t n = 0;
    if (has_next) {
      if (call_pill(draw, p, "next_frequency", at[n++], next_w, next_label,
                    Icon::arrow_down, false, true, everything,
                    picking && lit == gui::kHudPickNext)) {
        g.state->pressed_next = true;
      }
    }
    int index = 0;
    for (const CallButton &button : calls) {
      call_button(draw, p, button, index++, at[n++], button.width, everything);
    }
    *widest = std::max(*widest, strip_w);
    g.state->strip_width = strip_w;
    return strip_tail(draw, session, p, right, y + strip_h, strip_w, widest);
  }

  const float strip_h = kCallHeight + pad * 2.0f;
  const float strip_w = std::min(most, total_w + pad + strip_h * 0.5f);
  y += kGap;
  const ImVec2 min(right - strip_w, y);
  const ImVec2 max(right, y + strip_h);
  draw->AddRectFilled(min, max, glass(p), strip_h * 0.5f);
  draw->AddRect(min, max, edge(p), strip_h * 0.5f, 1.0f);

  const float row = y + pad;
  const ImVec4 everything(min.x, min.y, max.x, max.y);
  float x = min.x + pad;
  if (has_next) {
    if (call_pill(draw, p, "next_frequency", ImVec2(x, row), next_w, next_label,
                  Icon::arrow_down, false, true, everything,
                  picking && lit == gui::kHudPickNext)) {
      g.state->pressed_next = true;
    }
    x += next_w + kCallGap;
  }

  // The calls, scrolled and clipped to what is left of the strip. They stop
  // short of the strip's rounded end, so one cut off by the edge is cut by
  // glass rather than by the curve.
  float left = x;
  float end = max.x - strip_h * 0.5f;
  // More calls than fit: a button at each end that scrolls, because a wheel is
  // not something every pilot has (a trackpad in the sim sends none the HUD
  // sees), and a row that only scrolls under one is a row whose last calls
  // cannot be reached.
  const bool overflowing = calls_w > end - left;
  ImVec2 back_at{}, ahead_at{};
  if (overflowing) {
    back_at = ImVec2(left, row);
    left += kArrowHeight + kCallGap;
    ahead_at = ImVec2(max.x - pad - kArrowHeight, row);
    end = ahead_at.x - kCallGap;
  }
  const ImVec4 clip(left, min.y, end, max.y);
  const float visible = std::max(0.0f, clip.z - clip.x);
  const float overflow = std::max(0.0f, calls_w - visible);
  ImGuiIO &io = ImGui::GetIO();
  if (overflow > 0.0f && ImGui::IsMouseHoveringRect(min, max, false)) {
    g.state->strip_scroll -= (io.MouseWheel + io.MouseWheelH) * 40.0f;
  }
  // The light moved since last frame: scroll to it, so a menu walked with
  // buttons never lights an entry that is out of sight.
  const bool lit_moved = g.state->lit_seen != lit;
  g.state->lit_seen = lit;
  if (overflowing) {
    if (lit_moved) {
      float lead = 0.0f;
      for (const CallButton &button : calls) {
        if (button.lit) {
          if (lead < g.state->strip_scroll) {
            g.state->strip_scroll = lead;
          } else if (lead + button.width > g.state->strip_scroll + visible) {
            g.state->strip_scroll = lead + button.width - visible;
          }
          break;
        }
        lead += button.width + kCallGap;
      }
    }
    const float page = std::max(40.0f, visible * 0.8f);
    const bool can_back = g.state->strip_scroll > 0.5f;
    const bool can_ahead = g.state->strip_scroll < overflow - 0.5f;
    if (scroll_arrow(draw, p, "strip_back", back_at, kArrowHeight, false, can_back, true)) {
      g.state->strip_scroll -= page;
    }
    if (scroll_arrow(draw, p, "strip_ahead", ahead_at, kArrowHeight, true, can_ahead,
                     true)) {
      g.state->strip_scroll += page;
    }
  }
  g.state->strip_scroll = std::clamp(g.state->strip_scroll, 0.0f, overflow);

  draw->PushClipRect(ImVec2(clip.x, clip.y), ImVec2(clip.z, clip.w), true);
  float cx = left - g.state->strip_scroll;
  int index = 0;
  for (const CallButton &button : calls) {
    call_button(draw, p, button, index++, ImVec2(cx, row), button.width, clip);
    cx += button.width + kCallGap;
  }
  draw->PopClipRect();
  if (overflow > 0.0f) {
    // A fade at whichever edge has more, so a row that scrolls says so.
    constexpr float kFade = 18.0f;
    const ImU32 solid = rgba(p.sunken, 0.6f);
    const ImU32 clear = rgba(p.sunken, 0.0f);
    if (g.state->strip_scroll < overflow) {
      draw->AddRectFilledMultiColor(ImVec2(clip.z - kFade, row), ImVec2(clip.z, row + kCallHeight),
                                    clear, solid, solid, clear);
    }
    if (g.state->strip_scroll > 0.0f) {
      draw->AddRectFilledMultiColor(ImVec2(clip.x, row), ImVec2(clip.x + kFade, row + kCallHeight),
                                    solid, clear, clear, solid);
    }
  }
  *widest = std::max(*widest, strip_w);
  g.state->strip_width = strip_w;

  return strip_tail(draw, session, p, right, y + strip_h, strip_w, widest);
}

// Whichever arrangement the pilot chose.
float call_strip(ImDrawList *draw, HudSession &session, const Palette &p, float right,
                 float y, float *widest) {
  if (session.layout() == gui::HudLayout::horizontal) {
    return call_strip_horizontal(draw, session, p, right, y, widest);
  }
  return call_strip_vertical(draw, session, p, right, y, widest);
}
//
// A pilot who would rather type than speak or press: Enter sends what they
// wrote as a typed call, the way the panel's box does, without opening the
// panel. As wide as the call strip under it, or the bar where there is none.

constexpr float kTypeHeight = 28.0f;

float typing_line(ImDrawList *draw, const Palette &p, float right, float y, float bar_width,
                  float *widest, bool clear) {
  const float most = gui::HudPlacement{}.width - kPad * 2.0f;
  const float width =
      std::clamp(std::max(g.state->strip_width, bar_width), 240.0f, most);
  y += kGap;
  const ImVec2 min(right - width, y);
  const ImVec2 max(right, y + kTypeHeight);
  draw->AddRectFilled(min, max, glass(p), kTypeHeight * 0.5f);
  draw->AddRect(min, max, edge(p), kTypeHeight * 0.5f, 1.0f);

  const float px = css(kActionPx + 1.0f);
  ImGui::PushFont(g.face->regular, px);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_Text, rgba(p.text));
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, rgba(p.text_dim));
  ImGui::PushStyleColor(ImGuiCol_InputTextCursor, rgba(p.accent));
  ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, rgba(p.accent, 0.35f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, (kTypeHeight - px) * 0.5f));
  ImGui::SetCursorScreenPos(ImVec2(min.x + 14.0f, min.y));
  ImGui::SetNextItemWidth(width - 28.0f);
  if (ImGui::InputTextWithHint("##hud_typed", tr("Type a call, Enter to send"),
                               g.state->typed, sizeof(g.state->typed),
                               ImGuiInputTextFlags_EnterReturnsTrue) &&
      clear) {
    // Over a voice the line is kept, to be sent once RX goes out
    // (x-z7a/atc#1143).
    g.state->pressed_text = g.state->typed;
    g.state->typed[0] = '\0';
  }
  g.state->typing_active = ImGui::IsItemActive();
  ImGui::PopStyleVar();
  ImGui::PopStyleColor(7);
  ImGui::PopFont();
  *widest = std::max(*widest, width);
  return y + kTypeHeight;
}

// --- the flight plan notice ---------------------------------------------------
//
// What the console just filed, for kHudPlanNoticeMs: where the plan says the
// pilot is going. The plugin reloads the plan on its own when the aircraft
// loads, so this is often the only sign one arrived. Clicked, it goes.

constexpr float kNoticePad = 10.0f;
constexpr float kNoticeRoutePx = 15.0f;
constexpr float kNoticeLine = 17.0f;

float plan_notice(ImDrawList *draw, HudSession &session, const Palette &p,
                  float right, float y, float *widest) {
  const gui::HudPlanNotice *notice = session.plan_notice();
  if (notice == nullptr) {
    return y;
  }
  using Kind = gui::HudPlanNotice::Kind;
  const bool failed = notice->kind == Kind::failed;
  const unsigned ink = failed ? p.danger : p.active;
  const std::string heading = failed ? tr("No flight plan loaded")
                              : notice->kind == Kind::new_flight
                                  ? tr("New flight: plan received")
                                  : tr("Flight plan received");
  const float room = kErrorMaxWidth - kNoticePad * 2.0f;
  ImFont *semibold = g.face->semibold;
  ImFont *bold = g.face->bold;
  ImFont *regular = g.face->regular;

  std::vector<std::string> lines;
  if (failed) {
    lines.push_back(fit(regular, css(kActionPx), notice->error, room));
  } else {
    if (!notice->detail.empty()) {
      lines.push_back(fit(regular, css(kActionPx), notice->detail, room));
    }
    if (!notice->route.empty()) {
      lines.push_back(fit(regular, css(kActionPx), tr("via ") + notice->route, room));
    }
  }
  const std::string origin = notice->origin.empty() ? "?" : notice->origin;
  const float arrow = 18.0f;
  float width = kIcon + 6.0f + measure(semibold, css(kActionPx), heading).x;
  if (!failed) {
    width = std::max(width, measure(bold, css(kNoticeRoutePx), origin).x + arrow +
                                measure(bold, css(kNoticeRoutePx), notice->destination).x);
  }
  for (const std::string &line : lines) {
    width = std::max(width, measure(regular, css(kActionPx), line).x);
  }
  width = std::min(width, room) + kNoticePad * 2.0f;
  const float height = kNoticePad * 2.0f + kNoticeLine * (failed ? 1.0f : 2.0f) +
                       kNoticeLine * static_cast<float>(lines.size());

  y += kGap;
  const ImVec2 min(right - width, y);
  const ImVec2 max(right, y + height);
  bool hovered = false;
  if (hit("plan_notice", min, ImVec2(width, height), &hovered)) {
    session.dismiss_plan_notice();
  }
  draw->AddRectFilled(min, max, glass(p), kBarRadius);
  draw->AddRect(min, max, hovered ? rgba(ink, 0.9f) : rgba(ink, 0.5f), kBarRadius, 1.0f);
  draw->AddRectFilled(min, ImVec2(min.x + 3.0f, max.y), rgba(ink), kBarRadius,
                      ImDrawFlags_RoundCornersLeft);

  float ty = min.y + kNoticePad;
  float tx = min.x + kNoticePad;
  icon(draw, failed ? Icon::warn : Icon::check,
       ImVec2(tx, ty + (kNoticeLine - kIcon) * 0.5f), kIcon, rgba(ink));
  text(draw, semibold, css(kActionPx),
       ImVec2(tx + kIcon + 6.0f, ty + (kNoticeLine - css(kActionPx)) * 0.5f), rgba(ink),
       heading, p);
  ty += kNoticeLine;
  if (!failed) {
    const float ry = ty + (kNoticeLine - css(kNoticeRoutePx)) * 0.5f + 2.0f;
    text(draw, bold, css(kNoticeRoutePx), ImVec2(tx, ry), rgba(p.text), origin, p);
    const float ax = tx + measure(bold, css(kNoticeRoutePx), origin).x + 4.0f;
    const float am = ty + kNoticeLine * 0.5f + 2.0f;
    draw->AddLine(ImVec2(ax, am), ImVec2(ax + arrow - 8.0f, am), rgba(p.text_dim), 1.5f);
    draw->AddTriangleFilled(ImVec2(ax + arrow - 8.0f, am - 3.5f),
                            ImVec2(ax + arrow - 8.0f, am + 3.5f),
                            ImVec2(ax + arrow - 3.0f, am), rgba(p.text_dim));
    text(draw, bold, css(kNoticeRoutePx), ImVec2(ax + arrow, ry), rgba(p.text),
         notice->destination, p);
    ty += kNoticeLine;
  }
  for (const std::string &line : lines) {
    text(draw, regular, css(kActionPx),
         ImVec2(tx, ty + (kNoticeLine - css(kActionPx)) * 0.5f), rgba(p.text_dim), line, p);
    ty += kNoticeLine;
  }
  *widest = std::max(*widest, width);
  return max.y;
}

// --- one frame ---------------------------------------------------------------

// Ends the frame begun by build, recording how big it was and whether the
// mouse is over it. The window is exactly as big as the HUD, so a mouse
// anywhere in it is over the HUD.
void finish(float widest, float y) {
  const ImGuiIO &io = ImGui::GetIO();
  g.state->hovered = ImGui::IsMousePosValid() && io.MousePos.x >= 0.0f &&
                     io.MousePos.y >= 0.0f && io.MousePos.x < io.DisplaySize.x &&
                     io.MousePos.y < io.DisplaySize.y;
  ImGui::End();
  ImGui::PopStyleVar(2);

  g.state->content_width = widest + kPad * 2.0f;
  g.state->content_height = y + 4.0f;
}

// --- the bar -----------------------------------------------------------------
//
// The bar carries the flight number, the radio's annunciators, the console's
// warning and the handle that opens the menu. It comes in the two arrangements
// the pilot can choose: a column as narrow as the flight number with the menu
// under it, or a row across the screen with the menu beside it.

struct Bar {
  // Where the rows hung under the bar start.
  float bottom = 0.0f;
  // How wide the bar's own row is, bar and open menu together. The typing line
  // is as wide as it.
  float row_width = 0.0f;
};

struct MenuPanel {
  // Where the panel ends, which is where it started when it is not open.
  float bottom = 0.0f;
  float width = 0.0f;
};

// The menu's panel: the console's error when there is one, otherwise its
// buttons. `panel_right` is where its right edge sits and `min_y` its top;
// `stacked` runs the buttons down a column, which is what the vertical HUD
// does, or across a row at the bar's own height, which is what the horizontal
// one does so that opening the menu never changes the height.
MenuPanel draw_menu_panel(ImDrawList *draw, HudSession &session, const Palette &p,
                          float panel_right, float min_y, bool stacked) {
  const auto &menu = session.menu();
  MenuPanel out{min_y, 0.0f};
  if (!menu.open()) {
    return out;
  }
  ImFont *semibold = g.face->semibold;
  if (!menu.error().empty()) {
    const float mid = min_y + kBarHeight * 0.5f;
    const float text_room =
        kErrorMaxWidth - 10.0f - kIcon - 6.0f - 6.0f - kHandle - 3.0f;
    const std::string shown = fit(semibold, css(kActionPx), menu.error(), text_room);
    const float width =
        10.0f + kIcon + 6.0f + measure(semibold, css(kActionPx), shown).x + 6.0f + kHandle + 3.0f;
    const ImVec2 min(panel_right - width, min_y);
    const ImVec2 max(panel_right, min_y + kBarHeight);
    draw->AddRectFilled(min, max, glass(p), kBarRadius);
    draw->AddRect(min, max, rgba(p.danger, 0.5f), kBarRadius, 1.0f);
    float ex = min.x + 10.0f;
    icon(draw, Icon::warn, ImVec2(ex, mid - kIcon * 0.5f), kIcon, rgba(p.danger));
    ex += kIcon + 6.0f;
    text(draw, semibold, css(kActionPx), ImVec2(ex, mid - css(kActionPx) * 0.5f),
         rgba(p.danger), shown, p);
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

  std::vector<ActionButton> buttons = action_buttons(session);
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
  const float height = stacked ? kActionHeight * count + 2.0f * (count - 1.0f) + 2.0f * 2.0f
                               : kBarHeight;
  const ImVec2 min(panel_right - width, min_y);
  const ImVec2 max(panel_right, min_y + height);
  draw->AddRectFilled(min, max, glass(p), kBarRadius);
  draw->AddRect(min, max, edge(p), kBarRadius, 1.0f);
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
      g.state->pressed = id == "reload"       ? HudAction::reload_plan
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
      draw->AddText(semibold, css(kActionPx), ImVec2(tx, mid - css(kActionPx) * 0.5f),
                    faded(fg, alpha), gui::tr(button.label).c_str());
    } else {
      text(draw, semibold, css(kActionPx), ImVec2(tx, mid - css(kActionPx) * 0.5f), fg,
           button.label, p, alpha);
    }
    if (stacked) {
      by += kActionHeight + 2.0f;
    } else {
      bx += button.width + 2.0f;
    }
  }
  return MenuPanel{max.y, width};
}

// The bar as a column, as narrow as its widest row, with the menu under it.
Bar draw_bar_vertical(ImDrawList *draw, HudSession &session, const Palette &p, float right,
                      float top, float *widest) {
  ImFont *bold = g.face->bold;
  const bool open = session.menu().open();
  const bool reachable = session.reachable();
  // A column, so the HUD is as narrow as the flight number.
  const std::string title =
      session.callsign().empty() ? "zoal-atc" : session.callsign();
  const std::string warn = tr("CONSOLE UNREACHABLE");
  const bool show_warn = !open && !reachable;
  // The flight number stays on the bar with the menu open: it is what the
  // pilot reads to know whose calls the buttons make.
  // The radio's annunciators, as a COM radio shows them (x-z7a/atc#1143):
  // RX while a voice is on the channel the pilot transmits on, TX while the
  // microphone is open. Dim when out.
  const float annunciator = tracked_width(bold, css(kWarnPx), "RX", kWarnTracking);
  const float title_w = tracked_width(bold, css(kTitlePx), title, kTitleTracking);
  const float led_row_w = kLed + 8.0f + title_w;
  const float radio_w = annunciator * 2.0f + kRadioGap;
  const float warn_w =
      show_warn ? tracked_width(bold, css(kWarnPx), warn, kWarnTracking) : 0.0f;
  const float inner_w = std::max({led_row_w, radio_w, warn_w, kHandle});
  const float bar_width = inner_w + kBarPadX * 2.0f;
  float bar_height = kBarPadY + kTitleRow + kBarRowGap + kRadioRow;
  if (show_warn) {
    bar_height += kBarRowGap + kRadioRow;
  }
  bar_height += kBarRowGap + kHandle + kBarPadY;

  const ImVec2 bar_min(right - bar_width, top);
  const ImVec2 bar_max(right, top + bar_height);
  draw->AddRectFilled(bar_min, bar_max, glass(p), kBarRadius);
  draw->AddRect(bar_min, bar_max, edge(p), kBarRadius, 1.0f);
  const float centre_x = bar_min.x + bar_width * 0.5f;
  float row_y = top + kBarPadY;

  {
    // The LED and the flight number.
    const float mid = row_y + kTitleRow * 0.5f;
    float x = centre_x - led_row_w * 0.5f;
    const unsigned led = reachable ? p.active : p.warn;
    draw->AddCircleFilled(ImVec2(x + kLed * 0.5f, mid), kLed * 1.1f, rgba(led, 0.25f));
    draw->AddCircleFilled(ImVec2(x + kLed * 0.5f, mid), kLed * 0.5f, rgba(led));
    x += kLed + 8.0f;
    tracked_text(draw, bold, css(kTitlePx), ImVec2(x, mid - css(kTitlePx) * 0.5f),
                 rgba(p.text), title, p, kTitleTracking);
    row_y += kTitleRow + kBarRowGap;
  }
  {
    // RX and TX.
    const float mid = row_y + kRadioRow * 0.5f;
    float x = centre_x - radio_w * 0.5f;
    for (const auto &[label, lit, ink] :
         {std::tuple<const char *, bool, unsigned>{"RX", session.receiving(), p.active},
          std::tuple<const char *, bool, unsigned>{"TX", session.transmitting(), p.danger}}) {
      tracked_text(draw, bold, css(kWarnPx), ImVec2(x, mid - css(kWarnPx) * 0.5f),
                   lit ? rgba(ink) : rgba(p.text_dim, 0.45f), label, p, kWarnTracking);
      x += annunciator + kRadioGap;
    }
    row_y += kRadioRow + kBarRowGap;
  }
  if (show_warn) {
    const float mid = row_y + kRadioRow * 0.5f;
    tracked_text(draw, bold, css(kWarnPx),
                 ImVec2(centre_x - warn_w * 0.5f, mid - css(kWarnPx) * 0.5f),
                 rgba(p.warn), warn, p, kWarnTracking);
    row_y += kRadioRow + kBarRowGap;
  }
  const ImVec2 handle_min(centre_x - kHandle * 0.5f, row_y);
  {
    // The bar above its handle is what the HUD is dragged by: held, the
    // window follows the mouse. A press that does not move is no drag.
    bool hovered = false;
    hit("drag", bar_min, ImVec2(bar_width, std::max(1.0f, handle_min.y - bar_min.y)),
        &hovered);
    g.state->dragging = ImGui::IsItemActive();
    if (hovered || g.state->dragging) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    }
  }
  {
    bool hovered = false;
    if (hit("handle", handle_min, ImVec2(kHandle, kHandle), &hovered)) {
      session.toggle_menu();
    }
    const ImVec2 centre(handle_min.x + kHandle * 0.5f, handle_min.y + kHandle * 0.5f);
    if (hovered || open) {
      draw->AddCircleFilled(centre, kHandle * 0.5f, rgba(p.accent, 0.16f));
    }
    draw->AddCircle(centre, kHandle * 0.5f, edge(p), 0, 1.0f);
    const float size = 14.0f;
    icon(draw, open ? Icon::close : Icon::menu,
         ImVec2(centre.x - size * 0.5f, centre.y - size * 0.5f), size, rgba(p.accent));
  }

  const MenuPanel panel = draw_menu_panel(draw, session, p, right, bar_max.y + kGap, true);
  *widest = std::max({*widest, bar_width, panel.width});
  return Bar{open ? panel.bottom : bar_max.y, bar_width};
}

// The bar as a row across the screen, with the menu beside it, so opening the
// menu never changes the height of anything under it.
Bar draw_bar_horizontal(ImDrawList *draw, HudSession &session, const Palette &p, float right,
                        float top, float *widest) {
  ImFont *bold = g.face->bold;
  const bool open = session.menu().open();
  const bool reachable = session.reachable();
  const std::string title =
      session.callsign().empty() ? "zoal-atc" : session.callsign();
  const std::string warn = tr("CONSOLE UNREACHABLE");
  // The flight number stays on the bar with the menu open: it is what the
  // pilot reads to know whose calls the buttons make.
  float bar_width = 11.0f + kLed + 8.0f + kHandle + 3.0f;
  bar_width += tracked_width(bold, css(kTitlePx), title, kTitleTracking) + 8.0f;
  // The radio's annunciators, as a COM radio shows them (x-z7a/atc#1143):
  // RX while a voice is on the channel the pilot transmits on, TX while the
  // microphone is open. Dim when out.
  const float annunciator = tracked_width(bold, css(kWarnPx), "RX", kWarnTracking);
  bar_width += (annunciator + 6.0f) * 2.0f + 2.0f;
  if (!open && !reachable) {
    bar_width += tracked_width(bold, css(kWarnPx), warn, kWarnTracking) + 8.0f;
  }

  const ImVec2 bar_min(right - bar_width, top);
  const ImVec2 bar_max(right, top + kBarHeight);
  draw->AddRectFilled(bar_min, bar_max, glass(p), kBarRadius);
  draw->AddRect(bar_min, bar_max, edge(p), kBarRadius, 1.0f);
  const float mid = top + kBarHeight * 0.5f;
  float x = bar_min.x + 11.0f;
  const unsigned led = reachable ? p.active : p.warn;
  draw->AddCircleFilled(ImVec2(x + kLed * 0.5f, mid), kLed * 1.1f, rgba(led, 0.25f));
  draw->AddCircleFilled(ImVec2(x + kLed * 0.5f, mid), kLed * 0.5f, rgba(led));
  x += kLed + 8.0f;
  tracked_text(draw, bold, css(kTitlePx), ImVec2(x, mid - css(kTitlePx) * 0.5f),
               rgba(p.text), title, p, kTitleTracking);
  x += tracked_width(bold, css(kTitlePx), title, kTitleTracking) + 8.0f;
  for (const auto &[label, lit, ink] :
       {std::tuple<const char *, bool, unsigned>{"RX", session.receiving(), p.active},
        std::tuple<const char *, bool, unsigned>{"TX", session.transmitting(), p.danger}}) {
    tracked_text(draw, bold, css(kWarnPx), ImVec2(x, mid - css(kWarnPx) * 0.5f),
                 lit ? rgba(ink) : rgba(p.text_dim, 0.45f), label, p, kWarnTracking);
    x += annunciator + 6.0f;
  }
  x += 2.0f;
  if (!open && !reachable) {
    tracked_text(draw, bold, css(kWarnPx), ImVec2(x, mid - css(kWarnPx) * 0.5f),
                 rgba(p.warn), warn, p, kWarnTracking);
    x += tracked_width(bold, css(kWarnPx), warn, kWarnTracking) + 8.0f;
  }
  {
    // The bar, all but its handle, is what the HUD is dragged by: held, the
    // window follows the mouse. A press that does not move is no drag.
    bool hovered = false;
    hit("drag", bar_min, ImVec2(std::max(1.0f, x - bar_min.x), kBarHeight), &hovered);
    g.state->dragging = ImGui::IsItemActive();
    if (hovered || g.state->dragging) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    }
  }
  {
    const ImVec2 handle_min(x, mid - kHandle * 0.5f);
    bool hovered = false;
    if (hit("handle", handle_min, ImVec2(kHandle, kHandle), &hovered)) {
      session.toggle_menu();
    }
    const ImVec2 centre(x + kHandle * 0.5f, mid);
    if (hovered || open) {
      draw->AddCircleFilled(centre, kHandle * 0.5f, rgba(p.accent, 0.16f));
    }
    draw->AddCircle(centre, kHandle * 0.5f, edge(p), 0, 1.0f);
    const float size = 14.0f;
    icon(draw, open ? Icon::close : Icon::menu,
         ImVec2(centre.x - size * 0.5f, centre.y - size * 0.5f), size, rgba(p.accent));
  }

  // In the same row as the bar, to its left, so opening the menu never changes
  // the height of anything under it.
  const MenuPanel panel =
      draw_menu_panel(draw, session, p, bar_min.x - kGap, top, false);
  const float row_width = open ? bar_width + kGap + panel.width : bar_width;
  *widest = std::max(*widest, row_width);
  return Bar{bar_max.y, row_width};
}

// Whichever arrangement the pilot chose.
Bar draw_bar(ImDrawList *draw, HudSession &session, const Palette &p, float right, float top,
             float *widest) {
  if (session.layout() == gui::HudLayout::horizontal) {
    return draw_bar_horizontal(draw, session, p, right, top, widest);
  }
  return draw_bar_vertical(draw, session, p, right, top, widest);
}

void build(HudSession &session, std::int64_t wall, bool collapsed) {
  const Palette &p = palette(session.theme());
  ImFont *regular = g.face->regular;
  ImFont *bold = g.face->bold;

  ImGuiIO &io = ImGui::GetIO();
  ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
  ImGui::SetNextWindowSize(io.DisplaySize);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  ImGui::Begin("zoal-atc HUD", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoScrollWithMouse |
                   ImGuiWindowFlags_NoFocusOnAppearing |
                   ImGuiWindowFlags_NoBringToFrontOnFocus);
  ImDrawList *draw = ImGui::GetWindowDrawList();
  g.state->typing_active = false;

  // Everything hangs from the window's right edge, so the HUD hugs the
  // screen's corner and grows leftward.
  const float right = io.DisplaySize.x - kPad;
  const float top = kPad;
  float widest = 0.0f;

  // ---- the bar, and the menu it opens ----
  const Bar bar = draw_bar(draw, session, p, right, top, &widest);
  float y = bar.bottom;

  // ---- the flight plan the console just filed ----
  y = plan_notice(draw, session, p, right, y, &widest);
  // A minimized HUD at rest is its bar and nothing under it.
  if (collapsed) {
    finish(widest, y);
    return;
  }

  // ---- a line to type a call in, as wide as the strip under it ----
  if (session.shows_typing()) {
    y = typing_line(draw, p, right, y, bar.row_width, &widest, session.may_key_up());
  }

  // ---- the calls a pilot can make by pressing a button ----
  y = call_strip(draw, session, p, right, y, &widest);

  // ---- the transmissions ----
  const float bubble_max = gui::HudPlacement{}.width - kPad * 2.0f;
  const float wrap = bubble_max - kBubblePadX * 2.0f;
  static const std::vector<HudLine> kNone;
  for (const HudLine &line : session.shows_transcript() ? session.feed().lines() : kNone) {
    const float opacity = gui::hud_line_opacity(line, wall);
    if (opacity <= 0.0f) {
      continue;
    }
    const gui::HudEntry &entry = line.entry;
    const bool from_pilot = entry.kind != "atc";
    const HudTone tone = gui::hud_tone(entry);
    const unsigned seat = seat_colour(p, tone);
    const std::string speaker = upper(gui::tr(gui::hud_speaker(entry, session.callsign())));
    const std::string tag =
        entry.overheard
            ? (entry.addressed_to.empty() ? "overheard" : tr("to ") + entry.addressed_to)
            : "";

    const std::vector<std::string> lines =
        wrap_lines(regular, css(kBubblePx), gui::display_numbers(entry.text), wrap);
    float words_w = 0.0f;
    for (const std::string &part : lines) {
      words_w = std::max(words_w, measure(regular, css(kBubblePx), part).x);
    }
    const float bubble_w = std::min(bubble_max, words_w + kBubblePadX * 2.0f);
    const float bubble_h =
        kBubbleLine * static_cast<float>(lines.size()) + kBubblePadY * 2.0f;
    const float speaker_w =
        tracked_width(bold, css(kSpeakerPx), speaker, kSpeakerTracking);
    float label_w = speaker_w + 8.0f;
    const float tag_w =
        tag.empty() ? 0.0f : measure(regular, css(kTagPx), tag).x + 14.0f;
    if (!tag.empty()) {
      label_w += 6.0f + tag_w;
    }
    const float row_w = std::max(bubble_w, label_w);
    const float label_h = 16.0f;

    y += kGap;
    const float row_left = right - row_w;
    // A controller's name sits on the left of its row, this cockpit's on the
    // right, so whose words they were reads before the words do.
    float lx = from_pilot ? right - label_w + 4.0f : row_left + 4.0f;
    tracked_text(draw, bold, css(kSpeakerPx),
                 ImVec2(lx, y + (label_h - css(kSpeakerPx)) * 0.5f), rgba(seat),
                 speaker, p, kSpeakerTracking, opacity);
    if (!tag.empty()) {
      lx += speaker_w + 6.0f;
      const ImVec2 tmin(lx, y);
      const ImVec2 tmax(lx + tag_w, y + label_h);
      draw->AddRectFilled(tmin, tmax, faded(rgba(p.raised), opacity),
                          label_h * 0.5f);
      draw->AddText(regular, css(kTagPx),
                    ImVec2(lx + 7.0f, y + (label_h - css(kTagPx)) * 0.5f),
                    faded(rgba(p.text_dim), opacity), tag.c_str());
    }
    y += label_h + kSpeakerGap;

    const float bubble_left = from_pilot ? right - bubble_w : row_left;
    const ImVec2 bmin(bubble_left, y);
    const ImVec2 bmax(bubble_left + bubble_w, y + bubble_h);
    // The speaker's corner is tucked in, as in the panel's radio log.
    const ImDrawFlags corners =
        ImDrawFlags_RoundCornersAll &
        ~(from_pilot ? ImDrawFlags_RoundCornersTopRight
                     : ImDrawFlags_RoundCornersTopLeft);
    ImU32 fill = glass(p);
    ImU32 border = rgba(seat, 0.30f);
    ImU32 words_colour = rgba(p.text);
    if (entry.overheard) {
      fill = rgba(p.sunken, 0.45f);
      border = rgba(p.border, p.border_alpha);
      words_colour = rgba(p.text_feed);
    } else if (from_pilot) {
      // The panel's sage wash would vanish over the sky; mixed into the glass.
      fill = rgba(blend(p.sunken, p.active, 0.21f), 0.77f);
      border = rgba(p.active, 0.26f);
    }
    draw->AddRectFilled(bmin, bmax, faded(fill, opacity), kBubbleRadius, corners);
    draw->AddRect(bmin, bmax, faded(border, opacity), kBubbleRadius, 1.0f,
                  corners);
    float ly = bmin.y + kBubblePadY + (kBubbleLine - css(kBubblePx)) * 0.5f;
    for (const std::string &part : lines) {
      text(draw, regular, css(kBubblePx), ImVec2(bmin.x + kBubblePadX, ly),
           words_colour, part, p, opacity);
      ly += kBubbleLine;
    }
    y += bubble_h;
    widest = std::max(widest, row_w);
  }

  finish(widest, y);
}


} // namespace

void draw_hud(gui::HudSession &session, HudViewState &state, const Typeface &face,
              const HudFrame &frame) {
  g = Frame{&face, &state};
  apply_scale(state.scale);
  build(session, frame.wall_ms, frame.collapsed);
  g = Frame{};
}

} // namespace zoal_atc::ui
