#include "panel_view.hpp"

#include "zoal_atc/gui/display_numbers.hpp"
#include "zoal_atc/gui/i18n.hpp"
#include "zoal_atc/tts/voice_catalogue.hpp"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "imgui_internal.h"

using zoal_atc::gui::tr;

namespace zoal_atc::ui {

namespace {

using gui::HudEntry;
using gui::HudTheme;
using gui::HudTone;
using gui::PanelSession;

constexpr float kPi = 3.14159265358979f;

// --- the palette: tokens.css, per theme ------------------------------------------

struct Palette {
  ImU32 glass, surface, raised, surface_comm, glass_card, glass_well;
  ImU32 border, border_strong;
  ImU32 text, text_dim, text_feed;
  ImU32 accent, on_accent, accent_container, on_accent_container;
  ImU32 tonal, on_tonal, outline;
  ImU32 active, warn, on_warn, warn_surface, danger;
  ImU32 pilot_bubble, pilot_border;
  ImU32 delivery, seat, tower;
  ImU32 shadow;
  // The swatch a theme card shows for itself, whatever theme is worn.
  unsigned swatch_bg, swatch_text, swatch_accent, swatch_active;
};

Palette graphite() {
  Palette p{};
  p.glass = rgba(0x19191b, 0.90f);
  p.surface = rgba(0x222224);
  p.raised = rgba(0x2d2d30);
  p.surface_comm = rgba(0xfff8f0, 0.07f);
  p.glass_card = rgba(0xfff8f0, 0.045f);
  p.glass_well = rgba(0x000000, 0.22f);
  p.border = rgba(0xfff8f0, 0.08f);
  p.border_strong = rgba(0xfff8f0, 0.15f);
  p.text = rgba(0xefebe5);
  p.text_dim = rgba(0xa6a099);
  p.text_feed = rgba(0xd8d2ca);
  p.accent = rgba(0xefb45c);
  p.on_accent = rgba(0x2e1f06);
  p.accent_container = rgba(0x3d3121);
  p.on_accent_container = rgba(0xf8dcb2);
  p.tonal = rgba(0x2c3529);
  p.on_tonal = rgba(0xd3ecca);
  p.outline = rgba(0x4a4845);
  p.active = rgba(0xa9d39f);
  p.warn = rgba(0xff9b6a);
  p.on_warn = rgba(0x2b1206);
  p.warn_surface = rgba(0x3a2419);
  p.danger = rgba(0xff8a7a);
  p.pilot_bubble = rgba(0xa9d39f, 0.13f);
  p.pilot_border = rgba(0xa9d39f, 0.26f);
  p.delivery = rgba(0xc4b3e6);
  p.seat = rgba(0xe8a989);
  p.tower = rgba(0x9fc4e8);
  p.shadow = rgba(0x000000, 0.45f);
  return p;
}

Palette daylight() {
  Palette p{};
  p.glass = rgba(0xf2eee7, 0.92f);
  p.surface = rgba(0xfbf8f3);
  p.raised = rgba(0xe8e2d8);
  p.surface_comm = rgba(0xffffff, 0.72f);
  p.glass_card = rgba(0xffffff, 0.55f);
  p.glass_well = rgba(0x463219, 0.06f);
  p.border = rgba(0x463219, 0.12f);
  p.border_strong = rgba(0x463219, 0.21f);
  p.text = rgba(0x27231e);
  p.text_dim = rgba(0x6b6358);
  p.text_feed = rgba(0x3d3731);
  p.accent = rgba(0xa35d08);
  p.on_accent = rgba(0xffffff);
  p.accent_container = rgba(0xf2dab4);
  p.on_accent_container = rgba(0x48290a);
  p.tonal = rgba(0xd6e9cf);
  p.on_tonal = rgba(0x12300f);
  p.outline = rgba(0xc6bdb0);
  p.active = rgba(0x3b7738);
  p.warn = rgba(0xc0561d);
  p.on_warn = rgba(0xffffff);
  p.warn_surface = rgba(0xfae2d3);
  p.danger = rgba(0xb93a2a);
  p.pilot_bubble = rgba(0x3b7738, 0.12f);
  p.pilot_border = rgba(0x3b7738, 0.28f);
  p.delivery = rgba(0x6d53a6);
  p.seat = rgba(0xad552a);
  p.tower = rgba(0x2d6a9b);
  p.shadow = rgba(0x463219, 0.22f);
  return p;
}

Palette night() {
  Palette p{};
  p.glass = rgba(0x0e0c0b, 0.92f);
  p.surface = rgba(0x161312);
  p.raised = rgba(0x1f1b18);
  p.surface_comm = rgba(0xffebd7, 0.05f);
  p.glass_card = rgba(0xffebd7, 0.035f);
  p.glass_well = rgba(0x000000, 0.30f);
  p.border = rgba(0xffebd7, 0.07f);
  p.border_strong = rgba(0xffebd7, 0.12f);
  p.text = rgba(0xc8b8a7);
  p.text_dim = rgba(0x85776a);
  p.text_feed = rgba(0xb4a493);
  p.accent = rgba(0xcc8748);
  p.on_accent = rgba(0x1e1004);
  p.accent_container = rgba(0x33241a);
  p.on_accent_container = rgba(0xe4c09d);
  p.tonal = rgba(0x1f271c);
  p.on_tonal = rgba(0xbfd4b6);
  p.outline = rgba(0x3b332d);
  p.active = rgba(0x8cab81);
  p.warn = rgba(0xd8844f);
  p.on_warn = rgba(0x1f0c03);
  p.warn_surface = rgba(0x2a1a10);
  p.danger = rgba(0xd4705f);
  p.pilot_bubble = rgba(0x8cab81, 0.11f);
  p.pilot_border = rgba(0x8cab81, 0.22f);
  p.delivery = rgba(0xa394c0);
  p.seat = rgba(0xc48b70);
  p.tower = rgba(0x8aa5c0);
  p.shadow = rgba(0x000000, 0.55f);
  return p;
}

const Palette &palette(HudTheme theme) {
  static const Palette kGraphite = graphite();
  static const Palette kDaylight = daylight();
  static const Palette kNight = night();
  switch (theme) {
  case HudTheme::daylight:
    return kDaylight;
  case HudTheme::night:
    return kNight;
  case HudTheme::graphite:
    break;
  }
  return kGraphite;
}

struct ThemeOption {
  HudTheme theme;
  const char *name;
  const char *description;
  unsigned bg, text, accent, active;
};

constexpr ThemeOption kThemes[] = {
    {HudTheme::graphite, "Graphite", "Warm dark glass. The default.", 0x19191b,
     0xefebe5, 0xefb45c, 0xa9d39f},
    {HudTheme::daylight, "Daylight", "Light glass for a bright cockpit.",
     0xf2eee7, 0x27231e, 0xa35d08, 0x3b7738},
    {HudTheme::night, "Night", "Dim and low-glare, for flying in the dark.",
     0x0e0c0b, 0xc8b8a7, 0xcc8748, 0x8cab81},
};

ImU32 seat_colour(const Palette &p, HudTone tone) {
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

// --- sizes, in boxels: the React panel's CSS px ----------------------------------

constexpr float kPadTop = 12.0f;
constexpr float kPadX = 14.0f;
constexpr float kPadBottom = 14.0f;
constexpr float kGap = 10.0f;
constexpr float kRadius = 10.0f;
constexpr float kRadiusLg = 14.0f;
constexpr float kButtonHeight = 34.0f;
constexpr float kInputHeight = 36.0f;
// From here Home's cards stand in one row.
constexpr float kHomeOneRow = 980.0f;
constexpr float kTileGap = 6.0f;
constexpr float kTileHeight = 80.0f;
constexpr float kLabelTracking = 0.07f;
constexpr float kStickSlack = 48.0f;
constexpr float kWindowRadius = 16.0f;

// One frame's drawing context.
struct Ui {
  const Typeface &face;
  const Palette &p;
  ImDrawList *draw;
  const PanelFrame &frame;

  float css(float px) const { return face.css(px); }

  void later(std::function<void()> action) const {
    if (frame.later != nullptr) {
      frame.later->push_back(std::move(action));
    } else {
      action();
    }
  }
};

float centred(float top, float box, float size) {
  return top + (box - size) * 0.5f;
}

// A path with its own radius at each corner: CSS can tuck one corner of a
// bubble in to 4px, which ImGui's all-or-nothing corner flags cannot.
void rounded_path(ImDrawList *draw, ImVec2 a, ImVec2 b, float tl, float tr,
                  float br, float bl) {
  auto corner = [&](ImVec2 centre, float r, float from, float to,
                    ImVec2 point) {
    if (r <= 0.0f) {
      draw->PathLineTo(point);
    } else {
      draw->PathArcTo(centre, r, from, to);
    }
  };
  corner(ImVec2(a.x + tl, a.y + tl), tl, kPi, 1.5f * kPi, a);
  corner(ImVec2(b.x - tr, a.y + tr), tr, 1.5f * kPi, 2.0f * kPi,
         ImVec2(b.x, a.y));
  corner(ImVec2(b.x - br, b.y - br), br, 0.0f, 0.5f * kPi, b);
  corner(ImVec2(a.x + bl, b.y - bl), bl, 0.5f * kPi, kPi, ImVec2(a.x, b.y));
}

void label_text(const Ui &ui, ImVec2 pos, const std::string &value,
                ImU32 colour, float px = 11.0f, float tracking = kLabelTracking,
                ImFont *font = nullptr) {
  tracked_text(ui.draw, ui.face, font ? font : ui.face.semibold, ui.css(px),
               pos, colour, upper(value), tracking);
}

float label_width(const Ui &ui, const std::string &value, float px = 11.0f,
                  float tracking = kLabelTracking, ImFont *font = nullptr) {
  return tracked_width(ui.face, font ? font : ui.face.semibold, ui.css(px),
                       upper(value), tracking);
}

// --- controls -----------------------------------------------------------------------

enum class Variant { filled, tonal, outlined, text, warn };

float button_width(const Ui &ui, const std::string &label, float px = 14.0f,
                   float pad = 16.0f) {
  return measure(ui.face.semibold, ui.css(px), label).x + pad * 2.0f;
}

// A Materialize button: a pill, a state layer when hovered, the M3 disabled
// treatment when it cannot be pressed.
bool button(const Ui &ui, const char *id, ImVec2 min, ImVec2 size,
            const std::string &label, Variant variant, bool enabled = true,
            float px = 14.0f) {
  ImGui::SetCursorScreenPos(min);
  ImGui::PushID(id);
  const bool pressed = ImGui::InvisibleButton("##b", size) && enabled;
  const bool hovered = enabled && ImGui::IsItemHovered();
  const bool held = enabled && ImGui::IsItemActive();
  ImGui::PopID();
  if (enabled && ImGui::IsItemHovered()) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
  }

  const ImVec2 max(min.x + size.x, min.y + size.y);
  const float r = size.y * 0.5f;
  const Palette &p = ui.p;
  ImU32 bg = 0;
  ImU32 fg = p.accent;
  ImU32 edge = 0;
  switch (variant) {
  case Variant::filled:
    bg = p.accent;
    fg = p.on_accent;
    break;
  case Variant::tonal:
    bg = p.tonal;
    fg = p.on_tonal;
    break;
  case Variant::outlined:
    edge = p.outline;
    fg = p.accent;
    break;
  case Variant::text:
    fg = p.accent;
    break;
  case Variant::warn:
    bg = p.warn;
    fg = p.on_warn;
    break;
  }
  if (!enabled) {
    // Material's disabled roles: 12% of the text colour behind 38% of it.
    bg = (variant == Variant::text || variant == Variant::outlined)
             ? 0
             : faded(p.text, 0.12f);
    edge = variant == Variant::outlined ? faded(p.text, 0.12f) : 0;
    fg = faded(p.text, 0.38f);
  }
  if (bg != 0) {
    ui.draw->AddRectFilled(min, max, bg, r);
  }
  if (hovered || held) {
    ui.draw->AddRectFilled(min, max, faded(fg, held ? 0.16f : 0.08f), r);
  }
  if (edge != 0) {
    ui.draw->AddRect(min, max, edge, r, 1.0f);
  }
  const float size_px = ui.css(px);
  const ImVec2 text_size = measure(ui.face.semibold, size_px, label);
  ui.draw->AddText(ui.face.semibold, size_px,
                   ImVec2(min.x + (size.x - text_size.x) * 0.5f,
                          centred(min.y, size.y, size_px)),
                   fg, label.c_str());
  return pressed;
}

struct FieldOptions {
  const char *hint = "";
  bool password = false;
  bool readout = false; // a frequency: tabular, in the accent
  bool enabled = true;
};

// A sunken pill entry field, the FMS scratchpad look. Returns true when Enter
// was pressed in it.
bool field(const Ui &ui, const char *id, ImVec2 min, ImVec2 size, char *buffer,
           std::size_t capacity, const FieldOptions &options) {
  const Palette &p = ui.p;
  const float px = ui.css(15.0f);
  const float pad_x = 14.0f;
  const ImVec2 max(min.x + size.x, min.y + size.y);
  const float r = size.y * 0.5f;

  ImGui::PushID(id);
  const ImGuiID input_id = ImGui::GetID("##f");
  const bool focused = ImGui::GetActiveID() == input_id;
  const float alpha = options.enabled ? 1.0f : 0.5f;
  ui.draw->AddRectFilled(min, max, faded(p.glass_well, alpha), r);
  if (focused) {
    // The focus ring: the accent edge with a soft halo, as the CSS had it.
    ui.draw->AddRect(ImVec2(min.x - 3.0f, min.y - 3.0f),
                     ImVec2(max.x + 3.0f, max.y + 3.0f),
                     faded(p.accent, 0.22f), r + 3.0f, 3.0f);
    ui.draw->AddRect(min, max, p.accent, r, 1.0f);
  } else {
    ui.draw->AddRect(min, max, faded(p.border_strong, alpha), r, 1.0f);
  }

  ImGui::PushFont(ui.face.regular, px);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                      ImVec2(0.0f, (size.y - px) * 0.5f));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, IM_COL32(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, IM_COL32(0, 0, 0, 0));
  ImGui::PushStyleColor(ImGuiCol_Text,
                        faded(options.readout ? p.accent : p.text, alpha));
  ImGui::PushStyleColor(ImGuiCol_TextDisabled, faded(p.text_dim, 0.7f * alpha));
  ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, faded(p.accent, 0.30f));
  ImGui::PushStyleColor(ImGuiCol_InputTextCursor, p.accent);
  ImGui::SetCursorScreenPos(ImVec2(min.x + pad_x, min.y));
  ImGui::SetNextItemWidth(size.x - pad_x * 2.0f);
  ImGuiInputTextFlags flags = ImGuiInputTextFlags_EnterReturnsTrue;
  if (options.password) {
    flags |= ImGuiInputTextFlags_Password;
  }
  if (!options.enabled) {
    ImGui::BeginDisabled();
  }
  const bool entered =
      ImGui::InputTextWithHint("##f", options.hint, buffer, capacity, flags);
  if (!options.enabled) {
    ImGui::EndDisabled();
  }
  ImGui::PopStyleColor(7);
  ImGui::PopStyleVar(2);
  ImGui::PopFont();
  ImGui::PopID();
  if (entered) {
    // Enter sends and gives the keyboard back to the sim: a pilot types a
    // transmission, not an essay, and their next key is probably a command.
    ImGui::ClearActiveID();
  }
  return entered;
}

std::string trimmed(const char *buffer) {
  std::string value(buffer);
  const auto first = value.find_first_not_of(" \t");
  if (first == std::string::npos) {
    return "";
  }
  const auto last = value.find_last_not_of(" \t");
  return value.substr(first, last - first + 1);
}

void set_buffer(char *buffer, std::size_t capacity, const std::string &value) {
  std::snprintf(buffer, capacity, "%s", value.c_str());
}

// Wrapped prose, held to a reading measure. Returns its height.
float paragraph(const Ui &ui, ImVec2 pos, float width, const std::string &value,
                ImU32 colour, float px = 14.0f, float line_height = 1.5f) {
  const float size = ui.css(px);
  const float line = px * line_height;
  float y = pos.y;
  for (const std::string &part :
       wrap_lines(ui.face.regular, size, value, width)) {
    ui.draw->AddText(ui.face.regular, size,
                     ImVec2(pos.x, centred(y, line, size)), colour,
                     part.c_str());
    y += line;
  }
  return y - pos.y;
}

float paragraph_height(const Ui &ui, float width, const std::string &value,
                       float px = 14.0f, float line_height = 1.5f) {
  return static_cast<float>(
             wrap_lines(ui.face.regular, ui.css(px), value, width).size()) *
         px * line_height;
}

// --- the mast -------------------------------------------------------------------------

constexpr float kMastHeight = 44.0f;

