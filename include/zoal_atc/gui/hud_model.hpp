#ifndef ZOAL_ATC_GUI_HUD_MODEL_HPP
#define ZOAL_ATC_GUI_HUD_MODEL_HPP

#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace zoal_atc::gui {

// What the radio HUD shows and how its menu behaves, with no X-Plane and no
// ImGui: the window (src/xplane) draws this, and feeds it what the console
// says and what the pilot clicks. Every time is the wall clock in Unix
// milliseconds, passed in, so the rules are testable without waiting.

// One transmission as the console reports it (the panel's CommLogEntry).
struct HudEntry {
  std::string kind; // "pilot" or "atc"
  std::string text;
  std::string at;           // ISO-8601 when it was said; may be empty
  std::string spoken_by;    // controller position ("tower", ...); may be empty
  std::string addressed_to; // on an overheard line, whose it was
  bool overheard = false;   // a party-line copy addressed to someone else
};

// The HUD is not a second radio log. It answers "what did ATC just say?" with
// the panel closed: only what arrived while it was up, three lines at most,
// each for a minute.
inline constexpr std::size_t kHudLineLimit = 3;
inline constexpr std::int64_t kHudLifespanMs = 60'000;
// How long before the end a line starts to fade, so it leaves rather than
// vanishing mid-read.
inline constexpr std::int64_t kHudFadeMs = 5'000;
// Slack for the console's clock and this computer's disagreeing. A line whose
// own timestamp is older than its lifespan plus this was said before the HUD
// was looking: the plugin replays its newest cached line on attach, and a
// clearance from the last session is not news.
inline constexpr std::int64_t kHudClockSkewMs = 30'000;

struct HudLine {
  HudEntry entry;
  // When the HUD first showed it. The lifespan runs from here rather than from
  // the console's timestamp, so a skewed clock cannot cut a line short.
  std::int64_t shown_at_ms = 0;
};

// The transmissions the HUD is showing.
class HudFeed {
public:
  // A transmission arrived. Ignored when it is a line already seen (the
  // plugin replays its newest line) or was said long before now.
  void add(const HudEntry &entry, std::int64_t now_ms);
  // A new flight: what the last one was told is not this one's business.
  void clear();
  // Drops what has outlived its minute.
  void expire(std::int64_t now_ms);

  const std::vector<HudLine> &lines() const { return lines_; }
  bool empty() const { return lines_.empty(); }

private:
  bool seen_before(const HudEntry &entry) const;

  std::vector<HudLine> lines_;
  // Stamped lines recently seen, so a replay is recognised even after the
  // line itself has left the HUD.
  std::deque<HudEntry> seen_;
};

bool hud_line_fading(const HudLine &line, std::int64_t now_ms);
// 1 while a line is fresh, falling to 0 over its last kHudFadeMs.
float hud_line_opacity(const HudLine &line, std::int64_t now_ms);

// --- fixed or minimized ------------------------------------------------------
//
// Fixed shows the whole HUD all the time, which is what it always did.
// Minimized shows only its bar -- the callsign, the console light and the
// radio's annunciators -- and opens into the whole HUD while the pilot points
// at it, and for a while after a controller says something to them, so a
// clearance still pops up to be read and read back. Either way the pilot drags
// the bar to wherever on the screen they want it.
enum class HudMode { fixed, minimized };

// "minimized", or fixed for anything else, which is the default.
HudMode hud_mode_from_name(std::string_view name);
const char *hud_mode_name(HudMode mode);

// Which way the HUD's own widgets are laid out.
// Vertical stacks the bar's rows and the calls in columns down the right-hand
// side, which is what it does now. Horizontal is the older arrangement: the bar
// and the calls run across the screen in rows that wrap, which leaves more of
// the sky unobscured on a short screen and suits a wide HUD.
enum class HudLayout { vertical, horizontal };

// "horizontal", or vertical for anything else, which is the default.
HudLayout hud_layout_from_name(std::string_view name);
const char *hud_layout_name(HudLayout layout);

// How long a minimized HUD stays open after a controller's transmission to
// this aircraft is shown, and after the mouse leaves it: long enough to read a
// clearance and press its readback, and to move from the bar to a button
// without the HUD closing under the mouse.
inline constexpr std::int64_t kHudPopOutMs = 20'000;
inline constexpr std::int64_t kHudHoverGraceMs = 1'500;

// The newest controller transmission addressed to this aircraft that the HUD
// shows, as when it was shown; nullopt with none. Overheard lines and the
// pilot's own calls do not pop a minimized HUD open.
std::optional<std::int64_t> hud_newest_call_ms(const HudFeed &feed);

// HudReveal decides, frame by frame, whether a minimized HUD is open.
class HudReveal {
public:
  // `hovered` is the mouse over the HUD; `held` is anything that must not
  // close under the pilot (a menu open, the typing line being typed in, the
  // bar being dragged). `newest_call_ms` is hud_newest_call_ms of the feed.
  bool open(HudMode mode, std::int64_t now_ms, bool hovered, bool held,
            std::optional<std::int64_t> newest_call_ms);

private:
  std::optional<std::int64_t> last_held_ms_;
};

// How a line is labelled and coloured, as the panel's CommBubble does it.
enum class HudTone { pilot, surface, tower, delivery, advisory, radar, atc };

