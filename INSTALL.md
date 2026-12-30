# Installing and configuring zoal-atc

## Requirements

- **X-Plane 12.4.4 or newer.** The panel and HUD are drawn with the SDK 4.4
  panel-graphics ImGui helpers, which older versions do not have.
- **macOS (Apple Silicon), Windows x64 or Linux x64.**
- A microphone, and a key or joystick button for push-to-talk.
- About **600 MB** of disk for the plugin folder — the speech models are most of it.
- A **[SimBrief](https://www.simbrief.com/) account and an IFR flight plan**
  filed there. The console reads your route, altitudes and airports from the
  SimBrief OFP. IFR is what it is built around; VFR is only partly supported.

No cloud AI subscription is needed. Speech recognition and controller voices run
in the plugin on your machine. The console's language model runs locally too:
on the hosted console, or on your own hardware if you run one yourself (see
[Running your own console](#running-your-own-console)).

> zoal-atc tries to model real-world ATC as described in FAA and NAV CANADA
> publications, but it is a work in progress with known bugs and edge cases.
> Please report anything odd.

## Install

1. Download the archive for your platform (`zoal-atc-<platform>-<arch>.zip`) from
   [Releases](https://github.com/x-z7a/zoal-atc/releases) and unzip it.
2. Move the `zoal-atc` folder into `<X-Plane>/Resources/plugins/`. Replace any
   older copy entirely rather than merging into it, but keep the old copy's
   `logbook` folder if you want your flights: move it into the new one.
3. Launch X-Plane. In **Settings → Keyboard** (or **Joystick**), bind:
   - `zoal_atc/ptt` — "zoal-atc: Push-to-Talk" (hold to transmit)
   - optionally `zoal_atc/gui_toggle` — toggle the radio panel
   - optionally `zoal_atc/hud_toggle` — toggle the radio HUD
   - optionally `zoal_atc/traffic_labels_toggle` — show or hide the callsign
     tags over other aircraft
   - optionally, to choose calls without the mouse: `zoal_atc/menu` (hold it
     to show the call menu, let go to make the lit call) with `zoal_atc/menu_up`
     and `zoal_atc/menu_down` to move the light. The joystick hat's up and
     down move the light too while the menu button is held, with no need to
     bind anything: the plugin takes the hat's view commands (`hat_switch_*`,
     `rot_*`, `tilt_*`, `pan_*`) for as long as the button is down, so the view
     does not move
4. Open the panel with **Plugins → zoal-atc → Toggle Panel**. The HUD is shown at
   the top right of the screen; toggle it from **Plugins → zoal-atc → Toggle HUD**.
   **Toggle Traffic Tags** in the same menu shows or hides the tags over other
   aircraft.

The folder you install looks like this:

```
zoal-atc/
  mac_x64/ | win_x64/ | lin_x64/   zoal-atc.xpl (+ speech runtime libraries on Windows/Linux)
  models/                          whisper (speech-to-text) and Kokoro (controller voices)
  fonts/                           Inter, the panel's and HUD's typeface
  licenses/                        third-party notices
  README.txt
```

On first start the plugin builds its voice catalogue from the bundled Kokoro
model (writing `voices-zoal.bin` beside the stock voices in
`models/kokoro-multi-lang-v1_0/`). The plugin folder must be writable for
this one-time step.

At every start the plugin also checks `models/` against the models its own
version pins. One that is missing or out of date (a plugin updated by the
Skunkcrafts Updater, which never touches `models/`, or a folder copied
without it) is downloaded from HuggingFace in the background, checked
against its SHA-256 and moved into place, and loaded the moment it is; X-Plane
never waits for it. A download cut off is resumed at the next start. It uses
the system's `curl`, which macOS and Windows 10 and later include; on Linux,
install `curl` if your distribution does not.

## Using it

- **Talk:** hold push-to-talk, speak, release. The transmission goes out on the
  COM radio you have selected to transmit on. The words appear in the panel's
  radio log and the HUD.
- **Listen:** controller replies play on the COM radio tuned to the frequency the
  controller used, so that radio's volume knob controls them. Each position has
  its own voice.
- **Type instead:** the panel's composer sends a typed transmission, or tunes
  COM1. The HUD has a typing line of its own, sent with Enter (**Settings → HUD
  → Typing line on the HUD**).
- **Or press a button:** the HUD offers the calls that make sense right now as
  buttons, and makes the one you press in your own voice (**Settings → Voice →
  My voice**). **Auto readback** there reads each clearance back for you.
- **Flight plan (required):** before you call anyone, file an IFR plan on
  SimBrief and set your SimBrief pilot ID on **Settings → Flight plan**. The
  console fetches your newest OFP with that ID; until it has one, ATC has no
  route to clear you on. If you change the plan in SimBrief, re-fetch it with
  *Import now* (panel) or *Reload plan* (HUD menu).
- **New flight:** from the panel or the HUD menu, tells the console this is a
  different flight and clears the radio log.
- **Theme:** Graphite, Daylight or Night, on **Settings → Appearance**.
- **The HUD:** drag its bar to move it. **Settings → HUD** chooses vertical or
  horizontal, fixed or minimized to its bar, its size, and what it shows.
- **Traffic:** the panel's **Traffic** tab lists the aircraft around you. Click
  one to track it, double-click to follow it with a chase camera. **CSL
  models** there chooses the folder of aircraft models.
- **Logbook:** the panel's **Logbook** tab has every flight you finish, with
  totals, charts and each flight's radio log. The files are in the `logbook`
  folder inside the plugin folder.
- **Reply language:** English, Español, Français or Italiano, on **Settings →
  Voice**. You still speak and type in English.
- **Taxi lights:** a taxi route you have read back is lit in the cockpit view.
  **Settings → Cockpit** turns it off or changes the pulse.
- **Callsign:** on **Settings → Callsign**. ATC calls you the one your simulator
  reports, which comes from your SimBrief plan. To be called something else,
  turn on **Group flight mode** and type the callsign you want.

The panel can be dragged from anywhere that is not a control and resized from
its edges. It takes the keyboard only while you are typing in a field, and gives
it back on Enter, Escape or a click elsewhere. Cmd/Ctrl+V pastes.

## Other traffic plugins

The console brings its own traffic: other pilots on it, and AI airline flights
that call the same controllers you do. So zoal-atc **does not work alongside
another traffic source**: X-Plane's own AI aircraft, LiveTraffic, or the
aircraft an online network client such as xPilot, swift or X-IvAp puts around
you. Turn them off while you fly with zoal-atc.

- **ATC cannot see their aircraft.** The plugin reports only your own aircraft,
  so a controller cannot call, sequence or separate you from anything another
  plugin draws. It can clear you onto a runway one of them is landing on, and
  they ignore ATC.
- **Only one plugin can hold TCAS.** X-Plane gives its AI aircraft slots to one
  plugin at a time. zoal-atc asks for them when its traffic starts, and while
  it holds them X-Plane's own AI is not drawn. If another plugin took them
  first, the console's traffic is still drawn but is not on your TCAS, and the
  panel's **Traffic** tab says *"Not on TCAS. It is held by …"* with that
  plugin's name. Disable that plugin and zoal-atc takes the slots as soon as it
  lets go, with no restart.
- **Two skies at once.** With both running you see two unrelated fleets. The
  console's AI flights replay a past day's schedule at today's time, so the
  same airline flight can appear twice.
- **Sharing models is fine.** With no CSL models of its own, zoal-atc uses the
  ones LiveTraffic, xPilot or IVAO installed. It only reads those folders, and
  the other plugin does not have to be running.

## The console endpoint

By default the plugin connects to the hosted console at
`wss://atc.zoal.app/plugin`. You only need to configure anything if you run a
console yourself.

The endpoint is resolved at startup, last source winning:

1. the built-in default, `wss://atc.zoal.app/plugin`
2. `<X-Plane>/Output/preferences/zoal_atc.cfg`
3. the `ZOAL_ATC_CONSOLE_URL` / `ZOAL_ATC_CONSOLE_TOKEN` environment variables

X-Plane is usually launched from Finder, Explorer or Steam, where an exported
variable never reaches it, so **the config file is the option to rely on**. The
environment variables are for a terminal-launched development run.

For a console on the same machine:

```ini
url = ws://127.0.0.1:8765/plugin
```

The port is not optional — omitting it means the scheme default, 80.

`wss://` is **rejected**, not downgraded: the plugin has no TLS layer, and
accepting it would send push-to-talk data in the clear while the config claimed
otherwise. A malformed `url` is likewise refused rather than falling back to the
default.

## Running your own console

The console (`zoal-atc-console`) is not public yet. It will be open-sourced if
there is interest. When you do run one:

- **Run it on a different machine from X-Plane.** The console's language model
  needs a lot of CPU, GPU and memory, and so does the sim. Our testing ran the
  console on an M3 MacBook, with X-Plane on a separate machine.
- Set `url = ws://<console-host>:8765/plugin` in the config file below.
- Set a token on both sides. Once the console is reachable from your network
  and not just loopback, it should not be left open (see
  [Authentication](#authentication)).

## The config file

`<X-Plane>/Output/preferences/zoal_atc.cfg` is written by the plugin on first
run as a fully commented template, so it can be found where it is read. An
existing file is never overwritten. Unknown keys are ignored, so a file written
for a newer plugin does not stop an older one from starting. Every setting on
the panel's Settings tab is a line here: the tab rewrites the line it changes
and leaves the rest alone.

| Key | Set by | Meaning |
| --- | --- | --- |
| `url` | you | Console endpoint. Commented out means the hosted console. |
| `token` | you or the panel | Shared secret for a console that requires one (see below). |
| `simbrief_id` | you or the panel | SimBrief pilot ID the console fetches your flight plan with. |
| `group_flight` | you or the panel | `true` reports `own_callsign` to ATC instead of the callsign your simulator holds. See [Using it](#using-it). |
| `own_callsign` | you or the panel | The callsign group flight mode reports. Upper cased, letters, digits and spaces, at most 12 characters. |
| `panel_theme` | the panel | `graphite`, `daylight` or `night`. |
| `language` | the panel | The language controllers answer in: `en`, `es`, `fr` or `it`. |
| `my_voice`, `auto_readback` | the panel | The voice your button calls are spoken in, and whether clearances are read back for you. |
| `hud_mode`, `hud_layout`, `hud_typing`, `hud_transcript`, `hud_overheard` | the panel | How the HUD is shown and what it says. See **Settings → HUD**. |
| `hud_scale` | you or the panel | How big the HUD is drawn, `0.5` to `3` (`1.0` by default). Read at start. |
| `hud_right`, `hud_top` | the plugin | Where you dragged the HUD to. |
| `csl_path` | you or the panel | The folder of CSL aircraft models. Unset, the plugin uses its own `Resources/CSL` or the models another traffic plugin installed. |
| `traffic_label_mode` | you or the panel | When the tags over other aircraft are drawn: `all`, `no_cockpit` or `off`. |
| `taxi_lights` | you or the panel | The lit taxi route: `always` (the default), `matching` or `off`. Read at start. |
| `taxi_lights_pulse` | you or the panel | Lights a second the pulse runs along the greens, `0.5` to `60` (`20` by default); `0` or `off` for steady greens. Read at start. |
| `radio_own_only` | you or the panel | `true` keeps other aircraft out of the panel's radio log. |
| `logbook_keep`, `fuel_unit` | the panel | How many flights' radio logs are kept, and `kg` or `lb` in the Logbook. |
| `stt_model` | you or the panel | Which whisper model hears you: `small` (the default, shipped), `medium` or `large`. See [Speech recognition](#speech-recognition). |
| `stt_device` | you or the panel | Where whisper runs: `gpu` (the default) or `cpu`. The GPU is Metal on macOS and Vulkan on Windows and Linux. |
| `client_id` | the plugin | Identity of this installation, generated on first run. The console uses it to tell aircraft apart; don't copy it to another machine. |

The resolved endpoint is written to X-Plane's `Log.txt` at startup (the token is
reported only as present or absent, never echoed).

## Speech recognition

Push-to-talk is transcribed on your machine with whisper. Two settings, on
**Settings → Speech recognition** or in the config file, change how:

- **Model.** `small` (190 MB) ships with the plugin and is quick everywhere.
  `medium` (medium.en, 539 MB) and `large` (large-v3-turbo, 574 MB) hear
  clipped and accented calls better, and take roughly three times as long and
  as much memory. A larger model is downloaded into the plugin's `models/`
  folder the first time it is chosen, in the background, and is used from the
  next start after it arrives; until then the small one hears you. The choice
  takes effect when X-Plane next starts. On a computer whose GPU is not
  used, prefer `small`: a larger one on the CPU can take several seconds
  per call.
- **Runs on.** Whisper runs on the GPU by default: Metal on macOS, and Vulkan
  on Windows and Linux, which reaches Nvidia, AMD and Intel cards through the
  driver X-Plane already uses. It is quickest, but shares the graphics card
  with X-Plane. If the picture stutters as you let go of push-to-talk, choose
  `cpu`. The change applies from your next call, with no restart. A computer
  whose driver offers no GPU runs whisper on the CPU whatever is chosen, and
  the panel says so.

`Log.txt` says which model and device are in use:
`push-to-talk is transcribed in the cockpit with …/ggml-small.en-q5_1.bin on the GPU, NVIDIA GeForce RTX 3070`.

## Authentication

Set the token in the sim on **Settings → Connection → Access token**, or as
`token = …` in the config file. Saving in the panel rewrites only the `token`
line, keeping your comments and other keys, then reconnects so the status line
shows whether the console accepted it. Save it empty to clear it. The console
URL is deliberately read-only in the panel: a mistyped endpoint would take you
off the air with no way back from inside the sim.

With a token set, the plugin sends `Authorization: Bearer <token>` on the
WebSocket upgrade. A console enforces it when `ZOAL_ATC_PLUGIN_TOKEN` is set in
its environment, refusing the upgrade with `401`. Both unset leaves the endpoint
open, which is fine on loopback.

A console reachable from anything other than loopback **needs** a token —
otherwise anyone who can reach it can send transmissions in and read the replies.
Over `ws://` the token crosses the network in cleartext: it stops opportunistic
access to an open endpoint, but it is not a substitute for TLS.

## Troubleshooting

Look for lines starting with `[zoal-atc]` in `<X-Plane>/Log.txt`.

| Symptom | Check |
| --- | --- |
| HUD shows **CONSOLE UNREACHABLE** | The `url` in the log line at startup; that a self-hosted console is running and its port is spelled out; that a token is set if the console requires one. |
| Nothing happens on push-to-talk | That `zoal_atc/ptt` is bound, and that X-Plane has microphone permission (macOS: System Settings → Privacy & Security → Microphone). |
| ATC doesn't know your route or won't clear you | That your SimBrief pilot ID is set, that your newest OFP is the flight you're flying and is IFR, then *Import now* / *Reload plan*. |
| You hear no replies | The COM radio tuned to the controller's frequency, its audio selector and volume. |
| Console traffic missing from TCAS | The panel's **Traffic** tab names the plugin holding TCAS; disable it. See [Other traffic plugins](#other-traffic-plugins). |
| Aircraft ATC never mentions, or the same flight twice | Another traffic plugin or X-Plane's AI is running; see [Other traffic plugins](#other-traffic-plugins). |
| Panel or HUD text looks wrong | That `fonts/` is present in the plugin folder; without it the plugin falls back to X-Plane's Roboto. |
| Plugin fails to load | X-Plane version (12.4.4+), and that the whole folder — on Windows/Linux the libraries beside the `.xpl` — was copied. |
| The sim stutters when you release push-to-talk | Move speech recognition to the CPU: **Settings → Speech recognition → Runs on → CPU**. See [Speech recognition](#speech-recognition). |
| ATC can't hear you, or never speaks | The `[zoal-atc] models:` lines in `Log.txt`: a model still downloading says how far it has got, and one that failed says why (no network, no `curl`, a plugin folder that is not writable). It is tried again at the next start. |
