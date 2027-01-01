#include "panel/tabs/settings/settings_index.hpp"

#include "panel/components/label_mode.hpp"
#include "panel/tabs/settings/settings_rows.hpp"
#include "zoal_atc/gui/i18n.hpp"
#include "zoal_atc/tts/voice_catalogue.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <iterator> // std::size

// Every setting the tab offers, in the order the sidebar lists them, and the
// search over them.
namespace zoal_atc::ui::panel {
using gui::PanelSession;
using zoal_atc::gui::tr;

namespace {

// The press runs after the frame, like every other one: a settings change can
// rewrite the config file or re-dial the socket.
std::uint64_t steady_of(const Canvas &canvas) { return canvas.frame.steady_ms; }

// --- the search ---------------------------------------------------------------

// ASCII case folded, and accented Latin folded to its base, so a pilot who
// types "espanol" finds "Espantil" written with a tilde and one who types
// "NIGHT" finds "Night".
std::string fold(const std::string &value) {
  std::string out;
  out.reserve(value.size());
  for (std::size_t i = 0; i < value.size();) {
    const unsigned char lead = static_cast<unsigned char>(value[i]);
    std::size_t length = 1;
    unsigned code = lead;
    if ((lead & 0xE0u) == 0xC0u) {
      length = 2;
      code = lead & 0x1Fu;
    } else if ((lead & 0xF0u) == 0xE0u) {
      length = 3;
      code = lead & 0x0Fu;
    } else if ((lead & 0xF8u) == 0xF0u) {
      length = 4;
      code = lead & 0x07u;
    }
    if (i + length > value.size()) {
      length = 1;
      code = lead;
    }
    // Latin-1 Supplement and Latin Extended-A carry the diacritic above a base
    // letter, so subtracting the block's offset lands on the letter itself.
    if (code >= 0xC0u && code <= 0x17Fu) {
      const unsigned base = code - 0x40u;
      if (base < 0x80u) {
        out.push_back(static_cast<char>(std::tolower(base)));
        i += length;
        continue;
      }
    }
    if (length == 1 && code < 0x80u) {
      out.push_back(static_cast<char>(std::tolower(code)));
    } else {
      out.append(value, i, length);
    }
    i += length;
  }
  return out;
}

bool holds(const std::string &haystack, const std::string &needle) {
  return !needle.empty() && haystack.find(needle) != std::string::npos;
}

// --- the voices ----------------------------------------------------------------

// A catalogue name as a pilot reads it: "am_adam" is "Adam - American male".
// A blend's own name, which follows no such pattern, is shown as it is.
std::string voice_label(const std::string &name) {
  if (name.size() < 4 || name[2] != '_') {
    return name;
  }
  const char *accent = nullptr;
  switch (name[0]) {
  case 'a':
    accent = tr("American");
    break;
  case 'b':
    accent = tr("British");
    break;
  case 'e':
    accent = tr("Spanish");
    break;
  case 'f':
    accent = tr("French");
    break;
  case 'h':
    accent = tr("Hindi");
    break;
  case 'i':
    accent = tr("Italian");
    break;
  case 'j':
    accent = tr("Japanese");
    break;
  case 'p':
    accent = tr("Portuguese");
    break;
  case 'z':
    accent = tr("Mandarin");
    break;
  default:
    return name;
  }
  const char *voice = name[1] == 'f' ? tr(" female") : (name[1] == 'm' ? tr(" male") : "");
  std::string given = name.substr(3);
  given[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(given[0])));
  return given + " \xC2\xB7 " + accent + voice;
}

// The voices a pilot may pick for their own calls: the speakers of the language
// they are answered in, so a pilot flying in French sounds like one. The whole
// catalogue for a language with nobody in it.
std::vector<std::uint64_t> pilot_voices(const std::string &language) {
  std::vector<std::uint64_t> voices = tts::voices_in(language);
  if (voices.empty()) {
    for (std::uint64_t n = 1; n <= tts::voice_catalogue().size(); ++n) {
      voices.push_back(n);
    }
  }
  return voices;
}

// The voice shown for a language: the one picked when it speaks it, else that
// language's first, and English's default am_adam (12).
std::uint64_t pilot_voice_in(const std::string &language, std::uint64_t picked) {
  const std::vector<std::uint64_t> voices = pilot_voices(language);
  if (voices.empty()) {
    return 0;
  }
  if (picked == 0 && language == "en") {
    picked = 12;
  }
  if (std::find(voices.begin(), voices.end(), picked) != voices.end()) {
    return picked;
  }
  return voices.front();
}

// The languages a pilot can be answered in, in the words of each.
struct ReplyLanguage {
  const char *code;
  const char *name;
};
constexpr ReplyLanguage kReplyLanguages[] = {{"en", "English"},
                                             {"es", "Espa\xC3\xB1ol"},
                                             {"fr", "Fran\xC3\xA7"
                                                    "ais"},
                                             {"it", "Italiano"}};

// --- the settings ---------------------------------------------------------------

void draw_console(Flow &flow, PanelSession &session, PanelViewState &) {
  readout_row(flow, tr("Console"),
              tr("Where this plugin connects. Fixed here \xE2\x80\x94 change it in "
                 "Output/preferences/zoal_atc.cfg if you run your own console."),
              session.console_url().empty() ? gui::kUnknown : session.console_url());
}

void draw_token(Flow &flow, PanelSession &session, PanelViewState &state) {
  bool reveal = false;
  bool save_token = false;
  // Never gated on a save in flight: saving a token drops the socket on
  // purpose, so this is the request most likely to lose its answer, and
  // locking the field until then would take away the one control that
  // repairs a mistyped credential.
  text_row(flow, "token", tr("Access token"),
           tr("Authorises this aircraft with the console. Saving reconnects, so the connection "
              "status at the top of this panel shows straight away whether it was accepted. It is "
              "stored on this computer, not on the console. Save it empty to clear it."),
           state.token, sizeof(state.token),
           {tr("Leave empty if the console is open"), !state.token_revealed, false,
            session.connection_loaded()},
           {{state.token_revealed ? tr("Hide") : tr("Show"), Variant::outlined, true, &reveal},
            {tr("Save token"), Variant::tonal, session.connection_loaded(), &save_token}});
  if (reveal) {
    state.token_revealed = !state.token_revealed;
  }
  if (save_token && session.connection_loaded()) {
    const std::string token = trimmed(state.token);
    const std::uint64_t steady = steady_of(flow.canvas);
    flow.canvas.later([&session, token, steady] { session.save_token(token, steady); });
  }
  row_error(flow, session.local().error);
}

void draw_group_flight(Flow &flow, PanelSession &session, PanelViewState &) {
  const bool group = session.group_flight();
  const std::uint64_t steady = steady_of(flow.canvas);
  toggle_row(flow, "group_flight", tr("Group flight mode"),
             tr("Group flying: ATC calls you the callsign below instead of the one "
                "your simulator reports from your SimBrief plan. Your filed plan, "
                "route and clearances are the same either way."),
             group, session.settings_loaded(),
             [&session, steady](bool on) { session.set_group_flight(on, steady); });
}

void draw_own_callsign(Flow &flow, PanelSession &session, PanelViewState &state) {
  bool save_callsign = false;
  text_row(flow, "own_callsign", tr("Callsign"),
           tr("Letters, digits and spaces, up to 12; it is saved upper cased. "
              "Used only while group flight mode is on. Save it empty to go back "
              "to the one your simulator reports."),
           state.own_callsign, sizeof(state.own_callsign),
           {tr("For example DAL123"), false, false, session.settings_loaded()},
           {{tr("Save"), Variant::tonal, session.settings_loaded(), &save_callsign}});
  if (save_callsign && session.settings_loaded()) {
    const std::string callsign = trimmed(state.own_callsign);
    const std::uint64_t steady = steady_of(flow.canvas);
    flow.canvas.later(
        [&session, callsign, steady] { session.save_own_callsign(callsign, steady); });
  }
  row_error(flow, session.local().error);
}

void draw_pilot_id(Flow &flow, PanelSession &session, PanelViewState &state) {
  bool save_pilot = false;
  text_row(flow, "pilot", tr("SimBrief pilot ID"),
           tr("Remembered for this aircraft, so an import needs no ID. Two pilots "
              "connected to one console each keep their own."),
           state.pilot_id, sizeof(state.pilot_id),
           {tr("Pilot ID"), false, false, session.settings_loaded()},
           {{tr("Save"), Variant::tonal, session.settings_loaded(), &save_pilot}});
  if (save_pilot && session.settings_loaded()) {
    const std::string id = trimmed(state.pilot_id);
    const std::uint64_t steady = steady_of(flow.canvas);
    flow.canvas.later([&session, id, steady] { session.save_pilot_id(id, steady); });
  }
}

void draw_plan(Flow &flow, PanelSession &session, PanelViewState &) {
  const std::string detail = gui::format_plan_detail(session.plan());
  readout_row(flow, tr("Imported plan"), detail.empty() ? tr("No plan imported yet.") : detail,
              gui::format_plan_route(session.plan()));
  const std::uint64_t steady = steady_of(flow.canvas);
  action_row(flow, "import_plan", "", "", tr("Import now"), Variant::filled,
             !session.settings().busy(), [&session, steady] { session.import_now(steady); });
  row_error(flow, session.settings().error);
}

void draw_language(Flow &flow, PanelSession &session, PanelViewState &) {
  std::vector<std::string> names;
  for (const ReplyLanguage &language : kReplyLanguages) {
    names.emplace_back(tr(language.name));
  }
  int selected = 0;
  for (std::size_t i = 0; i < std::size(kReplyLanguages); ++i) {
    if (session.language() == kReplyLanguages[i].code) {
      selected = static_cast<int>(i);
    }
  }
  const std::uint64_t steady = steady_of(flow.canvas);
  choice_row(flow, "language", tr("Reply language"),
             tr("Controllers answer you in this language. Push-to-talk and typed "
                "calls are still English only: speak and type to them in English. "
                "Changing it reconnects to the console."),
             names, selected, session.settings_loaded(), [&session, steady](int index) {
               const std::string code = kReplyLanguages[static_cast<std::size_t>(index)].code;
               const std::uint64_t voice = pilot_voice_in(code, session.my_voice());
               session.pick_language(code, voice, steady);
             });
}

void draw_my_voice(Flow &flow, PanelSession &session, PanelViewState &) {
  const Canvas &canvas = flow.canvas;
  const auto &voices = tts::voice_catalogue();
  const std::vector<std::uint64_t> offered = pilot_voices(session.language());
  const std::uint64_t shown = pilot_voice_in(session.language(), session.my_voice());
  const std::string name = shown >= 1 && shown <= voices.size()
                               ? voice_label(voices[static_cast<std::size_t>(shown) - 1].name)
                               : std::string("default");
  const auto at = std::find(offered.begin(), offered.end(), shown);
  const std::size_t index =
      at == offered.end() ? 0 : static_cast<std::size_t>(at - offered.begin());
  const bool ready = session.settings_loaded() && !offered.empty();
  const std::uint64_t steady = steady_of(canvas);
  stepper_row(flow, "my_voice", tr("My voice"),
              tr("A call you make with the HUD's buttons is spoken in this voice on "
                 "your radio, so you hear yourself call. It is never the voice the "
                 "controller on that frequency speaks in."),
              name, ready, ready, [&session, offered, index, steady](int direction) {
                const std::size_t count = offered.size();
                const std::size_t next =
                    direction < 0 ? (index + count - 1) % count : (index + 1) % count;
                session.pick_voice(offered[next], steady);
              });
}

void draw_auto_readback(Flow &flow, PanelSession &session, PanelViewState &) {
  const bool on = session.auto_readback();
  const std::uint64_t steady = steady_of(flow.canvas);
  toggle_row(flow, "auto_readback", tr("Auto readback"),
             tr("Reads back each clearance or instruction for you once the controller has finished "
                "speaking. When off, you press the readback button yourself."),
             on, session.settings_loaded(),
             [&session, steady](bool next) { session.set_auto_readback(next, steady); });
}

void draw_stt_model(Flow &flow, PanelSession &session, PanelViewState &) {
  const std::uint64_t steady = steady_of(flow.canvas);
  choice_row(
      flow, "stt_model", tr("Model"),
      tr("Small is the one the plugin ships, and is quick everywhere. Medium (539 MB) and large "
         "(574 MB) understand clipped and accented calls better, but take about three times as "
         "long and three times the memory. Choose a larger one only if this computer has the room. "
         "A new model is used from the next time X-Plane starts. If it is not on this computer "
         "yet, it is downloaded then, and the small one is used until the download finishes."),
      {tr("Small"), tr("Medium"), tr("Large")},
      session.stt_model() == "small" ? 0 : (session.stt_model() == "large" ? 2 : 1),
      session.settings_loaded(), [&session, steady](int index) {
        session.set_stt_model(index == 0 ? "small" : (index == 2 ? "large" : "medium"), steady);
      });
}

void draw_stt_device(Flow &flow, PanelSession &session, PanelViewState &) {
  const bool gpu = session.stt_gpu();
  const std::uint64_t steady = steady_of(flow.canvas);
  choice_row(flow, "stt_device", tr("Runs on"),
             gpu ? tr("The GPU is quickest, but shares the graphics card with X-Plane. If "
                      "the picture stutters as you let go of push-to-talk, move it to the "
                      "CPU. The change applies from your next call.")
                 : tr("No graphics card on this computer offers itself for speech "
                      "recognition, so speech is recognised on the CPU. Updating the "
                      "graphics driver may change that."),
             {tr("GPU"), tr("CPU")}, session.stt_runs_on_gpu() ? 0 : 1,
             session.settings_loaded() && gpu, [&session, steady](int index) {
               session.set_stt_device(index == 0 ? "gpu" : "cpu", steady);
             });
}

void draw_hud_mode(Flow &flow, PanelSession &session, PanelViewState &) {
  const std::uint64_t steady = steady_of(flow.canvas);
  choice_row(flow, "hud_mode", tr("Mode"),
             tr("Fixed shows the whole HUD all the time. Minimized shows only its "
                "bar, and opens while you point at it and for a while after a "
                "controller calls you. Either way, drag the bar to put the HUD "
                "anywhere on the screen."),
             {tr("Fixed"), tr("Minimized")}, session.hud_mode() == gui::HudMode::minimized ? 1 : 0,
             session.settings_loaded(), [&session, steady](int index) {
               session.set_hud_mode(index == 1 ? gui::HudMode::minimized : gui::HudMode::fixed,
                                    steady);
             });
}

void draw_hud_layout(Flow &flow, PanelSession &session, PanelViewState &) {
  const std::uint64_t steady = steady_of(flow.canvas);
  choice_row(flow, "hud_layout", tr("Layout"),
             tr("Vertical stacks the calls and the menu down the side. Horizontal runs them across "
                "the screen in rows."),
             {tr("Vertical"), tr("Horizontal")},
             session.hud_layout() == gui::HudLayout::horizontal ? 1 : 0, session.settings_loaded(),
             [&session, steady](int index) {
               session.set_hud_layout(
                   index == 1 ? gui::HudLayout::horizontal : gui::HudLayout::vertical, steady);
             });
}

void draw_hud_typing(Flow &flow, PanelSession &session, PanelViewState &) {
  const bool on = session.hud_typing();
  const std::uint64_t steady = steady_of(flow.canvas);
  toggle_row(flow, "hud_typing", tr("Typing line on the HUD"),
             tr("A line under the HUD's bar to type a call in and send with Enter, "
                "without opening this panel. When off, the HUD shows only its buttons."),
             on, session.settings_loaded(),
             [&session, steady](bool next) { session.set_hud_typing(next, steady); });
}

void draw_hud_transcript(Flow &flow, PanelSession &session, PanelViewState &) {
  const bool on = session.hud_transcript();
  const std::uint64_t steady = steady_of(flow.canvas);
  toggle_row(flow, "hud_transcript", tr("Transcript on the HUD"),
             tr("The last few transmissions under the HUD's buttons. When off, you hear them on "
                "the radio and read them in this panel's radio log."),
             on, session.settings_loaded(),
             [&session, steady](bool next) { session.set_hud_transcript(next, steady); });
}

void draw_hud_overheard(Flow &flow, PanelSession &session, PanelViewState &) {
  const bool on = session.hud_overheard();
  const std::uint64_t steady = steady_of(flow.canvas);
  toggle_row(flow, "hud_overheard", tr("Other aircraft on the HUD"),
             tr("What other aircraft and their controllers say, in the HUD's "
                "transcript. When off, the HUD shows only your own exchanges; you still "
                "hear everyone on the radio and read them in this panel's radio "
                "log."),
             on, session.settings_loaded(),
             [&session, steady](bool next) { session.set_hud_overheard(next, steady); });
}

void draw_hud_reset(Flow &flow, PanelSession &session, PanelViewState &) {
  const std::uint64_t steady = steady_of(flow.canvas);
  action_row(flow, "hud_reset_position", tr("HUD position"),
             tr("Where the HUD sits on the screen. Drag its bar to move it; this "
                "puts it back in the corner it starts in."),
             tr("Move back to the corner"), Variant::outlined, session.settings_loaded(),
             [&session, steady] { session.reset_hud_position(steady); });
}

void draw_label_mode(Flow &flow, PanelSession &session, PanelViewState &) {
  const std::vector<gui::LabelMode> &modes = label_modes();
  const gui::LabelMode chosen = session.label_mode();
  const int selected =
      static_cast<int>(std::find(modes.begin(), modes.end(), chosen) - modes.begin());
  const std::uint64_t steady = steady_of(flow.canvas);
  choice_row(flow, "label_mode", tr("Traffic labels"),
             tr("The callsign tags over other aircraft. Hide in cockpit shows them only in outside "
                "views. Off shows none."),
             label_mode_labels(), selected, session.settings_loaded(),
             [&session, steady](int index) {
               session.set_label_mode(label_modes()[static_cast<std::size_t>(index)], steady);
             });
}

void draw_pushback_tug(Flow &flow, PanelSession &session, PanelViewState &) {
  const bool on = session.pushback_tug();
  const std::uint64_t steady = steady_of(flow.canvas);
  toggle_row(flow, "pushback_tug", tr("Pushback tug"),
             tr("Shows a tug at the other aircraft while they push back."), on,
             session.settings_loaded(),
             [&session, steady](bool next) { session.set_pushback_tug(next, steady); });
}

void draw_auto_update(Flow &flow, PanelSession &session, PanelViewState &) {
  const bool on = session.auto_update();
  const std::uint64_t steady = steady_of(flow.canvas);
  toggle_row(flow, "auto_update", tr("Install updates automatically"),
             tr("The plugin checks GitHub for a new release when X-Plane starts and every six "
                "hours, and shows a label at the top of this panel when one is out. When this is "
                "on, the new version is downloaded in the background during the flight, and "
                "X-Plane uses it the next time it starts. When it is off, you only see the label."),
             on, session.settings_loaded(),
             [&session, steady](bool next) { session.set_auto_update(next, steady); });
}

void draw_radio_own_only(Flow &flow, PanelSession &session, PanelViewState &) {
  const bool on = session.radio_own_only();
  const std::uint64_t steady = steady_of(flow.canvas);
  toggle_row(flow, "radio_own_only", tr("Only me and ATC in the radio log"),
             tr("The radio log on Home shows only your conversation with the "
                "controller. When off, it also shows what other aircraft and their "
                "controllers say."),
             on, session.settings_loaded(),
             [&session, steady](bool next) { session.set_radio_own_only(next, steady); });
}

void draw_logbook_keep(Flow &flow, PanelSession &session, PanelViewState &) {
  const std::uint64_t keep = session.logbook_keep();
  const std::uint64_t steady = steady_of(flow.canvas);
  stepper_row(flow, "logbook_keep", tr("Logs kept"),
              tr("Your conversation with ATC is written to the logbook folder inside the "
                 "zoal-atc plugin folder, one file per flight, in English and in the "
                 "reply language, with the filed plan and the flight's times. flights.csv "
                 "there lists every flight and is always kept. Only the newest files are "
                 "kept; past 100 keeps them all."),
              keep == 0 ? tr("All") : std::to_string(keep), session.settings_loaded() && keep != 1,
              session.settings_loaded() && keep != 0, [&session, keep, steady](int direction) {
                const std::uint64_t next = direction < 0
                                               ? (keep == 0 ? 100 : keep - (keep > 10 ? 5 : 1))
                                               : (keep >= 100 ? 0 : keep + (keep >= 10 ? 5 : 1));
                session.set_logbook_keep(next, steady);
              });
}

// A double as a pilot reads it: whole numbers without a decimal point.
std::string number(double value) {
  char buffer[32] = {};
  std::snprintf(buffer, sizeof(buffer), "%g", value);
  return buffer;
}

// The four that were only lines in zoal_atc.cfg. All are read when X-Plane
// starts, so each says so: a pilot who changes one and sees nothing happen has
// been told why before they restart.
void draw_hud_scale(Flow &flow, PanelSession &session, PanelViewState &) {
  const double scale = session.hud_scale();
  const std::uint64_t steady = steady_of(flow.canvas);
  stepper_row(flow, "hud_scale", tr("Size"),
              tr("How big the HUD is drawn, text and all. 1 is the size it is "
                 "designed at. Read when X-Plane starts, so a change shows from "
                 "your next flight."),
              number(scale) + tr("\xC3\x97"), scale > 0.5 + 1e-6, scale < 3.0 - 1e-6,
              [&session, scale, steady](int direction) {
                session.set_hud_scale(std::clamp(scale + direction * 0.25, 0.5, 3.0), steady);
              });
}

void draw_taxi_lights(Flow &flow, PanelSession &session, PanelViewState &) {
  const std::string &mode = session.taxi_lights();
  const std::uint64_t steady = steady_of(flow.canvas);
  choice_row(
      flow, "taxi_lights", tr("Taxi lights"),
      tr("Lights the taxi route Ground cleared, once you have read it back: green lead-on lights "
         "on the stretch ahead and a red stop bar at the hold short. Always shows them for every "
         "route. Matching shows them only when the route matches the runway ahead. Read when "
         "X-Plane starts."),
      {tr("Always"), tr("Matching"), tr("Off")}, mode == "matching" ? 1 : (mode == "off" ? 2 : 0),
      session.settings_loaded(), [&session, steady](int index) {
        session.set_taxi_lights(index == 1 ? "matching" : (index == 2 ? "off" : "always"), steady);
      });
}

void draw_taxi_pulse(Flow &flow, PanelSession &session, PanelViewState &) {
  const double pulse = session.taxi_pulse();
  const std::uint64_t steady = steady_of(flow.canvas);
  const bool steady_lights = pulse == 0.0;
  // 0 leaves the greens steady rather than running: stepping down from the
  // slowest run lands on it, and stepping up from it lands on the slowest.
  const bool can_fewer = !steady_lights;
  const bool can_more = steady_lights || pulse < 60.0 - 1e-6;
  stepper_row(flow, "taxi_pulse", tr("Pulse rate"),
              tr("How fast the light runs along the greens toward the aircraft. "
                 "0 leaves them steady. Read when X-Plane starts."),
              steady_lights ? tr("Steady") : number(pulse) + tr(" /s"), can_fewer, can_more,
              [&session, pulse, steady](int direction) {
                const double next =
                    pulse == 0.0 ? 5.0 : std::clamp(pulse + direction * 5.0, 0.0, 60.0);
                session.set_taxi_pulse(next <= 0.0 ? 0.0 : std::max(0.5, next), steady);
              });
}

void draw_client_id(Flow &flow, PanelSession &session, PanelViewState &) {
  readout_row(flow, tr("Installation ID"),
              tr("What the console knows this installation by, so it can tell "
                 "two aircraft apart. Deleting the client_id line from "
                 "zoal_atc.cfg makes the plugin write a new one at the next "
                 "start; two installs copying the same line look like one "
                 "aircraft to the console."),
              session.client_id().empty() ? gui::kUnknown : session.client_id());
}

void draw_fuel_unit(Flow &flow, PanelSession &session, PanelViewState &) {
  const bool in_lb = session.fuel_in_lb();
  const std::uint64_t steady = steady_of(flow.canvas);
  choice_row(flow, "fuel_unit", tr("Fuel in"),
             tr("For the Logbook tab and the flight logs. flights.csv is always in "
                "kg."),
             {"kg", "lb"}, in_lb ? 1 : 0, session.settings_loaded(),
             [&session, steady](int index) { session.set_fuel_in_lb(index == 1, steady); });
}

} // namespace

