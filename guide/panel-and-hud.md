# The panel and the HUD

ZOAL ATC draws two things in the sim. The **HUD** is the small strip you fly
with: your callsign, the calls you can make, and the last things said. The
**panel** is the full window, with four tabs: **Home**, **Traffic**,
**Logbook** and **Settings**.

| | Open or hide it with |
| --- | --- |
| The panel | **Plugins → zoal-atc → Toggle Panel**, the `zoal_atc/gui_toggle` command, or **Open panel** in the HUD's menu |
| The HUD | **Plugins → zoal-atc → Toggle HUD**, or the `zoal_atc/hud_toggle` command |
| The tags over other aircraft | **Plugins → zoal-atc → Toggle Traffic Tags**, or the `zoal_atc/traffic_labels_toggle` command |

Bind any of the commands to a key or button in X-Plane's **Settings →
Keyboard** or **Joystick**.

## The HUD

![The HUD with Delivery: the bar with the callsign TEST123 at the top right, the typing line under it, a column of buttons starting with Read back, and below them the clearance request and Delivery's clearance to Toronto](images/hud-delivery.png)

From the top:

- **The bar.** A dot that is green while ATC is connected, your callsign, and
  two lamps: **RX** lights while someone is speaking on the frequency you
  transmit on, **TX** while you are. If ATC cannot be reached, the bar says
  **CONSOLE UNREACHABLE**.
- **The menu**, on the round button in the bar: **Reload plan** fetches your
  newest SimBrief plan, **New flight** (then **Confirm**) tells ATC this is a
  different flight, and **Open panel** opens the panel.
- **The typing line**, if you have it turned on. See
  [Typing](using-atc.md#typing).
- **The buttons** for the calls that make sense right now. See
  [Buttons](using-atc.md#buttons). Arrows at the ends scroll when there are
  more than fit.
- **The transcript**: the last few transmissions, which fade after a while.

Drag the bar to put the HUD anywhere on the screen. The rest is chosen in the
panel, on **Settings › HUD**:

| Setting | What it does |
| --- | --- |
| **Mode** | **Fixed** shows the whole HUD all the time. **Minimized** shows only the bar; the rest opens while you point at it, and for a while after a controller calls you. |
| **Layout** | **Vertical** (the default) or **Horizontal**. See [How the HUD is laid out](using-atc.md#how-the-hud-is-laid-out). |
| **Typing line on the HUD** | Shows or hides the typing line. |
| **Transcript on the HUD** | Shows or hides the transcript. Off, you still hear every call and read it in the panel's radio log. |
| **Other aircraft on the HUD** | Whether the transcript includes what other aircraft and their controllers say. |
| **Size** | How big the HUD is drawn, from 0.5× to 3×. It changes at the next start of X-Plane. |
| **HUD position** | **Move back to the corner** puts a dragged HUD back at the top right. |

## Home

![The panel's Home tab: cards for the flight and its filed plan, the last 30 days' hours, total time and last flight above the radio log, with a box to type a transmission at the bottom](images/panel-home.png)

- **Flight** and **Filed plan** show the callsign ATC has for you and the plan
  it imported. **Reload** fetches your newest SimBrief plan. **New flight**
  (then **Confirm**) tells ATC this is a different flight and clears the radio
  log.
- **Last 30 days**, **Total time** and **Last flight** come from your
  [logbook](#logbook).
- **The radio log** has everything said on your frequency: your calls on the
  right, controllers on the left, each under the position that spoke. A call to
  another aircraft has a dashed outline and says who it was for. To see only
  your own conversation, turn on **Settings › Logbook › Only me and ATC in the
  radio log**.
- **At the bottom**, type a frequency and press **Tune** to set COM1, or type a
  transmission and press **Send**.

The dot at the top right of the panel is green while ATC is connected.

Drag the panel by any part that is not a control, and resize it from its edges.
It takes the keyboard only while you are typing in a field, and gives it back
on Enter, Escape or a click elsewhere.

## Traffic

The **Traffic** tab lists the aircraft ATC has around you, nearest first: other
ZOAL ATC pilots and the console's AI flights. A green dot marks a pilot, an
amber one an AI flight.

![The panel's Traffic tab: five aircraft listed with type, distance, bearing, altitude, speed and vertical speed, and above the list a card for the AI flight JZA7721 being followed, with Untrack and Stop following buttons and camera controls](images/panel-traffic.png)

- **The columns** are callsign, type, distance and bearing from you, altitude,
  altitude relative to yours, ground speed and vertical speed.
- **All**, **Pilots** and **AI**, at the top right, filter the list.
- **Click an aircraft to track it.** Its figures stay in a card above the list
  and its tag stays up at any distance. Click it again, or **Untrack**, to let
  it go.
- **Double-click an aircraft, or press Follow on its card, to follow it.** The
  view moves to a chase camera behind that aircraft. **−** and **+** bring the
  camera nearer or take it farther, and the arrows swing it round the aircraft.
  **Stop following** gives you your own view back.

If the tab says the traffic is *"Not on TCAS"*, another plugin holds X-Plane's
TCAS. See [Other traffic plugins](other-traffic.md#only-one-plugin-can-hold-tcas).

### Tags over other aircraft

Every aircraft the plugin draws carries a tag. A near one shows the callsign,
type, altitude, climb or descent, speed and distance from you. Farther away it
shortens to the callsign and altitude, then the callsign alone, and beyond about
16 NM there is no tag. The aircraft you are tracking keeps its full tag and is
outlined.

![Tags over six aircraft against the sky: full tags with altitude, speed and distance on the near ones, shorter tags on the far ones, and an outline round the tracked aircraft's tag](images/traffic-tags.png)

Choose when they are drawn with the switch at the top of the Traffic tab, or
with **Settings › Appearance › Traffic labels**:

- **All views** draws them everywhere.
- **Hide in cockpit** leaves them for the outside views.
- **Off** draws none.

**Toggle Traffic Tags** in the plugin's menu, and the
`zoal_atc/traffic_labels_toggle` command, hide them and bring them back without
changing that choice.

### Aircraft models

Other aircraft are drawn with **CSL models**. The plugin uses its own, or the
ones LiveTraffic, xPilot or IVAO installed. **CSL models** at the top of the
Traffic tab shows the folders found on your computer and the one in use, and
lets you choose another: a folder with aircraft packages in it, each with an
`xsb_aircraft.txt` file. A new folder is used at once and remembered. If no
models are found, the Traffic tab asks you to choose a folder before it shows
anything else.

## Logbook

The plugin keeps a logbook of your flights on your own computer. A flight is
added when you have landed, stopped and shut down the engines.

![The panel's Logbook tab over twelve months: totals for block, air and night time, flights, landings, distance and fuel, charts of hours by month, aircraft by hours and airports by flights, and a table of flights](images/panel-logbook.png)

- **30 days**, **12 months** and **All**, at the top right, set the period.
- **The totals** are block time (from first moving to coming to rest), air time, night time, flights,
  landings, distance and fuel used.
- **The charts** show your hours over the period, the aircraft types you flew
  most and the airports you used most.
- **The table** lists each flight with its times in UTC.

Click a flight to open it: its figures, the plan you filed, and the whole radio
log of that flight. **All flights** takes you back.

![One flight opened in the Logbook tab: ACA181 from CYYZ to CYHZ with its aircraft, block and air times, distance and fuel, the filed plan, and the flight's radio log from the clearance onwards](images/panel-logbook-flight.png)

The logbook is in the `logbook` folder inside the `zoal-atc` plugin folder.
`flights.csv` there lists every flight and is always kept. Each flight's radio
log is a file of its own, in English and in your reply language. **Settings ›
Logbook › Logs kept** sets how many of those are kept, and **Fuel in** chooses
kg or lb. A flight whose radio log is no longer kept stays in the table and the
totals.

Next: [Settings](settings.md).
