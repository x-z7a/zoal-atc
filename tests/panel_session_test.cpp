#include "console_frames.hpp"
#include "test_support.hpp"
#include "zoal_atc/gui/panel_session.hpp"

#include "zoal_atc/transport/json_util.hpp"

#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

using test::expect_eq;
using test::expect_true;
using test::g_failures;
using test::gui_event;
using test::gui_ok;
using test::gui_refused;

namespace {

using namespace zoal_atc::gui;
using zoal_atc::transport::json_string_field;
using zoal_atc::transport::json_uint_field;

constexpr std::int64_t kWall = 1'794'052'800'000;

std::string line(const std::string &kind, const std::string &text, const std::string &at) {
  return R"({"kind":")" + kind + R"(","text":")" + text + R"(","at":")" + at + R"("})";
}

// A bridge whose plugin answers the local actions the way xplane_plugin.cpp
// does, recording what it was asked.
struct Rig {
  struct Asked {
    std::string action;
    std::string payload;
  };
  std::vector<Asked> local;
  std::string theme = "graphite";
  std::string pilot_id = "123456";
  std::uint64_t my_voice = 0;
  bool auto_readback = false;
  std::string stt_model = "small";
  std::string stt_device = "gpu";
  bool stt_gpu = true;
  bool group_flight = false;
  std::string own_callsign;
  std::string label_mode = "all";
  std::string token;
  bool refuse_theme = false;
  bool refuse_callsign = false;
  GuiBridge bridge;
  PanelSession panel{bridge};

  Rig() {
    bridge.set_local_action([this](const std::string &action,
                                   const std::string &payload) -> std::optional<LocalAnswer> {
      auto settings = [this] {
        return R"({"simbriefPilotId":")" + pilot_id + R"(","theme":")" + theme + R"(","myVoice":)" +
               std::to_string(my_voice) + R"(,"autoReadback":)" +
               (auto_readback ? "true" : "false") + R"(,"sttModel":")" + stt_model +
               R"(","sttModelInUse":"small","sttDevice":")" + stt_device + R"(","sttGpu":)" +
               (stt_gpu ? "true" : "false") + R"(,"groupFlight":)" +
               (group_flight ? "true" : "false") + R"(,"ownCallsign":")" + own_callsign +
               R"(","labelMode":")" + label_mode + R"("})";
      };
      if (action == "settings") {
        local.push_back({action, payload});
        return LocalAnswer{true, settings(), ""};
      }
      if (action == "save_settings") {
        local.push_back({action, payload});
        if (const auto t = json_string_field(payload, "theme")) {
          if (refuse_theme) {
            return LocalAnswer{false, "null", "could not write"};
          }
          theme = *t;
        }
        if (const auto id = json_string_field(payload, "simbriefPilotId")) {
          pilot_id = *id;
        }
        if (const auto voice = zoal_atc::transport::json_uint_field(payload, "myVoice")) {
          my_voice = *voice;
        }
        if (const auto on = zoal_atc::transport::json_bool_field(payload, "autoReadback")) {
          auto_readback = *on;
        }
        if (const auto model = json_string_field(payload, "sttModel")) {
          stt_model = *model;
        }
        if (const auto device = json_string_field(payload, "sttDevice")) {
          stt_device = *device;
        }
        if (const auto on = zoal_atc::transport::json_bool_field(payload, "groupFlight")) {
          group_flight = *on;
        }
        if (const auto own = json_string_field(payload, "ownCallsign")) {
          if (refuse_callsign) {
            return LocalAnswer{false, "null", "could not write"};
          }
          own_callsign = *own;
        }
        if (const auto mode = json_string_field(payload, "labelMode")) {
          label_mode = *mode;
        }
        return LocalAnswer{true, settings(), ""};
      }
      if (action == "connection_settings" || action == "save_connection_settings") {
        local.push_back({action, payload});
        if (const auto t = json_string_field(payload, "token")) {
          token = *t;
        }
        return LocalAnswer{true,
                           R"({"token":")" + token + R"(","url":"wss://atc.zoal.app/plugin"})", ""};
      }
      if (action == "tune_radio") {
        local.push_back({action, payload});
        return LocalAnswer{true, "{}", ""};
      }
      return std::nullopt;
    });
  }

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

  // Connects, attaches the panel and has the console accept its
  // subscription. Returns what the panel asked the console on the way up.
  std::vector<Sent> bring_up() {
    bridge.set_connected(true, 0);
    panel.attach(0);
    for (const Sent &item : sent()) {
      if (item.what == "gui_subscribe") {
        bridge.on_socket_frame(gui_ok(item.id), 0);
      }
    }
    panel.pump(0, kWall);
    return sent();
  }

  static std::uint64_t id_of(const std::vector<Sent> &items, const std::string &action) {
    std::uint64_t id = 0;
    for (const Sent &item : items) {
      if (item.what == action) {
        id = item.id;
      }
    }
    return id;
  }
};