// English only, and deliberately so: this table is built once, on the first
// frame, and a pilot who changes the reply language halfway through a flight
// must see the new language on the next frame. Everything drawn or searched
// goes through tr() at the point of use.
const std::vector<Section> &settings_sections() {
  static const std::vector<Section> kSections = {
      {"Connection",
       {{"console", "Console", "url address server host websocket ws connect endpoint online",
         "Where this plugin connects. Fixed here \xE2\x80\x94 change it in "
         "Output/preferences/zoal_atc.cfg if you run your own console.",
         draw_console},
        {"client_id", "Installation ID",
         "identity client id duplicate two instances copy install machine",
         "What the console knows this installation by, so it can tell two "
         "aircraft apart. Deleting the client_id line from zoal_atc.cfg makes the "
         "plugin write a new one at the next start; two installs copying the same "
         "line look like one aircraft to the console.",
         draw_client_id},
        {"token", "Access token",
         "password secret authorise authorize auth bearer login credential shared",
         "Authorises this aircraft with the console. Saving reconnects, so the connection status "
         "at the top of this panel shows straight away whether it was accepted. It is stored on "
         "this computer, not on the console. Save it empty to clear it.",
         draw_token}}},
      {"Callsign",
       {{"group_flight", "Group flight mode", "group flying formation friends squadron multiplayer",
         "Group flying: ATC calls you the callsign below instead of the one your "
         "simulator reports from your SimBrief plan. Your filed plan, route and "
         "clearances are the same either way.",
         draw_group_flight},
        {"own_callsign", "Callsign", "name identifier group flight",
         "Letters, digits and spaces, up to 12; it is saved upper cased. Used only "
         "while group flight mode is on. Save it empty to go back to the one your "
         "simulator reports.",
         draw_own_callsign}}},
      {"Flight plan",
       {{"pilot_id", "SimBrief pilot ID", "simbrief ofp pilot id plan import",
         "Remembered for this aircraft, so an import needs no ID. Two pilots "
         "connected to one console each keep their own.",
         draw_pilot_id},
        {"plan", "Imported plan", "route ofp simbrief import plan flight", "No plan imported yet.",
         draw_plan}}},
      {"Voice",
       {{"language", "Reply language", "language english spanish french italian translate accent",
         "Controllers answer you in this language. Push-to-talk and typed calls "
         "are still English only: speak and type to them in English. Changing it "
         "reconnects to the console.",
         draw_language},
        {"my_voice", "My voice", "voice tts speaker read myself hearing",
         "A call you make with the HUD's buttons is spoken in this voice on your "
         "radio, so you hear yourself call. It is never the voice the controller "
         "on that frequency speaks in.",
         draw_my_voice},
        {"auto_readback", "Auto readback", "readback read back clearance automatic repeat",
         "Reads back each clearance or instruction for you once the controller has finished "
         "speaking. When off, you press the readback button yourself.",
         draw_auto_readback}}},
      {"Speech recognition",
       {{"stt_model", "Model",
         "whisper stt speech model transcription recognize recognise dictation "
         "download size",
         "Small is the one the plugin ships, and is quick everywhere. Medium (539 MB) and large "
         "(574 MB) understand clipped and accented calls better, but take about three times as "
         "long and three times the memory. Choose a larger one only if this computer has the room. "
         "A new model is used from the next time X-Plane starts. If it is not on this computer "
         "yet, it is downloaded then, and the small one is used until the download finishes.",
         draw_stt_model},
        {"stt_device", "Runs on", "gpu cpu graphics metal vulkan performance stutter device",
         "The GPU is quickest, but shares the graphics card with X-Plane. If the "
         "picture stutters as you let go of push-to-talk, move it to the CPU. The "
         "change applies from your next call.",
         draw_stt_device}}},
      {"HUD",
       {{"hud_mode", "HUD", "hud mode fixed minimized bar collapse window",
         "Fixed shows the whole HUD all the time. Minimized shows only its bar, "
         "and opens while you point at it and for a while after a controller calls "
         "you. Either way, drag the bar to put the HUD anywhere on the screen.",
         draw_hud_mode},
        {"hud_layout", "Layout", "layout vertical horizontal arrange rows",
         "Vertical stacks the calls and the menu down the side. Horizontal runs them across the "
         "screen in rows.",
         draw_hud_layout},
        {"hud_typing", "Typing line on the HUD", "typing type text line send enter keyboard",
         "A line under the HUD's bar to type a call in and send with Enter, "
         "without opening this panel. When off, the HUD shows only its buttons.",
         draw_hud_typing},
        {"hud_transcript", "Transcript on the HUD",
         "transcript text captions last transmissions hud",
         "The last few transmissions under the HUD's buttons. When off, you hear them on the radio "
         "and read them in this panel's radio log.",
         draw_hud_transcript},
        {"hud_overheard", "Other aircraft on the HUD",
         "overheard other aircraft traffic listening hearing",
         "What other aircraft and their controllers say, in the HUD's transcript. When off, the "
         "HUD shows only your own exchanges; you still hear everyone on "
         "the radio and read them in this panel's radio log.",
         draw_hud_overheard},
        {"hud_scale", "Size", "scale zoom size big small hud text draw magnify",
         "How big the HUD is drawn, text and all. 1 is the size it is designed at. "
         "Read when X-Plane starts, so a change shows from your next flight.",
         draw_hud_scale},
        {"hud_reset", "HUD position", "position corner move drag place reset screen",
         "Where the HUD sits on the screen. Drag its bar to move it; this puts it "
         "back in the corner it starts in.",
         draw_hud_reset}}},
      {"Appearance",
       {{"theme", "Theme", "theme dark light night graphite daylight colour color appearance look",
         "Applies to this panel and the HUD, and is remembered for this aircraft.", draw_theme},
        {"label_mode", "Traffic labels", "labels callsign tags traffic other aircraft cockpit hide",
         "The callsign tags over other aircraft. Hide in cockpit shows them only in outside views. "
         "Off shows none.",
         draw_label_mode},
        {"pushback_tug", "Pushback tug", "tug pushback tractor ground vehicle traffic",
         "Shows a tug at the other aircraft while they push back.", draw_pushback_tug}}},
      {"Cockpit",
       {{"taxi_lights", "Taxi lights",
         "taxi lights greens lead on hold short runway taxiway route ground",
         "Lights the taxi route Ground cleared, once you have read it back: green lead-on lights "
         "on the stretch ahead and a red stop bar at the hold short. Always shows them for every "
         "route. Matching shows them only when the route matches the runway ahead. Read when "
         "X-Plane starts.",
         draw_taxi_lights},
        {"taxi_pulse", "Pulse rate", "taxi lights pulse rate speed flash run greens animation",
         "How fast the light runs along the greens toward the aircraft. 0 leaves "
         "them steady. Read when X-Plane starts.",
         draw_taxi_pulse}}},
      {"Logbook",
       {{"radio_own_only", "Only me and ATC in the radio log",
         "radio log filter own only me atc conversation",
         "The radio log on Home shows only your conversation with the controller. When off, it "
         "also shows what other aircraft and their controllers say.",
         draw_radio_own_only},
        {"logbook_keep", "Logs kept", "logbook keep files disk storage delete recordings csv",
         "Your conversation with ATC is written to the logbook folder inside the "
         "zoal-atc plugin folder, one file per flight, in English and in the reply "
         "language, with the filed plan and the flight's times. flights.csv there "
         "lists every flight and is always kept. Only the newest files are kept; "
         "past 100 keeps them all.",
         draw_logbook_keep},
        {"fuel_unit", "Fuel in", "fuel kg lb pounds kilograms unit weight",
         "For the Logbook tab and the flight logs. flights.csv is always in kg.", draw_fuel_unit}}},
      {"Updates",
       {{"auto_update", "Install updates automatically",
         "update upgrade version release new latest download github automatic auto install",
         "The plugin checks GitHub for a new release when X-Plane starts and every six hours, and "
         "shows a label at the top of this panel when one is out. When this is on, the new version "
         "is downloaded in the background during the flight, and X-Plane uses it the next time it "
         "starts. When it is off, you only see the label.",
         draw_auto_update}}},
  };
  return kSections;
}

bool setting_matches(const Setting &setting, const Section &section, const std::string &query) {
  const std::string needle = fold(query);
  if (needle.empty()) {
    return true;
  }
  // The setting's words in the language the panel is drawn in and in English: a
  // pilot finds a setting by the words they read on screen, and the bug report
  // they paste quotes the English. The keywords are English only -- they are
  // never drawn, so there is nothing to translate.
  const std::string seen = fold(tr(setting.title)) + ' ' + fold(setting.title) + ' ' +
                           fold(setting.keywords) + ' ' + fold(tr(setting.help)) + ' ' +
                           fold(setting.help) + ' ' + fold(section.title);
  return holds(seen, needle);
}

bool section_matches(const Section &section, const std::string &query) {
  for (const Setting &setting : section.settings) {
    if (setting_matches(setting, section, query)) {
      return true;
    }
  }
  return false;
}

} // namespace zoal_atc::ui::panel