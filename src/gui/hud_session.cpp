#include "zoal_atc/gui/hud_session.hpp"
#include "zoal_atc/gui/i18n.hpp"

#include "zoal_atc/transport/json_util.hpp"

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <utility>

namespace zoal_atc::gui {

namespace {

using transport::json_raw_field;
using transport::json_unquote;

// Messages drained per frame. The bridge caps the queue; this caps the work.
constexpr std::size_t kMaxMessagesPerPump = 64;
constexpr std::uint64_t kMenuRetryMs = 2'000;
constexpr int kMenuRetries = 3;

// The entry the light is on: the one with this key if it can still be
// selected, otherwise the first that can, which is where a menu that changed
// under the pilot leaves it. Null only when there are no entries at all
// ("No action" can always be selected).
const HudPick *lit_entry(const std::vector<HudPick> &entries, const std::string &key) {
  for (const HudPick &entry : entries) {
    if (entry.enabled && entry.key == key) {
      return &entry;
    }
  }
  for (const HudPick &entry : entries) {
    if (entry.enabled) {
      return &entry;
    }
  }
  return nullptr;
}

// Top-level fields only: an envelope wraps a console payload with keys of its
// own ("kind" in a comm_log entry), which must not answer for the envelope.
std::optional<std::string> top_string(const std::string &json,
                                      std::string_view key) {
  const auto raw = json_raw_field(json, key);
  if (!raw.has_value()) {
    return std::nullopt;
  }
  return json_unquote(*raw);
}

bool top_bool(const std::string &json, std::string_view key) {
  const auto raw = json_raw_field(json, key);
  return raw.has_value() && *raw == "true";
}

std::optional<std::uint64_t> top_uint(const std::string &json,
                                      std::string_view key) {
  const auto raw = json_raw_field(json, key);
  if (!raw.has_value() || raw->empty()) {
    return std::nullopt;
  }
  std::uint64_t value = 0;
  for (const char c : *raw) {
    if (c < '0' || c > '9') {
      return std::nullopt;
    }
    value = value * 10 + static_cast<std::uint64_t>(c - '0');
  }
  return value;
}

const char *action_name(HudAction action) {
  switch (action) {
  case HudAction::reload_plan:
    return "refresh_flight_plan";
  case HudAction::end_flight:
    return "end_flight_session";
  case HudAction::open_panel:
    return "open_panel";
  case HudAction::none:
    break;
  }
  return "";
}

std::string request_json(const std::string &action) {
  // The reload names no pilot ID: the plugin's own SimBrief ID is used, as the
  // React HUD's empty pilotId asked for.
  if (action == "refresh_flight_plan") {
    return R"({"action":"refresh_flight_plan","payload":{"pilotId":""}})";
  }
  return R"({"action":")" + transport::json_escape(action) + R"("})";
}

} // namespace

HudTheme hud_theme_from_name(const std::string &name) {
  if (name == "daylight") {
    return HudTheme::daylight;
  }
  if (name == "night") {
    return HudTheme::night;
  }
  return HudTheme::graphite;
}

// One button: a call, or a choice whose options are calls.
static std::optional<HudCallItem> parse_call_item(const std::string &element, bool top) {
  HudCallItem item;
  item.key = top_string(element, "key").value_or("");
  item.label = top_string(element, "label").value_or("");
  item.sentence = top_string(element, "sentence").value_or("");
  item.said = top_string(element, "said").value_or("");
  item.readback = top_bool(element, "readback");
  if (top) {
    if (const auto raw = json_raw_field(element, "options")) {
      if (const auto options = transport::json_array_elements(*raw)) {
        for (const std::string &option : *options) {
          if (auto parsed = parse_call_item(option, false)) {
            item.options.push_back(std::move(*parsed));
          }
        }
      }
    }
  }
  if (item.key.empty()) {
    return std::nullopt;
  }
  if (!item.options.empty()) {
    if (item.label.empty()) {
      item.label = item.key;
    }
    return item;
  }
  // A button with nothing to say is not one a pilot can press.
  if (item.sentence.empty()) {
    return std::nullopt;
  }
  if (item.label.empty()) {
    item.label = item.sentence;
  }
  return item;
}

std::optional<HudCallMenu> parse_call_menu(const std::string &payload_json) {
  HudCallMenu menu;
  menu.frequency_hz = top_uint(payload_json, "frequencyHz").value_or(0);
  if (menu.frequency_hz == 0) {
    return std::nullopt;
  }
  menu.role = top_string(payload_json, "role").value_or("");
  menu.station = top_string(payload_json, "station").value_or("");
  menu.station_name = top_string(payload_json, "stationName").value_or("");
  menu.revision = top_uint(payload_json, "revision").value_or(0);
  menu.next_frequency_hz = top_uint(payload_json, "nextFrequencyHz").value_or(0);
  if (const auto raw = json_raw_field(payload_json, "items")) {
    if (const auto elements = transport::json_array_elements(*raw)) {
      for (const std::string &element : *elements) {
        if (auto item = parse_call_item(element, true)) {
          menu.items.push_back(std::move(*item));
        }
      }
    }
  }
  return menu;
}

std::optional<HudEntry> parse_hud_entry(const std::string &payload_json) {
  HudEntry entry;
  entry.text = top_string(payload_json, "text").value_or("");
  if (entry.text.empty()) {
    return std::nullopt;
  }
  entry.kind = top_string(payload_json, "kind").value_or("");
  entry.at = top_string(payload_json, "at").value_or("");
  entry.spoken_by = top_string(payload_json, "spokenBy").value_or("");
  entry.addressed_to = top_string(payload_json, "addressedTo").value_or("");
  entry.overheard = top_bool(payload_json, "overheard");
  return entry;
}

namespace {

// A cruising level as a pilot reads it off a plan: a flight level from 18,000
// feet, feet below.
std::string level_of(double feet) {
  if (feet <= 0.0) {
    return "";
  }
  const auto rounded = static_cast<long long>(feet / 100.0 + 0.5);
  if (rounded >= 180) {
    return "FL" + std::to_string(rounded);
  }
  return std::to_string(rounded * 100) + " ft";
}

} // namespace

std::optional<HudPlanNotice> parse_plan_notice(const std::string &event,
                                               const std::string &payload_json) {
  HudPlanNotice notice;
  if (event == "flight_plan_failed") {
    notice.kind = HudPlanNotice::Kind::failed;
    notice.error = top_string(payload_json, "error").value_or("");
    const std::string at = top_string(payload_json, "at").value_or("");
    notice.at_ms = parse_iso8601_ms(at).value_or(0);
    notice.key = "failed:" + at + ":" + notice.error;
    return notice;
  }
  if (event != "flight_plan" || !top_bool(payload_json, "hasPlan")) {
    return std::nullopt;
  }
  notice.destination = top_string(payload_json, "destination").value_or("");
  if (notice.destination.empty()) {
    return std::nullopt;
  }
  notice.kind = top_bool(payload_json, "newFlight") ? HudPlanNotice::Kind::new_flight
                                                    : HudPlanNotice::Kind::filed;
  notice.origin = top_string(payload_json, "origin").value_or("");
  notice.route = top_string(payload_json, "route").value_or("");
  std::string detail;
  for (const std::string &part :
       {top_string(payload_json, "callsign").value_or(""),
        level_of(json_raw_field(payload_json, "cruiseAltFt").has_value()
                     ? std::strtod(json_raw_field(payload_json, "cruiseAltFt")->c_str(), nullptr)
                     : 0.0),
        top_string(payload_json, "aircraftIcao").value_or("")}) {
    if (part.empty()) {
      continue;
    }
    if (!detail.empty()) {
      detail += "  \xC2\xB7  ";
    }
    detail += part;
  }
  notice.detail = detail;
  const std::string at = top_string(payload_json, "importedAt").value_or("");
  notice.at_ms = parse_iso8601_ms(at).value_or(0);
  notice.key = "filed:" + at + ":" + notice.origin + ":" + notice.destination;
  return notice;
}

HudSession::HudSession(GuiBridge &bridge) : bridge_(bridge) {}

void HudSession::attach(std::uint64_t steady_ms) {
  attached_ = true;
  menu_.set_ready(true);
  bridge_.attach_panel(steady_ms, GuiView::hud);
  settings_asked_ = false;
}

void HudSession::detach() {
  if (!attached_) {
    return;
  }
  attached_ = false;
  menu_.set_ready(false);
  pending_.clear();
  pick_cancel();
  bridge_.detach_panel(GuiView::hud);
}

void HudSession::set_visible(bool visible, std::uint64_t steady_ms) {
  if (attached_) {
    bridge_.set_panel_visible(visible, steady_ms, GuiView::hud);
  }
}

void HudSession::pump(std::uint64_t steady_ms, std::int64_t wall_ms) {
  if (attached_ && !settings_asked_) {
    // The theme is the plugin's to say; until it answers, the default stands.
    // Asked here rather than on attach: the plugin attaches the HUD while it
    // is still starting, before the handler that answers is installed.
    settings_asked_ = true;
    std::string ignored;
    send("settings", Pending{Request::settings, HudAction::none}, steady_ms,
         ignored);
  }
  if (attached_) {
    for (const JsMessage &message :
         bridge_.take_js_messages(kMaxMessagesPerPump, GuiView::hud)) {
      handle(message.payload, steady_ms, wall_ms);
    }
  }
  if (plan_notice_.has_value() &&
      wall_ms - plan_notice_->shown_at_ms >= kHudPlanNoticeMs) {
    plan_notice_.reset();
  }
  if (picking_ && (pick_entries().empty() ||
                   (!pick_held_ && steady_ms > pick_touched_ms_ &&
                    steady_ms - pick_touched_ms_ >= kHudPickIdleMs))) {
    // The menu went from under the pilot, or it was left up with nobody
    // holding the button (a choice's options) and nobody chose: shut. A button
    // that is still down keeps it, however long.
    pick_cancel();
  }
  if (attached_ && reachable_ && auto_readback_) {
    // A readback held back for a busy channel goes once it is clear.
    maybe_read_back(steady_ms, wall_ms);
  }
  if (attached_ && reachable_ && active_hz_ != 0) {
    if (asked_hz_ != active_hz_ || !asked_reachable_) {
      menu_retries_left_ = kMenuRetries;
      ask_for_menu(steady_ms);
    } else if (!calls() && menu_retries_left_ > 0 && steady_ms >= next_menu_retry_ms_) {
      // Older consoles may have stamped the first request with pre-retune
      // telemetry, and routing cannot answer before it has an aircraft record.
      --menu_retries_left_;
      ask_for_menu(steady_ms);
    }
  }
  spoken_.erase(std::remove_if(spoken_.begin(), spoken_.end(),
                               [wall_ms](const HeldLine &said) {
                                 return wall_ms - said.held_at_ms > kHudHoldMs;
                               }),
                spoken_.end());
  // A line whose voice never started is not lost: shown once it has waited
  // long enough that nothing is still going to say it.
  for (auto it = held_.begin(); it != held_.end();) {
    if (wall_ms - it->held_at_ms >= kHudHoldMs) {
      feed_.add(it->entry, wall_ms);
      it = held_.erase(it);
    } else {
      ++it;
    }
  }
  menu_.tick(wall_ms);
  feed_.expire(wall_ms);
}

void HudSession::reply_spoken(const std::string &text, std::int64_t wall_ms) {
  for (auto it = held_.begin(); it != held_.end(); ++it) {
    if (it->entry.text == text) {
      feed_.add(it->entry, wall_ms);
      held_.erase(it);
      return;
    }
  }
  // Not here yet: remembered, so it is shown the moment it arrives.
  HudEntry said;
  said.text = text;
  spoken_.push_back(HeldLine{said, wall_ms});
  constexpr std::size_t kSpokenKept = 8;
  if (spoken_.size() > kSpokenKept) {
    spoken_.erase(spoken_.begin());
  }
}

void HudSession::set_radio(int com, std::uint64_t active_hz,
                           std::uint64_t) {
  com_ = (com == 2) ? 2 : 1;
  active_hz_ = active_hz;
}

std::string HudSession::radio_fields() const {
  return R"("transmit_com":)" + std::to_string(com_) +
         R"(,"frequency_hz":)" + std::to_string(active_hz_);
}

void HudSession::ask_for_menu(std::uint64_t steady_ms) {
  asked_hz_ = active_hz_;
  asked_reachable_ = true;
  next_menu_retry_ms_ = steady_ms + kMenuRetryMs;
  std::string ignored;
  send_json(R"({"action":"pilot_menu","payload":{)" + radio_fields() + "}}",
            Pending{Request::menu, HudAction::none, "", "", active_hz_},
            steady_ms, ignored);
}

void HudSession::press_call(const std::string &key, std::uint64_t steady_ms,
                            std::int64_t) {
  if (key == kHudPickNone) {
    // "No action", pressed with the mouse.
    pick_cancel();
    return;
  }
  const HudCallMenu *menu = calls();
  const HudCallItem *item = menu == nullptr ? nullptr : menu->find(key);
  if (item == nullptr || in_flight_.count(key) > 0) {
    return;
  }
  if (!item->options.empty()) {
    // A choice: its options are the calls.
    toggle_choice(key);
    return;
  }
  if (!may_key_up()) {
    // A press is keying up (x-z7a/atc#1143): shut while RX is lit.
    return;
  }
  open_choice_.clear();
  picking_ = false;
  pick_held_ = false;
  pick_key_.clear();
  call_error_.clear();
  const std::string request =
      R"({"action":"pilot_call","payload":{"key":")" +
      transport::json_escape(item->key) + R"(","sentence":")" +
      transport::json_escape(item->sentence) + R"(","said":")" +
      transport::json_escape(item->said) + R"(","role":")" +
      transport::json_escape(item->role) + R"(",)" + radio_fields() + "}}";
  // The pilot hears themselves say it in their language where the console
  // offered the words; the English sentence is what is sent either way.
  const bool translated = !item->said.empty();
  std::string error;
  if (!send_json(request,
                 Pending{Request::call, HudAction::none, item->key,
                         translated ? item->said : item->sentence, active_hz_,
                         translated ? ui_language() : std::string()},
                 steady_ms, error)) {
    call_error_ = error.empty() ? tr("the call could not be sent") : error;
    return;
  }
  in_flight_.insert(item->key);
}