void formats_the_readouts() {
  PanelTelemetry t;
  t.altitude_ft_msl = 12345.4;
  expect_eq(format_altitude(t), "12,345 ft", "grouped altitude");
  t.on_ground = true;
  expect_eq(format_altitude(t), "on ground", "on the ground");
  expect_eq(format_thousands(999), "999", "no separator under a thousand");
  expect_eq(format_thousands(1000000), "1,000,000", "two separators");
  expect_eq(format_frequency(118.8), "118.800", "three decimals");
  expect_eq(format_frequency(0.0), kUnknown, "no frequency yet");
  expect_eq(format_standby(121.9), "sby 121.900", "standby");
  expect_eq(format_groundspeed(141.6), "142 kt", "rounded groundspeed");
  t.surveillance = "current";
  t.traffic_count = 3;
  expect_eq(format_traffic(t), "3 contacts", "current traffic");
  t.surveillance = "";
  expect_eq(format_traffic(t), "unavailable", "no feed is not no traffic");
  expect_eq(format_facility_count(1), "1 aircraft", "one");
  expect_eq(format_facility_count(4), "4 aircraft", "several");
  expect_eq(format_plan_route(std::nullopt), kUnknown, "no plan");
  PanelFlightPlan plan;
  plan.has_plan = true;
  plan.origin = "CYQT";
  plan.destination = "CYYZ";
  plan.cruise_alt_ft = 24000;
  plan.aircraft_icao = "DH8D";
  expect_eq(format_plan_route(plan), "CYQT \xE2\x86\x92 CYYZ", "route");
  expect_eq(format_plan_detail(plan), "DH8D \xC2\xB7 24,000 ft", "detail");
  PanelLink link;
  expect_eq(describe_link(link), "disconnected", "down");
  link.connected = true;
  expect_eq(describe_link(link), "subscribing", "not yet listening");
  link.subscribed = true;
  link.pending = 2;
  expect_eq(describe_link(link), "connected (2 in flight)", "busy");
  expect_true(parse_frequency(" 118.8").value_or(0) == 118.8, "a frequency");
  expect_true(!parse_frequency("tower").has_value(), "not a frequency");
}

void reads_the_stored_settings_on_the_way_up() {
  Rig rig;
  rig.theme = "night";
  rig.token = "secret";
  rig.bring_up();
  rig.panel.pump(0, kWall);
  expect_true(rig.panel.settings_loaded(), "settings read");
  expect_eq(rig.panel.simbrief_pilot_id(), "123456", "the stored pilot ID");
  expect_true(rig.panel.theme() == HudTheme::night, "the stored theme");
  expect_true(rig.panel.connection_loaded(), "connection read");
  expect_eq(rig.panel.token(), "secret", "the stored token");
  expect_eq(rig.panel.console_url(), "wss://atc.zoal.app/plugin", "the url");
}