// The speaker label: this cockpit's callsign (or "You") for the pilot's own
// words, the other aircraft for an overheard pilot line, and the controller's
// position for ATC.
std::string hud_speaker(const HudEntry &entry, std::string_view own_callsign);
HudTone hud_tone(const HudEntry &entry);
// "Tower", "Clearance Delivery", ...; "ATC" for no seat or an unknown one.
std::string format_position(std::string_view position);

// Unix milliseconds for an ISO-8601 timestamp ("2026-11-07T12:00:00Z",
// fractional seconds and a +hh:mm offset allowed; no offset reads as UTC).
std::optional<std::int64_t> parse_iso8601_ms(std::string_view text);

// --- the calls a pilot can make by pressing a button -----------------------
//
// The console's pilot_menu event: what the position on one frequency would
// take now, in the order it expects to hear it (atc docs/architecture/
// pilot-menu.md). The key is the position's own and goes back unchanged; the
// sentence is what the pilot is heard to say.

struct HudCallItem {
  std::string key;
  std::string label;
  std::string sentence;
  // said is the sentence in the pilot's language, where the console offered
  // one: what the pilot's voice says. The sentence is still what is sent.
  std::string said;
  // The item that reads back the instruction outstanding.
  bool readback = false;
  // The role whose menu offered it, sent back with a press so a channel two
  // roles share delivers it to the one that recognises the key.
  std::string role;
  // A choice rather than a call: pressing it shows these, and each is a call
  // of its own (the level, the runway, the procedure).
  std::vector<HudCallItem> options;
};

struct HudCallMenu {
  std::uint64_t frequency_hz = 0;
  std::string role;
  std::string station;
  std::string station_name;
  std::uint64_t revision = 0;
  // The channel the position told the pilot to contact; zero when none.
  std::uint64_t next_frequency_hz = 0;
  std::vector<HudCallItem> items;

  const HudCallItem *readback() const;
  const HudCallItem *find(std::string_view key) const;
};

// The latest menu for each frequency and role, so changing back to a channel
// shows what its positions last offered while the console is asked again, and
// a channel two roles share shows both.
class HudCalls {
public:
  void put(HudCallMenu menu);
  // The channel's menus merged into one; null when none has arrived.
  const HudCallMenu *on(std::uint64_t frequency_hz) const;
  void clear() {
    menus_.clear();
    merged_.clear();
  }

private:
  void merge(std::uint64_t frequency_hz);

  std::vector<HudCallMenu> menus_;
  std::vector<HudCallMenu> merged_;
};

// "121.900" for 121900000 Hz.
std::string format_mhz(std::uint64_t frequency_hz);

// --- the bar's menu ----------------------------------------------------------

// What a press asks the window to do; it runs the action and reports back
// with action_succeeded / action_failed.
enum class HudAction { none, reload_plan, end_flight, open_panel };

// How long "New flight" stays armed: it throws a clearance away, and must not
// be one stray click. The same as the panel's.
inline constexpr std::int64_t kHudArmedMs = 5'000;
// What an armed "New flight" asks for: the key of its label, for tr(). In the
// air the next press takes the clearance down with the flight, and the pilot
// flies on with no strip (x-z7a/atc#1477), so the button says so.
const char *confirm_new_flight_label(bool airborne);
// How long a button shows what it just did, in place of its label.
inline constexpr std::int64_t kHudDoneMs = 3'000;

class HudMenu {
public:
  // The handle: opens or closes the menu, forgetting an armed press, a
  // finished one and an error.
  void toggle();

  // The three buttons. Each returns the action to run, or none when the press
  // only changed the menu (arming New flight) or the button is disabled.
  HudAction press_reload(std::int64_t now_ms);
  HudAction press_new_flight(std::int64_t now_ms);
  HudAction press_open_panel();

  void action_succeeded(HudAction action, std::int64_t now_ms);
  void action_failed(HudAction action, const std::string &error);
  void dismiss_error() { error_.clear(); }

  // Lapses an armed New flight and a finished button's label.
  void tick(std::int64_t now_ms);

  // Whether the console is up, connected and subscribed; buttons that reach it
  // are disabled until it is.
  void set_ready(bool ready) { ready_ = ready; }

  bool open() const { return open_; }
  bool busy() const { return busy_; }
  bool armed() const { return armed_; }
  // Whether the aircraft is in the air, for what the armed button says.
  void set_airborne(bool airborne) { airborne_ = airborne; }
  bool airborne() const { return airborne_; }
  // The action whose button shows its "done" label, or none.
  HudAction done() const { return done_; }
  const std::string &error() const { return error_; }
  bool reload_enabled() const { return ready_ && !busy_; }
  bool new_flight_enabled() const { return ready_ && !busy_; }
  bool open_panel_enabled() const { return ready_; }

private:
  HudAction start(HudAction action);

  bool open_ = false;
  bool ready_ = false;
  bool busy_ = false;
  bool armed_ = false;
  bool airborne_ = false;
  std::int64_t armed_at_ms_ = 0;
  HudAction done_ = HudAction::none;
  std::int64_t done_at_ms_ = 0;
  std::string error_;
};

} // namespace zoal_atc::gui

#endif