void status_chip(const Ui &ui, ImVec2 max_right, bool ready,
                 const std::string &value, float *out_left) {
  const Palette &p = ui.p;
  const float px = ui.css(12.0f);
  const float height = 26.0f;
  const float width =
      10.0f + 6.0f + 7.0f + measure(ui.face.semibold, px, value).x + 12.0f;
  const ImVec2 min(max_right.x - width, centred(max_right.y, kMastHeight, height));
  const ImVec2 max(max_right.x, min.y + height);
  ui.draw->AddRectFilled(min, max, p.glass_well, height * 0.5f);
  ui.draw->AddRect(min, max, ready ? p.border : faded(p.warn, 0.4f),
                   height * 0.5f, 1.0f);
  const ImU32 light = ready ? p.active : p.warn;
  const ImVec2 dot(min.x + 10.0f + 3.0f, min.y + height * 0.5f);
  ui.draw->AddCircleFilled(dot, 6.0f, faded(light, 0.18f));
  ui.draw->AddCircleFilled(dot, 3.0f, light);
  ui.draw->AddText(ui.face.semibold, px,
                   ImVec2(min.x + 10.0f + 6.0f + 7.0f, centred(min.y, height, px)),
                   ready ? p.text_feed : p.warn, value.c_str());
  *out_left = min.x;
}

// The round handle the HUD uses, so the two read as one instrument.
bool round_button(const Ui &ui, const char *id, ImVec2 centre, float diameter,
                  Icon which, ImU32 colour) {
  const ImVec2 min(centre.x - diameter * 0.5f, centre.y - diameter * 0.5f);
  ImGui::SetCursorScreenPos(min);
  const bool pressed = ImGui::InvisibleButton(id, ImVec2(diameter, diameter));
  const bool hovered = ImGui::IsItemHovered();
  if (hovered) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ui.draw->AddCircleFilled(centre, diameter * 0.5f, faded(colour, 0.16f));
  }
  ui.draw->AddCircle(centre, diameter * 0.5f, ui.p.border_strong, 0, 1.0f);
  const float size = diameter * 0.5f;
  icon(ui.draw, which, ImVec2(centre.x - size * 0.5f, centre.y - size * 0.5f),
       size, colour);
  return pressed;
}

void mast(const Ui &ui, PanelSession &session, ImVec2 min, float width,
          PanelViewResult &result) {
  const Palette &p = ui.p;
  // The close handle, then the console's verdict, from the right.
  const float right = min.x + width;
  const float close_d = 30.0f;
  if (round_button(ui, "close", ImVec2(right - close_d * 0.5f, min.y + kMastHeight * 0.5f),
                   close_d, Icon::close, p.text_dim)) {
    result.close = true;
  }
  float chip_left = 0.0f;
  status_chip(ui, ImVec2(right - close_d - 10.0f, min.y), session.reachable(),
              tr("Console ") + gui::describe_link(session.link()), &chip_left);

  const float eyebrow_px = 11.0f;
  const float title_px = 20.0f;
  const float eyebrow_box = eyebrow_px * 1.4f;
  const float title_box = title_px * 1.2f;
  const float top = centred(min.y, kMastHeight, eyebrow_box + 1.0f + title_box);
  label_text(ui, ImVec2(min.x + 4.0f, centred(top, eyebrow_box, ui.css(eyebrow_px))),
             "zoal-atc " + ui.frame.version, p.text_dim);
  const float ty = top + eyebrow_box + 1.0f;
  // A bezel caption, not a landing page's headline.
  tracked_text(ui.draw, ui.face, ui.face.bold, ui.css(title_px),
               ImVec2(min.x + 4.0f, centred(ty, title_box, ui.css(title_px))),
               p.text, tr("Radio Panel"), -0.01f);
}

// --- tabs: a segmented control -----------------------------------------------------------

constexpr float kTabsHeight = 36.0f;

void tabs(const Ui &ui, PanelViewState &state, ImVec2 min) {
  const Palette &p = ui.p;
  const char *labels[] = {tr("Home"), tr("Traffic"), tr("Logbook"), tr("Settings")};
  constexpr int kTabs = 4;
  const float px = ui.css(13.0f);
  float width = 3.0f * 2.0f + 2.0f * (kTabs - 1);
  float widths[kTabs];
  for (int i = 0; i < kTabs; ++i) {
    widths[i] = measure(ui.face.semibold, px, labels[i]).x + 32.0f;
    width += widths[i];
  }
  const ImVec2 max(min.x + width, min.y + kTabsHeight);
  ui.draw->AddRectFilled(min, max, p.glass_well, kTabsHeight * 0.5f);
  ui.draw->AddRect(min, max, p.border, kTabsHeight * 0.5f, 1.0f);
  float x = min.x + 4.0f;
  for (int i = 0; i < kTabs; ++i) {
    const ImVec2 bmin(x, min.y + 4.0f);
    const ImVec2 bsize(widths[i], kTabsHeight - 8.0f);
    const ImVec2 bmax(bmin.x + bsize.x, bmin.y + bsize.y);
    ImGui::SetCursorScreenPos(bmin);
    ImGui::PushID(i);
    if (ImGui::InvisibleButton("tab", bsize)) {
      state.tab = i;
      state.open_flight.reset();  // the tab again is the way back
    }
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    const bool selected = state.tab == i;
    ImU32 fg = p.text_dim;
    if (selected) {
      ui.draw->AddRectFilled(bmin, bmax, p.accent_container, bsize.y * 0.5f);
      fg = p.on_accent_container;
    } else if (hovered) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      ui.draw->AddRectFilled(bmin, bmax, faded(p.accent, 0.08f), bsize.y * 0.5f);
      fg = p.text;
    }
    const float tw = measure(ui.face.semibold, px, labels[i]).x;
    ui.draw->AddText(ui.face.semibold, px,
                     ImVec2(bmin.x + (bsize.x - tw) * 0.5f, centred(bmin.y, bsize.y, px)),
                     fg, labels[i]);
    x += widths[i] + 2.0f;
  }
}

// How wide a segmented chooser of these labels is, which is what the row above
// needs to know before it can place anything beside one.
float segmented_width(const Ui &ui, const std::vector<std::string> &labels) {
  const float px = ui.css(12.0f);
  float width = 6.0f + 2.0f * static_cast<float>(labels.size() - 1);
  for (const std::string &label : labels) {
    width += measure(ui.face.semibold, px, label).x + 24.0f;
  }
  return width;
}

// A segmented chooser starting at `left`. Returns which is chosen.
int segmented_at(const Ui &ui, const char *id, float left, float y,
                 const std::vector<std::string> &labels, int selected, float *out_width) {
  const Palette &p = ui.p;
  const float px = ui.css(12.0f);
  const float height = 28.0f;
  const float width = segmented_width(ui, labels);
  const ImVec2 min(left, y);
  const ImVec2 max(left + width, y + height);
  ui.draw->AddRectFilled(min, max, p.glass_well, height * 0.5f);
  ui.draw->AddRect(min, max, p.border, height * 0.5f, 1.0f);
  int chosen = selected;
  float x = min.x + 3.0f;
  for (int i = 0; i < static_cast<int>(labels.size()); ++i) {
    const std::string &label = labels[static_cast<std::size_t>(i)];
    const float tw = measure(ui.face.semibold, px, label).x;
    const ImVec2 bmin(x, y + 3.0f);
    const ImVec2 bsize(tw + 24.0f, height - 6.0f);
    const ImVec2 bmax(bmin.x + bsize.x, bmin.y + bsize.y);
    ImGui::SetCursorScreenPos(bmin);
    ImGui::PushID(i);
    if (ImGui::InvisibleButton(id, bsize)) {
      chosen = i;
    }
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    ImU32 fg = p.text_dim;
    if (i == selected) {
      ui.draw->AddRectFilled(bmin, bmax, p.accent_container, bsize.y * 0.5f);
      fg = p.on_accent_container;
    } else if (hovered) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      ui.draw->AddRectFilled(bmin, bmax, faded(p.accent, 0.08f), bsize.y * 0.5f);
      fg = p.text;
    }
    ui.draw->AddText(ui.face.semibold, px, ImVec2(bmin.x + 12.0f, centred(bmin.y, bsize.y, px)),
                     fg, label.c_str());
    x += bsize.x + 2.0f;
  }
  if (out_width != nullptr) {
    *out_width = width;
  }
  return chosen;
}

// A segmented chooser, the tabs' look at a smaller size, ending at `right`.
// Returns which is chosen.
int segmented(const Ui &ui, const char *id, float right, float y,
              const std::vector<std::string> &labels, int selected, float *out_width) {
  return segmented_at(ui, id, right - segmented_width(ui, labels), y, labels, selected,
                      out_width);
}

// --- the stale banner: a caution annunciator -------------------------------------------

float banner_height() { return 13.0f * 1.4f + 14.0f; }

void banner(const Ui &ui, ImVec2 min, float width, const std::string &message) {
  const Palette &p = ui.p;
  const ImVec2 max(min.x + width, min.y + banner_height());
  ui.draw->AddRectFilled(min, max, p.warn_surface, kRadius);
  ui.draw->AddRect(min, max, faded(p.warn, 0.4f), kRadius, 1.0f);
  const float icon_size = 14.0f;
  icon(ui.draw, Icon::warn, ImVec2(min.x + 10.0f, centred(min.y, max.y - min.y, icon_size)),
       icon_size, p.warn);
  tracked_text(ui.draw, ui.face, ui.face.semibold, ui.css(13.0f),
               ImVec2(min.x + 10.0f + icon_size + 8.0f,
                      centred(min.y, max.y - min.y, ui.css(13.0f))),
               p.warn, message, 0.02f);
}

// --- Home ---------------------------------------------------------------------------------

struct TileAction {
  std::string label;
  bool enabled = true;
  std::function<void()> run;
  Variant variant = Variant::text;
};

void card(const Ui &ui, ImVec2 min, ImVec2 max) {
  ui.draw->AddRectFilled(min, max, ui.p.glass_card, kRadiusLg);
  ui.draw->AddRect(min, max, ui.p.border, kRadiusLg, 1.0f);
}

// A label, a value and a detail, on whatever card they stand.
void tile(const Ui &ui, const char *id, ImVec2 min, ImVec2 size,
          const std::string &label, const std::string &value,
          const std::string &detail, bool dim, const TileAction *action) {
  const Palette &p = ui.p;
  const ImVec2 max(min.x + size.x, min.y + size.y);
  const float inner = size.x - 24.0f;

  const float label_box = 16.0f;
  float y = min.y + 9.0f;
  label_text(ui, ImVec2(min.x + 12.0f, centred(y, label_box, ui.css(11.0f))),
             label, p.text_dim);
  if (action != nullptr) {
    // The one obvious thing to do with a readout, on its label line so it
    // costs no height.
    const float bw = button_width(ui, action->label, 12.0f, 8.0f);
    const ImVec2 bmin(max.x - 6.0f - bw, y - 2.0f);
    if (button(ui, id, bmin, ImVec2(bw, 20.0f), action->label, action->variant,
               action->enabled, 12.0f)) {
      ui.later(action->run);
    }
  }
  y += label_box + 3.0f;

  const float value_px = ui.css(19.0f);
  const float value_box = 19.0f * 1.35f;
  ui.draw->AddText(ui.face.semibold, value_px,
                   ImVec2(min.x + 12.0f, centred(y, value_box, value_px)),
                   faded(p.text, dim ? 0.45f : 1.0f),
                   fit(ui.face.semibold, value_px, value, inner).c_str());
  y += value_box + 3.0f;
  if (!detail.empty()) {
    const float detail_px = ui.css(12.0f);
    ui.draw->AddText(ui.face.regular, detail_px,
                     ImVec2(min.x + 12.0f, centred(y, 12.0f * 1.4f, detail_px)),
                     p.text_dim,
                     fit(ui.face.regular, detail_px, detail, inner).c_str());
  }
}

struct Bubble {
  std::vector<std::string> lines;
  std::string speaker;
  std::string tag;
  float width = 0.0f;  // the bubble
  float row = 0.0f;    // the bubble or its label, whichever is wider
  float height = 0.0f; // label, gap and bubble
};

constexpr float kBubblePadX = 13.0f;
constexpr float kBubblePadY = 8.0f;
constexpr float kBubblePx = 15.0f;
constexpr float kBubbleLine = 15.0f * 1.45f;
constexpr float kSpeakerBox = 16.0f;
constexpr float kSpeakerGap = 3.0f;

Bubble measure_bubble(const Ui &ui, const HudEntry &entry,
                      const std::string &own_callsign, float max_width) {
  Bubble b;
  b.speaker = upper(tr(gui::hud_speaker(entry, own_callsign)));
  if (entry.overheard) {
    b.tag = upper(entry.addressed_to.empty() ? "overheard"
                                             : tr("to ") + entry.addressed_to);
  }
  const float px = ui.css(kBubblePx);
  b.lines = wrap_lines(ui.face.regular, px, gui::display_numbers(entry.text),
                       max_width - kBubblePadX * 2.0f);
  float words = 0.0f;
  for (const std::string &line : b.lines) {
    words = std::max(words, measure(ui.face.regular, px, line).x);
  }
  b.width = std::min(max_width, std::ceil(words) + kBubblePadX * 2.0f);
  float label = label_width(ui, b.speaker, 11.0f, kLabelTracking, ui.face.bold) + 8.0f;
  if (!b.tag.empty()) {
    label += 6.0f + label_width(ui, b.tag, 10.0f, 0.06f, ui.face.bold) + 14.0f;
  }
  b.row = std::max(b.width, label);
  b.height = kSpeakerBox + kSpeakerGap +
             kBubbleLine * static_cast<float>(b.lines.size()) +
             kBubblePadY * 2.0f;
  return b;
}

// One transmission, as a chat bubble: who spoke is carried by side, by colour
// and by a name above it -- three cues, because this is read at a glance.
// The HUD draws the same bubble (hud_window.cpp); one radio, one look.
void bubble(const Ui &ui, const HudEntry &entry, const Bubble &b, float left,
            float right, float y) {
  const Palette &p = ui.p;
  const bool from_pilot = entry.kind != "atc";
  const ImU32 seat = seat_colour(p, gui::hud_tone(entry));

  // The speaker, on the bubble's own side.
  float label_w = label_width(ui, b.speaker, 11.0f, kLabelTracking, ui.face.bold);
  float tag_w = 0.0f;
  if (!b.tag.empty()) {
    tag_w = label_width(ui, b.tag, 10.0f, 0.06f, ui.face.bold) + 14.0f;
  }
  const float whole = label_w + (tag_w > 0.0f ? 6.0f + tag_w : 0.0f);
  float x = from_pilot ? right - 4.0f - whole : left + 4.0f;
  label_text(ui, ImVec2(x, centred(y, kSpeakerBox, ui.css(11.0f))), b.speaker,
             seat, 11.0f, kLabelTracking, ui.face.bold);
  if (tag_w > 0.0f) {
    x += label_w + 6.0f;
    const ImVec2 tmin(x, y);
    const ImVec2 tmax(x + tag_w, y + kSpeakerBox);
    ui.draw->AddRectFilled(tmin, tmax, p.raised, kSpeakerBox * 0.5f);
    label_text(ui, ImVec2(x + 7.0f, centred(y, kSpeakerBox, ui.css(10.0f))),
               b.tag, p.text_dim, 10.0f, 0.06f, ui.face.bold);
  }
  y += kSpeakerBox + kSpeakerGap;

  const float bx = from_pilot ? right - b.width : left;
  const ImVec2 bmin(bx, y);
  const ImVec2 bmax(bx + b.width, y + b.height - kSpeakerBox - kSpeakerGap);
  // The speaker's corner tucked in.
  const float tl = from_pilot ? kRadiusLg : 4.0f;
  const float tr = from_pilot ? 4.0f : kRadiusLg;
  ImU32 fill = p.surface_comm;
  ImU32 edge = mix(seat & ~IM_COL32_A_MASK, seat, 0.30f);
  ImU32 words = p.text;
  if (entry.overheard) {
    // Another aircraft's clearance must not read as this cockpit's, or a
    // routing bug looks like normal operation.
    fill = 0;
    words = p.text_feed;
  } else if (from_pilot) {
    fill = p.pilot_bubble;
    edge = p.pilot_border;
  }
  if (fill != 0) {
    rounded_path(ui.draw, bmin, bmax, tl, tr, kRadiusLg, kRadiusLg);
    ui.draw->PathFillConvex(fill);
  }
  if (entry.overheard) {
    const ImDrawFlags corners =
        ImDrawFlags_RoundCornersAll &
        ~(from_pilot ? ImDrawFlags_RoundCornersTopRight
                     : ImDrawFlags_RoundCornersTopLeft);
    dashed_rect(ui.draw, bmin, bmax, p.border_strong, kRadiusLg, corners);
  } else {
    rounded_path(ui.draw, ImVec2(bmin.x + 0.5f, bmin.y + 0.5f),
                 ImVec2(bmax.x - 0.5f, bmax.y - 0.5f), tl, tr, kRadiusLg,
                 kRadiusLg);
    ui.draw->PathStroke(edge, 1.0f, ImDrawFlags_Closed);
  }
  const float px = ui.css(kBubblePx);
  float ly = bmin.y + kBubblePadY;
  for (const std::string &line : b.lines) {
    ui.draw->AddText(ui.face.regular, px,
                     ImVec2(bmin.x + kBubblePadX, centred(ly, kBubbleLine, px)),
                     words, line.c_str());
    ly += kBubbleLine;
  }
}

