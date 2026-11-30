#include "plugin_new_flight.hpp"

#include "plugin_runtime.hpp"
#include "sim_datarefs.hpp"

#include <string>

namespace zoal_atc::xplane::plugin {

namespace {

struct AutoNewFlightActions {
  bool end_flight_pending = false;
  bool reload_plan_pending = false;
  bool was_paused = false;
  bool airport_changed_while_paused = false;
  std::uint64_t unpaused_at_ms = 0;
  std::uint64_t last_queued_ms = 0;
};
AutoNewFlightActions g_auto_new_flight_actions;
constexpr std::uint64_t kAutoNewFlightCooldownMs = 30'000;
constexpr std::uint64_t kAirportChangeAfterUnpauseWindowMs = 15'000;

} // namespace

void queue_auto_new_flight(std::string_view reason, std::uint64_t now_ms) {
  if (g_auto_new_flight_actions.last_queued_ms != 0 &&
      now_ms - g_auto_new_flight_actions.last_queued_ms <
          kAutoNewFlightCooldownMs) {
    return;
  }
  g_auto_new_flight_actions.end_flight_pending = true;
  g_auto_new_flight_actions.reload_plan_pending = true;
  g_auto_new_flight_actions.last_queued_ms = now_ms;
  log_line("new flight detected (" + std::string(reason) +
           "): auto reset and SimBrief reload queued");
}

void note_airport_changed(std::uint64_t now_ms) {
  if (g_auto_new_flight_actions.was_paused) {
    g_auto_new_flight_actions.airport_changed_while_paused = true;
  } else if (g_auto_new_flight_actions.unpaused_at_ms != 0 &&
             now_ms - g_auto_new_flight_actions.unpaused_at_ms <=
                 kAirportChangeAfterUnpauseWindowMs) {
    queue_auto_new_flight("airport changed just after unpause", now_ms);
  }
}

void detect_airport_change_new_flight(std::uint64_t now_ms) {
  const bool paused = read_i(g_datarefs.paused) != 0;
  if (g_auto_new_flight_actions.was_paused && !paused) {
    g_auto_new_flight_actions.unpaused_at_ms = now_ms;
    if (g_auto_new_flight_actions.airport_changed_while_paused) {
      queue_auto_new_flight("airport changed while paused", now_ms);
      g_auto_new_flight_actions.airport_changed_while_paused = false;
    }
  }
  g_auto_new_flight_actions.was_paused = paused;
}

void run_auto_new_flight_actions(std::uint64_t now_ms) {
  if (!g_auto_new_flight_actions.end_flight_pending &&
      !g_auto_new_flight_actions.reload_plan_pending) {
    return;
  }
  if (g_auto_new_flight_actions.end_flight_pending) {
    const auto accepted = g_gui_bridge.submit(
        R"({"action":"end_flight_session"})", now_ms, zoal_atc::gui::GuiView::panel);
    if (accepted.accepted) {
      g_auto_new_flight_actions.end_flight_pending = false;
    }
  }
  if (g_auto_new_flight_actions.reload_plan_pending) {
    const auto accepted = g_gui_bridge.submit(
        R"({"action":"refresh_flight_plan","payload":{"pilotId":""}})", now_ms,
        zoal_atc::gui::GuiView::panel);
    if (accepted.accepted) {
      g_auto_new_flight_actions.reload_plan_pending = false;
    }
  }
}

} // namespace zoal_atc::xplane::plugin
