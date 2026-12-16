#include "zoal_atc/gui/hud_session.hpp"
#include "zoal_atc/gui/i18n.hpp"

#include "zoal_atc/transport/json_util.hpp"

#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {

int g_failures = 0;

void expect_true(bool condition, const char *label) {
  if (condition) {
    return;
  }
  std::cerr << label << ": expected true\n";
  ++g_failures;
}

void expect_str(const std::string &got, const std::string &want,
                const char *label) {
  if (got == want) {
    return;
  }
  std::cerr << label << ": got \"" << got << "\", want \"" << want << "\"\n";
  ++g_failures;
}

using namespace zoal_atc::gui;
using zoal_atc::transport::json_raw_field;
using zoal_atc::transport::json_string_field;
using zoal_atc::transport::json_uint_field;

// 2026-11-07T12:00:00Z.
constexpr std::int64_t kWall = 1'794'052'800'000;
constexpr const char *kWallIso = "2026-11-07T12:00:00Z";

std::string gui_event(const std::string &name, const std::string &payload) {
  return R"({"type":"gui_event","event":")" + name + R"(","payload":)" +
         payload + "}";
}

std::string gui_ok(std::uint64_t id, const std::string &payload = "{}") {
  return R"({"type":"gui_response","request_id":)" + std::to_string(id) +
         R"(,"ok":true,"payload":)" + payload + "}";
}

std::string gui_refused(std::uint64_t id, const std::string &error) {
  return R"({"type":"gui_response","request_id":)" + std::to_string(id) +
         R"(,"ok":false,"error":")" + error + R"("})";
}

std::string atc_line(const std::string &text) {
  return R"({"kind":"atc","text":")" + text + R"(","at":")" + kWallIso +
         R"(","spokenBy":"tower"})";
}

// A bridge whose plugin answers the HUD's local actions the way
// xplane_plugin.cpp does, recording what it was asked.
struct Rig {
  std::vector<std::string> local_actions;
  std::vector<std::string> tunes;
  std::string theme = "graphite";
  GuiBridge bridge;
  HudSession hud{bridge};

  Rig() {
    bridge.set_local_action(
        [this](const std::string &action,
               const std::string &payload) -> std::optional<LocalAnswer> {
          if (action == "settings") {
            local_actions.push_back(action);
            return LocalAnswer{true, R"({"theme":")" + theme + R"("})", ""};
          }
          if (action == "open_panel") {
            local_actions.push_back(action);
            return LocalAnswer{true, R"({"opened":true})", ""};
          }
          if (action == "tune_radio") {
            local_actions.push_back(action);
            tunes.push_back(payload);
            return LocalAnswer{true, "{}", ""};
          }
          return std::nullopt;
        });
  }

  // The frames the bridge has for the console, as {action or type, id}.
  struct Sent {
    std::string what;
    std::uint64_t id = 0;
    std::string frame;
  };
  std::vector<Sent> sent() {
    std::vector<Sent> out;
    for (const std::string &frame : bridge.take_socket_frames()) {
      Sent item;
      item.frame = frame;
      item.what = json_string_field(frame, "action")
                      .value_or(json_string_field(frame, "type").value_or(""));
      item.id = json_uint_field(frame, "request_id").value_or(0);
      out.push_back(item);
    }
    return out;
  }

  // Connects, attaches the HUD and has the console accept its subscription.
  void bring_up() {
    bridge.set_connected(true, 0);
    hud.attach(0);
    for (const Sent &item : sent()) {
      if (item.what == "gui_subscribe") {
        bridge.on_socket_frame(gui_ok(item.id), 0);
      }
    }
    hud.pump(0, kWall);
  }

  std::uint64_t last_request(const std::string &action) {
    std::uint64_t id = 0;
    for (const Sent &item : sent()) {
      if (item.what == action) {
        id = item.id;
      }
    }
    return id;
  }
};

void says_the_console_is_reachable_once_subscribed() {
  Rig rig;
  rig.bridge.set_connected(true, 0);
  rig.hud.attach(0);
  rig.hud.pump(0, kWall);
  expect_true(!rig.hud.reachable(), "connected is not yet listening");

  for (const auto &item : rig.sent()) {
    if (item.what == "gui_subscribe") {
      rig.bridge.on_socket_frame(gui_ok(item.id), 0);
    }
  }
  rig.hud.pump(0, kWall);
  expect_true(rig.hud.reachable(), "subscribed is reachable");

  rig.bridge.set_connected(false, 10);
  rig.hud.pump(10, kWall);
  expect_true(!rig.hud.reachable(), "a dropped socket is unreachable");
}

void shows_what_atc_just_said() {
  Rig rig;
  rig.bring_up();
  rig.bridge.on_socket_frame(gui_event("comm_log", atc_line("Cleared to land")),
                             0);
  rig.hud.pump(0, kWall);
  expect_true(rig.hud.feed().lines().size() == 1, "one line");
  if (!rig.hud.feed().empty()) {
    const HudEntry &entry = rig.hud.feed().lines().front().entry;
    expect_str(entry.text, "Cleared to land", "its words");
    expect_str(entry.kind, "atc", "the entry's own kind, not the envelope's");
    expect_str(entry.spoken_by, "tower", "the seat");
  }
}