void comm_log(const Ui &ui, PanelSession &session, PanelViewState &state,
              ImVec2 min, ImVec2 size) {
  const Palette &p = ui.p;
  const auto &all_entries = session.comm();
  // "Only me and ATC": drop the party line, the other aircraft's calls and the
  // replies addressed to them.
  std::vector<HudEntry> own_entries;
  if (session.radio_own_only()) {
    for (const HudEntry &entry : all_entries) {
      if (!entry.overheard) {
        own_entries.push_back(entry);
      }
    }
  }
  const auto &entries = session.radio_own_only() ? own_entries : all_entries;

  // New lines: follow them if the pilot is at the bottom, count them if not.
  bool follow = false;
  if (session.comm_revision() != state.comm_revision) {
    if (state.stick) {
      follow = true;
      state.pending_below = 0;
    } else if (entries.size() > state.comm_count) {
      state.pending_below += static_cast<int>(entries.size() - state.comm_count);
    } else {
      state.pending_below += 1;
    }
    state.comm_revision = session.comm_revision();
    state.comm_count = entries.size();
  }
  if (session.radio_own_only() != state.own_only_drawn) {
    // The list changed under the reader: show the newest again.
    state.own_only_drawn = session.radio_own_only();
    state.comm_count = entries.size();
    state.pending_below = 0;
    state.stick = true;
    follow = true;
  }
  if (state.jump) {
    state.jump = false;
    state.stick = true;
    state.pending_below = 0;
    follow = true;
  }

  ImGui::SetCursorScreenPos(min);
  ImGui::BeginChild("log", size, ImGuiChildFlags_None,
                    ImGuiWindowFlags_NoBackground);
  ImDrawList *draw = ImGui::GetWindowDrawList();
  Ui inner{ui.face, ui.p, draw, ui.frame};

  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x;
  if (entries.empty()) {
    // An empty radio says what fills it, rather than nothing at all.
    const std::string first = tr("No transmissions yet");
    const std::string second =
        tr("Hold push-to-talk, or type a transmission below.");
    const float fp = ui.css(15.0f);
    const float sp = ui.css(13.0f);
    const float cy = origin.y + size.y * 0.5f - 22.0f;
    const float fw = measure(ui.face.semibold, fp, first).x;
    const float sw = measure(ui.face.regular, sp, second).x;
    draw->AddText(ui.face.semibold, fp,
                  ImVec2(origin.x + (width - fw) * 0.5f, cy), p.text_feed,
                  first.c_str());
    draw->AddText(ui.face.regular, sp,
                  ImVec2(origin.x + (width - sw) * 0.5f, cy + 24.0f),
                  p.text_dim, second.c_str());
    ImGui::Dummy(ImVec2(width, 1.0f));
  } else {
    const float max_width = std::floor(width * 0.82f);
    float y = origin.y + 2.0f;
    const float left = origin.x + 2.0f;
    const float right = origin.x + width - 2.0f;
    for (const HudEntry &entry : entries) {
      const Bubble b = measure_bubble(inner, entry, session.callsign(), max_width);
      // Only what is on screen is drawn; the rest only takes its height.
      const float top = ImGui::GetWindowPos().y;
      const float bottom = top + ImGui::GetWindowHeight();
      if (y + b.height >= top && y <= bottom) {
        bubble(inner, entry, b, left, right, y);
      }
      y += b.height + 10.0f;
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width, y - origin.y - 10.0f + 2.0f));
  }

  const float scroll = ImGui::GetScrollY();
  const float max_scroll = ImGui::GetScrollMaxY();
  if (follow) {
    ImGui::SetScrollHereY(1.0f);
  } else if (ImGui::IsWindowHovered() || ImGui::IsWindowFocused()) {
    state.stick = max_scroll - scroll <= kStickSlack;
    if (state.stick) {
      state.pending_below = 0;
    }
  }
  ImGui::EndChild();

  // Reading back through the log must not mean missing the call that just
  // came in.
  if (state.pending_below > 0) {
    const std::string label = state.pending_below == 1
                                  ? tr("1 new transmission")
                                  : std::to_string(state.pending_below) +
                                        tr(" new transmissions");
    const float bw = button_width(ui, label, 13.0f, 14.0f) + 18.0f;
    const ImVec2 bmin(min.x + size.x - 12.0f - bw, min.y + size.y - 10.0f - 30.0f);
    ui.draw->AddRectFilled(ImVec2(bmin.x, bmin.y + 2.0f),
                           ImVec2(bmin.x + bw, bmin.y + 32.0f), p.shadow, 15.0f);
    if (button(ui, "jump", bmin, ImVec2(bw, 30.0f), label + "    ",
               Variant::filled, true, 13.0f)) {
      state.jump = true;
    }
    icon(ui.draw, Icon::arrow_down,
         ImVec2(bmin.x + bw - 14.0f - 12.0f, bmin.y + 9.0f), 12.0f, p.on_accent);
  }
}

// --- the logbook's figures --------------------------------------------------------------

const gui::LogbookStats &figures(const Ui &ui) {
  static const gui::LogbookStats kNone;
  return ui.frame.logbook != nullptr ? *ui.frame.logbook : kNone;
}

std::string count_flights(std::size_t n) {
  return n == 0   ? tr("No flights yet")
         : n == 1 ? tr("1 flight")
                  : gui::format_thousands(static_cast<double>(n)) + tr(" flights");
}

std::string month_name(int month) {
  static const char *const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  return month >= 1 && month <= 12 ? tr(kMonths[month - 1]) : "";
}

// "22 Nov 2026", or the file's own words for a date that is not one.
std::string date_name(const std::string &iso) {
  if (iso.size() != 10 || iso[4] != '-' || iso[7] != '-') {
    return iso;
  }
  return std::to_string(std::atoi(iso.c_str() + 8)) + " " +
         month_name(std::atoi(iso.c_str() + 5)) + " " + iso.substr(0, 4);
}

std::string route_name(const gui::LoggedFlight &flight) {
  return (flight.from.empty() ? gui::kUnknown : flight.from) + " \xE2\x86\x92 " +
         (flight.to.empty() ? gui::kUnknown : flight.to);
}

// A column from the baseline, its top corners eased.
void column(ImDrawList *draw, float x, float width, float base, float height, ImU32 colour) {
  if (height <= 0.0f) {
    return;
  }
  draw->AddRectFilled(ImVec2(x, base - height), ImVec2(x + width, base), colour,
                      std::min({4.0f, width * 0.5f, height}), ImDrawFlags_RoundCornersTop);
}

std::uint64_t most_minutes(const std::vector<gui::FlightBar> &bars) {
  std::uint64_t most = 0;
  for (const gui::FlightBar &bar : bars) {
    most = std::max(most, bar.minutes);
  }
  return most;
}

// The shape of the last 30 days in a corner: no axis, the Logbook tab has that.
void sparkline(const Ui &ui, const std::vector<gui::FlightBar> &bars, ImVec2 min, ImVec2 max) {
  const std::uint64_t most = most_minutes(bars);
  if (bars.empty()) {
    return;
  }
  const float slot = (max.x - min.x) / static_cast<float>(bars.size());
  const float width = std::max(1.5f, slot - 2.0f);
  for (std::size_t i = 0; i < bars.size(); ++i) {
    const float x = min.x + slot * static_cast<float>(i);
    ui.draw->AddRectFilled(ImVec2(x, max.y - 1.0f), ImVec2(x + width, max.y),
                           ui.p.border_strong);
    if (bars[i].minutes > 0) {
      const float share = static_cast<float>(bars[i].minutes) / static_cast<float>(most);
      column(ui.draw, x, width, max.y, std::max(2.0f, share * (max.y - min.y)), ui.p.accent);
    }
  }
}

// A card that opens the Logbook tab.
void logbook_tile(const Ui &ui, PanelViewState &state, const char *id, ImVec2 min, ImVec2 size,
                  const std::string &label, const std::string &value,
                  const std::string &detail) {
  const ImVec2 max(min.x + size.x, min.y + size.y);
  card(ui, min, max);
  ImGui::SetCursorScreenPos(min);
  if (ImGui::InvisibleButton(id, size)) {
    state.tab = kLogbookTab;
    state.open_flight.reset();
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ui.draw->AddRectFilled(min, max, faded(ui.p.accent, 0.06f), kRadiusLg);
  }
  tile(ui, id, min, size, label, value, detail, false, nullptr);
}

// Home's top: the flight and its plan on one card, then what the logbook says.
// One row, or the flight above its figures in a narrow window. Returns its height.
float home_cards(const Ui &ui, PanelSession &session, PanelViewState &state, ImVec2 min,
                 float width) {
  const Palette &p = ui.p;
  const std::uint64_t steady = ui.frame.steady_ms;
  const std::int64_t wall = ui.frame.wall_ms;
  const bool dim = !session.reachable();
  const bool busy = session.home().busy();
  const bool one_row = width >= kHomeOneRow;
  const float unit = one_row ? (width - kTileGap * 3.0f) / 5.0f : (width - kTileGap * 2.0f) / 3.0f;

  // ---- the flight ----
  const ImVec2 flight_size(one_row ? unit * 2.0f : width, kTileHeight);
  const ImVec2 flight_max(min.x + flight_size.x, min.y + kTileHeight);
  card(ui, min, flight_max);
  // Armed is a warning colour: the next press throws a clearance away.
  const TileAction new_flight{session.armed() ? tr("Confirm") : tr("New flight"), !busy,
                              [&session, steady, wall] { session.press_new_flight(steady, wall); },
                              session.armed() ? Variant::warn : Variant::text};
  const auto &plan = session.plan();
  const TileAction import{plan.has_value() && plan->has_plan ? tr("Reload") : "SimBrief", !busy,
                          [&session, steady] { session.import_plan(steady); }};
  const float left = std::floor(flight_size.x * 0.42f);
  tile(ui, "flight", min, ImVec2(left, kTileHeight), tr("Flight"),
       session.callsign().empty() ? tr("waiting") : session.callsign(), session.lifecycle(), dim,
       &new_flight);
  ui.draw->AddLine(ImVec2(min.x + left, min.y + 12.0f),
                   ImVec2(min.x + left, flight_max.y - 12.0f), p.border_strong, 1.0f);
  tile(ui, "plan", ImVec2(min.x + left, min.y), ImVec2(flight_size.x - left, kTileHeight),
       tr("Filed plan"), gui::format_plan_route(plan), gui::format_plan_detail(plan), dim,
       &import);

  // ---- the logbook ----
  const gui::LogbookStats &stats = figures(ui);
  const float y = one_row ? min.y : min.y + kTileHeight + kTileGap;
  float x = one_row ? flight_max.x + kTileGap : min.x;
  const ImVec2 size(unit, kTileHeight);
  const std::string hours = gui::format_hours(stats.recent.block_minutes);
  logbook_tile(ui, state, "recent", ImVec2(x, y), size, tr("Last 30 days"), hours,
               stats.recent.flights == 0 ? tr("No flights") : count_flights(stats.recent.flights));
  const float spark_left =
      x + 12.0f + measure(ui.face.semibold, ui.css(19.0f), hours).x + 20.0f;
  sparkline(ui, stats.recent_days, ImVec2(std::max(spark_left, x + unit - 12.0f - 120.0f), y + 32.0f),
            ImVec2(x + unit - 12.0f, y + kTileHeight - 14.0f));
  x += unit + kTileGap;

  std::string detail = count_flights(stats.career.flights);
  if (stats.career.landings > 0) {
    detail += " \xC2\xB7 " + gui::format_thousands(stats.career.landings) + tr(" landings");
  }
  logbook_tile(ui, state, "career", ImVec2(x, y), size, tr("Total time"),
               gui::format_hours(stats.career.block_minutes), detail);
  x += unit + kTileGap;

  std::string last_route = gui::kUnknown;
  std::string last_detail = tr("No flights yet");
  if (stats.last) {
    last_route = route_name(*stats.last);
    last_detail = gui::format_hours(stats.last->block_minutes);
    if (!stats.last->aircraft_type.empty()) {
      last_detail += " \xC2\xB7 " + stats.last->aircraft_type;
    }
    last_detail += " \xC2\xB7 " + date_name(stats.last->date);
  }
  logbook_tile(ui, state, "last", ImVec2(x, y), size, tr("Last flight"), last_route, last_detail);
  return one_row ? kTileHeight : kTileHeight * 2.0f + kTileGap;
}

void home(const Ui &ui, PanelSession &session, PanelViewState &state,
          ImVec2 min, ImVec2 max) {
  const Palette &p = ui.p;
  const float width = max.x - min.x;
  const std::uint64_t steady = ui.frame.steady_ms;
  const bool busy = session.home().busy();
  const float y = min.y + home_cards(ui, session, state, min, width) + kGap;

  // ---- the radio: everything the cards leave ----
  const ImVec2 cmin(min.x, y);
  const ImVec2 cmax(max.x, max.y);
  ui.draw->AddRectFilled(cmin, cmax, p.glass_card, kRadiusLg);
  ui.draw->AddRect(cmin, cmax, p.border, kRadiusLg, 1.0f);
  const float ix = cmin.x + 12.0f;
  const float iw = cmax.x - cmin.x - 24.0f;
  float cy = cmin.y + 10.0f;

  const float head = 16.0f;
  label_text(ui, ImVec2(ix + 2.0f, centred(cy, head, ui.css(11.0f))), tr("Radio"),
             p.text_dim);
  // The receive light, beside the radio's name.
  const ImU32 led = session.reachable() ? p.active : p.warn;
  const ImVec2 led_at(ix + 2.0f + label_width(ui, tr("Radio")) + 10.0f, cy + head * 0.5f);
  ui.draw->AddCircleFilled(led_at, 7.0f, faded(led, 0.15f));
  ui.draw->AddCircleFilled(led_at, 4.0f, led);
  const std::string dropped = gui::format_dropped_events(session.link().dropped_events);
  if (!dropped.empty()) {
    const float dw = label_width(ui, dropped);
    label_text(ui, ImVec2(ix + iw - 2.0f - dw, centred(cy, head, ui.css(11.0f))),
               dropped, p.text_dim);
  }
  cy += head + 8.0f;
  ui.draw->AddLine(ImVec2(ix, cy), ImVec2(ix + iw, cy), p.border, 1.0f);
  cy += 8.0f;

  const std::string &error = session.home().error;
  const float error_h = error.empty() ? 0.0f : paragraph_height(ui, iw, error) + 8.0f;
  const float composer_h = 1.0f + 8.0f + kInputHeight;
  const float log_bottom = cmax.y - 12.0f - composer_h - 8.0f - error_h;
  comm_log(ui, session, state, ImVec2(ix, cy),
           ImVec2(iw, std::max(40.0f, log_bottom - cy)));

  float by = log_bottom + 8.0f;
  if (!error.empty()) {
    paragraph(ui, ImVec2(ix, by), iw, error, p.danger);
    by += error_h;
  }

  // ---- the composer: docked to the log, as a chat's input is ----
  ui.draw->AddLine(ImVec2(ix, by), ImVec2(ix + iw, by), p.border, 1.0f);
  by += 1.0f + 8.0f;
  const float tune_w = button_width(ui, tr("Tune"));
  const float send_w = button_width(ui, tr("Send"));
  const float bdy = (kInputHeight - kButtonHeight) * 0.5f;
  float x = ix;

  // Tuning is a radio action, so it lives with the radio. Narrow: a frequency
  // is six characters and a transmission is a sentence.
  bool tune = field(ui, "tune", ImVec2(x, by), ImVec2(110.0f, kInputHeight),
                    state.tune, sizeof(state.tune), {"118.800", false, true});
  x += 110.0f + 6.0f;
  tune |= button(ui, "tune_button", ImVec2(x, by + bdy),
                 ImVec2(tune_w, kButtonHeight), tr("Tune"), Variant::tonal, !busy);
  x += tune_w + 12.0f;
  if (tune && !busy) {
    const std::string value = trimmed(state.tune);
    if (!value.empty()) {
      ui.later([&session, value, steady] { session.tune(value, steady); });
      state.tune[0] = '\0';
    }
  }

  const float say_w = std::max(120.0f, ix + iw - x - 6.0f - send_w);
  bool send = field(ui, "say", ImVec2(x, by), ImVec2(say_w, kInputHeight),
                    state.say, sizeof(state.say),
                    {tr("Type a transmission\xE2\x80\xA6")});
  // Shut while the cockpit is still saying something on the channel: a typed
  // call is keying up, and the line waits in the box (x-z7a/atc#1143).
  const bool clear = session.may_key_up();
  send |= button(ui, "send", ImVec2(x + say_w + 6.0f, by + bdy),
                 ImVec2(send_w, kButtonHeight), tr("Send"), Variant::filled, !busy && clear);
  if (send && !busy && clear) {
    const std::string value = trimmed(state.say);
    if (!value.empty()) {
      ui.later([&session, value, steady] { session.transmit(value, steady); });
      state.say[0] = '\0';
    }
  }
}

// --- Traffic ------------------------------------------------------------------------------
//
// The aircraft this plugin draws for the console, nearest first: tap one to
// track it (its label turns cyan in the sim and it is pinned in the card
// above the list), and follow it to chase it with the outside camera.

constexpr float kTrafficRow = 32.0f;
constexpr float kTrafficHead = 22.0f;

void run_track(const Ui &ui, const std::string &id) {
  const TrafficActions *actions = ui.frame.traffic_actions;
  if (actions != nullptr && actions->track) {
    ui.later([actions, id] { actions->track(id); });
  }
}

void run_follow(const Ui &ui, const std::string &id) {
  const TrafficActions *actions = ui.frame.traffic_actions;
  if (actions != nullptr && actions->follow) {
    ui.later([actions, id] { actions->follow(id); });
  }
}