void HudSession::toggle_choice(const std::string &key) {
  open_choice_ = open_choice_ == key ? std::string() : key;
}

const HudCallItem *HudSession::open_choice() const {
  if (open_choice_.empty()) {
    return nullptr;
  }
  const HudCallMenu *menu = calls();
  const HudCallItem *item = menu == nullptr ? nullptr : menu->find(open_choice_);
  return item != nullptr && !item->options.empty() ? item : nullptr;
}

std::vector<HudPick> HudSession::pick_entries() const {
  std::vector<HudPick> entries;
  const HudCallMenu *menu = calls();
  // A call is keying up, so it is shut while another voice is on the channel
  // (x-z7a/atc#1143), and while it is in flight; the strip dims the same ones.
  const bool free_to_call = may_key_up();
  if (const HudCallItem *open = open_choice()) {
    for (const HudCallItem &option : open->options) {
      entries.push_back(
          HudPick{option.key, option.label, free_to_call && !call_in_flight(option.key), false, false});
    }
  } else if (menu != nullptr) {
    if (menu->next_frequency_hz != 0 && menu->next_frequency_hz != active_hz_) {
      entries.push_back(HudPick{kHudPickNext, format_mhz(menu->next_frequency_hz), true, false, false});
    }
    for (const HudCallItem &item : menu->items) {
      entries.push_back(HudPick{item.key, item.label, free_to_call && !call_in_flight(item.key),
                                !item.options.empty(), item.readback});
    }
  }
  if (!entries.empty()) {
    entries.push_back(HudPick{kHudPickNone, "No action", true, false, false});
  }
  return entries;
}