// The bridge replays its cache to a view that attaches: the last line the
// console sent is shown if it is still news.
void picks_up_the_cached_line_on_attach() {
  Rig rig;
  rig.bridge.set_connected(true, 0);
  rig.bridge.on_socket_frame(gui_event("comm_log", atc_line("Hold short")), 0);
  rig.hud.attach(0);
  rig.hud.pump(0, kWall);
  expect_true(rig.hud.feed().lines().size() == 1, "replayed line shown");

  // Detaching and attaching again replays it a second time; it is one line.
  rig.hud.detach();
  rig.hud.attach(1);
  rig.hud.pump(1, kWall + 1'000);
  expect_true(rig.hud.feed().lines().size() == 1, "a replay is not news");
}

void reads_the_callsign_from_the_flight_snapshot() {
  Rig rig;
  rig.bring_up();
  rig.bridge.on_socket_frame(
      gui_event("flight_snapshot",
                R"({"hasSession":true,"callsign":"N123AB","lifecycle":"taxi"})"),
      0);
  rig.hud.pump(0, kWall);
  expect_str(rig.hud.callsign(), "N123AB", "callsign");
}

void wears_the_theme_the_plugin_names() {
  Rig rig;
  rig.theme = "night";
  rig.bring_up();
  expect_true(rig.local_actions.size() == 1 &&
                  rig.local_actions.front() == "settings",
              "asked for the settings on attach");
  expect_true(rig.hud.theme() == HudTheme::night, "night from the answer");

  rig.hud.on_settings_changed(R"({"theme":"daylight"})");
  expect_true(rig.hud.theme() == HudTheme::daylight, "changed in the panel");
  rig.hud.on_settings_changed(R"({"simbriefPilotId":"123"})");
  expect_true(rig.hud.theme() == HudTheme::daylight,
              "a save that names no theme leaves it");
  rig.hud.on_settings_changed(R"({"theme":"neon"})");
  expect_true(rig.hud.theme() == HudTheme::graphite, "unknown is the default");
}

// The plugin attaches the HUD while it is still starting and installs the
// handler that answers "settings" afterwards (xplane_plugin.cpp).
void asks_for_the_theme_once_the_plugin_is_listening() {
  GuiBridge bridge;
  HudSession hud(bridge);
  hud.attach(0);
  bridge.set_local_action(
      [](const std::string &action,
         const std::string &) -> std::optional<LocalAnswer> {
        if (action == "settings") {
          return LocalAnswer{true, R"({"theme":"night"})", ""};
        }
        return std::nullopt;
      });
  hud.pump(0, kWall);
  hud.pump(1, kWall);
  expect_true(hud.theme() == HudTheme::night, "answered after start-up");
}

void reloads_the_flight_plan_through_the_console() {
  Rig rig;
  rig.bring_up();
  rig.hud.toggle_menu();
  rig.hud.press_reload(5, kWall);
  const auto sent = rig.sent();
  expect_true(sent.size() == 1 && sent.front().what == "refresh_flight_plan",
              "one refresh_flight_plan request");
  if (sent.empty()) {
    return;
  }
  expect_str(json_raw_field(sent.front().frame, "payload").value_or(""),
             R"({"pilotId":""})", "the plugin's own pilot ID");
  expect_true(rig.hud.menu().busy(), "busy while it runs");

  rig.bridge.on_socket_frame(gui_ok(sent.front().id, R"({"hasPlan":true})"), 6);
  rig.hud.pump(6, kWall + 300);
  expect_true(!rig.hud.menu().busy(), "settled");
  expect_true(rig.hud.menu().done() == HudAction::reload_plan, "Plan loaded");
}

void shows_the_consoles_refusal() {
  Rig rig;
  rig.bring_up();
  rig.hud.toggle_menu();
  rig.hud.press_reload(5, kWall);
  const std::uint64_t id = rig.last_request("refresh_flight_plan");
  rig.bridge.on_socket_frame(gui_refused(id, "no SimBrief pilot ID"), 6);
  rig.hud.pump(6, kWall);
  expect_str(rig.hud.menu().error(), "no SimBrief pilot ID", "its words");
}

void says_so_when_the_console_is_down() {
  Rig rig;
  rig.hud.attach(0);
  rig.hud.toggle_menu();
  rig.hud.press_reload(5, kWall);
  expect_str(rig.hud.menu().error(), "console disconnected",
             "refused at once, not after a timeout");
  expect_true(!rig.hud.menu().busy(), "not left busy");
}

void a_request_the_console_never_answers_times_out() {
  Rig rig;
  rig.bring_up();
  rig.hud.toggle_menu();
  rig.hud.press_reload(5, kWall);
  rig.bridge.tick(5 + 60'000);
  rig.hud.pump(5 + 60'000, kWall + 60'000);
  expect_str(rig.hud.menu().error(), "request timed out", "timed out");
  expect_true(!rig.hud.menu().busy(), "no longer busy");
}

void starts_a_new_flight_on_the_second_press() {
  Rig rig;
  rig.bring_up();
  rig.bridge.on_socket_frame(gui_event("comm_log", atc_line("Taxi via A")), 0);
  rig.hud.pump(0, kWall);
  rig.hud.toggle_menu();

  rig.hud.press_new_flight(5, kWall);
  expect_true(rig.sent().empty(), "the first press only arms");
  rig.hud.press_new_flight(6, kWall + 1'000);
  const std::uint64_t id = rig.last_request("end_flight_session");
  expect_true(id != 0, "the second ends the session");

  rig.bridge.on_socket_frame(gui_ok(id), 7);
  rig.hud.pump(7, kWall + 1'200);
  expect_true(rig.hud.menu().done() == HudAction::end_flight, "Started");
  expect_true(rig.hud.feed().empty(), "the last flight's lines are gone");
}

void opens_the_panel_without_the_console() {
  Rig rig;
  rig.hud.attach(0);
  rig.hud.pump(0, kWall);
  rig.hud.toggle_menu();
  rig.hud.press_open_panel(5);
  expect_true(rig.local_actions.size() == 2 &&
                  rig.local_actions.back() == "open_panel",
              "the plugin opened the panel");
  rig.hud.pump(5, kWall);
  expect_true(!rig.hud.menu().busy(), "answered locally");
  expect_true(rig.hud.menu().error().empty(), "no error");
}

void an_answer_for_someone_else_is_ignored() {
  Rig rig;
  rig.bring_up();
  rig.hud.toggle_menu();
  rig.hud.press_reload(5, kWall);
  // The panel's request, answered: nothing of the HUD's.
  rig.bridge.on_socket_frame(gui_ok(999), 6);
  rig.hud.pump(6, kWall);
  expect_true(rig.hud.menu().busy(), "still waiting for its own");
}

void reads_a_comm_log_entry() {
  const auto entry = parse_hud_entry(
      R"({"kind":"pilot","sessionId":"s1","overheard":true,"addressedTo":"N1",)"
      R"("text":"Roger \"wilco\"","at":"2026-11-07T12:00:00Z","spokenBy":"DAL42"})");
  expect_true(entry.has_value(), "parsed");
  if (entry) {
    expect_str(entry->kind, "pilot", "kind");
    expect_str(entry->text, "Roger \"wilco\"", "escaped text");
    expect_str(entry->addressed_to, "N1", "addressed to");
    expect_str(entry->spoken_by, "DAL42", "spoken by");
    expect_true(entry->overheard, "overheard");
  }
  expect_true(!parse_hud_entry(R"({"kind":"atc","text":""})").has_value(),
              "nothing to show");
  expect_true(!parse_hud_entry("null").has_value(), "null payload");
}

// --- calls by button ---------------------------------------------------------

constexpr std::uint64_t kGround = 121'900'000;
constexpr std::uint64_t kTower = 118'800'000;

std::string ground_menu(std::uint64_t revision, bool readback) {
  std::string items =
      R"({"key":"taxi_departure","label":"Taxi for departure","sentence":"Ground, AC21, ready to taxi"})";
  if (readback) {
    items = R"({"key":"readback:abc","label":"Read back","sentence":"taxi via A, AC21","readback":true},)" +
            items;
  }
  return R"({"frequencyHz":121900000,"role":"ground","station":"CYOW_GND","revision":)" +
         std::to_string(revision) +
         R"(,"nextFrequencyHz":118800000,"items":[)" + items + "]}";
}

void asks_the_position_on_a_new_channel_for_its_menu() {
  Rig rig;
  rig.bring_up();
  rig.sent();
  rig.hud.set_radio(1, kGround, 0);
  rig.hud.pump(0, kWall);
  expect_true(rig.last_request("pilot_menu") != 0, "asked on tuning");
  rig.hud.pump(1, kWall);
  expect_true(rig.last_request("pilot_menu") == 0, "asked once per channel");
  rig.hud.set_radio(2, kTower, 2);
  rig.hud.pump(2, kWall);
  const auto requests = rig.sent();
  expect_true(requests.size() == 1 && requests.front().what == "pilot_menu",
              "asked again on retuning");
  if (!requests.empty()) {
    expect_true(requests.front().frame.find(R"("transmit_com":2,"frequency_hz":118800000)") !=
                    std::string::npos,
                "uses the radio the pilot just tuned");
  }
  rig.hud.pump(2'002, kWall + 2'000);
  expect_true(rig.last_request("pilot_menu") != 0, "retries a missing menu");
}

void parses_a_menu() {
  const auto menu = parse_call_menu(ground_menu(4, true));
  expect_true(menu.has_value(), "parsed");
  if (!menu) {
    return;
  }
  expect_true(menu->frequency_hz == kGround, "its channel");
  expect_true(menu->next_frequency_hz == kTower, "the next channel");
  expect_true(menu->items.size() == 2, "two items");
  expect_true(menu->readback() != nullptr, "a readback");
  expect_str(menu->items.at(1).sentence, "Ground, AC21, ready to taxi", "the sentence");
  expect_true(!parse_call_menu(R"({"items":[]})").has_value(), "no channel");
  expect_str(format_mhz(126'575'000), "126.575", "an 8.33 channel");
}

void a_press_is_a_call_spoken_once_the_console_takes_it() {
  Rig rig;
  std::vector<std::string> spoken;
  rig.hud.set_own_call_speaker(
      [&spoken](const std::string &sentence, std::uint64_t, const std::string &) { spoken.push_back(sentence); });
  rig.bring_up();
  rig.hud.set_radio(1, kGround, 0);
  rig.bridge.on_socket_frame(gui_event("pilot_menu", ground_menu(1, false)), 0);
  rig.hud.pump(0, kWall);
  expect_true(rig.hud.calls() != nullptr, "the tuned channel's menu");

  rig.sent();
  rig.hud.press_call("taxi_departure", 1, kWall);
  std::uint64_t id = 0;
  std::string frame;
  for (const auto &item : rig.sent()) {
    if (item.what == "pilot_call") {
      id = item.id;
      frame = item.frame;
    }
  }
  expect_true(id != 0, "a pilot_call went to the console");
  expect_true(frame.find("taxi_departure") != std::string::npos, "with the key");
  expect_true(frame.find(R"("frequency_hz":121900000)") != std::string::npos,
              "on the frequency the button was offered for");
  expect_true(rig.hud.call_in_flight("taxi_departure"), "in flight");
  expect_true(rig.hud.awaiting_own_call(), "ATC waits even before the acceptance arrives");
  rig.hud.press_call("taxi_departure", 1, kWall);
  expect_true(rig.last_request("pilot_call") == 0, "not sent twice");
  expect_true(spoken.empty(), "not spoken before the console took it");

  rig.bridge.on_socket_frame(gui_ok(id), 2);
  rig.hud.pump(2, kWall);
  expect_true(spoken.size() == 1 && spoken.front() == "Ground, AC21, ready to taxi",
              "spoken in the pilot's voice");
  expect_true(!rig.hud.call_in_flight("taxi_departure"), "settled");
  expect_true(!rig.hud.awaiting_own_call(), "the accepted call is now handed to audio");
}

// A pilot answered in Spanish hears themselves say the call in Spanish, and
// the English sentence is still what the console is sent.
void a_press_in_another_language_is_said_in_it() {
  zoal_atc::gui::set_ui_language("es");
  Rig rig;
  std::vector<std::string> spoken;
  std::vector<std::string> languages;
  rig.hud.set_own_call_speaker(
      [&](const std::string &sentence, std::uint64_t, const std::string &language) {
        spoken.push_back(sentence);
        languages.push_back(language);
      });
  rig.bring_up();
  rig.hud.set_radio(1, kGround, 0);
  const std::string menu =
      R"({"frequencyHz":121900000,"role":"ground","station":"CYOW_GND","revision":1,"items":[)"
      R"({"key":"taxi_departure","label":"Taxi","sentence":"Ground, AC21, request taxi","said":"Ground, AC21, solicito rodaje"}]})";
  rig.bridge.on_socket_frame(gui_event("pilot_menu", menu), 0);
  rig.hud.pump(0, kWall);
  rig.sent();
  rig.hud.press_call("taxi_departure", 1, kWall);
  std::uint64_t id = 0;
  std::string frame;
  for (const auto &item : rig.sent()) {
    if (item.what == "pilot_call") {
      id = item.id;
      frame = item.frame;
    }
  }
  expect_true(frame.find(R"("sentence":"Ground, AC21, request taxi")") != std::string::npos,
              "the English is sent");
  expect_true(frame.find(R"("said":"Ground, AC21, solicito rodaje")") != std::string::npos,
              "with what the pilot said");
  rig.bridge.on_socket_frame(gui_ok(id), 2);
  rig.hud.pump(2, kWall);
  expect_true(spoken.size() == 1 && spoken.front() == "Ground, AC21, solicito rodaje",
              "said in Spanish");
  expect_true(languages.size() == 1 && languages.front() == "es", "read as Spanish");
  zoal_atc::gui::set_ui_language("en");
}

void a_refused_call_is_shown_and_not_spoken() {
  Rig rig;
  std::vector<std::string> spoken;
  rig.hud.set_own_call_speaker(
      [&spoken](const std::string &sentence, std::uint64_t, const std::string &) { spoken.push_back(sentence); });
  rig.bring_up();
  rig.hud.set_radio(1, kGround, 0);
  rig.bridge.on_socket_frame(gui_event("pilot_menu", ground_menu(1, false)), 0);
  rig.hud.pump(0, kWall);
  rig.sent();
  rig.hud.press_call("taxi_departure", 1, kWall);
  const std::uint64_t id = rig.last_request("pilot_call");
  rig.bridge.on_socket_frame(gui_refused(id, "the console could not take your call"), 2);
  rig.hud.pump(2, kWall);
  expect_true(spoken.empty(), "a refused call was never made");
  expect_str(rig.hud.call_error(), "the console could not take your call", "why");
}

void auto_readback_reads_back_what_was_heard() {
  Rig rig;
  rig.bring_up();
  rig.hud.on_settings_changed(R"({"autoReadback":true})");
  rig.hud.set_radio(1, kGround, 0);
  rig.hud.pump(0, kWall);
  rig.sent();

  // Heard first, menu second: the readback is pressed when the menu arrives.
  rig.hud.reply_heard(kGround, 1, kWall);
  expect_true(rig.last_request("pilot_call") == 0, "nothing to read back yet");
  rig.bridge.on_socket_frame(gui_event("pilot_menu", ground_menu(2, true)), 2);
  rig.hud.pump(2, kWall + 1'000);
  expect_true(rig.last_request("pilot_call") != 0, "read back on its own");

  // The same readback is not pressed twice.
  rig.bridge.on_socket_frame(gui_event("pilot_menu", ground_menu(3, true)), 3);
  rig.hud.pump(3, kWall + 2'000);
  rig.hud.reply_heard(kGround, 4, kWall + 2'000);
  expect_true(rig.last_request("pilot_call") == 0, "once");
}

// A controller still queued on the channel is not heard yet, so auto readback
// waits for it rather than reading back on the strength of the transmission
// before it. When the last one finishes, the readback goes.
void auto_readback_waits_for_the_controller_to_finish() {
  Rig rig;
  rig.bring_up();
  bool queued = true;
  rig.hud.set_controller_speech_pending([&queued](std::uint64_t) { return queued; });
  rig.hud.on_settings_changed(R"({"autoReadback":true})");
  rig.hud.set_radio(1, kGround, 0);
  rig.hud.pump(0, kWall);
  rig.sent();

  // The transmission before it played, and the readback arrived, but the
  // instruction it reads back is still waiting its turn.
  rig.hud.reply_heard(kGround, 1, kWall);
  rig.bridge.on_socket_frame(gui_event("pilot_menu", ground_menu(2, true)), 2);
  rig.hud.pump(2, kWall + 1'000);
  expect_true(rig.last_request("pilot_call") == 0, "not while the controller is still to be heard");

  queued = false;
  rig.hud.reply_heard(kGround, 3, kWall + 6'000);
  expect_true(rig.last_request("pilot_call") != 0, "read back once it has played");
}

// A pressed or typed call is keying up, and nobody keys up over a voice in
// their headset (x-z7a/atc#1143): while the cockpit is still saying something
// on the channel, a press or a typed line is not sent and the HUD says why;
// an automatic readback waits, and goes on the first pump the channel is
// clear, without another transmission to prompt it.
void nobody_presses_over_a_voice() {
  Rig rig;
  rig.bring_up();
  bool busy = true;
  rig.hud.set_may_key_up([&busy] { return !busy; });
  rig.hud.set_radio(1, kGround, 0);
  rig.bridge.on_socket_frame(gui_event("pilot_menu", ground_menu(1, false)), 0);
  rig.hud.pump(0, kWall);
  rig.sent();

  expect_true(!rig.hud.may_key_up(), "busy");
  rig.hud.press_call("taxi_departure", 1, kWall);
  rig.hud.submit_text("request taxi", 1);
  expect_true(rig.last_request("pilot_call") == 0, "no press over a voice");
  expect_true(rig.last_request("submit_text") == 0, "no typed call over one either");
  expect_true(rig.hud.call_error().empty(), "and nothing said: RX is lit");

  busy = false;
  rig.hud.press_call("taxi_departure", 2, kWall);
  expect_true(rig.last_request("pilot_call") != 0, "pressed once it is clear");
}

void auto_readback_waits_for_the_channel() {
  Rig rig;
  rig.bring_up();
  bool busy = true;
  rig.hud.set_may_key_up([&busy] { return !busy; });
  rig.hud.on_settings_changed(R"({"autoReadback":true})");
  rig.hud.set_radio(1, kGround, 0);
  rig.hud.pump(0, kWall);
  rig.sent();

  rig.hud.reply_heard(kGround, 1, kWall);
  rig.bridge.on_socket_frame(gui_event("pilot_menu", ground_menu(2, true)), 2);
  rig.hud.pump(2, kWall + 1'000);
  expect_true(rig.last_request("pilot_call") == 0, "not over another aircraft's call");

  busy = false;
  rig.hud.pump(3, kWall + 3'000);
  expect_true(rig.last_request("pilot_call") != 0, "read back once the channel is clear");
}

void auto_readback_off_presses_nothing() {
  Rig rig;
  rig.bring_up();
  rig.hud.set_radio(1, kGround, 0);
  rig.hud.pump(0, kWall);
  rig.bridge.on_socket_frame(gui_event("pilot_menu", ground_menu(2, true)), 1);
  rig.hud.pump(1, kWall);
  rig.sent();
  rig.hud.reply_heard(kGround, 2, kWall);
  expect_true(rig.last_request("pilot_call") == 0, "off by default");
}

// A tower working ground control: Tower's and Ground's menus on one channel
// are shown together, readbacks first, and a press names its role.
void a_shared_channel_shows_both_roles() {
  Rig rig;
  rig.bring_up();
  rig.hud.set_radio(1, kTower, 0);
  rig.bridge.on_socket_frame(
      gui_event("pilot_menu",
                R"({"frequencyHz":118800000,"role":"tower","station":"VVNB_TWR","revision":3,)"
                R"("items":[{"key":"runway_vacated","label":"Clear of runway","sentence":"Tower, AC21, clear of the runway"},)"
                R"({"key":"radio_check","label":"Radio check","sentence":"Tower, AC21, radio check"}]})"),
      0);
  rig.bridge.on_socket_frame(
      gui_event("pilot_menu",
                R"({"frequencyHz":118800000,"role":"ground","station":"VVNB_TWR_GND","revision":1,)"
                R"("items":[{"key":"taxi_gate","label":"Taxi to the gate","sentence":"Ground, AC21, request taxi to the gate"},)"
                R"({"key":"radio_check","label":"Radio check","sentence":"Ground, AC21, radio check"}]})"),
      0);
  rig.hud.pump(0, kWall);
  const HudCallMenu *menu = rig.hud.calls();
  expect_true(menu != nullptr, "a merged menu");
  if (menu == nullptr) {
    return;
  }
  expect_true(menu->items.size() == 3, "both roles' calls, the radio check once");
  expect_str(menu->items.front().key, "taxi_gate", "the role heard from last first");
  expect_true(menu->find("runway_vacated") != nullptr, "and the other role's");

  rig.sent();
  rig.hud.press_call("runway_vacated", 1, kWall);
  std::string frame;
  for (const auto &item : rig.sent()) {
    if (item.what == "pilot_call") {
      frame = item.frame;
    }
  }
  expect_true(frame.find(R"("role":"tower")") != std::string::npos, "the press names its role");
}

void the_next_frequency_tunes_the_selected_radio() {
  Rig rig;
  rig.bring_up();
  rig.hud.set_radio(2, kGround, 0);
  rig.bridge.on_socket_frame(gui_event("pilot_menu", ground_menu(1, false)), 0);
  rig.hud.pump(0, kWall);
  rig.hud.press_next_frequency(1);
  expect_true(rig.tunes.size() == 1, "tuned once");
  if (!rig.tunes.empty()) {
    expect_true(rig.tunes.front().find("118.800") != std::string::npos, "to Tower");
    expect_true(rig.tunes.front().find(R"("com":2)") != std::string::npos, "on COM2");
  }
}

// A controller's line waits for its voice: the reply is queued behind the
// pilot's own call, and words before the voice read as the answer arriving
// before the question.
void a_reply_is_shown_when_its_voice_starts() {
  Rig rig;
  rig.hud.set_holds_until_spoken(true);
  rig.bring_up();
  rig.bridge.on_socket_frame(gui_event("comm_log", atc_line("Cleared to land")), 0);
  rig.hud.pump(0, kWall);
  expect_true(rig.hud.feed().empty(), "held while the pilot's own call plays");
  rig.hud.reply_spoken("Cleared to land", kWall + 3'000);
  rig.hud.pump(1, kWall + 3'000);
  expect_true(rig.hud.feed().lines().size() == 1, "shown as the controller starts");
}

void a_reply_whose_voice_never_starts_is_still_shown() {
  Rig rig;
  rig.hud.set_holds_until_spoken(true);
  rig.bring_up();
  rig.bridge.on_socket_frame(gui_event("comm_log", atc_line("Cleared to land")), 0);
  rig.hud.pump(0, kWall);
  rig.hud.pump(1, kWall + kHudHoldMs);
  expect_true(rig.hud.feed().lines().size() == 1, "not lost");
}

void a_voice_that_starts_before_its_line_shows_the_line_at_once() {
  Rig rig;
  rig.hud.set_holds_until_spoken(true);
  rig.bring_up();
  rig.hud.reply_spoken("Cleared to land", kWall);
  rig.bridge.on_socket_frame(gui_event("comm_log", atc_line("Cleared to land")), 0);
  rig.hud.pump(0, kWall + 500);
  expect_true(rig.hud.feed().lines().size() == 1, "already said");
}

void without_voices_a_reply_is_shown_at_once() {
  Rig rig;
  rig.bring_up();
  rig.bridge.on_socket_frame(gui_event("comm_log", atc_line("Cleared to land")), 0);
  rig.hud.pump(0, kWall);
  expect_true(rig.hud.feed().lines().size() == 1, "nothing to wait for");
}

// A choice opens its options; pressing one sends that option's key, and the
// choice closes.
void a_choice_opens_and_its_option_is_the_call() {
  Rig rig;
  rig.bring_up();
  rig.hud.set_radio(1, kGround, 0);
  rig.bridge.on_socket_frame(
      gui_event("pilot_menu",
                R"({"frequencyHz":121900000,"role":"center","station":"CZUL","revision":1,)"
                R"("items":[{"key":"level","label":"Altitude","options":[)"
                R"({"key":"level:27000","label":"FL270","sentence":"Montreal, AC21, request FL270"},)"
                R"({"key":"level:25000","label":"FL250","sentence":"Montreal, AC21, request FL250"}]}]})"),
      0);
  rig.hud.pump(0, kWall);
  const HudCallMenu *menu = rig.hud.calls();
  expect_true(menu != nullptr && menu->items.size() == 1, "one item");
  if (menu == nullptr || menu->items.empty()) {
    return;
  }
  expect_true(menu->items.front().options.size() == 2, "its two options");

  rig.sent();
  rig.hud.press_call("level", 1, kWall);
  expect_true(rig.last_request("pilot_call") == 0, "a choice is not a call");
  expect_true(rig.hud.open_choice() != nullptr, "it opens");

  rig.hud.press_call("level:25000", 2, kWall);
  std::string frame;
  for (const auto &item : rig.sent()) {
    if (item.what == "pilot_call") {
      frame = item.frame;
    }
  }
  expect_true(frame.find("level:25000") != std::string::npos, "the option's key is the call");
  expect_true(rig.hud.open_choice() == nullptr, "and the choice closes");
}

// --- the call menu, walked with buttons --------------------------------------

// The pilot_call frame the console was just sent, or empty.
std::string sent_call(Rig &rig) {
  std::string frame;
  for (const auto &item : rig.sent()) {
    if (item.what == "pilot_call") {
      frame = item.frame;
    }
  }
  return frame;
}

// A rig on Ground, whose menu is [tune Tower, Read back, Taxi, No action].
void on_ground(Rig &rig) {
  rig.bring_up();
  rig.hud.set_radio(1, kGround, 0);
  rig.bridge.on_socket_frame(gui_event("pilot_menu", ground_menu(1, true)), 0);
  rig.hud.pump(0, kWall);
  rig.sent();
}

// A rig on a Center whose one item is a choice of two levels.
void on_center(Rig &rig) {
  rig.bring_up();
  rig.hud.set_radio(1, kGround, 0);
  rig.bridge.on_socket_frame(
      gui_event("pilot_menu",
                R"({"frequencyHz":121900000,"role":"center","station":"CZUL","revision":1,)"
                R"("items":[{"key":"level","label":"Altitude","options":[)"
                R"({"key":"level:27000","label":"FL270","sentence":"Montreal, AC21, request FL270"},)"
                R"({"key":"level:25000","label":"FL250","sentence":"Montreal, AC21, request FL250"}]}]})"),
      0);
  rig.hud.pump(0, kWall);
  rig.sent();
}

void the_call_menu_lists_the_strip_and_ends_with_no_action() {
  Rig rig;
  on_ground(rig);
  const std::vector<HudPick> entries = rig.hud.pick_entries();
  expect_true(entries.size() == 4, "four entries");
  if (entries.size() == 4) {
    expect_str(entries[0].key, kHudPickNext, "the tuning shortcut first");
    expect_str(entries[0].label, "118.800", "named by its frequency");
    expect_str(entries[1].key, "readback:abc", "then the readback");
    expect_true(entries[1].readback, "which is the readback");
    expect_str(entries[2].key, "taxi_departure", "then the calls");
    expect_str(entries[3].key, kHudPickNone, "and No action last");
  }
  expect_true(!rig.hud.picking(), "closed until opened");
  expect_str(rig.hud.pick_lit(), "", "nothing lit while closed");
}

void the_menu_opens_on_no_action_and_the_light_walks_round() {
  Rig rig;
  on_ground(rig);
  rig.hud.pick_open(1'000);
  expect_true(rig.hud.picking(), "opens");
  expect_true(rig.hud.pick_held(), "while the button is down");
  expect_str(rig.hud.pick_lit(), kHudPickNone, "on No action, whatever is offered");
  rig.hud.pick_move(1, 1'100);
  expect_str(rig.hud.pick_lit(), kHudPickNext, "down round to the first entry");
  rig.hud.pick_move(1, 1'200);
  expect_str(rig.hud.pick_lit(), "readback:abc", "down");
  rig.hud.pick_move(1, 1'300);
  expect_str(rig.hud.pick_lit(), "taxi_departure", "down");
  rig.hud.pick_move(1, 1'400);
  expect_str(rig.hud.pick_lit(), kHudPickNone, "down to No action");
  rig.hud.pick_move(-1, 1'500);
  expect_str(rig.hud.pick_lit(), "taxi_departure", "up round to the last call");
  rig.hud.pick_select(1'600, kWall);
  rig.sent();
  rig.hud.pick_open(2'000);
  expect_str(rig.hud.pick_lit(), kHudPickNone, "every press starts on No action");
}

void letting_go_on_no_action_does_nothing() {
  Rig rig;
  on_ground(rig);
  rig.hud.pick_open(1'000);
  rig.hud.pick_select(1'100, kWall);
  expect_true(sent_call(rig).empty(), "a press with no step is no call");
  expect_true(!rig.hud.picking(), "and the menu is gone");
  expect_true(!rig.hud.pick_held(), "button up");
}

void letting_go_on_a_call_makes_it() {
  Rig rig;
  on_ground(rig);
  rig.hud.pick_open(1'000);
  rig.hud.pick_move(-1, 1'100);
  expect_str(rig.hud.pick_lit(), "taxi_departure", "up from No action is the last call");
  rig.hud.pick_select(1'200, kWall);
  const std::string frame = sent_call(rig);
  expect_true(frame.find("taxi_departure") != std::string::npos, "the lit call went to the console");
  expect_true(!rig.hud.picking(), "and the menu shut");
  expect_true(rig.hud.call_in_flight("taxi_departure"), "as a press does");
}

void letting_go_on_the_tuning_shortcut_tunes_the_radio() {
  Rig rig;
  on_ground(rig);
  rig.hud.pick_open(1'000);
  rig.hud.pick_move(1, 1'100);
  expect_str(rig.hud.pick_lit(), kHudPickNext, "the shortcut is lit");
  rig.hud.pick_select(1'200, kWall);
  expect_true(rig.tunes.size() == 1, "tuned once");
  if (!rig.tunes.empty()) {
    expect_true(rig.tunes.front().find("118.800") != std::string::npos, "to Tower");
  }
  expect_true(!rig.hud.picking(), "shut");
}

void a_choice_opens_its_options_and_the_next_press_carries_on() {
  Rig rig;
  on_center(rig);
  rig.hud.pick_open(1'000);
  rig.hud.pick_move(-1, 1'100);
  expect_str(rig.hud.pick_lit(), "level", "the choice is lit");
  rig.hud.pick_select(1'200, kWall);
  expect_true(sent_call(rig).empty(), "a choice is not a call");
  expect_true(rig.hud.open_choice() != nullptr, "its options open");
  expect_true(rig.hud.picking() && !rig.hud.pick_held(), "the menu waits, button up");
  const std::vector<HudPick> entries = rig.hud.pick_entries();
  expect_true(entries.size() == 3 && entries.back().key == kHudPickNone, "two options and No action");
  rig.hud.pick_open(1'300);
  expect_str(rig.hud.pick_lit(), kHudPickNone, "the next press starts on No action again");
  rig.hud.pick_move(-1, 1'400);
  expect_str(rig.hud.pick_lit(), "level:25000", "up is the last option");
  rig.hud.pick_select(1'500, kWall);
  expect_true(sent_call(rig).find("level:25000") != std::string::npos, "the option is the call");
  expect_true(rig.hud.open_choice() == nullptr, "the choice closes");
  expect_true(!rig.hud.picking(), "and the menu with it");
}

void no_action_in_a_choice_shuts_it_too() {
  Rig rig;
  on_center(rig);
  rig.hud.pick_open(1'000);
  rig.hud.pick_move(-1, 1'100);
  rig.hud.pick_select(1'200, kWall);
  rig.hud.pick_open(1'300);
  rig.hud.pick_select(1'400, kWall);
  expect_true(sent_call(rig).empty(), "no call");
  expect_true(rig.hud.open_choice() == nullptr, "the options close");
  expect_true(!rig.hud.picking(), "and the menu");
}

void the_light_skips_calls_that_are_shut() {
  Rig rig;
  on_ground(rig);
  rig.hud.press_call("taxi_departure", 1, kWall);
  rig.sent();
  rig.hud.pick_open(1'000);
  rig.hud.pick_move(-1, 1'100);
  expect_str(rig.hud.pick_lit(), "readback:abc", "up skips the call in flight");

  Rig busy;
  on_ground(busy);
  busy.hud.set_may_key_up([] { return false; });
  busy.hud.pick_open(1'000);
  busy.hud.pick_move(1, 1'100);
  expect_str(busy.hud.pick_lit(), kHudPickNext, "over a voice the tuning shortcut is open");
  busy.hud.pick_move(1, 1'200);
  expect_str(busy.hud.pick_lit(), kHudPickNone, "and then No action, the calls being shut");
}

void a_held_menu_stays_and_a_waiting_one_times_out() {
  Rig rig;
  on_ground(rig);
  rig.hud.pick_open(1'000);
  rig.hud.pump(1'000 + kHudPickIdleMs * 2, kWall);
  expect_true(rig.hud.picking(), "held, it stays however long");
  rig.hud.pick_select(1'000 + kHudPickIdleMs * 2 + 1, kWall);
  expect_true(!rig.hud.picking(), "and goes with the button");

  Rig waiting;
  on_center(waiting);
  waiting.hud.pick_open(1'000);
  waiting.hud.pick_move(-1, 1'050);
  waiting.hud.pick_select(1'100, kWall);
  waiting.hud.pump(1'100 + kHudPickIdleMs - 1, kWall);
  expect_true(waiting.hud.picking(), "a choice's options wait for the next press");
  waiting.hud.pump(1'100 + kHudPickIdleMs, kWall);
  expect_true(!waiting.hud.picking(), "but not for ever");
  expect_true(waiting.hud.open_choice() == nullptr, "and go with the menu");
}

void a_menu_that_goes_shuts_the_call_menu() {
  Rig rig;
  on_ground(rig);
  rig.hud.pick_open(1'000);
  rig.hud.set_radio(1, kTower, 1'100);
  rig.hud.pump(1'100, kWall);
  expect_true(!rig.hud.picking(), "no menu on the new channel, nothing to choose");
}

void there_is_no_call_menu_without_a_menu() {
  Rig rig;
  rig.bring_up();
  rig.hud.pick_open(1'000);
  expect_true(!rig.hud.picking(), "nothing to open");
  rig.hud.pick_move(1, 1'100);
  rig.hud.pick_select(1'200, kWall);
  expect_true(sent_call(rig).empty(), "and nothing sent");
}

void a_mouse_press_shuts_the_call_menu() {
  Rig rig;
  on_ground(rig);
  rig.hud.pick_open(1'000);
  rig.hud.press_call(kHudPickNone, 1'100, kWall);
  expect_true(!rig.hud.picking(), "No action, clicked");
  expect_true(sent_call(rig).empty(), "is not a call");
  rig.hud.pick_open(1'200);
  rig.hud.press_call("taxi_departure", 1'300, kWall);
  expect_true(!rig.hud.picking(), "a call, clicked, shuts it as well");
  expect_true(sent_call(rig).find("taxi_departure") != std::string::npos, "and goes");
}

// A call typed in the HUD goes as a typed turn, spoken in the pilot's voice
// once the console takes it.
void a_typed_call_is_sent_and_spoken() {
  Rig rig;
  std::vector<std::string> spoken;
  rig.hud.set_own_call_speaker(
      [&spoken](const std::string &sentence, std::uint64_t, const std::string &) { spoken.push_back(sentence); });
  rig.bring_up();
  rig.sent();
  rig.hud.submit_text("  request higher  ", 1);
  std::uint64_t id = 0;
  std::string frame;
  for (const auto &item : rig.sent()) {
    if (item.what == "submit_text") {
      id = item.id;
      frame = item.frame;
    }
  }
  expect_true(id != 0, "a submit_text went to the console");
  expect_true(frame.find(R"("text":"request higher")") != std::string::npos, "trimmed");
  rig.bridge.on_socket_frame(gui_ok(id), 2);
  rig.hud.pump(2, kWall);
  expect_true(spoken.size() == 1 && spoken.front() == "request higher", "spoken in the pilot's voice");

  rig.hud.submit_text("   ", 3);
  expect_true(rig.last_request("submit_text") == 0, "nothing to send is not sent");
}

void the_transcript_is_a_setting() {
  Rig rig;
  expect_true(rig.hud.shows_transcript(), "shown by default");
  rig.hud.on_settings_changed(R"({"hudTranscript":false})");
  expect_true(!rig.hud.shows_transcript(), "hidden when turned off");
}

// Off, the HUD keeps only the pilot's own exchanges; somebody else's never
// enters the feed, so a busy frequency cannot push the pilot's out
// (x-z7a/atc#1135).
void other_aircraft_on_the_hud_is_a_setting() {
  Rig rig;
  rig.bring_up();
  expect_true(rig.hud.shows_overheard(), "shown by default");
  const std::string overheard =
      R"({"kind":"atc","text":"Jazz four fifty, taxi via Alpha","overheard":true,"addressedTo":"JZA450","at":")" +
      std::string(kWallIso) + R"(","spokenBy":"ground"})";
  rig.bridge.on_socket_frame(gui_event("comm_log", overheard), 0);
  rig.hud.pump(0, kWall);
  expect_true(rig.hud.feed().lines().size() == 1, "somebody else's line, shown");

  rig.hud.on_settings_changed(R"({"hudOverheard":false})");
  expect_true(!rig.hud.shows_overheard(), "turned off");
  rig.bridge.on_socket_frame(gui_event("comm_log", overheard), 0);
  rig.bridge.on_socket_frame(gui_event("comm_log", atc_line("Cleared to land")), 0);
  rig.hud.pump(1, kWall);
  expect_true(rig.hud.feed().lines().size() == 2, "the pilot's own line, and no new overheard one");
}

// The radio's annunciators (x-z7a/atc#1143): RX while a voice is on the
// channel, TX while the microphone is open. There is no "busy" message.
void the_radio_shows_rx_and_tx() {
  Rig rig;
  bool busy = true;
  rig.hud.set_may_key_up([&busy] { return !busy; });
  expect_true(rig.hud.receiving() && !rig.hud.transmitting(), "a voice on the channel: RX");
  busy = false;
  rig.hud.set_transmitting(true);
  expect_true(!rig.hud.receiving() && rig.hud.transmitting(), "keyed up: TX");
  rig.hud.set_transmitting(false);
  expect_true(!rig.hud.receiving() && !rig.hud.transmitting(), "both out");
  expect_true(rig.hud.call_error().empty(), "and nothing said about it");
}

void the_typing_line_is_a_setting() {
  Rig rig;
  expect_true(rig.hud.shows_typing(), "shown by default");
  rig.hud.on_settings_changed(R"({"hudTyping":false})");
  expect_true(!rig.hud.shows_typing(), "hidden when turned off");
  rig.hud.on_settings_changed(R"({"theme":"night"})");
  expect_true(!rig.hud.shows_typing(), "another setting leaves it alone");
}

void the_mode_and_the_corner_are_settings() {
  Rig rig;
  expect_true(rig.hud.mode() == HudMode::fixed, "fixed by default");
  expect_true(rig.hud.placement().margin_right == kDefaultMarginRight &&
                  rig.hud.placement().margin_top == kDefaultMarginTop,
              "in the top right corner by default");
  rig.hud.on_settings_changed(R"({"hudMode":"minimized","hudRight":300,"hudTop":220})");
  expect_true(rig.hud.mode() == HudMode::minimized, "minimized when chosen");
  expect_true(rig.hud.placement().margin_right == 300 &&
                  rig.hud.placement().margin_top == 220,
              "where it was dragged to");
  rig.hud.on_settings_changed(R"({"hudRight":-5,"hudTop":"x"})");
  expect_true(rig.hud.placement().margin_right == 300 &&
                  rig.hud.placement().margin_top == 220,
              "a margin that makes no sense is ignored");
  rig.hud.on_settings_changed(R"({"theme":"night"})");
  expect_true(rig.hud.mode() == HudMode::minimized, "another setting leaves it alone");
}

void the_layout_is_a_setting() {
  Rig rig;
  expect_true(rig.hud.layout() == HudLayout::vertical, "vertical by default");
  rig.hud.on_settings_changed(R"({"hudLayout":"horizontal"})");
  expect_true(rig.hud.layout() == HudLayout::horizontal, "horizontal when chosen");
  rig.hud.on_settings_changed(R"({"theme":"night"})");
  expect_true(rig.hud.layout() == HudLayout::horizontal, "another setting leaves it alone");
  rig.hud.on_settings_changed(R"({"hudLayout":"diagonal"})");
  expect_true(rig.hud.layout() == HudLayout::vertical,
              "a layout that does not exist falls back to the default");
  // The two settings are independent: each is left alone when the other changes.
  rig.hud.on_settings_changed(R"({"hudLayout":"horizontal"})");
  rig.hud.on_settings_changed(R"({"hudMode":"minimized"})");
  expect_true(rig.hud.mode() == HudMode::minimized &&
                  rig.hud.layout() == HudLayout::horizontal,
              "changing the mode leaves the layout alone");
  rig.hud.on_settings_changed(R"({"hudLayout":"vertical"})");
  expect_true(rig.hud.mode() == HudMode::minimized &&
                  rig.hud.layout() == HudLayout::vertical,
              "changing the layout leaves the mode alone");
}

} // namespace

// The console announces every plan it files, including the ones the plugin
// fetched on its own when the aircraft loaded, and the HUD says where it goes.
void says_where_the_filed_plan_goes() {
  Rig rig;
  rig.bring_up();
  rig.bridge.on_socket_frame(
      gui_event("flight_plan",
                std::string(R"({"hasPlan":true,"callsign":"ACA401","origin":"CYUL",)") +
                    R"("destination":"KJFK","cruiseAltFt":35000,"aircraftIcao":"A20N",)" +
                    R"("route":"HABBS7 YUL J555","importedAt":")" + kWallIso +
                    R"(","newFlight":false})"),
      1);
  rig.hud.pump(1, kWall + 500);
  const HudPlanNotice *notice = rig.hud.plan_notice();
  expect_true(notice != nullptr, "a notice is up");
  if (notice == nullptr) {
    return;
  }
  expect_true(notice->kind == HudPlanNotice::Kind::filed, "filed");
  expect_str(notice->origin, "CYUL", "from");
  expect_str(notice->destination, "KJFK", "to");
  expect_str(notice->detail, "ACA401  \xC2\xB7  FL350  \xC2\xB7  A20N", "callsign, level, type");
  expect_str(notice->route, "HABBS7 YUL J555", "route");

  rig.hud.pump(2, kWall + 500 + kHudPlanNoticeMs);
  expect_true(rig.hud.plan_notice() == nullptr, "and it goes");
}

void says_a_new_flight_started_and_feet_below_flight_levels() {
  Rig rig;
  rig.bring_up();
  rig.bridge.on_socket_frame(
      gui_event("flight_plan",
                std::string(R"({"hasPlan":true,"origin":"CYOW","destination":"CYYZ",)") +
                    R"("cruiseAltFt":9000,"importedAt":")" + kWallIso + R"(","newFlight":true})"),
      1);
  rig.hud.pump(1, kWall);
  const HudPlanNotice *notice = rig.hud.plan_notice();
  expect_true(notice != nullptr && notice->kind == HudPlanNotice::Kind::new_flight,
              "a new flight");
  if (notice != nullptr) {
    expect_str(notice->detail, "9000 ft", "feet below FL180");
  }
}

void says_why_no_plan_arrived() {
  Rig rig;
  rig.bring_up();
  rig.bridge.on_socket_frame(
      gui_event("flight_plan_failed",
                std::string(R"({"error":"no flight plan: SimBrief has none","at":")") +
                    kWallIso + R"("})"),
      1);
  rig.hud.pump(1, kWall);
  const HudPlanNotice *notice = rig.hud.plan_notice();
  expect_true(notice != nullptr && notice->kind == HudPlanNotice::Kind::failed, "failed");
  if (notice != nullptr) {
    expect_str(notice->error, "no flight plan: SimBrief has none", "the console's reason");
  }
  rig.hud.dismiss_plan_notice();
  expect_true(rig.hud.plan_notice() == nullptr, "dismissed");
}

// The bridge replays its cached events when the HUD reattaches: the same plan
// again, or one from long ago, is not news.
void an_old_plan_replayed_is_not_news() {
  Rig rig;
  rig.bring_up();
  const std::string plan = gui_event(
      "flight_plan", std::string(R"({"hasPlan":true,"origin":"CYUL","destination":"KJFK",)") +
                         R"("importedAt":")" + kWallIso + R"("})");
  rig.bridge.on_socket_frame(plan, 1);
  rig.hud.pump(1, kWall);
  rig.hud.dismiss_plan_notice();
  rig.bridge.on_socket_frame(plan, 2);
  rig.hud.pump(2, kWall + 1'000);
  expect_true(rig.hud.plan_notice() == nullptr, "the same plan twice is shown once");

  Rig later;
  later.bring_up();
  later.bridge.on_socket_frame(plan, 1);
  later.hud.pump(1, kWall + kHudPlanNoticeFreshMs + 1'000);
  expect_true(later.hud.plan_notice() == nullptr, "a plan filed long ago");
}

int main() {
  says_where_the_filed_plan_goes();
  says_a_new_flight_started_and_feet_below_flight_levels();
  says_why_no_plan_arrived();
  an_old_plan_replayed_is_not_news();
  the_mode_and_the_corner_are_settings();
  the_layout_is_a_setting();
  says_the_console_is_reachable_once_subscribed();
  shows_what_atc_just_said();
  picks_up_the_cached_line_on_attach();
  reads_the_callsign_from_the_flight_snapshot();
  wears_the_theme_the_plugin_names();
  asks_for_the_theme_once_the_plugin_is_listening();
  reloads_the_flight_plan_through_the_console();
  shows_the_consoles_refusal();
  says_so_when_the_console_is_down();
  a_request_the_console_never_answers_times_out();
  starts_a_new_flight_on_the_second_press();
  opens_the_panel_without_the_console();
  an_answer_for_someone_else_is_ignored();
  reads_a_comm_log_entry();
  asks_the_position_on_a_new_channel_for_its_menu();
  parses_a_menu();
  a_press_is_a_call_spoken_once_the_console_takes_it();
  a_press_in_another_language_is_said_in_it();
  a_refused_call_is_shown_and_not_spoken();
  auto_readback_reads_back_what_was_heard();
  auto_readback_waits_for_the_controller_to_finish();
  auto_readback_off_presses_nothing();
  the_next_frequency_tunes_the_selected_radio();
  a_shared_channel_shows_both_roles();
  a_reply_is_shown_when_its_voice_starts();
  a_reply_whose_voice_never_starts_is_still_shown();
  a_voice_that_starts_before_its_line_shows_the_line_at_once();
  without_voices_a_reply_is_shown_at_once();
  a_choice_opens_and_its_option_is_the_call();
  the_call_menu_lists_the_strip_and_ends_with_no_action();
  the_menu_opens_on_no_action_and_the_light_walks_round();
  letting_go_on_no_action_does_nothing();
  letting_go_on_a_call_makes_it();
  letting_go_on_the_tuning_shortcut_tunes_the_radio();
  a_choice_opens_its_options_and_the_next_press_carries_on();
  no_action_in_a_choice_shuts_it_too();
  the_light_skips_calls_that_are_shut();
  a_held_menu_stays_and_a_waiting_one_times_out();
  a_menu_that_goes_shuts_the_call_menu();
  there_is_no_call_menu_without_a_menu();
  a_mouse_press_shuts_the_call_menu();
  a_typed_call_is_sent_and_spoken();
  the_typing_line_is_a_setting();
  the_transcript_is_a_setting();
  nobody_presses_over_a_voice();
  auto_readback_waits_for_the_channel();
  the_radio_shows_rx_and_tx();
  other_aircraft_on_the_hud_is_a_setting();

  if (g_failures != 0) {
    std::cerr << g_failures << " failure(s)\n";
    return EXIT_FAILURE;
  }
  std::cout << "hud session: all checks passed\n";
  return EXIT_SUCCESS;
}