// The filter's chooser. Returns its width.
float traffic_filters(const Ui &ui, PanelViewState &state, float right, float y) {
  const gui::TrafficFilter filters[] = {gui::TrafficFilter::all, gui::TrafficFilter::pilots,
                                        gui::TrafficFilter::ai};
  const int selected = static_cast<int>(
      std::find(std::begin(filters), std::end(filters), state.traffic_filter) -
      std::begin(filters));
  float width = 0.0f;
  state.traffic_filter = filters[segmented(ui, "traffic_filter", right, y,
                                           {tr("All"), tr("Pilots"), tr("AI")}, selected, &width)];
  return width;
}

ImU32 trend_colour(const Palette &p, int trend) {
  return trend > 0 ? p.active : (trend < 0 ? p.warn : p.text_dim);
}

// A person or the console's AI: the dot before every callsign.
ImU32 kind_colour(const Palette &p, bool pilot) { return pilot ? p.active : p.accent; }

// The tracked aircraft, live, with the camera's controls.
float tracking_card(const Ui &ui, const gui::TrafficPanel &traffic,
                    const gui::TrafficPanelRow &row, ImVec2 min, float width) {
  const Palette &p = ui.p;
  const float height = 104.0f;
  const ImVec2 max(min.x + width, min.y + height);
  ui.draw->AddRectFilled(min, max, p.glass_card, kRadiusLg);
  ui.draw->AddRect(min, max, row.followed ? p.accent : p.border_strong, kRadiusLg,
                   row.followed ? 2.0f : 1.0f);

  const float x = min.x + 14.0f;
  float y = min.y + 10.0f;
  const std::string eyebrow = row.followed ? tr("Following") : tr("Tracking");
  label_text(ui, ImVec2(x, centred(y, 16.0f, ui.css(11.0f))), eyebrow,
             row.followed ? p.accent : p.text_dim);
  const std::string kind = row.pilot ? tr("Pilot") : tr("AI");
  const float ew = label_width(ui, eyebrow);
  ui.draw->AddCircleFilled(ImVec2(x + ew + 12.0f, y + 8.0f), 3.5f, kind_colour(p, row.pilot));
  label_text(ui, ImVec2(x + ew + 20.0f, centred(y, 16.0f, ui.css(11.0f))), kind,
             kind_colour(p, row.pilot));
  y += 18.0f;

  const float name_px = ui.css(22.0f);
  ui.draw->AddText(ui.face.bold, name_px, ImVec2(x, centred(y, 28.0f, name_px)), p.text,
                   row.callsign.c_str());
  const float name_w = measure(ui.face.bold, name_px, row.callsign).x;
  const float type_px = ui.css(14.0f);
  ui.draw->AddText(ui.face.regular, type_px,
                   ImVec2(x + name_w + 10.0f, centred(y, 28.0f, type_px)), p.text_dim,
                   row.type.c_str());
  y += 32.0f;

  // The readouts, label over value, as the Home tiles have them.
  struct Cell {
    const char *label;
    std::string value;
    ImU32 colour;
  };
  const Cell cells[] = {
      {tr("Distance"), row.distance, p.text},
      {tr("Bearing"), row.bearing, p.text},
      {tr("Altitude"), row.altitude, p.text},
      {tr("Relative"), row.relative.empty() ? std::string(gui::kUnknown) : row.relative, p.text},
      {tr("Speed"), row.speed, p.text},
      {tr("Vertical"), row.vertical.empty() ? std::string(gui::kUnknown) : row.vertical,
       trend_colour(p, row.trend)},
  };
  // Buttons on the right; the readouts get what is left.
  const std::string follow_label = row.followed ? tr("Stop following") : tr("Follow");
  const float fw = button_width(ui, follow_label, 13.0f, 14.0f);
  const float uw = button_width(ui, tr("Untrack"), 13.0f, 14.0f);
  const float bh = 30.0f;
  const float right = max.x - 12.0f;
  if (button(ui, "traffic_follow", ImVec2(right - fw, min.y + 12.0f), ImVec2(fw, bh),
             follow_label, row.followed ? Variant::outlined : Variant::filled,
             ui.frame.traffic_actions != nullptr, 13.0f)) {
    run_follow(ui, row.followed ? std::string() : row.id);
  }
  if (button(ui, "traffic_untrack", ImVec2(right - fw - 8.0f - uw, min.y + 12.0f),
             ImVec2(uw, bh), tr("Untrack"), Variant::text,
             ui.frame.traffic_actions != nullptr, 13.0f)) {
    run_track(ui, "");
    if (row.followed) {
      run_follow(ui, "");
    }
  }
  float cells_right = right;
  if (row.followed) {
    // The camera: nearer, farther, and round the aircraft.
    const char *labels[] = {"\xE2\x88\x92", "+", "\xE2\x97\x80", "\xE2\x96\xB6"};
    const char *ids[] = {"chase_closer", "chase_farther", "orbit_left", "orbit_right"};
    const float sw = bh;
    float bx = right - 4.0f * sw - 3.0f * 6.0f;
    cells_right = bx - 12.0f;
    const float by = max.y - 12.0f - bh;
    const std::string chase =
        std::to_string(static_cast<long long>(std::lround(traffic.chase_distance_m))) + " m";
    const float cw = measure(ui.face.semibold, ui.css(12.0f), chase).x;
    ui.draw->AddText(ui.face.semibold, ui.css(12.0f),
                     ImVec2(bx - 8.0f - cw, centred(by, bh, ui.css(12.0f))), p.text_dim,
                     chase.c_str());
    cells_right -= cw + 8.0f;
    for (int i = 0; i < 4; ++i) {
      if (button(ui, ids[i], ImVec2(bx, by), ImVec2(sw, bh), labels[i], Variant::outlined,
                 true, 13.0f)) {
        const TrafficActions *actions = ui.frame.traffic_actions;
        if (actions != nullptr) {
          if (i < 2 && actions->zoom) {
            const double factor = i == 0 ? 1.0 / 1.25 : 1.25;
            ui.later([actions, factor] { actions->zoom(factor); });
          } else if (i >= 2 && actions->orbit) {
            const double degrees = i == 2 ? -30.0 : 30.0;
            ui.later([actions, degrees] { actions->orbit(degrees); });
          }
        }
      }
      bx += sw + 6.0f;
    }
  }
  const float cell_w = (cells_right - x) / 6.0f;
  for (int i = 0; i < 6; ++i) {
    const float cx = x + static_cast<float>(i) * cell_w;
    label_text(ui, ImVec2(cx, centred(y, 14.0f, ui.css(10.0f))), cells[i].label, p.text_dim,
               10.0f);
    const float vpx = ui.css(15.0f);
    ui.draw->AddText(ui.face.semibold, vpx, ImVec2(cx, centred(y + 15.0f, 20.0f, vpx)),
                     cells[i].colour,
                     fit(ui.face.semibold, vpx, cells[i].value, cell_w - 8.0f).c_str());
  }
  return height;
}

// The CSL folder: where the models come from, and the pilot's way to choose
// one when none was found (or to change it). One press on a folder found on
// this computer, the system's folder dialog, or a typed path.
void csl_picker(const Ui &ui, PanelViewState &state, const gui::TrafficPanel &traffic,
                ImVec2 min, ImVec2 max) {
  const Palette &p = ui.p;
  const gui::CslStatus &csl = traffic.csl;
  const TrafficActions *actions = ui.frame.traffic_actions;
  const bool can = actions != nullptr;
  ui.draw->AddRectFilled(min, max, p.glass_card, kRadiusLg);
  ui.draw->AddRect(min, max, p.border, kRadiusLg, 1.0f);

  ImGui::SetCursorScreenPos(ImVec2(min.x + 16.0f, min.y + 12.0f));
  ImGui::BeginChild("csl_picker", ImVec2(max.x - min.x - 28.0f, max.y - min.y - 24.0f),
                    ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
  Ui inner{ui.face, ui.p, ImGui::GetWindowDrawList(), ui.frame};
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x - 10.0f;
  float y = origin.y;
  const float x = origin.x;

  // ---- what this is ----
  const std::string title = csl.missing ? tr("No CSL models found") : tr("CSL models");
  const float title_px = inner.css(17.0f);
  inner.draw->AddText(inner.face.semibold, title_px, ImVec2(x + 2.0f, y), p.text, title.c_str());
  if (!csl.missing) {
    const std::string done = tr("Done");
    const float dw = button_width(inner, done, 13.0f, 14.0f);
    if (button(inner, "csl_done", ImVec2(x + width - dw, y - 4.0f), ImVec2(dw, 30.0f), done,
               Variant::outlined, true, 13.0f)) {
      state.csl_picking = false;
    }
  }
  y += 30.0f;
  const std::string about =
      csl.missing
          ? tr("Other pilots and the console's traffic are drawn with CSL aircraft models, and "
               "none were found where the plugin looks. Choose the folder that holds yours: a "
               "folder with aircraft packages in it, each with an xsb_aircraft.txt file.")
          : tr("Other pilots and the console's traffic are drawn with these models. A new "
               "folder is used at once and remembered for the next flight.");
  y += paragraph(inner, ImVec2(x + 2.0f, y), std::min(width - 4.0f, 720.0f), about, p.text_dim);
  if (!csl.missing && !csl.folder.empty()) {
    y += 8.0f;
    label_text(inner, ImVec2(x + 2.0f, centred(y, 16.0f, inner.css(11.0f))), tr("In use"),
               p.text_dim);
    y += 18.0f;
    const std::string models =
        csl.folder + "  \xC2\xB7  " + gui::format_thousands(static_cast<double>(csl.models)) +
        tr(" models");
    inner.draw->AddText(inner.face.regular, inner.css(14.0f), ImVec2(x + 2.0f, y), p.text,
                        fit(inner.face.regular, inner.css(14.0f), models, width - 4.0f).c_str());
    y += 22.0f;
  }

  // ---- what was found on this computer ----
  y += 12.0f;
  label_text(inner, ImVec2(x + 2.0f, centred(y, 16.0f, inner.css(11.0f))),
             tr("Found on this computer"), p.text_dim);
  y += 20.0f;
  if (csl.found.empty()) {
    inner.draw->AddText(inner.face.regular, inner.css(14.0f), ImVec2(x + 2.0f, y), p.text_dim,
                        tr("None under X-Plane's plugins folder."));
    y += 24.0f;
  }
  const std::string use = tr("Use");
  const float uw = button_width(inner, use, 13.0f, 14.0f);
  int index = 0;
  for (const gui::CslOffer &offer : csl.found) {
    const ImVec2 rmin(x, y);
    const ImVec2 rmax(x + width, y + 38.0f);
    const bool current = !csl.missing && offer.path == csl.folder;
    inner.draw->AddRectFilled(rmin, rmax, current ? p.accent_container : p.glass_well, 10.0f);
    inner.draw->AddText(inner.face.semibold, inner.css(14.0f),
                        ImVec2(x + 12.0f, centred(y, 38.0f, inner.css(14.0f))),
                        current ? p.on_accent_container : p.text,
                        fit(inner.face.semibold, inner.css(14.0f), offer.label,
                            width - uw - 36.0f).c_str());
    ImGui::PushID(index++);
    if (button(inner, "csl_use", ImVec2(x + width - uw - 6.0f, y + 4.0f), ImVec2(uw, 30.0f),
               current ? tr("In use") : use, Variant::tonal, can && !current, 13.0f)) {
      const std::string path = offer.path;
      ui.later([actions, path] { actions->use_csl(path); });
    }
    ImGui::PopID();
    y += 38.0f + 6.0f;
  }

  // ---- anywhere else ----
  y += 12.0f;
  label_text(inner, ImVec2(x + 2.0f, centred(y, 16.0f, inner.css(11.0f))),
             tr("Another folder"), p.text_dim);
  y += 20.0f;
  const std::string browse = csl.browsing ? tr("Choosing\xE2\x80\xA6") : tr("Browse\xE2\x80\xA6");
  const float bw = button_width(inner, browse);
  const float sw = button_width(inner, use);
  const float field_w = std::max(160.0f, width - bw - sw - 16.0f);
  const bool entered =
      field(inner, "csl_path", ImVec2(x, y), ImVec2(field_w, kInputHeight), state.csl_path,
            sizeof(state.csl_path), {tr("Path to a CSL folder"), false, false, can});
  const float by = y + (kInputHeight - kButtonHeight) * 0.5f;
  if (button(inner, "csl_browse", ImVec2(x + field_w + 8.0f, by), ImVec2(bw, kButtonHeight),
             browse, Variant::outlined, can && !csl.browsing)) {
    ui.later([actions] { actions->browse_csl(); });
  }
  const bool pressed = button(inner, "csl_use_typed", ImVec2(x + field_w + 8.0f + bw + 8.0f, by),
                              ImVec2(sw, kButtonHeight), use, Variant::filled, can);
  if ((entered || pressed) && can) {
    const std::string path = trimmed(state.csl_path);
    ui.later([actions, path] { actions->use_csl(path); });
  }
  y += kInputHeight + 8.0f;
  if (!csl.error.empty()) {
    y += paragraph(inner, ImVec2(x + 2.0f, y), width - 4.0f, tr(csl.error), p.danger);
  } else if (!csl.notice.empty()) {
    y += paragraph(inner, ImVec2(x + 2.0f, y), width - 4.0f, tr(csl.notice), p.text_dim);
  }

  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(1.0f, y - origin.y + 4.0f));
  ImGui::EndChild();
}

// When the tags over the aircraft are drawn, as the Traffic tab and Settings
// both offer it. Returns the width taken, so a row can place beside it.
float label_mode_picker(const Ui &ui, PanelSession &session, float left, float y,
                        bool ready) {
  const gui::LabelMode modes[] = {gui::LabelMode::all, gui::LabelMode::no_cockpit,
                                  gui::LabelMode::off};
  const gui::LabelMode chosen = session.label_mode();
  const int selected = static_cast<int>(
      std::find(std::begin(modes), std::end(modes), chosen) - std::begin(modes));
  const std::vector<std::string> labels{tr("All views"), tr("Hide in cockpit"), tr("Off")};
  float width = 0.0f;
  const int picked = segmented_at(ui, "label_mode", left, y, labels, selected, &width);
  if (modes[picked] != chosen && ready) {
    const gui::LabelMode mode = modes[picked];
    const std::uint64_t steady = ui.frame.steady_ms;
    ui.later([&session, mode, steady] { session.set_label_mode(mode, steady); });
  }
  return width;
}