std::string HudSession::pick_lit() const {
  if (!picking_) {
    return std::string();
  }
  const std::vector<HudPick> entries = pick_entries();
  const HudPick *lit = lit_entry(entries, pick_key_);
  return lit == nullptr ? std::string() : lit->key;
}

void HudSession::pick_open(std::uint64_t steady_ms) {
  if (pick_entries().empty()) {
    // Nothing to choose from: no menu to open.
    return;
  }
  picking_ = true;
  pick_held_ = true;
  // Nothing is chosen until the pilot moves the light: a press and a release
  // with no step between is no call.
  pick_key_ = kHudPickNone;
  pick_touched_ms_ = steady_ms;
}

void HudSession::pick_move(int step, std::uint64_t steady_ms) {
  if (!picking_ || step == 0) {
    return;
  }
  const std::vector<HudPick> entries = pick_entries();
  const HudPick *lit = lit_entry(entries, pick_key_);
  if (lit == nullptr) {
    // The menu went altogether.
    pick_cancel();
    return;
  }
  const std::size_t count = entries.size();
  const std::size_t at = static_cast<std::size_t>(lit - entries.data());
  for (std::size_t i = 1; i <= count; ++i) {
    const std::size_t next = step > 0 ? (at + i) % count : (at + count - i % count) % count;
    if (entries[next].enabled) {
      pick_key_ = entries[next].key;
      break;
    }
  }
  pick_touched_ms_ = steady_ms;
}