void follows_the_console() {
  Rig rig;
  rig.bring_up();
  expect_true(rig.panel.reachable(), "reachable once subscribed");
  rig.bridge.on_socket_frame(
      gui_event(
          "telemetry",
          R"({"frequencyMhz":118.8,"altitudeFtMsl":3500,"groundspeedKts":120,"onGround":false,"airport":"CYQT","surveillance":"current","trafficCount":2})"),
      0);
  rig.bridge.on_socket_frame(
      gui_event("flight_snapshot", R"({"hasSession":true,"callsign":"ACA21","lifecycle":"taxi"})"),
      0);
  rig.bridge.on_socket_frame(
      gui_event("facility_snapshot", R"({"count":3,"flights":[{"count":9}]})"), 0);
  rig.panel.pump(0, kWall);
  expect_true(rig.panel.telemetry().has_value(), "telemetry");
  if (rig.panel.telemetry()) {
    expect_eq(rig.panel.telemetry()->airport, "CYQT", "airport");
    expect_eq(format_traffic(*rig.panel.telemetry()), "2 contacts", "traffic");
  }
  expect_eq(rig.panel.callsign(), "ACA21", "callsign");
  expect_eq(rig.panel.lifecycle(), "taxi", "lifecycle");
  expect_true(rig.panel.facility_count().value_or(0) == 3, "the top-level count, not a nested one");

  expect_true(rig.panel.freshness(kWall + 1000) == PanelFreshness::fresh, "fresh");
  expect_true(rig.panel.freshness(kWall + 5000) == PanelFreshness::stale,
              "stale after four seconds of silence");
  expect_eq(rig.panel.freshness_message(kWall + 9000), "No telemetry for 9s", "says how stale");
  rig.bridge.set_connected(false, 10);
  rig.panel.pump(10, kWall);
  expect_true(rig.panel.freshness(kWall) == PanelFreshness::unreachable,
              "an unreachable console outranks stale telemetry");
}

void keeps_the_radio_log() {
  Rig rig;
  const auto up = rig.bring_up();
  const std::uint64_t sync = Rig::id_of(up, "comm_log");
  expect_true(sync != 0, "asks for the whole log when the link comes up");
  expect_true(Rig::id_of(up, "flight_plan") != 0, "and for the flight plan");

  // A line pushed while the resync is in flight...
  rig.bridge.on_socket_frame(
      gui_event("comm_log", line("atc", "taxi via alpha", "2026-11-07T12:00:02Z")), 0);
  rig.panel.pump(0, kWall);
  expect_true(rig.panel.comm().size() == 1, "shown at once");

  // ...is kept when the record that comes back does not have it.
  rig.bridge.on_socket_frame(
      gui_ok(sync, "[" + line("pilot", "request taxi", "2026-11-07T12:00:00Z") + "," +
                       line("atc", "hold short", "2026-11-07T12:00:01Z") + "]"),
      0);
  rig.panel.pump(0, kWall);
  expect_true(rig.panel.comm().size() == 3, "record plus the line since");
  if (rig.panel.comm().size() == 3) {
    expect_eq(rig.panel.comm()[0].text, "request taxi", "oldest first");
    expect_eq(rig.panel.comm()[2].text, "taxi via alpha", "newest last");
  }

  // A replayed line is not a second transmission.
  const std::uint64_t revision = rig.panel.comm_revision();
  rig.bridge.on_socket_frame(
      gui_event("comm_log", line("atc", "taxi via alpha", "2026-11-07T12:00:02Z")), 0);
  rig.panel.pump(0, kWall);
  expect_true(rig.panel.comm().size() == 3, "replay ignored");
  expect_true(rig.panel.comm_revision() == revision, "nothing changed");

  for (int i = 0; i < 120; ++i) {
    rig.bridge.on_socket_frame(gui_event("comm_log", line("atc", "line " + std::to_string(i), "")),
                               0);
    rig.panel.pump(0, kWall);
  }
  expect_true(rig.panel.comm().size() == kPanelCommLimit, "capped");
  expect_eq(rig.panel.comm().back().text, "line 119", "keeps the newest");
}

void tunes_through_the_plugin() {
  Rig rig;
  rig.bring_up();
  rig.panel.tune("tower", 0);
  expect_true(!rig.panel.home().error.empty(), "not a frequency is said");
  rig.panel.tune("118.8", 0);
  expect_true(rig.panel.home().error.empty(), "a new try clears it");
  expect_true(!rig.local.empty() && rig.local.back().action == "tune_radio", "the plugin is asked");
  if (!rig.local.empty()) {
    expect_true(rig.local.back().payload.find("\"mhz\":118.8") != std::string::npos,
                "with the frequency");
  }
}