void traffic_tab(const Ui &ui, PanelSession &session, PanelViewState &state, ImVec2 min,
                 ImVec2 max) {
  const Palette &p = ui.p;
  const float width = max.x - min.x;
  const gui::TrafficPanel *traffic = ui.frame.traffic;

  // No models: choosing a folder is the only thing this tab can do.
  if (traffic != nullptr && traffic->csl.missing) {
    csl_picker(ui, state, *traffic, min, max);
    return;
  }
  if (traffic == nullptr || !traffic->available) {
    const std::string why = traffic == nullptr || traffic->unavailable.empty()
                                ? std::string(tr("Traffic is not running in this build."))
                                : tr(traffic->unavailable);
    const float y = min.y + 24.0f;
    const float px = ui.css(16.0f);
    ui.draw->AddText(ui.face.semibold, px, ImVec2(min.x + 4.0f, y), p.text,
                     tr("Traffic is off"));
    paragraph(ui, ImVec2(min.x + 4.0f, y + 28.0f), std::min(width - 8.0f, 680.0f), why,
              p.text_dim);
    return;
  }

  // ---- the summary and the filter ----
  float y = min.y;
  const std::string summary =
      std::to_string(traffic->total) + tr(" aircraft") + "  \xC2\xB7  " +
      std::to_string(traffic->pilots) + tr(" pilots") + "  \xC2\xB7  " +
      std::to_string(traffic->ai) + " AI";
  label_text(ui, ImVec2(min.x + 4.0f, centred(y, 28.0f, ui.css(11.0f))), summary, p.text_dim);
  const float filters_w = traffic_filters(ui, state, max.x, y);
  // Where the models come from, and the way to change it.
  const std::string models = tr("CSL models");
  const float mw = button_width(ui, models, 12.0f, 12.0f);
  if (button(ui, "csl_change", ImVec2(max.x - filters_w - 10.0f - mw, y), ImVec2(mw, 28.0f),
             models, state.csl_picking ? Variant::tonal : Variant::text,
             ui.frame.traffic_actions != nullptr, 12.0f)) {
    state.csl_picking = !state.csl_picking;
    if (state.csl_picking && ui.frame.traffic_actions->rescan_csl) {
      const TrafficActions *actions = ui.frame.traffic_actions;
      ui.later([actions] { actions->rescan_csl(); });
    }
  }
  y += 28.0f + kGap;
  // When the tags are drawn: the same choice Settings › Appearance offers.
  label_mode_picker(ui, session, min.x + 4.0f, y, session.settings_loaded());
  y += 28.0f + kGap;
  if (!traffic->tcas_holder.empty()) {
    // Drawn, but not on TCAS: the pilot otherwise has no way to know why.
    y += paragraph(ui, ImVec2(min.x + 4.0f, y), std::min(width - 8.0f, 680.0f),
                   tr("Not on TCAS. It is held by ") + traffic->tcas_holder +
                       tr(". Disable that plugin to see this traffic there."),
                   p.warn) +
         kGap;
  }
  if (state.csl_picking) {
    csl_picker(ui, state, *traffic, ImVec2(min.x, y), max);
    return;
  }

  // ---- the tracked aircraft ----
  const gui::TrafficPanelRow *tracked = nullptr;
  for (const auto &row : traffic->rows) {
    if (row.tracked) {
      tracked = &row;
    }
  }
  if (tracked != nullptr) {
    y += tracking_card(ui, *traffic, *tracked, ImVec2(min.x, y), width) + kGap;
  }

  // ---- the list ----
  const ImVec2 lmin(min.x, y);
  const ImVec2 lmax(max.x, max.y);
  ui.draw->AddRectFilled(lmin, lmax, p.glass_card, kRadiusLg);
  ui.draw->AddRect(lmin, lmax, p.border, kRadiusLg, 1.0f);
  const float ix = lmin.x + 12.0f;
  const float iw = lmax.x - lmin.x - 24.0f;

  // Columns as fractions of the row: the callsign gets the most.
  struct Column {
    const char *label;
    float at;
  };
  const Column columns[] = {{tr("Callsign"), 0.0f},  {tr("Type"), 0.19f},
                            {tr("Dist"), 0.36f},     {tr("Brg"), 0.46f},
                            {tr("Alt"), 0.55f},      {tr("Rel"), 0.67f},
                            {tr("GS"), 0.77f},       {tr("VS"), 0.87f}};
  float hy = lmin.y + 8.0f;
  for (const Column &c : columns) {
    label_text(ui, ImVec2(ix + 18.0f * (c.at == 0.0f ? 1.0f : 0.0f) + c.at * iw,
                          centred(hy, kTrafficHead, ui.css(10.0f))),
               c.label, p.text_dim, 10.0f);
  }
  hy += kTrafficHead;
  ui.draw->AddLine(ImVec2(ix, hy), ImVec2(ix + iw, hy), p.border, 1.0f);
  hy += 2.0f;

  if (traffic->rows.empty()) {
    const std::string title =
        traffic->total == 0 ? tr("No traffic nearby") : tr("Nothing matches this filter");
    const float px = ui.css(15.0f);
    const float tw = measure(ui.face.semibold, px, title).x;
    const float cy = hy + std::max(20.0f, (lmax.y - hy) * 0.35f);
    ui.draw->AddText(ui.face.semibold, px, ImVec2(ix + (iw - tw) * 0.5f, cy), p.text, title.c_str());
    const std::string hint = tr("Aircraft the console sends appear here, nearest first.");
    const float hw = measure(ui.face.regular, ui.css(13.0f), hint).x;
    ui.draw->AddText(ui.face.regular, ui.css(13.0f),
                     ImVec2(ix + (iw - hw) * 0.5f, cy + 24.0f), p.text_dim, hint.c_str());
    return;
  }

  ImGui::SetCursorScreenPos(ImVec2(ix, hy));
  ImGui::BeginChild("traffic_rows", ImVec2(iw, std::max(20.0f, lmax.y - 8.0f - hy)),
                    ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
  ImDrawList *draw = ImGui::GetWindowDrawList();
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float rw = ImGui::GetContentRegionAvail().x;
  const float px = ui.css(14.0f);
  float ry = origin.y;
  for (const gui::TrafficPanelRow &row : traffic->rows) {
    const ImVec2 rmin(origin.x, ry);
    const ImVec2 rmax(origin.x + rw, ry + kTrafficRow);
    ImGui::SetCursorScreenPos(rmin);
    ImGui::PushID(row.id.c_str());
    const bool pressed = ImGui::InvisibleButton("row", ImVec2(rw, kTrafficRow));
    const bool hovered = ImGui::IsItemHovered();
    const bool twice = hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    ImGui::PopID();
    if (hovered) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    // A tap tracks (again: untracks); a double tap follows.
    if (twice) {
      run_track(ui, row.id);
      run_follow(ui, row.id);
    } else if (pressed) {
      run_track(ui, row.tracked ? std::string() : row.id);
    }
    if (row.tracked) {
      draw->AddRectFilled(rmin, rmax, p.accent_container, 8.0f);
    } else if (hovered) {
      draw->AddRectFilled(rmin, rmax, faded(p.accent, 0.08f), 8.0f);
    }
    if (row.followed) {
      draw->AddRect(rmin, rmax, p.accent, 8.0f, 1.5f);
    }
    const ImU32 fg = row.tracked ? p.on_accent_container : p.text;
    const ImU32 dim = row.tracked ? faded(p.on_accent_container, 0.75f) : p.text_dim;
    const float ty = centred(ry, kTrafficRow, px);
    draw->AddCircleFilled(ImVec2(origin.x + 8.0f, ry + kTrafficRow * 0.5f), 3.5f,
                          kind_colour(p, row.pilot));
    struct Value {
      const std::string *text;
      float at;
      float next;
      ImU32 colour;
      ImFont *font;
    };
    const Value values[] = {
        {&row.callsign, 0.0f, 0.19f, fg, ui.face.semibold},
        {&row.type, 0.19f, 0.36f, dim, ui.face.regular},
        {&row.distance, 0.36f, 0.46f, fg, ui.face.regular},
        {&row.bearing, 0.46f, 0.55f, fg, ui.face.regular},
        {&row.altitude, 0.55f, 0.67f, fg, ui.face.regular},
        {&row.relative, 0.67f, 0.77f, dim, ui.face.regular},
        {&row.speed, 0.77f, 0.87f, fg, ui.face.regular},
        {&row.vertical, 0.87f, 1.0f, row.tracked ? fg : trend_colour(p, row.trend),
         ui.face.regular},
    };
    for (const Value &v : values) {
      const float lead = v.at == 0.0f ? 18.0f : 0.0f;
      const float vx = origin.x + lead + v.at * rw;
      const float room = (v.next - v.at) * rw - lead - 8.0f;
      draw->AddText(v.font, px, ImVec2(vx, ty), v.colour,
                    fit(v.font, px, *v.text, room).c_str());
    }
    ry += kTrafficRow + 2.0f;
  }
  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(1.0f, ry - origin.y));
  ImGui::EndChild();
}

// --- Logbook ------------------------------------------------------------------------------
//
// What flights.csv adds up to over a range: the figures, the hours through it,
// what was flown and where, and every flight.

constexpr float kFigureHeight = 80.0f;
constexpr float kChartHeight = 186.0f;
constexpr float kFlightRow = 30.0f;
constexpr int kTopShares = 5;

// A round number of minutes between gridlines, for three of them at most.
std::uint64_t grid_step(std::uint64_t most) {
  for (const std::uint64_t hours : {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000}) {
    if (most <= hours * 60 * 3) {
      return hours * 60;
    }
  }
  return (most / 180 + 1) * 60;
}

std::string bar_name(const gui::FlightBar &bar) {
  if (bar.month == 0) {
    return std::to_string(bar.year);
  }
  return bar.day == 0 ? month_name(bar.month) + " " + std::to_string(bar.year)
                      : std::to_string(bar.day) + " " + month_name(bar.month);
}

std::string bar_tick(const gui::FlightBar &bar) {
  return bar.month == 0 || bar.day != 0 ? bar_name(bar) : month_name(bar.month);
}

void chart_title(const Ui &ui, ImVec2 min, const std::string &title) {
  label_text(ui, ImVec2(min.x + 12.0f, centred(min.y + 9.0f, 16.0f, ui.css(11.0f))), title,
             ui.p.text_dim);
}

// What a mark stands for, above it.
void tooltip(const Ui &ui, ImVec2 at, float left, float right, const std::string &value,
             const std::string &detail) {
  const float vp = ui.css(14.0f);
  const float dp = ui.css(12.0f);
  const float width = std::max(measure(ui.face.semibold, vp, value).x,
                               measure(ui.face.regular, dp, detail).x) + 20.0f;
  const float height = 44.0f;
  const float x = std::clamp(at.x - width * 0.5f, left, std::max(left, right - width));
  const ImVec2 min(x, at.y - height - 6.0f);
  const ImVec2 max(x + width, at.y - 6.0f);
  ImDrawList *draw = ImGui::GetForegroundDrawList();
  draw->AddRectFilled(min, max, ui.p.raised, 8.0f);
  draw->AddRect(min, max, ui.p.border_strong, 8.0f, 1.0f);
  draw->AddText(ui.face.semibold, vp, ImVec2(min.x + 10.0f, centred(min.y + 5.0f, 18.0f, vp)),
                ui.p.text, value.c_str());
  draw->AddText(ui.face.regular, dp, ImVec2(min.x + 10.0f, centred(min.y + 23.0f, 16.0f, dp)),
                ui.p.text_dim, detail.c_str());
}

// Block time through the range, a column each day, month or year.
void hours_chart(const Ui &ui, const gui::LogbookStats &stats, ImVec2 min, ImVec2 max) {
  const Palette &p = ui.p;
  card(ui, min, max);
  const bool by_day = !stats.bars.empty() && stats.bars.front().day != 0;
  const bool by_year = !stats.bars.empty() && stats.bars.front().month == 0;
  chart_title(ui, min,
              by_day ? tr("Hours by day") : by_year ? tr("Hours by year") : tr("Hours by month"));
  if (stats.bars.empty()) {
    return;
  }
  const std::uint64_t most = most_minutes(stats.bars);
  const std::uint64_t step = grid_step(most);
  const std::uint64_t top_minutes = std::max(step, (most + step - 1) / step * step);
  const float tick = ui.css(11.0f);
  const float axis = measure(ui.face.regular, tick, std::to_string(top_minutes / 60) + " h").x + 10.0f;
  const float left = min.x + 12.0f + axis;
  const float right = max.x - 12.0f;
  const float top = min.y + 48.0f;
  const float base = max.y - 28.0f;
  const auto height_of = [&](std::uint64_t minutes) {
    return (base - top) * static_cast<float>(minutes) / static_cast<float>(top_minutes);
  };
  for (std::uint64_t at = 0; at <= top_minutes; at += step) {
    const float y = std::round(base - height_of(at));
    ui.draw->AddLine(ImVec2(left, y), ImVec2(right, y), at == 0 ? p.border_strong : p.border, 1.0f);
    const std::string label = std::to_string(at / 60) + " h";
    const float w = measure(ui.face.regular, tick, label).x;
    ui.draw->AddText(ui.face.regular, tick, ImVec2(left - 8.0f - w, y - tick * 0.5f), p.text_dim,
                     label.c_str());
  }

  const float slot = (right - left) / static_cast<float>(stats.bars.size());
  const float width = std::min(24.0f, std::max(2.0f, slot - std::max(2.0f, slot * 0.3f)));
  // As many dates along the bottom as fit, always with the latest.
  float widest = 0.0f;
  for (const gui::FlightBar &bar : stats.bars) {
    widest = std::max(widest, measure(ui.face.regular, tick, bar_tick(bar)).x);
  }
  const std::size_t every =
      static_cast<std::size_t>(std::max(1.0f, std::ceil((widest + 10.0f) / slot)));
  bool most_labelled = false;
  for (std::size_t i = 0; i < stats.bars.size(); ++i) {
    const gui::FlightBar &bar = stats.bars[i];
    const float x = left + slot * static_cast<float>(i);
    const float middle = x + slot * 0.5f;
    const float height =
        bar.minutes > 0 ? std::max(2.0f, height_of(bar.minutes)) : 0.0f;
    ImGui::SetCursorScreenPos(ImVec2(x, top));
    ImGui::PushID(static_cast<int>(i));
    ImGui::InvisibleButton("bar", ImVec2(slot, base - top));
    ImGui::PopID();
    const bool hovered = ImGui::IsItemHovered();
    if (hovered) {
      ui.draw->AddRectFilled(ImVec2(x, top), ImVec2(x + slot, base), faded(p.accent, 0.10f));
      // Above the plot, where it hides no other bar.
      tooltip(ui, ImVec2(middle, top), min.x, max.x, gui::format_hours(bar.minutes),
              bar_name(bar) + " \xC2\xB7 " +
                  (bar.flights == 0 ? tr("No flights") : count_flights(bar.flights)));
    }
    column(ui.draw, middle - width * 0.5f, width, base, height, p.accent);
    // The busiest says how much; the rest are read off the grid or pointed at.
    if (bar.minutes == most && most > 0 && !most_labelled) {
      most_labelled = true;
      const std::string label = gui::format_hours(most);
      const float w = measure(ui.face.semibold, tick, label).x;
      ui.draw->AddText(ui.face.semibold, tick,
                       ImVec2(std::clamp(middle - w * 0.5f, left, right - w),
                              base - height - tick - 2.0f),
                       p.text, label.c_str());
    }
    if ((stats.bars.size() - 1 - i) % every == 0) {
      const std::string label = bar_tick(bar);
      const float w = measure(ui.face.regular, tick, label).x;
      ui.draw->AddText(ui.face.regular, tick,
                       ImVec2(std::clamp(middle - w * 0.5f, left, right - w), base + 7.0f),
                       p.text_dim, label.c_str());
    }
  }
}

// The most of something, a bar each: aircraft by time, airports by flights.
void share_chart(const Ui &ui, ImVec2 min, ImVec2 max, const std::string &title,
                 const std::vector<gui::FlightShare> &shares, bool by_time) {
  const Palette &p = ui.p;
  card(ui, min, max);
  chart_title(ui, min, title);
  if (shares.empty()) {
    return;
  }
  const auto amount = [by_time](const gui::FlightShare &s) {
    return static_cast<float>(by_time ? s.minutes : s.flights);
  };
  const auto said = [by_time](const gui::FlightShare &s) {
    return by_time ? gui::format_hours(s.minutes) : std::to_string(s.flights);
  };
  const float px = ui.css(13.0f);
  const std::size_t n = std::min<std::size_t>(kTopShares, shares.size());
  float names = 0.0f;
  float values = 0.0f;
  for (std::size_t i = 0; i < n; ++i) {
    names = std::max(names, measure(ui.face.semibold, px, shares[i].name).x);
    values = std::max(values, measure(ui.face.regular, px, said(shares[i])).x);
  }
  names = std::min(names, (max.x - min.x) * 0.35f);
  const float left = min.x + 12.0f + names + 10.0f;
  const float right = max.x - 12.0f - values - 8.0f;
  const float most = std::max(1.0f, amount(shares.front()));
  const float row = (max.y - 12.0f - (min.y + 34.0f)) / static_cast<float>(kTopShares);
  for (std::size_t i = 0; i < n; ++i) {
    const float y = min.y + 34.0f + row * static_cast<float>(i);
    const float ty = centred(y, row, px);
    ui.draw->AddText(ui.face.semibold, px, ImVec2(min.x + 12.0f, ty), p.text,
                     fit(ui.face.semibold, px, shares[i].name, names + 1.0f).c_str());
    const float length = std::max(3.0f, (right - left) * amount(shares[i]) / most);
    const float by = centred(y, row, 8.0f);
    ui.draw->AddRectFilled(ImVec2(left, by), ImVec2(left + length, by + 8.0f), p.accent,
                           std::min(4.0f, length * 0.5f), ImDrawFlags_RoundCornersRight);
    ui.draw->AddText(ui.face.regular, px, ImVec2(left + length + 8.0f, ty), p.text_feed,
                     said(shares[i]).c_str());
  }
}

std::string percent_of_block(std::uint64_t minutes, std::uint64_t block) {
  return std::to_string(block == 0 ? 0 : (minutes * 100 + block / 2) / block) + tr("% of block");
}

struct Figure {
  const char *id;
  std::string label, value, detail;
};

// Seven figures on one card: a row, or two in a narrow window. Returns its height.
float figure_card(const Ui &ui, const std::vector<Figure> &figures, ImVec2 min, float width) {
  const std::size_t columns = width >= kHomeOneRow ? figures.size() : 4;
  const std::size_t rows = (figures.size() + columns - 1) / columns;
  const float height = kFigureHeight * static_cast<float>(rows);
  card(ui, min, ImVec2(min.x + width, min.y + height));
  const float each = width / static_cast<float>(columns);
  for (std::size_t i = 0; i < figures.size(); ++i) {
    const Figure &f = figures[i];
    tile(ui, f.id,
         ImVec2(min.x + each * static_cast<float>(i % columns),
                min.y + kFigureHeight * static_cast<float>(i / columns)),
         ImVec2(each, kFigureHeight), f.label, f.value, f.detail, false, nullptr);
  }
  return height;
}

std::string fuel_per_hour(double kg, std::uint64_t minutes, bool in_lb) {
  const double hours = static_cast<double>(minutes) / 60.0;
  return gui::format_fuel(hours > 0.0 ? kg / hours : 0.0, in_lb) + tr(" per hour");
}

std::vector<Figure> range_figures(const gui::LogbookStats &stats, bool in_lb) {
  const gui::FlightTotals &t = stats.totals;
  return {
      {"block", tr("Block"), gui::format_hours(t.block_minutes),
       tr("average ") + gui::format_hours(t.flights == 0 ? 0 : t.block_minutes / t.flights)},
      {"air", tr("Air"), gui::format_hours(t.air_minutes),
       percent_of_block(t.air_minutes, t.block_minutes)},
      {"night", tr("Night"), gui::format_hours(t.night_minutes),
       percent_of_block(t.night_minutes, t.block_minutes)},
      {"flights", tr("Flights"), gui::format_thousands(static_cast<double>(t.flights)),
       std::to_string(stats.airports.size()) +
           (stats.airports.size() == 1 ? tr(" airport") : tr(" airports"))},
      {"landings", tr("Landings"), gui::format_thousands(t.landings),
       std::to_string(t.night_landings) + tr(" at night")},
      {"distance", tr("Distance"), gui::format_thousands(t.distance_nm) + " nm",
       tr("longest ") + gui::format_thousands(t.longest_nm) + " nm"},
      {"fuel", tr("Fuel used"), gui::format_fuel(t.fuel_used_kg, in_lb),
       fuel_per_hour(t.fuel_used_kg, t.block_minutes, in_lb)},
  };
}