void HudSession::pick_select(std::uint64_t steady_ms, std::int64_t wall_ms) {
  pick_held_ = false;
  if (!picking_) {
    return;
  }
  const std::vector<HudPick> entries = pick_entries();
  const HudPick *lit = lit_entry(entries, pick_key_);
  if (lit == nullptr || lit->key == kHudPickNone) {
    pick_cancel();
    return;
  }
  const std::string key = lit->key;
  const bool choice = lit->choice;
  pick_touched_ms_ = steady_ms;
  if (key == kHudPickNext) {
    press_next_frequency(steady_ms);
    pick_cancel();
    return;
  }
  // A call closes the menu itself (press_call). A choice opens its options,
  // which are the entries now, and the menu waits for the next press.
  press_call(key, steady_ms, wall_ms);
  if (choice) {
    pick_key_ = kHudPickNone;
  }
}

void HudSession::pick_cancel() {
  const bool was_picking = picking_;
  picking_ = false;
  pick_held_ = false;
  pick_key_.clear();
  if (was_picking) {
    // The options a choice showed go with the menu.
    open_choice_.clear();
  }
}

void HudSession::submit_text(const std::string &text, std::uint64_t steady_ms) {
  std::string said = text;
  const auto first = said.find_first_not_of(" \t");
  const auto last = said.find_last_not_of(" \t");
  said = first == std::string::npos ? std::string() : said.substr(first, last - first + 1);
  if (said.empty()) {
    return;
  }
  if (!may_key_up()) {
    // So is a typed call (x-z7a/atc#1143). The HUD keeps the line.
    return;
  }
  call_error_.clear();
  const std::string request = R"({"action":"submit_text","payload":{"text":")" +
                              transport::json_escape(said) + R"(",)" +
                              radio_fields() + "}}";
  std::string error;
  if (!send_json(request, Pending{Request::call, HudAction::none, "", said, active_hz_},
                 steady_ms, error)) {
    call_error_ = error.empty() ? tr("the message could not be sent") : error;
  }
}

