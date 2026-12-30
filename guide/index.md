# Quick start

ZOAL ATC gives X-Plane 12 voice air traffic control. You talk to ATC with a
push-to-talk key, and controllers answer over your COM radios: Clearance
Delivery, Ground, Tower, Departure, Approach, Center and Oceanic, each one a
separate controller with its own frequency and voice.

> **This is a hobby project, not an ATC trainer.** The phraseology and
> procedures are modelled as closely as we could on published FAA, NAV CANADA
> and ICAO material, but they are an approximation. Never use it as a reference
> for real-world flying. See [Limitations](limitations.md) for what it does not do.

## What you need

- **X-Plane 12.4.4 or newer.**
- **A microphone**, and a key or joystick button for push-to-talk.
- **A SimBrief account.** ATC learns your flight from your SimBrief plan: your
  callsign, route, cruise altitude, departure and destination. A free account at
  [simbrief.com](https://www.simbrief.com/) is enough.
- **An IFR flight plan** filed in SimBrief. IFR is what ZOAL ATC is built
  around. VFR is only partly supported.

You do not need a cloud AI subscription or any server of your own. Speech
recognition and the controllers' voices run on your computer; the plugin
connects to our hosted ATC console out of the box.

### Hosting your own

You can also run the ATC console on your own hardware, with Docker.

- **Redis** is only needed if you run more than one console instance.
- **A local language model (Ollama)** is optional. Without one, you fly by
  [buttons](using-atc.md#buttons) only. Speaking (push-to-talk) and typing free
  text both need it, and it is best run on a different computer from X-Plane,
  because both need a lot of power.

The console is not open source yet, so if you are interested, contact us on
[GitHub](https://github.com/x-z7a/zoal-atc/issues) or
[Discord](https://discord.gg/wWbTuueRdC) and we will help you set it up.

## 1. Install the plugin

1. Download the zip for your computer from the
   [latest release](https://github.com/x-z7a/zoal-atc/releases/latest):

   | Your computer | File |
   | --- | --- |
   | Mac (Apple Silicon) | `zoal-atc-macos-arm64.zip` |
   | Windows | `zoal-atc-windows-x64.zip` |
   | Linux | `zoal-atc-linux-x64.zip` |

   It is large (about 600 MB unzipped), mostly the speech models.
2. Unzip it. You get a folder called `zoal-atc`.
3. Move that folder into `<X-Plane>/Resources/plugins/`. If an older version is
   already there, **delete it first**. Do not merge the two folders. Your
   [logbook](panel-and-hud.md#logbook) is the `logbook` folder inside the old
   one: move it into the new folder to keep your flights.

Once installed, the Skunkcrafts Updater can keep the plugin up to date.

## 2. Bind push-to-talk

Start X-Plane, open **Settings → Keyboard** (or **Joystick**), search for
`zoal-atc`, and bind **"zoal-atc: Push-to-Talk"** to a key or button. Hold it
while you talk and let go when you have finished.

On a Mac, allow X-Plane to use the microphone when asked (or later, under
System Settings → Privacy & Security → Microphone).

## 3. Connect SimBrief

![The radio panel's Home tab: cards for the flight and its filed plan, the last 30 days' hours, total time and last flight above the radio log, with a box to type a transmission at the bottom](images/panel-home.png)
*The radio panel. Screenshots in this guide are drawn by the plugin's own
code from a scripted session, not a live flight.*

1. Open the panel from **Plugins → zoal-atc → Toggle Panel**.
2. Open the panel's **Settings** tab and choose the **Flight plan** section.
3. Enter your **SimBrief Pilot ID**. It is a number from SimBrief's *Account
   Settings*, not your username.
4. Click **Import now**. Your filed plan appears under *Imported plan*.

![The panel's Settings tab with the Flight plan section chosen: the sections down the left, and on the right a SimBrief pilot ID field with a Save button above the imported plan CYQT to CYYZ with an Import now button](images/panel-flight-plan.png)

You only do this once; the plugin remembers it.

## 4. Fly your first flight

1. File an IFR plan in SimBrief and generate the OFP.
2. Load your aircraft at the departure airport.
3. Check the **HUD** at the top right of the screen. It should show **your
   callsign** with a green dot beside it, which means ATC is connected. If the
   callsign is missing or wrong, open the HUD menu (the round button in its
   bar) and click **Reload plan**.
4. Tune Clearance Delivery (or Ground, if the airport has no Delivery) on COM1
   and make your first call:

   > *"Boston Clearance, Delta one two three, IFR to Atlanta."*

   ![The HUD after a clearance request: the pilot's call to Ottawa Clearance, the controller's IFR clearance to Toronto, and buttons for Read back, Squawk?, Altitude? and Departure freq?](images/hud-delivery.png)

5. Read the clearance back. From there, each controller hands you to the next.

Your callsign comes from SimBrief. File as `DAL123` and ATC calls you "Delta
one two three". To change it, change it in SimBrief, file again and reload the
plan.

### Flying with a group

Flying for the fun of it with friends, without filing a plan for the sake of
it? In **Settings › Callsign**, turn on **Group flight mode** and type the
callsign you want. ATC calls you that instead of the one SimBrief filed. Your
filed plan, route and clearances are the same either way — the mode changes
only your name, not what you are flying.

## Finding your way around

The HUD is what you fly with. The panel has the rest, on four tabs: **Home**
(your flight and the radio log), **Traffic** (the aircraft around you),
**Logbook** (your flights and hours) and **Settings**. See
[The panel and the HUD](panel-and-hud.md).

## Starting another flight

With X-Plane still running, file the new plan in SimBrief, then in the HUD menu
click **New flight → Confirm** and **Reload plan**. "New flight" tells ATC this
is a different flight and clears the radio log. Loading a new aircraft or moving
to another airport usually does this for you.

## If something is wrong

| Problem | Check |
| --- | --- |
| Push-to-talk does nothing | The key is bound to "zoal-atc: Push-to-Talk", and X-Plane has microphone permission. |
| Nobody answers | You are tuned to a frequency the airport or airspace actually publishes, and the HUD shows the console as connected. |
| ATC says "say again" every time | Read the panel's radio log: it shows what the plugin heard. Speak at a normal pace and hold the key a moment before talking. |
| ATC has no clearance for you | Your SimBrief plan is imported (HUD shows your callsign). Try **Reload plan**. |

Bug reports and questions are welcome on
[GitHub](https://github.com/x-z7a/zoal-atc/issues) and
[Discord](https://discord.gg/wWbTuueRdC). Include what you said and what ATC
answered (the radio log has both), your departure, destination and route, and
the `[zoal-atc]` lines from X-Plane's `Log.txt`.

Next: [How to use ATC](using-atc.md).