// "22:05Z – 23:20Z", with a dash for an end that never came.
std::string between(const std::string &from, const std::string &to) {
  return (from.empty() ? gui::kUnknown : from) + " \xE2\x80\x93 " +
         (to.empty() ? gui::kUnknown : to);
}

std::vector<Figure> flight_figures(const gui::LoggedFlight &f, bool in_lb) {
  return {
      {"aircraft", tr("Aircraft"), f.aircraft_type.empty() ? gui::kUnknown : f.aircraft_type,
       f.registration},
      {"block", tr("Block"), gui::format_hours(f.block_minutes), between(f.out, f.in)},
      {"air", tr("Air"), gui::format_hours(f.air_minutes), between(f.off, f.on)},
      {"night", tr("Night"), gui::format_hours(f.night_minutes),
       percent_of_block(f.night_minutes, f.block_minutes)},
      {"landings", tr("Landings"), std::to_string(f.day_landings + f.night_landings),
       std::to_string(f.night_landings) + tr(" at night")},
      {"distance", tr("Distance"), gui::format_thousands(f.distance_nm) + " nm",
       tr("up to ") + gui::format_thousands(f.max_altitude_ft) + " ft"},
      {"fuel", tr("Fuel used"), gui::format_fuel(f.fuel_used_kg, in_lb),
       fuel_per_hour(f.fuel_used_kg, f.block_minutes, in_lb)},
  };
}

// Two centred lines where there is nothing to list.
void nothing_here(const Ui &ui, ImVec2 min, ImVec2 max, const std::string &title,
                  const std::string &hint) {
  const float middle = (min.x + max.x) * 0.5f;
  const float y = min.y + (max.y - min.y) * 0.4f;
  const float tp = ui.css(15.0f);
  const float hp = ui.css(13.0f);
  ui.draw->AddText(ui.face.semibold, tp,
                   ImVec2(middle - measure(ui.face.semibold, tp, title).x * 0.5f, y),
                   ui.p.text_feed, title.c_str());
  ui.draw->AddText(ui.face.regular, hp,
                   ImVec2(middle - measure(ui.face.regular, hp, hint).x * 0.5f, y + 24.0f),
                   ui.p.text_dim, hint.c_str());
}