bool HudSession::awaiting_own_call() const {
  return speak_own_ && std::any_of(pending_.begin(), pending_.end(), [](const auto &request) {
    return request.second.kind == Request::call;
  });
}

void HudSession::press_next_frequency(std::uint64_t steady_ms) {
  const HudCallMenu *menu = calls();
  if (menu == nullptr || menu->next_frequency_hz == 0 ||
      menu->next_frequency_hz == active_hz_) {
    return;
  }
  const std::string request =
      R"({"action":"tune_radio","payload":{"mhz":)" +
      format_mhz(menu->next_frequency_hz) + R"(,"com":)" +
      std::to_string(com_) + R"(,"target":"active"}})";
  std::string error;
  if (!send_json(request,
                 Pending{Request::tune, HudAction::none, "", "",
                         menu->next_frequency_hz},
                 steady_ms, error)) {
    call_error_ = error.empty() ? tr("the radio could not be tuned") : error;
  }
}

void HudSession::reply_heard(std::uint64_t frequency_hz,
                             std::uint64_t steady_ms, std::int64_t wall_ms) {
  if (frequency_hz == 0) {
    frequency_hz = active_hz_;
  }
  heard_at_[frequency_hz] = wall_ms;
  maybe_read_back(steady_ms, wall_ms);
}

// Auto readback presses the readback the moment there is both a transmission
// the pilot heard and a menu offering its readback, whichever came second,
// and nothing more from a controller on this channel is still to play. Only a
// transmission that played counts: the readback says the pilot heard it, and a
// pilot whose radio did not play it did not. A transmission still queued is
// one they have not heard either, and when it finishes reply_heard looks
// again.
void HudSession::maybe_read_back(std::uint64_t steady_ms,
                                 std::int64_t wall_ms) {
  if (!auto_readback_) {
    return;
  }
  const HudCallMenu *menu = calls();
  const HudCallItem *item = menu == nullptr ? nullptr : menu->readback();
  if (item == nullptr || call_in_flight(item->key) ||
      auto_pressed_.count(item->key) > 0) {
    return;
  }
  const auto heard = heard_at_.find(active_hz_);
  if (heard == heard_at_.end() || wall_ms - heard->second > kAutoReadbackWindowMs) {
    return;
  }
  if (controller_speech_pending_ && controller_speech_pending_(active_hz_)) {
    return;
  }
  if (!may_key_up()) {
    // Another voice on the channel still: the readback waits for it, and is
    // looked at again every pump (x-z7a/atc#1143).
    return;
  }
  auto_pressed_.insert(item->key);
  press_call(item->key, steady_ms, wall_ms);
}

