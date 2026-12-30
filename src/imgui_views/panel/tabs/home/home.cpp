#include "panel/tabs/home/home.hpp"
#include "panel/canvas.hpp"
#include "panel/components/charts.hpp"
#include "panel/components/logbook_words.hpp"
#include "panel/components/tile.hpp"
#include "panel/tabs/home/comm_log.hpp"
#include "panel/widgets.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

// The Home tab: the flight and its plan, what the logbook adds up to, and
// the radio with the composer docked under it.
namespace zoal_atc::ui::panel {
using gui::PanelSession;
using zoal_atc::gui::tr;

// The shape of the last 30 days in a corner: no axis, the Logbook tab has that.
void sparkline(const Canvas &canvas, const std::vector<gui::FlightBar> &bars, ImVec2 min,
               ImVec2 max) {
  const std::uint64_t most = most_minutes(bars);
  if (bars.empty()) {
    return;
  }
  const float slot = (max.x - min.x) / static_cast<float>(bars.size());
  const float width = std::max(1.5f, slot - 2.0f);
  for (std::size_t i = 0; i < bars.size(); ++i) {
    const float x = min.x + slot * static_cast<float>(i);
    canvas.draw->AddRectFilled(ImVec2(x, max.y - 1.0f), ImVec2(x + width, max.y),
                               canvas.p.border_strong);
    if (bars[i].minutes > 0) {
      const float share = static_cast<float>(bars[i].minutes) / static_cast<float>(most);
      column(canvas.draw, x, width, max.y, std::max(2.0f, share * (max.y - min.y)),
             canvas.p.accent);
    }
  }
}

// A card that opens the Logbook tab.
void logbook_tile(const Canvas &canvas, PanelViewState &state, const char *id, ImVec2 min,
                  ImVec2 size, const std::string &label, const std::string &value,
                  const std::string &detail) {
  const ImVec2 max(min.x + size.x, min.y + size.y);
  card(canvas, min, max);
  ImGui::SetCursorScreenPos(min);
  if (ImGui::InvisibleButton(id, size)) {
    state.tab = kLogbookTab;
    state.open_flight.reset();
  }
  if (ImGui::IsItemHovered()) {
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    canvas.draw->AddRectFilled(min, max, faded(canvas.p.accent, 0.06f), kRadiusLg);
  }
  tile(canvas, id, min, size, label, value, detail, false, nullptr);
}

// Home's top: the flight and its plan on one card, then what the logbook says.
// One row, or the flight above its figures in a narrow window. Returns its height.
float home_cards(const Canvas &canvas, PanelSession &session, PanelViewState &state, ImVec2 min,
                 float width) {
  const Palette &p = canvas.p;
  const std::uint64_t steady = canvas.frame.steady_ms;
  const std::int64_t wall = canvas.frame.wall_ms;
  const bool dim = !session.reachable();
  const bool busy = session.home().busy();
  const bool one_row = width >= kHomeOneRow;
  const float unit = one_row ? (width - kTileGap * 3.0f) / 5.0f : (width - kTileGap * 2.0f) / 3.0f;

  // ---- the flight ----
  const ImVec2 flight_size(one_row ? unit * 2.0f : width, kTileHeight);
  const ImVec2 flight_max(min.x + flight_size.x, min.y + kTileHeight);
  card(canvas, min, flight_max);
  // Armed is a warning colour: the next press throws a clearance away.
  // In the air it says what the press drops (x-z7a/atc#1477).
  const bool airborne = session.telemetry().has_value() && !session.telemetry()->on_ground;
  const TileAction new_flight{session.armed() ? tr(gui::confirm_new_flight_label(airborne))
                                              : tr("New flight"),
                              !busy,
                              [&session, steady, wall] { session.press_new_flight(steady, wall); },
                              session.armed() ? Variant::warn : Variant::text};
  const auto &plan = session.plan();
  const TileAction import{plan.has_value() && plan->has_plan ? tr("Reload") : "SimBrief", !busy,
                          [&session, steady] { session.import_plan(steady); }};
  const float left = std::floor(flight_size.x * 0.42f);
  tile(canvas, "flight", min, ImVec2(left, kTileHeight), tr("Flight"),
       session.callsign().empty() ? tr("waiting") : session.callsign(), session.lifecycle(), dim,
       &new_flight);
  canvas.draw->AddLine(ImVec2(min.x + left, min.y + 12.0f),
                       ImVec2(min.x + left, flight_max.y - 12.0f), p.border_strong, 1.0f);
  tile(canvas, "plan", ImVec2(min.x + left, min.y), ImVec2(flight_size.x - left, kTileHeight),
       tr("Filed plan"), gui::format_plan_route(plan), gui::format_plan_detail(plan), dim, &import);

  // ---- the logbook ----
  const gui::LogbookStats &stats = figures(canvas);
  const float y = one_row ? min.y : min.y + kTileHeight + kTileGap;
  float x = one_row ? flight_max.x + kTileGap : min.x;
  const ImVec2 size(unit, kTileHeight);
  const std::string hours = gui::format_hours(stats.recent.block_minutes);
  logbook_tile(canvas, state, "recent", ImVec2(x, y), size, tr("Last 30 days"), hours,
               stats.recent.flights == 0 ? tr("No flights") : count_flights(stats.recent.flights));
  const float spark_left =
      x + 12.0f + measure(canvas.face.semibold, canvas.css(19.0f), hours).x + 20.0f;
  sparkline(canvas, stats.recent_days,
            ImVec2(std::max(spark_left, x + unit - 12.0f - 120.0f), y + 32.0f),
            ImVec2(x + unit - 12.0f, y + kTileHeight - 14.0f));
  x += unit + kTileGap;

  std::string detail = count_flights(stats.career.flights);
  if (stats.career.landings > 0) {
    detail += " \xC2\xB7 " + gui::format_thousands(stats.career.landings) + tr(" landings");
  }
  logbook_tile(canvas, state, "career", ImVec2(x, y), size, tr("Total time"),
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
  logbook_tile(canvas, state, "last", ImVec2(x, y), size, tr("Last flight"), last_route,
               last_detail);
  return one_row ? kTileHeight : kTileHeight * 2.0f + kTileGap;
}

void home(const Canvas &canvas, PanelSession &session, PanelViewState &state, ImVec2 min,
          ImVec2 max) {
  const Palette &p = canvas.p;
  const float width = max.x - min.x;
  const std::uint64_t steady = canvas.frame.steady_ms;
  const bool busy = session.home().busy();
  const float y = min.y + home_cards(canvas, session, state, min, width) + kGap;

  // ---- the radio: everything the cards leave ----
  const ImVec2 cmin(min.x, y);
  const ImVec2 cmax(max.x, max.y);
  canvas.draw->AddRectFilled(cmin, cmax, p.glass_card, kRadiusLg);
  canvas.draw->AddRect(cmin, cmax, p.border, kRadiusLg, 1.0f);
  const float ix = cmin.x + 12.0f;
  const float iw = cmax.x - cmin.x - 24.0f;
  float cy = cmin.y + 10.0f;

  const float head = 16.0f;
  label_text(canvas, ImVec2(ix + 2.0f, centred(cy, head, canvas.css(11.0f))), tr("Radio"),
             p.text_dim);
  // The receive light, beside the radio's name.
  const ImU32 led = session.reachable() ? p.active : p.warn;
  const ImVec2 led_at(ix + 2.0f + label_width(canvas, tr("Radio")) + 10.0f, cy + head * 0.5f);
  canvas.draw->AddCircleFilled(led_at, 7.0f, faded(led, 0.15f));
  canvas.draw->AddCircleFilled(led_at, 4.0f, led);
  const std::string dropped = gui::format_dropped_events(session.link().dropped_events);
  if (!dropped.empty()) {
    const float dw = label_width(canvas, dropped);
    label_text(canvas, ImVec2(ix + iw - 2.0f - dw, centred(cy, head, canvas.css(11.0f))), dropped,
               p.text_dim);
  }
  cy += head + 8.0f;
  canvas.draw->AddLine(ImVec2(ix, cy), ImVec2(ix + iw, cy), p.border, 1.0f);
  cy += 8.0f;

  const std::string &error = session.home().error;
  const float error_h = error.empty() ? 0.0f : paragraph_height(canvas, iw, error) + 8.0f;
  const float composer_h = 1.0f + 8.0f + kInputHeight;
  const float log_bottom = cmax.y - 12.0f - composer_h - 8.0f - error_h;
  comm_log(canvas, session, state, ImVec2(ix, cy), ImVec2(iw, std::max(40.0f, log_bottom - cy)));

  float by = log_bottom + 8.0f;
  if (!error.empty()) {
    paragraph(canvas, ImVec2(ix, by), iw, error, p.danger);
    by += error_h;
  }

  // ---- the composer: docked to the log, as a chat's input is ----
  canvas.draw->AddLine(ImVec2(ix, by), ImVec2(ix + iw, by), p.border, 1.0f);
  by += 1.0f + 8.0f;
  const float tune_w = button_width(canvas, tr("Tune"));
  const float send_w = button_width(canvas, tr("Send"));
  const float bdy = (kInputHeight - kButtonHeight) * 0.5f;
  float x = ix;

  // Tuning is a radio action, so it lives with the radio. Narrow: a frequency
  // is six characters and a transmission is a sentence.
  bool tune = field(canvas, "tune", ImVec2(x, by), ImVec2(110.0f, kInputHeight), state.tune,
                    sizeof(state.tune), {"118.800", false, true});
  x += 110.0f + 6.0f;
  tune |= button(canvas, "tune_button", ImVec2(x, by + bdy), ImVec2(tune_w, kButtonHeight),
                 tr("Tune"), Variant::tonal, !busy);
  x += tune_w + 12.0f;
  if (tune && !busy) {
    const std::string value = trimmed(state.tune);
    if (!value.empty()) {
      canvas.later([&session, value, steady] { session.tune(value, steady); });
      state.tune[0] = '\0';
    }
  }

  const float say_w = std::max(120.0f, ix + iw - x - 6.0f - send_w);
  bool send = field(canvas, "say", ImVec2(x, by), ImVec2(say_w, kInputHeight), state.say,
                    sizeof(state.say), {tr("Type a transmission\xE2\x80\xA6")});
  // Shut while the cockpit is still saying something on the channel: a typed
  // call is keying up, and the line waits in the box (x-z7a/atc#1143).
  const bool clear = session.may_key_up();
  send |= button(canvas, "send", ImVec2(x + say_w + 6.0f, by + bdy), ImVec2(send_w, kButtonHeight),
                 tr("Send"), Variant::filled, !busy && clear);
  if (send && !busy && clear) {
    const std::string value = trimmed(state.say);
    if (!value.empty()) {
      canvas.later([&session, value, steady] { session.transmit(value, steady); });
      state.say[0] = '\0';
    }
  }
}

} // namespace zoal_atc::ui::panel