// One flight: its figures, its plan, and all that was said to and by it.
void flight_log(const Ui &ui, PanelViewState &state, bool in_lb, ImVec2 min, ImVec2 max) {
  const Palette &p = ui.p;
  const OpenFlight &open = *state.open_flight;
  const gui::LoggedFlight &f = open.flight;
  float y = min.y;

  const std::string back = std::string("\xE2\x86\x90  ") + tr("All flights");
  const float bw = button_width(ui, back, 12.0f, 12.0f);
  const bool leave = button(ui, "flight_back", ImVec2(min.x, y), ImVec2(bw, 28.0f), back,
                            Variant::outlined, true, 12.0f);
  float x = min.x + bw + 14.0f;
  const float tp = ui.css(16.0f);
  const std::string title = f.callsign.empty() ? route_name(f) : f.callsign + "  " + route_name(f);
  ui.draw->AddText(ui.face.semibold, tp, ImVec2(x, centred(y, 28.0f, tp)), p.text, title.c_str());
  x += measure(ui.face.semibold, tp, title).x + 12.0f;
  const float dp = ui.css(13.0f);
  ui.draw->AddText(ui.face.regular, dp, ImVec2(x, centred(y, 28.0f, dp)), p.text_dim,
                   date_name(f.date).c_str());
  y += 28.0f + kGap;

  const float width = max.x - min.x;
  y += figure_card(ui, flight_figures(f, in_lb), ImVec2(min.x, y), width) + kTileGap;

  if (open.log && !open.log->plan.empty()) {
    const float height = 36.0f;
    card(ui, ImVec2(min.x, y), ImVec2(max.x, y + height));
    const std::string label = tr("Filed plan");
    label_text(ui, ImVec2(min.x + 12.0f, centred(y, height, ui.css(11.0f))), label, p.text_dim);
    const float px = min.x + 12.0f + label_width(ui, label) + 14.0f;
    ui.draw->AddText(ui.face.regular, dp, ImVec2(px, centred(y, height, dp)), p.text,
                     fit(ui.face.regular, dp, open.log->plan, max.x - 12.0f - px).c_str());
    y += height + kTileGap;
  }

  const ImVec2 lmin(min.x, y);
  card(ui, lmin, max);
  if (!open.log) {
    nothing_here(ui, lmin, max, tr("This flight's radio log is no longer kept"),
                 tr("Settings has how many logs are kept."));
  } else if (open.log->lines.empty()) {
    nothing_here(ui, lmin, max, tr("No radio calls"), tr("Nothing was said on this flight."));
  } else {
    ImGui::SetCursorScreenPos(ImVec2(lmin.x + 12.0f, lmin.y + 10.0f));
    // Its own scroll for each flight.
    ImGui::PushID((f.date + f.out + f.log).c_str());
    ImGui::BeginChild("flight_log", ImVec2(width - 24.0f, max.y - lmin.y - 20.0f),
                      ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    const Ui inner{ui.face, ui.p, ImGui::GetWindowDrawList(), ui.frame};
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const float avail = ImGui::GetContentRegionAvail().x;
    const float top = ImGui::GetWindowPos().y;
    const float bottom = top + ImGui::GetWindowHeight();
    float ly = origin.y + 2.0f;
    for (const gui::FlightLogLine &line : open.log->lines) {
      HudEntry entry;
      entry.kind = line.pilot ? "pilot" : "atc";
      entry.text = line.text;
      entry.spoken_by = line.position;
      Bubble b = measure_bubble(inner, entry, line.speaker, std::floor(avail * 0.82f));
      b.speaker = upper(line.speaker);
      b.tag = line.time;
      if (ly + b.height >= top && ly <= bottom) {
        bubble(inner, entry, b, origin.x + 2.0f, origin.x + avail - 8.0f, ly);
      }
      ly += b.height + 10.0f;
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(1.0f, ly - origin.y));
    ImGui::EndChild();
    ImGui::PopID();
  }
  if (leave) {
    state.open_flight.reset();
  }
}

// Every flight of the range, newest first; one whose radio log is kept opens it.
// Returns its height.
float flight_table(const Ui &ui, PanelViewState &state, const gui::LogbookStats &stats, ImVec2 min, float width,
                   float at_least) {
  const Palette &p = ui.p;
  const float height = std::max(
      at_least, 8.0f + kTrafficHead + 4.0f + kFlightRow * static_cast<float>(stats.flights.size()) + 8.0f);
  card(ui, min, ImVec2(min.x + width, min.y + height));
  const float ix = min.x + 12.0f;
  const float chevron = 18.0f;  // at the end of a row that opens
  const float iw = width - 24.0f - chevron;
  struct Column {
    std::string label;
    float at;
    float next;
    bool right;  // numbers stand under each other from the right
  };
  // A narrow window leaves out when it left and arrived.
  const bool wide = width >= kHomeOneRow;
  const std::vector<Column> columns =
      wide ? std::vector<Column>{{tr("Date"), 0.0f, 0.115f, false},
                                 {tr("Flight"), 0.115f, 0.21f, false},
                                 {tr("Aircraft"), 0.21f, 0.365f, false},
                                 {tr("Route"), 0.365f, 0.52f, false},
                                 {tr("Block"), 0.65f, 0.715f, true},
                                 {tr("Air"), 0.715f, 0.78f, true},
                                 {tr("Night"), 0.78f, 0.845f, true},
                                 {tr("Ldg"), 0.845f, 0.90f, true},
                                 {tr("Distance"), 0.90f, 1.0f, true},
                                 {tr("Out"), 0.52f, 0.585f, false},
                                 {tr("In"), 0.585f, 0.65f, false}}
           : std::vector<Column>{{tr("Date"), 0.0f, 0.145f, false},
                                 {tr("Flight"), 0.145f, 0.26f, false},
                                 {tr("Aircraft"), 0.26f, 0.455f, false},
                                 {tr("Route"), 0.455f, 0.635f, false},
                                 {tr("Block"), 0.635f, 0.705f, true},
                                 {tr("Air"), 0.705f, 0.765f, true},
                                 {tr("Night"), 0.765f, 0.835f, true},
                                 {tr("Ldg"), 0.835f, 0.885f, true},
                                 {tr("Distance"), 0.885f, 1.0f, true}};
  float y = min.y + 8.0f;
  for (const Column &c : columns) {
    const float w = label_width(ui, c.label, 10.0f);
    const float x = c.right ? ix + c.next * iw - w : ix + c.at * iw;
    label_text(ui, ImVec2(x, centred(y, kTrafficHead, ui.css(10.0f))), c.label, p.text_dim, 10.0f);
  }
  y += kTrafficHead;
  ui.draw->AddLine(ImVec2(ix, y), ImVec2(ix + iw + chevron, y), p.border, 1.0f);
  y += 4.0f;

  int row_id = 0;
  const float px = ui.css(13.0f);
  const float top = ImGui::GetWindowPos().y;
  const float bottom = top + ImGui::GetWindowHeight();
  for (const gui::LoggedFlight &f : stats.flights) {
    ++row_id;
    // Only what is on screen is drawn; the rest only takes its height.
    if (y + kFlightRow >= top && y <= bottom) {
      if (f.log_kept && ui.frame.read_log != nullptr) {
        const ImVec2 rmin(ix - 6.0f, y);
        const ImVec2 size(iw + chevron + 12.0f, kFlightRow);
        ImGui::SetCursorScreenPos(rmin);
        ImGui::PushID(row_id);
        if (ImGui::InvisibleButton("open", size)) {
          ui.later([&state, flight = f, read = ui.frame.read_log] {
            state.open_flight = OpenFlight{flight, read(flight)};
          });
        }
        ImGui::PopID();
        const bool hovered = ImGui::IsItemHovered();
        if (hovered) {
          ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
          ui.draw->AddRectFilled(rmin, ImVec2(rmin.x + size.x, rmin.y + size.y),
                                 faded(p.accent, 0.08f), 8.0f);
        }
        const ImVec2 tip(ix + iw + chevron - 2.0f, y + kFlightRow * 0.5f);
        const ImVec2 points[] = {{tip.x - 4.0f, tip.y - 4.0f}, tip, {tip.x - 4.0f, tip.y + 4.0f}};
        ui.draw->AddPolyline(points, 3, hovered ? p.accent : p.text_dim, 1.5f);
      }
      std::string aircraft = f.aircraft_type;
      if (!f.registration.empty()) {
        aircraft += (aircraft.empty() ? "" : " \xC2\xB7 ") + f.registration;
      }
      const std::string values[] = {
          date_name(f.date), f.callsign, aircraft, route_name(f),
          gui::format_hours(f.block_minutes), gui::format_hours(f.air_minutes),
          gui::format_hours(f.night_minutes), std::to_string(f.day_landings + f.night_landings),
          gui::format_thousands(f.distance_nm) + " nm", f.out, f.in};
      for (std::size_t i = 0; i < columns.size(); ++i) {
        const Column &c = columns[i];
        const bool strong = i == 1 || i == 4;
        // No night flown is said quietly.
        const bool quiet = i == 0 || i == 2 || (i == 6 && f.night_minutes == 0);
        ImFont *font = strong ? ui.face.semibold : ui.face.regular;
        const std::string said = fit(font, px, values[i], (c.next - c.at) * iw - 8.0f);
        const float x =
            c.right ? ix + c.next * iw - measure(font, px, said).x : ix + c.at * iw;
        ui.draw->AddText(font, px, ImVec2(x, centred(y, kFlightRow, px)),
                         quiet ? p.text_dim : p.text, said.c_str());
      }
    }
    y += kFlightRow;
  }
  return height;
}

void logbook_tab(const Ui &ui, PanelSession &session, PanelViewState &state, ImVec2 min,
                 ImVec2 max) {
  const Palette &p = ui.p;
  if (state.open_flight) {
    flight_log(ui, state, session.fuel_in_lb(), min, max);
    return;
  }
  const gui::LogbookStats &stats = figures(ui);
  if (stats.career.flights == 0) {
    card(ui, min, max);
    nothing_here(ui, min, max, tr("No flights yet"),
                 tr("A flight is added when you have landed, stopped and shut down the engines."));
    return;
  }

  // ---- the range, which everything under it follows ----
  label_text(ui, ImVec2(min.x + 4.0f, centred(min.y, 28.0f, ui.css(11.0f))),
             stats.bars.empty() ? ""
                                : bar_name(stats.bars.front()) + " \xE2\x80\x93 " +
                                      bar_name(stats.bars.back()),
             p.text_dim);
  state.logbook_range = static_cast<gui::LogbookRange>(
      segmented(ui, "logbook_range", max.x, min.y, {tr("30 days"), tr("12 months"), tr("All")},
                static_cast<int>(state.logbook_range), nullptr));

  ImGui::SetCursorScreenPos(ImVec2(min.x, min.y + 28.0f + kGap));
  ImGui::BeginChild("logbook", ImVec2(max.x - min.x, max.y - min.y - 28.0f - kGap),
                    ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
  const Ui inner{ui.face, ui.p, ImGui::GetWindowDrawList(), ui.frame};
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float width = ImGui::GetContentRegionAvail().x - (ImGui::GetScrollMaxY() > 0.0f ? 6.0f : 0.0f);
  float y = origin.y;

  y += figure_card(inner, range_figures(stats, session.fuel_in_lb()), ImVec2(origin.x, y), width) +
       kTileGap;

  // Side by side, or the hours above the other two in a narrow window.
  const bool one_row = width >= kHomeOneRow;
  const float chart_w = one_row ? std::floor((width - kTileGap * 2.0f) * 0.54f) : width;
  hours_chart(inner, stats, ImVec2(origin.x, y), ImVec2(origin.x + chart_w, y + kChartHeight));
  float x = origin.x + chart_w + kTileGap;
  float share_w = (width - chart_w - kTileGap * 2.0f) * 0.5f;
  if (!one_row) {
    y += kChartHeight + kTileGap;
    x = origin.x;
    share_w = (width - kTileGap) * 0.5f;
  }
  share_chart(inner, ImVec2(x, y), ImVec2(x + share_w, y + kChartHeight), tr("Aircraft by hours"),
              stats.aircraft, true);
  x += share_w + kTileGap;
  share_chart(inner, ImVec2(x, y), ImVec2(x + share_w, y + kChartHeight),
              tr("Airports by flights"), stats.airports, false);
  y += kChartHeight + kTileGap;

  y += flight_table(inner, state, stats, ImVec2(origin.x, y), width,
                    ImGui::GetWindowHeight() - (y - origin.y));
  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(1.0f, y - origin.y));
  ImGui::EndChild();
}

// --- Settings -------------------------------------------------------------------------

struct Flow {
  const Ui &ui;
  float x;
  float width;
  float y;
  bool first_section = true;

  void section(const std::string &title) {
    const Palette &p = ui.p;
    if (!first_section) {
      y += 14.0f;
    }
    first_section = false;
    const float box = 12.0f * 1.4f;
    label_text(ui, ImVec2(x, centred(y, box, ui.css(12.0f))), title, p.accent,
               12.0f, 0.08f, ui.face.bold);
    y += box + 4.0f;
    ui.draw->AddLine(ImVec2(x, y), ImVec2(x + width, y), p.border_strong, 1.0f);
    y += 1.0f;
  }

  void begin_setting() { y += 10.0f; }

  void end_setting(bool last = false) {
    y += 10.0f;
    if (!last) {
      ui.draw->AddLine(ImVec2(x, y), ImVec2(x + width, y), ui.p.border, 1.0f);
      y += 1.0f;
    }
  }

  void gap() { y += 6.0f; }

  void label(const std::string &value) {
    const float box = 16.0f;
    label_text(ui, ImVec2(x + 2.0f, centred(y, box, ui.css(11.0f))), value,
               ui.p.text_dim);
    y += box;
  }

  void strong(const std::string &value) {
    const float px = ui.css(15.0f);
    const float box = 15.0f * 1.4f;
    ui.draw->AddText(ui.face.semibold, px, ImVec2(x + 2.0f, centred(y, box, px)),
                     ui.p.text, fit(ui.face.semibold, px, value, width).c_str());
    y += box;
  }

  void help(const std::string &value) {
    // Held to a reading measure: a 1400px line is read once and lost on the
    // way back.
    y += paragraph(ui, ImVec2(x + 2.0f, y), std::min(width - 4.0f, 680.0f),
                   value, ui.p.text_dim);
  }

  void error(const std::string &value) {
    if (value.empty()) {
      return;
    }
    gap();
    y += paragraph(ui, ImVec2(x + 2.0f, y), width - 4.0f, value, ui.p.danger);
  }
};

void theme_picker(Flow &flow, PanelSession &session) {
  const Ui &ui = flow.ui;
  const Palette &p = ui.p;
  const float gap = 8.0f;
  const float avail = std::min(flow.width, 780.0f);
  int columns = std::clamp(static_cast<int>((avail + gap) / (180.0f + gap)), 1, 3);
  const float card_w =
      (avail - gap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
  // The text column beside the swatch, and the description wrapped into it:
  // every card as tall as the one with the most to say.
  const float text_x = 12.0f + 47.0f + 10.0f;
  const float text_w = card_w - text_x - 12.0f;
  const float desc_px = ui.css(12.0f);
  const float desc_line = 12.0f * 1.35f;
  std::size_t most_lines = 1;
  for (const ThemeOption &option : kThemes) {
    most_lines = std::max(
        most_lines,
        wrap_lines(ui.face.regular, desc_px, tr(option.description), text_w).size());
  }
  const float block =
      14.0f * 1.4f + 2.0f + desc_line * static_cast<float>(most_lines);
  const float card_h = std::max(58.0f, block + 20.0f);
  const std::uint64_t steady = ui.frame.steady_ms;

  int index = 0;
  for (const ThemeOption &option : kThemes) {
    const int col = index % columns;
    const int row = index / columns;
    const ImVec2 min(flow.x + static_cast<float>(col) * (card_w + gap),
                     flow.y + static_cast<float>(row) * (card_h + gap));
    const ImVec2 max(min.x + card_w, min.y + card_h);
    ImGui::SetCursorScreenPos(min);
    ImGui::PushID(index);
    const bool pressed = ImGui::InvisibleButton("theme", ImVec2(card_w, card_h));
    const bool hovered = ImGui::IsItemHovered();
    ImGui::PopID();
    const bool selected = session.theme() == option.theme;
    if (pressed && !selected) {
      const HudTheme theme = option.theme;
      ui.later([&session, theme, steady] { session.pick_theme(theme, steady); });
    }
    if (hovered) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    ui.draw->AddRectFilled(min, max, p.glass_card, kRadiusLg);
    if (selected) {
      ui.draw->AddRect(min, max, p.accent, kRadiusLg, 2.0f);
    } else {
      ui.draw->AddRect(min, max, hovered ? p.border_strong : p.border, kRadiusLg,
                       1.0f);
    }

    // The swatch shows the theme's own colours, whatever is being worn.
    const ImVec2 smin(min.x + 12.0f, centred(min.y, card_h, 21.0f));
    const ImVec2 smax(smin.x + 47.0f, smin.y + 21.0f);
    ui.draw->AddRectFilled(smin, smax, rgba(option.bg), 10.5f);
    ui.draw->AddRect(smin, smax, IM_COL32(128, 128, 128, 77), 10.5f, 1.0f);
    const unsigned dots[] = {option.text, option.accent, option.active};
    for (int d = 0; d < 3; ++d) {
      ui.draw->AddCircleFilled(
          ImVec2(smin.x + 7.0f + 4.5f + static_cast<float>(d) * 12.0f,
                 smin.y + 10.5f),
          4.5f, rgba(dots[d]));
    }

    const float tx = min.x + text_x;
    const float name_px = ui.css(14.0f);
    const float top = centred(min.y, card_h, block);
    ui.draw->AddText(ui.face.semibold, name_px,
                     ImVec2(tx, centred(top, 14.0f * 1.4f, name_px)), p.text,
                     tr(option.name));
    float dy = top + 14.0f * 1.4f + 2.0f;
    for (const std::string &line :
         wrap_lines(ui.face.regular, desc_px, tr(option.description), text_w)) {
      ui.draw->AddText(ui.face.regular, desc_px,
                       ImVec2(tx, centred(dy, desc_line, desc_px)), p.text_dim,
                       line.c_str());
      dy += desc_line;
    }
    ++index;
  }
  const int rows = (index + columns - 1) / columns;
  flow.y += static_cast<float>(rows) * card_h + static_cast<float>(rows - 1) * gap;
}

// A label, an entry field and the buttons that act on it, in one row.
struct RowButton {
  std::string label;
  Variant variant;
  bool enabled;
  bool *pressed;
};

bool control_row(Flow &flow, const char *id, const std::string &label,
                 char *buffer, std::size_t capacity, const FieldOptions &options,
                 std::vector<RowButton> buttons) {
  const Ui &ui = flow.ui;
  const float label_w = 150.0f;
  const float x0 = flow.x;
  label_text(ui, ImVec2(x0 + 2.0f, centred(flow.y, kInputHeight, ui.css(11.0f))),
             label, ui.p.text_dim);
  float buttons_w = 0.0f;
  for (const RowButton &b : buttons) {
    buttons_w += button_width(ui, b.label) + 8.0f;
  }
  const float field_x = x0 + label_w;
  const float field_w = std::max(120.0f, flow.width - label_w - buttons_w);
  const bool entered = field(ui, id, ImVec2(field_x, flow.y),
                             ImVec2(field_w, kInputHeight), buffer, capacity, options);
  float bx = field_x + field_w + 8.0f;
  ImGui::PushID(id);
  for (const RowButton &b : buttons) {
    const float bw = button_width(ui, b.label);
    if (button(ui, b.label.c_str(), ImVec2(bx, flow.y + 1.0f),
               ImVec2(bw, kButtonHeight), b.label, b.variant, b.enabled)) {
      *b.pressed = true;
    }
    bx += bw + 8.0f;
  }
  ImGui::PopID();
  flow.y += kInputHeight;
  return entered;
}

// A catalogue name as a pilot reads it: "am_adam" is "Adam · American male".
// A blend's own name, which follows no such pattern, is shown as it is.
std::string voice_label(const std::string &name) {
  if (name.size() < 4 || name[2] != '_') {
    return name;
  }
  const char *accent = nullptr;
  switch (name[0]) {
  case 'a': accent = tr("American"); break;
  case 'b': accent = tr("British"); break;
  case 'e': accent = tr("Spanish"); break;
  case 'f': accent = tr("French"); break;
  case 'h': accent = tr("Hindi"); break;
  case 'i': accent = tr("Italian"); break;
  case 'j': accent = tr("Japanese"); break;
  case 'p': accent = tr("Portuguese"); break;
  case 'z': accent = tr("Mandarin"); break;
  default: return name;
  }
  const char *voice = name[1] == 'f' ? tr(" female") : (name[1] == 'm' ? tr(" male") : "");
  std::string given = name.substr(3);
  given[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(given[0])));
  return given + " \xC2\xB7 " + accent + voice;
}

// The voice a pressed call is spoken in, and whether a transmission is read
// back the moment it has played (atc docs/architecture/pilot-menu.md).
// The languages a pilot can be answered in, in the words of each.
struct ReplyLanguage {
  const char *code;
  const char *name;
};
constexpr ReplyLanguage kReplyLanguages[] = {
    {"en", "English"}, {"es", "Espa\xC3\xB1ol"}, {"fr", "Fran\xC3\xA7" "ais"},
    {"it", "Italiano"}};

// The voices a pilot may pick for their own calls: the speakers of the
// language they are answered in, so a pilot flying in French sounds like one.
// The whole catalogue for a language with nobody in it.
std::vector<std::uint64_t> pilot_voices(const std::string &language) {
  std::vector<std::uint64_t> voices = tts::voices_in(language);
  if (voices.empty()) {
    for (std::uint64_t n = 1; n <= tts::voice_catalogue().size(); ++n) {
      voices.push_back(n);
    }
  }
  return voices;
}

// The voice shown for a language: the one picked when it speaks it, else
// that language's first, and English's default am_adam (12).
std::uint64_t pilot_voice_in(const std::string &language, std::uint64_t picked) {
  const std::vector<std::uint64_t> voices = pilot_voices(language);
  if (picked == 0 && language == "en") {
    picked = 12;
  }
  if (std::find(voices.begin(), voices.end(), picked) != voices.end()) {
    return picked;
  }
  return voices.front();
}

// How many radio logs the plugin keeps on disk: a stepper, because the number
// is small and a pilot nudges it rather than types it.
void logbook_settings(Flow &flow, PanelSession &session, const Ui &inner,
                      std::uint64_t steady) {
  flow.begin_setting();
  const std::uint64_t keep = session.logbook_keep();
  flow.label(tr("Logs kept"));
  flow.strong(keep == 0 ? std::string(tr("All")) : std::to_string(keep));
  flow.gap();
  const float mw = button_width(inner, "\xE2\x88\x92") + 8.0f; // a minus sign
  const float pw = button_width(inner, "+") + 8.0f;
  const bool ready = session.settings_loaded();
  if (button(inner, "logbook_fewer", ImVec2(flow.x + 2.0f, flow.y), ImVec2(mw, kButtonHeight),
             "\xE2\x88\x92", Variant::outlined, ready && keep != 1)) {
    const std::uint64_t next = keep == 0 ? 100 : keep - (keep > 10 ? 5 : 1);
    flow.ui.later([&session, next, steady] { session.set_logbook_keep(next, steady); });
  }
  if (button(inner, "logbook_more", ImVec2(flow.x + 2.0f + mw + 8.0f, flow.y),
             ImVec2(pw, kButtonHeight), "+", Variant::outlined, ready && keep != 0)) {
    const std::uint64_t next = keep >= 100 ? 0 : keep + (keep >= 10 ? 5 : 1);
    flow.ui.later([&session, next, steady] { session.set_logbook_keep(next, steady); });
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("Your conversation with ATC is written to the logbook folder inside the "
               "zoal-atc plugin folder, one file per flight, in English and in the "
               "reply language, with the filed plan and the flight's times. flights.csv there "
               "lists every flight and is always kept. Only the newest files are kept; past 100 "
               "keeps them all."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Fuel in"));
  flow.gap();
  const bool in_lb = session.fuel_in_lb();
  const float uw = std::max(button_width(inner, "kg"), button_width(inner, "lb"));
  if (button(inner, "fuel_kg", ImVec2(flow.x + 2.0f, flow.y), ImVec2(uw, kButtonHeight), "kg",
             in_lb ? Variant::outlined : Variant::filled, ready)) {
    flow.ui.later([&session, steady] { session.set_fuel_in_lb(false, steady); });
  }
  if (button(inner, "fuel_lb", ImVec2(flow.x + 2.0f + uw + 8.0f, flow.y),
             ImVec2(uw, kButtonHeight), "lb", in_lb ? Variant::filled : Variant::outlined, ready)) {
    flow.ui.later([&session, steady] { session.set_fuel_in_lb(true, steady); });
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("For the Logbook tab and the flight logs. flights.csv is always in kg."));
  flow.end_setting();
}

// Whisper's size and device (x-z7a/zoal-atc#66): a row of buttons each, like
// the HUD's mode.
void speech_settings(Flow &flow, PanelSession &session, const Ui &inner,
                     std::uint64_t steady) {
  const bool ready = session.settings_loaded();
  flow.begin_setting();
  flow.label(tr("Model"));
  flow.gap();
  {
    float bx = flow.x + 2.0f;
    for (const auto &[size, label] : {std::pair<const char *, const char *>{"small", "Small"},
                                      std::pair<const char *, const char *>{"medium", "Medium"},
                                      std::pair<const char *, const char *>{"large", "Large"}}) {
      const std::string text = tr(label);
      const float width = button_width(inner, text) + 12.0f;
      const bool chosen = session.stt_model() == size;
      const std::string id = std::string("stt_model_") + size;
      if (button(inner, id.c_str(), ImVec2(bx, flow.y),
                 ImVec2(width, kButtonHeight), text,
                 chosen ? Variant::filled : Variant::outlined, ready) &&
          !chosen) {
        const std::string picked = size;
        flow.ui.later([&session, picked, steady] { session.set_stt_model(picked, steady); });
      }
      bx += width + 6.0f;
    }
  }
  flow.y += kButtonHeight;
  flow.gap();
  if (session.stt_model() != session.stt_model_in_use()) {
    flow.help(tr("Used from the next time X-Plane starts. A model that is not on this computer "
                 "yet is downloaded then, while the small one goes on hearing you."));
    flow.gap();
  }
  flow.help(tr("Small is the one the plugin ships, and is quick everywhere. Medium (539 MB) and "
               "large (574 MB) hear clipped and accented calls better, and take about three "
               "times as long and as much memory. Choose a larger one only if this computer "
               "has the room."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Runs on"));
  flow.gap();
  const bool gpu = session.stt_gpu();
  {
    float bx = flow.x + 2.0f;
    for (const auto &[device, label] : {std::pair<const char *, const char *>{"gpu", "GPU"},
                                        std::pair<const char *, const char *>{"cpu", "CPU"}}) {
      const std::string text = tr(label);
      const float width = button_width(inner, text) + 12.0f;
      const bool chosen = gpu ? session.stt_device() == device : std::string(device) == "cpu";
      const std::string id = std::string("stt_device_") + device;
      if (button(inner, id.c_str(), ImVec2(bx, flow.y),
                 ImVec2(width, kButtonHeight), text,
                 chosen ? Variant::filled : Variant::outlined, ready && gpu) &&
          !chosen) {
        const std::string picked = device;
        flow.ui.later([&session, picked, steady] { session.set_stt_device(picked, steady); });
      }
      bx += width + 6.0f;
    }
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(gpu ? tr("The GPU is quickest, but shares the graphics card with X-Plane. If the "
                     "picture stutters as you let go of push-to-talk, move it to the CPU. The "
                     "change applies from your next call.")
                : tr("No graphics card on this computer offers itself for speech recognition, "
                     "so speech is recognised on the CPU. Updating the graphics driver may "
                     "change that."));
  flow.end_setting();
}

void calls_settings(Flow &flow, PanelSession &session, const Ui &inner,
                    std::uint64_t steady) {
  const auto &voices = tts::voice_catalogue();
  const std::uint64_t count = voices.size();
  const bool ready = session.settings_loaded() && count > 0;

  flow.label(tr("Reply language"));
  flow.gap();
  float x = flow.x + 2.0f;
  for (const ReplyLanguage &language : kReplyLanguages) {
    const float width = button_width(inner, language.name) + 12.0f;
    const bool chosen = session.language() == language.code;
    const std::string id = std::string("language_") + language.code;
    if (button(inner, id.c_str(), ImVec2(x, flow.y),
               ImVec2(width, kButtonHeight), language.name,
               chosen ? Variant::filled : Variant::outlined, ready && !chosen)) {
      const std::string code = language.code;
      const std::uint64_t voice = pilot_voice_in(code, session.my_voice());
      flow.ui.later([&session, code, voice, steady] { session.pick_language(code, voice, steady); });
    }
    x += width + 8.0f;
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("Controllers answer you in this language. Push-to-talk and typed "
            "calls are still English only: speak and type to them in English. "
            "Changing it reconnects to the console."));
  flow.end_setting();

  flow.begin_setting();
  const std::vector<std::uint64_t> offered = pilot_voices(session.language());
  const std::uint64_t shown = pilot_voice_in(session.language(), session.my_voice());
  const std::string name =
      shown >= 1 && shown <= count ? voice_label(voices[shown - 1].name) : std::string("default");
  flow.label(tr("My voice"));
  flow.strong(name);
  flow.gap();
  const float pw = button_width(inner, tr("Previous"));
  const float nw = button_width(inner, tr("Next"));
  const auto at = std::find(offered.begin(), offered.end(), shown);
  const std::size_t index = at == offered.end() ? 0 : static_cast<std::size_t>(at - offered.begin());
  if (button(inner, "voice_previous", ImVec2(flow.x + 2.0f, flow.y), ImVec2(pw, kButtonHeight),
             tr("Previous"), Variant::outlined, ready)) {
    const std::uint64_t voice = offered[index == 0 ? offered.size() - 1 : index - 1];
    flow.ui.later([&session, voice, steady] { session.pick_voice(voice, steady); });
  }
  if (button(inner, "voice_next", ImVec2(flow.x + 2.0f + pw + 8.0f, flow.y),
             ImVec2(nw, kButtonHeight), tr("Next"), Variant::outlined, ready)) {
    const std::uint64_t voice = offered[(index + 1) % offered.size()];
    flow.ui.later([&session, voice, steady] { session.pick_voice(voice, steady); });
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("A call you make with the HUD's buttons is spoken in this voice on "
            "your radio, so you hear yourself call. It is never the voice the "
            "controller on that frequency speaks in."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Auto readback"));
  flow.gap();
  const bool on = session.auto_readback();
  const std::string toggle = on ? tr("On") : tr("Off");
  if (button(inner, "auto_readback", ImVec2(flow.x + 2.0f, flow.y),
             ImVec2(button_width(inner, tr("Off")) + 12.0f, kButtonHeight), toggle,
             on ? Variant::filled : Variant::outlined, session.settings_loaded())) {
    flow.ui.later([&session, on, steady] { session.set_auto_readback(!on, steady); });
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("Reads back a clearance or instruction for you, with the readback "
            "button, once the transmission has finished playing on your radio. "
            "Off, you press the readback yourself."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Pushback tug"));
  flow.gap();
  const bool tug = session.pushback_tug();
  if (button(inner, "pushback_tug", ImVec2(flow.x + 2.0f, flow.y),
             ImVec2(button_width(inner, tr("Off")) + 12.0f, kButtonHeight), tug ? tr("On") : tr("Off"),
             tug ? Variant::filled : Variant::outlined, session.settings_loaded())) {
    flow.ui.later([&session, tug, steady] { session.set_pushback_tug(!tug, steady); });
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("Shows a tug at the other aircraft while they push back."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Typing line on the HUD"));
  flow.gap();
  const bool typing = session.hud_typing();
  if (button(inner, "hud_typing", ImVec2(flow.x + 2.0f, flow.y),
             ImVec2(button_width(inner, tr("Off")) + 12.0f, kButtonHeight), typing ? tr("On") : tr("Off"),
             typing ? Variant::filled : Variant::outlined, session.settings_loaded())) {
    flow.ui.later([&session, typing, steady] { session.set_hud_typing(!typing, steady); });
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("A line under the HUD's bar to type a call in and send with Enter, "
            "without opening this panel. Off, the HUD shows only its buttons."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Transcript on the HUD"));
  flow.gap();
  const bool transcript = session.hud_transcript();
  if (button(inner, "hud_transcript", ImVec2(flow.x + 2.0f, flow.y),
             ImVec2(button_width(inner, tr("Off")) + 12.0f, kButtonHeight),
             transcript ? tr("On") : tr("Off"), transcript ? Variant::filled : Variant::outlined,
             session.settings_loaded())) {
    flow.ui.later(
        [&session, transcript, steady] { session.set_hud_transcript(!transcript, steady); });
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("The last few transmissions under the HUD's buttons. Off, you hear "
            "them on the radio and read them in this panel's radio log."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Other aircraft on the HUD"));
  flow.gap();
  const bool overheard = session.hud_overheard();
  if (button(inner, "hud_overheard", ImVec2(flow.x + 2.0f, flow.y),
             ImVec2(button_width(inner, tr("Off")) + 12.0f, kButtonHeight),
             overheard ? tr("On") : tr("Off"), overheard ? Variant::filled : Variant::outlined,
             session.settings_loaded())) {
    flow.ui.later(
        [&session, overheard, steady] { session.set_hud_overheard(!overheard, steady); });
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("What other aircraft and their controllers say, in the HUD's transcript. "
            "Off, the HUD shows only your own exchanges; you still hear everyone on the "
            "radio and read them in this panel's radio log."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Only me and ATC in the radio log"));
  flow.gap();
  const bool own_only = session.radio_own_only();
  if (button(inner, "own_only", ImVec2(flow.x + 2.0f, flow.y),
             ImVec2(button_width(inner, tr("Off")) + 12.0f, kButtonHeight),
             own_only ? tr("On") : tr("Off"), own_only ? Variant::filled : Variant::outlined,
             session.settings_loaded())) {
    flow.ui.later([&session, own_only, steady] { session.set_radio_own_only(!own_only, steady); });
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("The radio log on Home shows only your conversation with the "
            "controller. Off, it also shows what other aircraft and their "
            "controllers say."));
  flow.end_setting();
  flow.error(session.local().error);
}

void settings(const Ui &ui, PanelSession &session, PanelViewState &state,
              ImVec2 min, ImVec2 max) {
  const std::uint64_t steady = ui.frame.steady_ms;

  // A field showing a stored value reloads when the plugin's value changes:
  // once it is first read, and after a save.
  if (session.connection_loaded() &&
      (!state.token_loaded || session.token() != state.token_stored)) {
    state.token_loaded = true;
    state.token_stored = session.token();
    set_buffer(state.token, sizeof(state.token), state.token_stored);
  }
  if (session.settings_loaded() &&
      (!state.pilot_loaded || session.simbrief_pilot_id() != state.pilot_stored)) {
    state.pilot_loaded = true;
    state.pilot_stored = session.simbrief_pilot_id();
    set_buffer(state.pilot_id, sizeof(state.pilot_id), state.pilot_stored);
  }
  // The callsign comes back cleaned, so the field is refilled with what was
  // saved rather than what was typed: "  dal-123 " is stored as DAL 123.
  if (session.settings_loaded() &&
      (!state.own_callsign_loaded ||
       session.own_callsign() != state.own_callsign_stored)) {
    state.own_callsign_loaded = true;
    state.own_callsign_stored = session.own_callsign();
    set_buffer(state.own_callsign, sizeof(state.own_callsign),
               state.own_callsign_stored);
  }

  ImGui::SetCursorScreenPos(min);
  ImGui::BeginChild("settings", ImVec2(max.x - min.x, max.y - min.y),
                    ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
  Ui inner{ui.face, ui.p, ImGui::GetWindowDrawList(), ui.frame};
  const ImVec2 origin = ImGui::GetCursorScreenPos();
  const float scrollbar = ImGui::GetScrollMaxY() > 0.0f ? 14.0f : 0.0f;
  Flow flow{inner, origin.x, ImGui::GetContentRegionAvail().x - scrollbar,
            origin.y};

  // ---- appearance ----
  flow.section(tr("Appearance"));
  flow.begin_setting();
  flow.label(tr("Theme"));
  flow.gap();
  theme_picker(flow, session);
  flow.gap();
  flow.help(tr("Applies to this panel and the HUD, and is remembered for this "
            "aircraft."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("HUD"));
  flow.gap();
  {
    const gui::HudMode mode = session.hud_mode();
    float bx = flow.x + 2.0f;
    for (const auto &[option, label] :
         {std::pair<gui::HudMode, const char *>{gui::HudMode::fixed, "Fixed"},
          std::pair<gui::HudMode, const char *>{gui::HudMode::minimized, "Minimized"}}) {
      const std::string text = tr(label);
      const float width = button_width(inner, text) + 12.0f;
      if (button(inner, option == gui::HudMode::fixed ? "hud_fixed" : "hud_minimized",
                 ImVec2(bx, flow.y), ImVec2(width, kButtonHeight), text,
                 mode == option ? Variant::filled : Variant::outlined,
                 session.settings_loaded()) &&
          mode != option) {
        const gui::HudMode picked = option;
        flow.ui.later([&session, picked, steady] { session.set_hud_mode(picked, steady); });
      }
      bx += width + 6.0f;
    }
    const std::string reset = tr("Move back to the corner");
    if (button(inner, "hud_reset_position", ImVec2(bx + 10.0f, flow.y),
               ImVec2(button_width(inner, reset) + 12.0f, kButtonHeight), reset,
               Variant::outlined, session.settings_loaded())) {
      flow.ui.later([&session, steady] { session.reset_hud_position(steady); });
    }
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("Fixed shows the whole HUD all the time. Minimized shows only its bar, and "
            "opens while you point at it and for a while after a controller calls you. "
            "Either way, drag the bar to put the HUD anywhere on the screen."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Layout"));
  flow.gap();
  {
    const gui::HudLayout layout = session.hud_layout();
    float bx = flow.x + 2.0f;
    for (const auto &[option, label] :
         {std::pair<gui::HudLayout, const char *>{gui::HudLayout::vertical, "Vertical"},
          std::pair<gui::HudLayout, const char *>{gui::HudLayout::horizontal, "Horizontal"}}) {
      const std::string text = tr(label);
      const float width = button_width(inner, text) + 12.0f;
      if (button(inner,
                 option == gui::HudLayout::vertical ? "hud_vertical" : "hud_horizontal",
                 ImVec2(bx, flow.y), ImVec2(width, kButtonHeight), text,
                 layout == option ? Variant::filled : Variant::outlined,
                 session.settings_loaded()) &&
          layout != option) {
        const gui::HudLayout picked = option;
        flow.ui.later([&session, picked, steady] { session.set_hud_layout(picked, steady); });
      }
      bx += width + 6.0f;
    }
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("Vertical stacks the calls and the menu down the side. Horizontal runs them "
            "across the screen in rows, the way the HUD was laid out before."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Traffic labels"));
  flow.gap();
  label_mode_picker(inner, session, flow.x + 2.0f, flow.y, session.settings_loaded());
  flow.y += 28.0f;
  flow.gap();
  flow.help(tr("The callsign tags over other aircraft. Hide in cockpit leaves them for the "
            "views from outside, where they are read best, and off draws none."));
  flow.end_setting();

  // ---- calls by button ----
  flow.section(tr("Calls by button"));
  flow.begin_setting();
  calls_settings(flow, session, inner, steady);
  flow.end_setting();

  // ---- speech recognition ----
  flow.section(tr("Speech recognition"));
  speech_settings(flow, session, inner, steady);

  // ---- logbook ----
  flow.section(tr("Logbook"));
  logbook_settings(flow, session, inner, steady);

  // ---- connection ----
  flow.section(tr("Connection"));
  flow.begin_setting();
  flow.label(tr("Console"));
  flow.strong(session.console_url().empty() ? gui::kUnknown
                                            : session.console_url());
  flow.gap();
  flow.help(tr("Where this plugin connects. Fixed here \xE2\x80\x94 change it in "
            "Output/preferences/zoal_atc.cfg if you run your own console."));
  flow.end_setting();

  flow.begin_setting();
  bool reveal = false;
  bool save_token = false;
  // Never gated on a save in flight: saving a token drops the socket on
  // purpose, so this is the request most likely to lose its answer, and
  // locking the field until then would take away the one control that
  // repairs a mistyped credential.
  save_token |= control_row(
      flow, "token", tr("Access token"), state.token, sizeof(state.token),
      {tr("Leave empty if the console is open"), !state.token_revealed, false,
       session.connection_loaded()},
      {{state.token_revealed ? tr("Hide") : tr("Show"), Variant::outlined, true, &reveal},
       {tr("Save token"), Variant::tonal, session.connection_loaded(), &save_token}});
  if (reveal) {
    state.token_revealed = !state.token_revealed;
  }
  if (save_token && session.connection_loaded()) {
    const std::string token = trimmed(state.token);
    ui.later([&session, token, steady] { session.save_token(token, steady); });
  }
  flow.gap();
  flow.help(tr("Authorises this aircraft with the console. Saving reconnects, so "
            "the status above tells you straight away whether it was "
            "accepted. Unlike everything else here it is stored by the "
            "plugin, not the console \xE2\x80\x94 it has to work while the "
            "console is unreachable, because it is how it becomes reachable. "
            "Save it empty to clear it."));
  flow.error(session.local().error);
  flow.end_setting();

  // ---- callsign ----
  //
  // Group flight mode (x-z7a/zoal-atc#95), for pilots flying together rather
  // than filing a plan for the sake of it. Above the flight plan it belongs
  // to: both are about who this aircraft is, and the mode is what lets the
  // name come from the pilot instead of from SimBrief.
  flow.section(tr("Callsign"));
  flow.begin_setting();
  flow.label(tr("Group flight mode"));
  flow.gap();
  const bool group = session.group_flight();
  if (button(inner, "group_flight", ImVec2(flow.x + 2.0f, flow.y),
             ImVec2(button_width(inner, tr("Off")) + 12.0f, kButtonHeight),
             group ? tr("On") : tr("Off"),
             group ? Variant::filled : Variant::outlined, session.settings_loaded())) {
    flow.ui.later(
        [&session, group, steady] { session.set_group_flight(!group, steady); });
  }
  flow.y += kButtonHeight;
  flow.gap();
  flow.help(tr("Group flying: ATC calls you the callsign below instead of the one "
            "your simulator reports from your SimBrief plan. Your filed plan, "
            "route and clearances are the same either way."));
  flow.end_setting();

  flow.begin_setting();
  bool save_callsign = false;
  save_callsign |= control_row(
      flow, "own_callsign", tr("Callsign"), state.own_callsign,
      sizeof(state.own_callsign), {tr("For example DAL123"), false, false,
                                   session.settings_loaded()},
      {{tr("Save"), Variant::tonal, session.settings_loaded(), &save_callsign}});
  if (save_callsign && session.settings_loaded()) {
    const std::string callsign = trimmed(state.own_callsign);
    ui.later(
        [&session, callsign, steady] { session.save_own_callsign(callsign, steady); });
  }
  flow.gap();
  flow.help(tr("Letters, digits and spaces, up to 12; it is saved upper cased. "
            "Used only while group flight mode is on. Save it empty to go back "
            "to the one your simulator reports."));
  flow.error(session.local().error);
  flow.end_setting();

  // ---- flight plan ----
  flow.section(tr("Flight plan"));
  flow.begin_setting();
  bool save_pilot = false;
  save_pilot |= control_row(
      flow, "pilot", tr("SimBrief pilot ID"), state.pilot_id, sizeof(state.pilot_id),
      {tr("Pilot ID"), false, false, session.settings_loaded()},
      {{tr("Save"), Variant::tonal, session.settings_loaded(), &save_pilot}});
  if (save_pilot && session.settings_loaded()) {
    const std::string id = trimmed(state.pilot_id);
    ui.later([&session, id, steady] { session.save_pilot_id(id, steady); });
  }
  flow.gap();
  flow.help(tr("Remembered for this aircraft, so an import needs no ID. Two pilots "
            "connected to one console each keep their own."));
  flow.end_setting();

  flow.begin_setting();
  flow.label(tr("Imported plan"));
  flow.strong(gui::format_plan_route(session.plan()));
  flow.gap();
  const std::string detail = gui::format_plan_detail(session.plan());
  flow.help(detail.empty() ? tr("No plan imported yet.") : detail);
  flow.gap();
  flow.gap();
  const float iw = button_width(inner, tr("Import now"));
  if (button(inner, "import", ImVec2(flow.x + 2.0f, flow.y),
             ImVec2(iw, kButtonHeight), tr("Import now"), Variant::filled,
             !session.settings().busy())) {
    ui.later([&session, steady] { session.import_now(steady); });
  }
  flow.y += kButtonHeight;
  flow.error(session.settings().error);
  flow.end_setting(true);

  ImGui::SetCursorScreenPos(origin);
  ImGui::Dummy(ImVec2(1.0f, flow.y - origin.y + 4.0f));
  ImGui::EndChild();
}

} // namespace

void setup_panel_style() {
  ImGuiStyle &style = ImGui::GetStyle();
  style.ItemSpacing = ImVec2(0.0f, 0.0f);
  style.WindowPadding = ImVec2(0.0f, 0.0f);
  style.WindowBorderSize = 0.0f;
  style.ChildBorderSize = 0.0f;
  style.ScrollbarSize = 8.0f;
  style.ScrollbarRounding = 4.0f;
  style.ScrollbarPadding = 1.0f;
  style.DisabledAlpha = 0.5f;
  ImGuiIO &io = ImGui::GetIO();
  // A window inside a sim: no ini file, no nav highlight on mouse use.
  io.ConfigWindowsMoveFromTitleBarOnly = true;
}

PanelViewResult draw_panel(PanelSession &session, PanelViewState &state,
                           const Typeface &face, const PanelFrame &frame) {
  PanelViewResult result;
  const Palette &p = palette(session.theme());
  ImGuiIO &io = ImGui::GetIO();
  const ImVec2 display = io.DisplaySize;

  ImGuiStyle &style = ImGui::GetStyle();
  style.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
  style.Colors[ImGuiCol_ScrollbarGrab] = ImGui::ColorConvertU32ToFloat4(p.border_strong);
  style.Colors[ImGuiCol_ScrollbarGrabHovered] =
      ImGui::ColorConvertU32ToFloat4(faded(p.text_dim, 0.5f));
  style.Colors[ImGuiCol_ScrollbarGrabActive] =
      ImGui::ColorConvertU32ToFloat4(faded(p.text_dim, 0.7f));

  ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
  ImGui::SetNextWindowSize(display);
  ImGui::Begin("zoal-atc panel", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoScrollWithMouse |
                   ImGuiWindowFlags_NoBringToFrontOnFocus);
  ImDrawList *draw = ImGui::GetWindowDrawList();
  const Ui ui{face, p, draw, frame};

  // The glass: mostly opaque, so text reads over a bright sky, but not a wall.
  draw->AddRectFilled(ImVec2(0.0f, 0.0f), display, p.glass, kWindowRadius);
  draw->AddRect(ImVec2(0.0f, 0.0f), display, p.border_strong, kWindowRadius, 1.0f);

  const float width = display.x - kPadX * 2.0f;
  float y = kPadTop;
  mast(ui, session, ImVec2(kPadX, y), width, result);
  y += kMastHeight + kGap;

  tabs(ui, state, ImVec2(kPadX, y));
  y += kTabsHeight + kGap;

  const std::string stale = session.freshness_message(frame.wall_ms);
  if (!stale.empty()) {
    banner(ui, ImVec2(kPadX, y), width, stale);
    y += banner_height() + kGap;
  }

  const ImVec2 content_min(kPadX, y);
  const ImVec2 content_max(display.x - kPadX, display.y - kPadBottom);
  if (state.tab == kHomeTab) {
    home(ui, session, state, content_min, content_max);
  } else if (state.tab == kTrafficTab) {
    traffic_tab(ui, session, state, content_min, content_max);
  } else if (state.tab == kLogbookTab) {
    logbook_tab(ui, session, state, content_min, content_max);
  } else {
    settings(ui, session, state, content_min, content_max);
  }

  // The whole panel is its grip: a press on anything that is not a control --
  // a field, a button, a tab, a scrollbar -- moves the window.
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsAnyItemHovered() &&
      !ImGui::IsAnyItemActive()) {
    state.moving = true;
    result.drag_started = true;
  }
  if (state.moving && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
    state.moving = false;
  }
  result.dragging = state.moving;
  if (state.moving) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
  }

  ImGui::End();
  return result;
}

} // namespace zoal_atc::ui
