#ifndef ZOAL_ATC_UI_PANEL_VIEW_HPP
#define ZOAL_ATC_UI_PANEL_VIEW_HPP

#include "kit.hpp"
#include "zoal_atc/gui/flight_stats.hpp"
#include "zoal_atc/gui/logbook.hpp"
#include "zoal_atc/gui/panel_session.hpp"
#include "zoal_atc/gui/traffic_panel.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The radio panel, drawn with Dear ImGui: what the React panel drew in a
// browser window, drawn natively so a click on it never makes X-Plane's
// "active browser" -- the state that blanks other plugins' UIs.
//
// It is a view of gui::PanelSession and nothing else: no X-Plane here, so the
// same frame can be rendered off-screen (tools/panel_preview.cpp).
namespace zoal_atc::ui {

inline constexpr int kHomeTab = 0;
inline constexpr int kTrafficTab = 1;
inline constexpr int kLogbookTab = 2;
inline constexpr int kSettingsTab = 3;

// The flight whose radio log is open on the Logbook tab.
struct OpenFlight {
  gui::LoggedFlight flight;
  std::optional<gui::FlightLog> log;  // nullopt when it is no longer kept
};

// What the view keeps between frames that the session has no business
// holding: which tab is up, what is half-typed, where the log is scrolled.
struct PanelViewState {
  int tab = 0; // kHomeTab, kTrafficTab, kLogbookTab, kSettingsTab
  gui::TrafficFilter traffic_filter = gui::TrafficFilter::all;
  gui::LogbookRange logbook_range = gui::LogbookRange::months_12;
  std::optional<OpenFlight> open_flight;
  // The CSL folder being typed, and whether the picker is open over a
  // running list (it is always shown when there are no models).
  char csl_path[1024] = {};
  bool csl_picking = false;
  char tune[32] = {};
  char say[512] = {};
  char token[512] = {};
  char pilot_id[64] = {};
  bool token_revealed = false;
  // The stored values the fields were last filled from. A field reloads only
  // when the plugin's value changes, so saving a theme does not wipe a pilot
  // ID being typed.
  bool token_loaded = false;
  std::string token_stored;
  bool pilot_loaded = false;
  std::string pilot_stored;
  // Whether the log follows the radio: true until the pilot scrolls up to
  // read something, true again the moment they come back down.
  bool stick = true;
  std::uint64_t comm_revision = 0;
  std::size_t comm_count = 0;
  int pending_below = 0;
  bool jump = false;
  // The radio log's filter (PanelSession::radio_own_only) as last drawn.
  bool own_only_drawn = false;
  // The pilot pressed on the panel away from any control and is moving it.
  bool moving = false;
};

// What the Traffic tab's presses do, run after the frame like any press.
struct TrafficActions {
  std::function<void(const std::string &)> track;  // "" clears
  std::function<void(const std::string &)> follow; // "" stops
  std::function<void(double)> zoom;                // factor
  std::function<void(double)> orbit;               // degrees clockwise
  std::function<void(const std::string &)> use_csl; // a CSL folder, by path
  std::function<void()> browse_csl;                 // the system folder dialog
  std::function<void()> rescan_csl;                 // look for folders to offer again
};

struct PanelFrame {
  std::string version;
  std::uint64_t steady_ms = 0;
  std::int64_t wall_ms = 0;
  // Presses run after the frame rather than inside it: an action can write a
  // dataref, rewrite the config file or re-dial the socket, none of which
  // belongs in a draw callback.
  std::vector<std::function<void()>> *later = nullptr;
  // The Traffic tab's picture, filled with state.traffic_filter, and what its
  // buttons do. Null where there is no traffic layer (the preview without
  // one): the tab says so.
  const gui::TrafficPanel *traffic = nullptr;
  const TrafficActions *traffic_actions = nullptr;
  // What the logbook adds up to over state.logbook_range. Null without one: the
  // figures read as no flights yet.
  const gui::LogbookStats *logbook = nullptr;
  // Reads a flight's radio log from disk, after the frame. A null one opens none.
  std::optional<gui::FlightLog> (*read_log)(const gui::LoggedFlight &) = nullptr;
};


struct PanelViewResult {
  bool close = false;
  // The panel is being dragged from anywhere that is not a control: the
  // window follows the mouse.
  bool drag_started = false;
  bool dragging = false;
};

// Sets the context's style for the panel. Once, after fonts are loaded.
void setup_panel_style();

// One frame of the panel, filling the display.
PanelViewResult draw_panel(gui::PanelSession &session, PanelViewState &state,
                           const Typeface &face, const PanelFrame &frame);

} // namespace zoal_atc::ui

#endif