void HudSession::on_settings_changed(const std::string &payload_json) {
  if (const auto theme = top_string(payload_json, "theme")) {
    theme_ = hud_theme_from_name(*theme);
  }
  if (const auto raw = json_raw_field(payload_json, "autoReadback")) {
    auto_readback_ = *raw == "true";
  }
  if (const auto raw = json_raw_field(payload_json, "hudTyping")) {
    shows_typing_ = *raw != "false";
  }
  if (const auto raw = json_raw_field(payload_json, "hudTranscript")) {
    shows_transcript_ = *raw != "false";
  }
  if (const auto raw = json_raw_field(payload_json, "hudOverheard")) {
    shows_overheard_ = *raw != "false";
  }
  if (const auto mode = top_string(payload_json, "hudMode")) {
    mode_ = hud_mode_from_name(*mode);
  }
  if (const auto layout = top_string(payload_json, "hudLayout")) {
    layout_ = hud_layout_from_name(*layout);
  }
  // A margin that is not a small whole number is ignored rather than trusted:
  // hud_rect clamps whatever is left onto the screen.
  const auto margin = [&](const char *key, int *out) {
    if (const auto raw = json_raw_field(payload_json, key)) {
      char *end = nullptr;
      const long n = std::strtol(raw->c_str(), &end, 10);
      if (end != raw->c_str() && n >= 0 && n <= 100'000) {
        *out = static_cast<int>(n);
      }
    }
  };
  margin("hudRight", &placement_.margin_right);
  margin("hudTop", &placement_.margin_top);
}

void HudSession::save_placement(const HudPlacement &placement,
                                std::uint64_t steady_ms) {
  placement_.margin_right = placement.margin_right;
  placement_.margin_top = placement.margin_top;
  std::string error;
  // Answered with every setting, which is applied like the first answer: the
  // margins come back as saved.
  send_json(R"({"action":"save_settings","payload":{"hudRight":)" +
                std::to_string(placement_.margin_right) + R"(,"hudTop":)" +
                std::to_string(placement_.margin_top) + "}}",
            Pending{Request::settings, HudAction::none}, steady_ms, error);
}

void HudSession::press_reload(std::uint64_t steady_ms, std::int64_t wall_ms) {
  run(menu_.press_reload(wall_ms), steady_ms, wall_ms);
}

void HudSession::press_new_flight(std::uint64_t steady_ms,
                                  std::int64_t wall_ms) {
  run(menu_.press_new_flight(wall_ms), steady_ms, wall_ms);
}

void HudSession::press_open_panel(std::uint64_t steady_ms) {
  run(menu_.press_open_panel(), steady_ms, 0);
}

void HudSession::run(HudAction action, std::uint64_t steady_ms,
                     std::int64_t) {
  if (action == HudAction::none) {
    return;
  }
  std::string error;
  if (!send(action_name(action), Pending{Request::action, action}, steady_ms,
            error)) {
    menu_.action_failed(action, error);
  }
}

bool HudSession::send(const std::string &action, Pending pending,
                      std::uint64_t steady_ms, std::string &error) {
  return send_json(request_json(action), std::move(pending), steady_ms, error);
}

bool HudSession::send_json(const std::string &request, Pending pending,
                           std::uint64_t steady_ms, std::string &error) {
  if (!attached_) {
    error = tr("the HUD is not attached to the console");
    return false;
  }
  const SubmitResult result = bridge_.submit(request, steady_ms, GuiView::hud);
  if (!result.accepted) {
    error = top_string(result.ack_json, "error").value_or("");
    return false;
  }
  // Local actions answer inside submit, so the answer may already be queued;
  // recording the request before the next pump is all that ordering needs.
  pending_[result.request_id] = pending;
  return true;
}