void transmits_and_shows_a_refusal() {
  Rig rig;
  rig.bring_up();
  rig.panel.transmit("ACA21 \"ready\"", 0);
  expect_true(rig.panel.home().busy(), "in flight");
  const auto items = rig.sent();
  const std::uint64_t id = Rig::id_of(items, "submit_text");
  expect_true(id != 0, "sent to the console");
  for (const auto &item : items) {
    if (item.what == "submit_text") {
      expect_true(item.frame.find(R"(ACA21 \"ready\")") != std::string::npos, "escaped");
    }
  }
  rig.bridge.on_socket_frame(gui_refused(id, "no session"), 0);
  rig.panel.pump(0, kWall);
  expect_true(!rig.panel.home().busy(), "settled");
  expect_eq(rig.panel.home().error, "no session", "the console's own words");

  rig.bridge.set_connected(false, 0);
  rig.panel.pump(0, kWall);
  rig.panel.transmit("anyone", 0);
  expect_eq(rig.panel.home().error, "console disconnected",
            "refused at once while the socket is down");
}

void ends_the_flight_on_the_second_press() {
  Rig rig;
  rig.bring_up();
  rig.bridge.on_socket_frame(
      gui_event("comm_log", line("atc", "cleared to CYYZ", "2026-11-07T12:00:00Z")), 0);
  rig.panel.pump(0, kWall);
  rig.sent();

  rig.panel.press_new_flight(0, kWall);
  expect_true(rig.panel.armed(), "the first press arms");
  expect_true(Rig::id_of(rig.sent(), "end_flight_session") == 0, "and sends nothing");
  rig.panel.pump(0, kWall + kPanelArmedMs);
  expect_true(!rig.panel.armed(), "arming lapses");

  rig.panel.press_new_flight(0, kWall);
  rig.panel.press_new_flight(0, kWall + 100);
  expect_true(!rig.panel.armed(), "the confirm disarms");
  const std::uint64_t id = Rig::id_of(rig.sent(), "end_flight_session");
  expect_true(id != 0, "the confirm ends the flight");
  rig.bridge.on_socket_frame(gui_ok(id), 0);
  rig.panel.pump(0, kWall + 200);
  expect_true(rig.panel.comm().empty(), "the log starts again");
}

void imports_the_plan() {
  Rig rig;
  rig.bring_up();
  rig.panel.pump(0, kWall);
  rig.panel.import_now(0);
  const auto items = rig.sent();
  const std::uint64_t id = Rig::id_of(items, "refresh_flight_plan");
  expect_true(id != 0, "asked");
  for (const auto &item : items) {
    if (item.what == "refresh_flight_plan") {
      expect_true(item.frame.find("123456") != std::string::npos, "naming the stored pilot ID");
    }
  }
  rig.bridge.on_socket_frame(gui_ok(id, R"({"hasPlan":true,"origin":"CYQT","destination":"CYYZ"})"),
                             0);
  rig.panel.pump(0, kWall);
  expect_eq(format_plan_route(rig.panel.plan()), "CYQT \xE2\x86\x92 CYYZ",
            "the answer is the plan");
}

// The voice a pressed call is spoken in, and auto readback, are the plugin's
// to store, like the theme.
void saves_the_call_settings_locally() {
  Rig rig;
  rig.bring_up();
  rig.panel.pump(0, kWall);
  expect_true(rig.panel.my_voice() == 0, "the default voice");
  expect_true(!rig.panel.auto_readback(), "auto readback is off");
  rig.panel.pick_voice(21, 0);
  rig.panel.set_auto_readback(true, 0);
  rig.panel.pump(0, kWall);
  expect_true(rig.my_voice == 21, "the voice is stored");
  expect_true(rig.auto_readback, "auto readback is stored");
  expect_true(rig.panel.my_voice() == 21, "and shown");
  expect_true(rig.panel.auto_readback(), "and shown on");
}