void HudSession::handle(const std::string &envelope, std::uint64_t steady_ms,
                        std::int64_t wall_ms) {
  const auto kind = top_string(envelope, "kind");
  if (!kind.has_value()) {
    return;
  }
  if (*kind == "status") {
    handle_status(envelope);
  } else if (*kind == "event") {
    handle_event(envelope, steady_ms, wall_ms);
  } else if (*kind == "response") {
    handle_response(envelope, wall_ms);
  }
}

void HudSession::handle_status(const std::string &envelope) {
  reachable_ = top_bool(envelope, "connected") && top_bool(envelope, "subscribed");
  if (!reachable_) {
    asked_reachable_ = false;
    // Nothing in flight on a socket that went away will be answered.
    in_flight_.clear();
  }
}

void HudSession::handle_event(const std::string &envelope,
                              std::uint64_t steady_ms,
                              std::int64_t wall_ms) {
  const auto event = top_string(envelope, "event");
  const auto payload = json_raw_field(envelope, "payload");
  if (!event.has_value() || !payload.has_value()) {
    return;
  }
  if (*event == "comm_log") {
    if (const auto entry = parse_hud_entry(*payload)) {
      if (entry->overheard && !shows_overheard_) {
        // Somebody else's exchange: on the radio and in the panel's log, and
        // not on this HUD. Left out of the feed rather than hidden in it, so
        // a busy frequency cannot push the pilot's own lines out.
        return;
      }
      if (holds_until_spoken_ && entry->kind == "atc" && !entry->overheard) {
        const auto said = std::find_if(spoken_.begin(), spoken_.end(),
                                      [&](const HeldLine &line) {
                                        return line.entry.text == entry->text;
                                      });
        if (said == spoken_.end()) {
          held_.push_back(HeldLine{*entry, wall_ms});
          return;
        }
        spoken_.erase(said);
      }
      feed_.add(*entry, wall_ms);
    }
  } else if (*event == "flight_snapshot") {
    callsign_ = top_string(*payload, "callsign").value_or("");
  } else if (*event == "flight_plan" || *event == "flight_plan_failed") {
    auto notice = parse_plan_notice(*event, *payload);
    if (!notice.has_value() || notice->key == plan_notice_key_) {
      return;
    }
    plan_notice_key_ = notice->key;
    if (notice->at_ms != 0 && wall_ms - notice->at_ms > kHudPlanNoticeFreshMs) {
      // The bridge's cache, replayed on attach: an old plan, not news.
      return;
    }
    notice->shown_at_ms = wall_ms;
    plan_notice_ = std::move(notice);
  } else if (*event == "pilot_menu") {
    if (auto menu = parse_call_menu(*payload)) {
      calls_.put(std::move(*menu));
      maybe_read_back(steady_ms, wall_ms);
    }
  }
}

void HudSession::handle_response(const std::string &envelope,
                                 std::int64_t wall_ms) {
  const auto id = top_uint(envelope, "request_id");
  if (!id.has_value()) {
    return;
  }
  const auto found = pending_.find(*id);
  if (found == pending_.end()) {
    return;
  }
  const Pending pending = found->second;
  pending_.erase(found);
  const bool ok = top_bool(envelope, "ok");

  switch (pending.kind) {
  case Request::menu:
    return;
  case Request::tune:
    if (!ok) {
      call_error_ = top_string(envelope, "error").value_or(tr("the radio could not be tuned"));
    }
    return;
  case Request::call:
    in_flight_.erase(pending.key);
    if (!ok) {
      call_error_ = top_string(envelope, "error").value_or(tr("the console refused the call"));
      return;
    }
    // Taken: the pilot hears themselves make it, as on a real radio.
    if (speak_own_) {
      speak_own_(pending.sentence, pending.frequency_hz, pending.language);
    }
    return;
  case Request::action:
  case Request::settings:
    break;
  }

  if (pending.kind == Request::settings) {
    if (ok) {
      if (const auto payload = json_raw_field(envelope, "payload")) {
        on_settings_changed(*payload);
      }
    }
    return;
  }
  if (!ok) {
    menu_.action_failed(pending.action,
                        top_string(envelope, "error").value_or(""));
    return;
  }
  menu_.action_succeeded(pending.action, wall_ms);
  if (pending.action == HudAction::end_flight) {
    // A new flight: what the last one was told is not this one's business.
    feed_.clear();
  }
}

} // namespace zoal_atc::gui