// x-z7a/zoal-atc#66: whisper's size and device are the plugin's to store. The
// size chosen is shown beside the one hearing the pilot, which stays until the
// next start.
void saves_the_speech_settings_locally() {
  Rig rig;
  rig.bring_up();
  rig.panel.pump(0, kWall);
  expect_eq(rig.panel.stt_model(), "small", "small by default");
  expect_eq(rig.panel.stt_device(), "gpu", "on the GPU by default");
  expect_true(rig.panel.stt_gpu(), "the plugin says it has one");
  expect_true(rig.panel.stt_runs_on_gpu(), "so the GPU is shown as chosen");
  rig.panel.set_stt_model("large", 0);
  expect_eq(rig.panel.stt_model(), "large", "shown at once");
  rig.panel.set_stt_device("cpu", 0);
  rig.panel.pump(0, kWall);
  expect_eq(rig.stt_model, "large", "the size is stored");
  expect_eq(rig.stt_device, "cpu", "the device is stored");
  expect_eq(rig.panel.stt_model(), "large", "and shown");
  expect_eq(rig.panel.stt_model_in_use(), "small", "while small still hears the pilot");
  expect_eq(rig.panel.stt_device(), "cpu", "and the CPU shown");
  expect_true(rig.panel.stt_gpu(), "the GPU is still there");
  expect_true(!rig.panel.stt_runs_on_gpu(), "but is not shown as chosen");
  rig.panel.set_stt_device("gpu", 0);
  rig.panel.pump(0, kWall);
  expect_eq(rig.stt_device, "gpu", "and the pilot can go back to it");
  expect_true(rig.panel.stt_runs_on_gpu(), "which is shown again");
}

// Without a GPU whisper runs on the CPU whatever the file says.
void shows_the_cpu_when_there_is_no_gpu() {
  Rig rig;
  rig.stt_gpu = false;
  rig.bring_up();
  rig.panel.pump(0, kWall);
  expect_eq(rig.panel.stt_device(), "gpu", "the GPU is what the file says");
  expect_true(!rig.panel.stt_runs_on_gpu(), "but the CPU is what runs");
}

void saves_settings_locally() {
  Rig rig;
  rig.bring_up();
  rig.panel.pump(0, kWall);
  const std::uint64_t revision = rig.panel.settings_revision();
  rig.panel.save_pilot_id("777", 0);
  rig.panel.pump(0, kWall);
  expect_eq(rig.panel.simbrief_pilot_id(), "777", "saved");
  expect_true(rig.panel.settings_revision() != revision, "the field reloads");

  rig.panel.pick_theme(HudTheme::daylight, 0);
  expect_true(rig.panel.theme() == HudTheme::daylight, "shown at once");
  rig.panel.pump(0, kWall);
  expect_eq(rig.theme, "daylight", "stored");

  rig.refuse_theme = true;
  rig.panel.pick_theme(HudTheme::night, 0);
  rig.panel.pump(0, kWall);
  expect_true(rig.panel.theme() == HudTheme::daylight, "a refused save puts the old one back");
  expect_eq(rig.panel.local().error, "could not write", "and says why");

  // Local settings work while the console is down: they repair it.
  rig.bridge.set_connected(false, 0);
  rig.panel.pump(0, kWall);
  rig.panel.save_token("fresh", 0);
  rig.panel.pump(0, kWall);
  expect_eq(rig.panel.token(), "fresh", "token saved with no console");

  rig.panel.on_settings_changed(R"({"theme":"night"})");
  expect_true(rig.panel.theme() == HudTheme::night, "follows a save elsewhere");
}

// Group flight mode (x-z7a/zoal-atc#95): a toggle and the callsign beside it,
// both answered by the plugin rather than the console, and both shown at once.
void saves_group_flight_locally() {
  Rig rig;
  rig.bring_up();
  rig.panel.pump(0, kWall);
  expect_true(!rig.panel.group_flight(), "off to begin with");
  expect_eq(rig.panel.own_callsign(), "", "no callsign typed yet");

  rig.panel.save_own_callsign("FLYING1", 0);
  rig.panel.pump(0, kWall);
  expect_eq(rig.own_callsign, "FLYING1", "stored");
  expect_eq(rig.panel.own_callsign(), "FLYING1", "and shown back");
  expect_true(!rig.panel.group_flight(), "typing one does not turn the mode on");

  rig.panel.set_group_flight(true, 0);
  expect_true(rig.panel.group_flight(), "shown at once");
  rig.panel.pump(0, kWall);
  expect_true(rig.group_flight, "stored");

  // Clearing it goes back to whatever the simulator reports.
  rig.panel.save_own_callsign("", 0);
  rig.panel.pump(0, kWall);
  expect_eq(rig.panel.own_callsign(), "", "cleared");

  // The mode is a local setting: it saves while the console is down, which is
  // when a pilot is most likely to be fiddling with it.
  rig.bridge.set_connected(false, 0);
  rig.panel.pump(0, kWall);
  rig.panel.save_own_callsign("FLYING2", 0);
  rig.panel.pump(0, kWall);
  expect_eq(rig.panel.own_callsign(), "FLYING2", "saved with no console");

  // A refused save leaves the stored one alone and says why.
  rig.refuse_callsign = true;
  rig.panel.save_own_callsign("NOPE", 0);
  rig.panel.pump(0, kWall);
  expect_eq(rig.panel.own_callsign(), "FLYING2", "the stored one survives");
  expect_eq(rig.panel.local().error, "could not write", "and the pilot is told");
}

// When the tags over the traffic are drawn. A config from before the setting
// existed carries no labelMode, and reads as every view.
void saves_the_label_mode_locally() {
  Rig rig;
  rig.bring_up();
  rig.panel.pump(0, kWall);
  expect_true(rig.panel.label_mode() == LabelMode::all, "every view to start with");

  rig.panel.set_label_mode(LabelMode::no_cockpit, 0);
  rig.panel.pump(0, kWall);
  expect_eq(rig.label_mode, "no_cockpit", "written to the config");

  rig.panel.set_label_mode(LabelMode::off, 0);
  rig.panel.pump(0, kWall);
  expect_eq(rig.label_mode, "off", "and off");
  expect_true(rig.panel.label_mode() == LabelMode::off, "and shown at once");

  // The settings read back on the way up are what the panel draws from, so a
  // mode it cannot make out is every view rather than none.
  rig.label_mode = "nonsense";
  rig.panel.save_pilot_id("777", 0);
  rig.panel.pump(0, kWall);
  expect_true(rig.panel.label_mode() == LabelMode::all, "an unknown mode is every view");
}

void splits_a_json_array() {
  using zoal_atc::transport::json_array_elements;
  const auto three = json_array_elements(R"( [1, {"a":[2,3]}, "x,y"] )");
  expect_true(three.has_value() && three->size() == 3, "three elements");
  if (three && three->size() == 3) {
    expect_eq((*three)[1], R"({"a":[2,3]})", "nested kept whole");
    expect_eq((*three)[2], R"("x,y")", "a comma in a string");
  }
  expect_true(json_array_elements("[]").value_or(std::vector<std::string>{1}).empty(), "empty");
  expect_true(!json_array_elements("{}").has_value(), "not an array");
  expect_true(!json_array_elements("[1,").has_value(), "truncated");
}

} // namespace

// A line typed in the panel is a call, and is not sent over a voice the
// cockpit is still saying (x-z7a/atc#1143).
void a_typed_line_waits_for_the_channel() {
  Rig rig;
  rig.bring_up();
  bool busy = true;
  rig.panel.set_may_key_up([&busy] { return !busy; });
  rig.sent();
  rig.panel.transmit("request taxi", 0);
  expect_true(Rig::id_of(rig.sent(), "submit_text") == 0, "not sent over a voice");
  expect_true(!rig.panel.may_key_up(), "Send is shut");
  expect_true(rig.panel.home().error.empty(), "and nothing said about it");
  busy = false;
  rig.panel.transmit("request taxi", 0);
  expect_true(Rig::id_of(rig.sent(), "submit_text") != 0, "sent once it is clear");
}

int main() {
  a_typed_line_waits_for_the_channel();
  formats_the_readouts();
  reads_the_stored_settings_on_the_way_up();
  follows_the_console();
  keeps_the_radio_log();
  tunes_through_the_plugin();
  transmits_and_shows_a_refusal();
  ends_the_flight_on_the_second_press();
  imports_the_plan();
  saves_settings_locally();
  saves_group_flight_locally();
  saves_the_label_mode_locally();
  saves_the_call_settings_locally();
  saves_the_speech_settings_locally();
  shows_the_cpu_when_there_is_no_gpu();
  splits_a_json_array();

  if (g_failures != 0) {
    std::cerr << g_failures << " failure(s)\n";
    return EXIT_FAILURE;
  }
  std::cout << "panel session: all checks passed\n";
  return EXIT_SUCCESS;
}
