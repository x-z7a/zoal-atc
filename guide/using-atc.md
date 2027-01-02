# How to use ATC

ZOAL ATC works like a real frequency. You call a controller on their channel,
they answer on the radio tuned there, and they hand you to the next controller
when you leave their area. This page covers the three ways to make a call, the
reply languages, and the flow of a flight from gate to gate.

## Three ways to make a call

You can mix all three on one flight. Every call, however you make it, reaches
the controller on the frequency your radio is tuned to, in the order you made
them.

### Push-to-talk

Hold the push-to-talk key, speak, let go.

- Your speech is transcribed **on your own computer**. The recording never
  leaves the aircraft; only the words are sent.
- The plugin is primed with your callsign, the station you are calling, the
  runways and your filed route, so those words are heard correctly.
- The radio and frequency are captured **when you press the key**. Retuning
  while you talk does not send the call somewhere else.
- Hold the key a moment before you start and let go only after you have
  finished. Clipped words are the most common cause of "say again".
- If the plugin mishears you, the panel's radio log shows exactly what it
  heard.

### The call menu on a button

To choose a call without the mouse, hold the **menu** button
(`zoal_atc/menu`) as you would push-to-talk. The HUD's call menu stays up while
you hold it, with **No action** lit. **Menu up** and **menu down**
(`zoal_atc/menu_up`, `zoal_atc/menu_down`) move the light, and letting go of the
menu button makes the lit call. The **hat switch** does the same: while the
menu button is held, the hat's up and down move the light and the plugin keeps
them from X-Plane, so the view does not pan (left and right are held back too).
Let go of the menu button and the hat looks around as usual. This works when the
hat is set, in X-Plane's joystick settings, to one of the general view commands
(*hat switch*, *rotate*, *tilt* or *pan* up, down, left, right); a hat set to
X-Plane's built-in *Look around (POV)* has no command the plugin can take, so
bind it to those commands instead. Let go on **No action** and nothing is sent, so
a press that moves nothing is harmless. A choice such as an altitude shows its
options when you let go on it; hold the button again to pick one. The menu only
works while the HUD is showing.

### Typing

Type a call instead of speaking it:

- In the **panel's composer** (Plugins → zoal-atc → Toggle Panel), type the
  transmission and press **Send**.
- On the **HUD's typing line**, if you have it turned on in Settings
  (*Typing line on the HUD*), type and press **Enter**.

![The HUD with "Ottawa Ground, TEST123, ready to taxi" typed on its typing line, above the buttons Ground offers](images/hud-typing.png)

A typed call is treated exactly like a spoken one. Write it the way you would
say it: *"Ottawa Ground, Air Canada 21, ready to taxi"*.

### Buttons

The controller on your frequency offers the calls that make sense right now as
buttons on the HUD (*Calls by button*): **Check in**, **IFR clearance**,
**Request pushback**, **Ready for departure**, **Read back**, **Say again**,
**Position report**, **Weather deviation**, and quick questions such as **Wind?**, **Squawk?**,
**Runway?** or **Taxi route?**. Some have options, such as which departure
procedure or **No SID**.

![The HUD after a taxi readback: Ground says "contact Tower 118.8", and the first button tunes 118.800](images/hud-ground-handoff.png)

- A button makes the call for you on the radio, in your own voice (*My voice*
  in Settings), so you hear yourself call.
- After a handoff, a button with the **next frequency** tunes your radio to it.
- **Auto readback** (Settings) reads back each clearance or instruction for you
  once it has finished playing. Off, you press **Read back** yourself.
- The buttons change as the flight moves on. A button from an older menu that
  no longer applies gets "say again", and the new menu replaces it.

Buttons are the most reliable way to fly if speech recognition struggles with
your accent or microphone.

### How the HUD is laid out

In the panel's **Settings**, open the **HUD** section and choose **Vertical** or
**Horizontal** under *Layout*.

- **Vertical**, the default, stacks the bar and the buttons down the right of
  the screen, in a column as narrow as your callsign. It leaves most of the
  instrument panel in view.
- **Horizontal** is the older arrangement: the bar runs across the top and the
  buttons follow it in rows that wrap, which leaves more of the sky unobscured
  on a short screen.

The buttons do the same thing either way, and so does the call menu on a
button.

## Reply languages

In the panel's **Settings**, open the **Voice** section and choose
**English**, **Español**, **Français** or **Italiano** under *Reply language*.
Changing it reconnects to ATC.

- **Only the replies change.** Speak and type to ATC in **English**, whatever
  language they answer in.
- **Every controller** answers in the language you choose, from Delivery to
  Oceanic.
- Airport, fix, procedure and position names are said **as published**.
- A Spanish, French or Italian reply is read by a voice of that language.

## Controller voices

Each controller position keeps its own voice for the whole flight, so Ground,
Tower and Departure sound like different people. A controller who works two
positions on one channel (a tower that also works ground, say) speaks both in
the same voice, because it is one person. Voices are chosen to fit the country:
American and British English, and English with Spanish, French, Italian,
Portuguese, Hindi, Japanese or Mandarin accents. They are filtered to sound like
VHF and play on the COM radio tuned to that controller, so that radio's volume
knob sets how loud they are.

## Frequencies

**A controller can only hear you on their frequency, and you only hear them on
the radio tuned there.**

- Use the frequency the airport or airspace publishes, or the one the last
  controller gave you. Your chart or FMS has them; the panel's *Facility* card
  shows the station you are tuned to.
- If you retune before a reply is said, you will not hear it. The controller
  knows it was not delivered and does not wait for a readback of something you
  never heard.
- Other pilots on the same frequency hear the controller talking to you, and
  you see their exchanges in the radio log, marked as overheard. (You read
  other pilots' calls; you do not hear their voices.)
- At a small field one controller may work several positions. When the next
  position is on the same channel you will hear **"remain this frequency"**.
- At a field with no tower and no Clearance Delivery, the **Center** above it
  gives your IFR clearance on its own frequency, with a **void time**: depart
  before it, or call back.

## The flow of a flight

Each controller hands you to the next, just like real IFR. The usual order is
below; small fields combine some of these.

| Phase | Who | What you say | What you get |
| --- | --- | --- | --- |
| Clearance | Delivery (or Ground) | *"Clearance, Delta 123, IFR to Atlanta"* | Route, departure procedure, altitude, departure frequency, squawk. Read it back. |
| Pushback | Ground (or Apron) | *"Ground, Delta 123, gate B4, request pushback"* | Push approval, or a wait for traffic. After landing, taxi to a gate and park first. |
| Taxi | Ground | *"Ground, Delta 123, ready to taxi"* | Runway, taxi route and hold short. Read back the runway, the route and **every hold short**. |
| Takeoff | Tower | *"Tower, Delta 123, holding short runway 22L, ready"* | Line up and wait, or the takeoff clearance with the wind. |
| Climb | Departure, on the frequency Tower gives you (at a busy field it may not be the one in your clearance) | Check in with your altitude | Radar identification, climbs, headings, traffic, and a handoff to Center. |
| Cruise | Center | Check in with your level | Levels, direct-to on your route, deviations around weather, traffic, the descent, and the next centre. |
| Oceanic | Oceanic | Position reports over each reporting point | Report acknowledgements, levels and the handoff at the edge of the ocean area. No radar. |
| Arrival | Approach | Check in with your altitude and the ATIS or "have the field" | Vectors, descents, speeds, the approach clearance and a handoff to Tower. |
| Landing | Tower | *"Tower, Delta 123, ILS 24 at 8 miles"* | The landing clearance with the wind, or a go-around if the runway is not clear. |
| Taxi in | Ground | *"Ground, Delta 123, clear of 24 at Kilo"* | A taxi route to the gate. If another aircraft takes that gate while you taxi, Ground gives you a new one without being asked: *"Gate A52 is occupied, taxi to Gate A48 via ..."*. |

### What each controller offers

The HUD while each controller works a flight: the last exchanges and the
buttons that position offers at that moment. These are drawn from the
console's own controller tests, so the words and buttons are the real ones.

=== "Delivery"

    ![The HUD with Delivery: an IFR clearance to Toronto, with Read back and questions about the squawk, altitude and departure frequency](images/hud-delivery.png)

=== "Ground"

    ![The HUD with Ground: a taxi instruction to runway 14 with a hold short, and buttons to report holding short or ask about the runway and route](images/hud-ground.png)

=== "Tower"

    ![The HUD with Tower: a takeoff clearance off runway 25 with the wind, and buttons to ask the wind, the departure and ground frequencies](images/hud-tower.png)

=== "Departure"

    ![The HUD with Departure: radar contact after departure and a climb to 9,000 feet, with buttons to request an altitude or make a radio check](images/hud-departure.png)

=== "Approach"

    ![The HUD with Approach: radar contact on arrival and a visual approach clearance to runway 25, with buttons to ask the runway, the ceiling and the tower frequency](images/hud-approach.png)

=== "Center"

    ![The HUD with Center: a climb to flight level 270 from Centre, and buttons to request an altitude or ask the level](images/hud-center.png)

=== "Oceanic"

    ![The HUD with Oceanic: a position report at flight level 350 acknowledged by Gander Oceanic, with buttons for the next position report, an altitude request and the next fix](images/hud-oceanic.png)

If your client supports it, a taxi route you have read back is **lit in the
cockpit**: follow the greens to the hold short. A brighter light runs along
them, away from you, so you can tell them from the airport's own taxiway
lights. `taxi_lights_pulse` in `zoal_atc.cfg` sets how fast, in lights a
second (`20` by default, `off` for steady greens).

### Taking a wrong turn

Ground watches that you taxi the way you were sent.

- **On the wrong taxiway, or going back along the right one**, you are told where
  you are and given a route from there: *"you are off your route on Charlie, taxi to
  runway 32 via Charlie, Delta, hold short of runway 32"*. Keep rolling and read it
  back like any other taxi. If there is no way on ahead, the route starts behind you
  and how you turn round is up to you.
- **Off your route and heading for a runway**, you are told to stop: *"hold
  position, hold short of runway 25"*. Stop first, then read it back. The way on
  follows once you have stopped.
- **If you notice first**, say so: *"Ground, Delta 123, we missed our turn"*. You get
  a route from where you are.

Another way round to the same place along the same taxiways is not a wrong turn, and
nobody says anything. Nor do they on a ramp, or on pavement the scenery gives no name.

### Passing other aircraft on a taxiway

Ground may tell you to hold some way before a junction where another aircraft is
standing. Stop where you are and do not roll up to it: the room you leave lets it go.

You can hear this right after your taxi, before you move: *"hold position, B38M ahead"*.
Stay where you are until you hear *"continue taxi"*. The taxi itself can also name the
aircraft: *"give way to the B739"*. Then stop short of the junction where it stands and go
on once it has passed. Nobody calls you again for that.

If you and another aircraft stand in each other's way, one of you is sent on after a
minute or more with *"continue taxi"*. There can be little room between the wings: as
little as 20 feet for an airliner like a 737. Go slowly and look out. If you do not think
you fit, stay where you are and say so.

### Asking for an approach

Name the one you want: *"request RNAV Zulu runway 23"*, or press its button.
The letter counts. If the one you ask for is not published, the controller says
which ones are.

At most airports an arrival is vectored to final. To fly the approach from one of
its own fixes instead, ask: *"request direct TEFLY for the RNAV Zulu"*, or press
**Direct TEFLY**, which is there while the controller can give it. If you are too
close, too high or the turn is too sharp, the answer is "unable" and vectors. With
no arrival in your flight plan you may be cleared direct without asking.

At a busy airport in the United States landing on parallel runways, Approach tells
you to expect the ILS even in good weather. Report the field in sight, or ask for
the visual, if you want it. Your turn to base can come a little later than you
expect, or with a climb, when it would lead you towards another arrival. If you
are too close beside your final to turn onto it, you first get one more heading,
about 20 degrees away from it, and the base after that.

Tower may answer your call on final with *"continue"* and clear you to land a little
later, when an aircraft is about to cross your runway and you are more than four
miles out. Keep flying the approach; you do not have to call again.

A few airports, like Queenstown, have only approaches that **curve between
mountains** down to the runway, and there you fly the published path:

- Stay on your arrival. The controller names the fix where the approach begins:
  *"at UGPED, cleared RNAV Zulu runway 23 approach"*. Keep the altitudes on the
  chart.
- With no arrival that leads there, you get a heading or a direct to a fix where
  the approach starts.
- These are RNP AR approaches, which need an approved crew and aircraft. If you
  cannot fly one, say *"unable RNP, not approved"* or press **Unable RNP AR**, and
  you are offered something else.
- If you go around, fly the published missed approach. You are not given a
  heading until you are above the high ground.

### Readbacks

Read back what you were told, the way a real pilot would: altitudes, headings,
speeds, frequencies, runways, hold shorts, squawk codes and clearances.

- **Correct** — the controller carries on, often without a word.
- **Wrong or incomplete** — the controller corrects you with the right
  instruction. A taxi readback without the hold short is always wrong.
- **Not understood** — "say again". Say it again.
- **No readback** — after a while the controller reminds you.

### Your departure runway

At a field with parallel runways you may be given another departure runway than the one in
your flight plan. Departures leave from the side their departure procedure turns to, or
from the runway with more room when it goes nearly straight ahead. If you need a certain
runway, ask Ground for it by name when you ask for taxi.

If the field changes runways while Ground is holding you on a taxiway, you get a new
taxi with the reason first: *"runway change, taxi to runway three four right via ..."*.
Read back the new route and forget the old one.

### Waiting to take off

Call ready when you are near the runway. If you call from farther back, or others are
ahead of you on the taxiway, Tower answers *"hold short of runway two seven left"*.
Read it back and keep following the line. You do not have to call again: the takeoff
clearance comes when you are first.

You may also hear *"hold short of runway two two left, landing traffic"* when the arrival
is for another runway. Its path passes low over yours. The takeoff clearance follows once
it is past, without another call.

In poor weather you may line up beside a parallel runway that others are landing on:
*"runway three four left, line up and wait"*. If the two runways are close together, Tower
keeps you there until there is a gap between the arrivals. You do not have to call again.

If you are cleared but have stopped behind another aircraft, Tower takes the clearance
back: *"cancel takeoff clearance, hold position, hold short of runway two seven left,
traffic departing"*. After *"line up and wait"* you only hear *"hold position, hold
short of runway two seven left"*. Stay where you are and read it back. You are cleared
again when you are first.

If your connection drops while Tower is talking, Tower may not know whether you heard a
clearance. After about six minutes it says the clearance again if you have not moved.
Read it back as usual. If you are still short of the runway and nothing is heard from
you, Tower takes the clearance back: *"cancel takeoff clearance, hold position, hold
short of runway two seven left"*. Read that back, or call ready again.

If another aircraft on its way in has an emergency, Tower may hold you: *"hold position,
emergency traffic on final"*. Stay where you are. You do not have to call again: the
takeoff clearance comes once that aircraft is down and off the runway, or has gone
somewhere else.

### Crossing a runway

If your route goes over more than one runway, Ground names every hold short at
the start: *"..., hold short of runway two seven left, hold short of runway two
seven center"*. If it goes over the same runway twice, you hear *"hold short of
runway two seven left again"*. Read them all back. Ground does not send you to
Tower for the first crossing until you have.

Stop at each one. A clearance to cross is for one runway, one time. *"Continue
taxi"* is never a clearance to cross, so after a hold for traffic Ground repeats
the next hold short: *"continue taxi, hold short of runway two seven left"*.

Cross only when Tower clears you across, and go promptly: the runway is held for
you for a few minutes, not for good.

Where the crossing is a long one, round the end of a runway for instance, Tower
holds you for an arrival that is still four or five miles out: *"hold short of
runway three five left, traffic four mile final"*. A short crossing waits only for
one inside about three miles.

If you have not moved when that time is up, or the runway is needed first, Tower
takes the clearance back. It also does so when you set off and then stand for a minute
before the line: *"cancel crossing clearance, hold position, hold short of runway
28R"*. Stay where you are and read it back. You do not have to ask again. Tower clears
you across when the runway is free.

Some taxiways run beside a runway, or under its approach, and have that runway's
hold line drawn across them. Ground tells you to hold short there as well. If your
route never goes over the runway, Tower says *"proceed past the runway two eight
right hold line"* and not *"cross"*. Go on along your taxiway, and stay off the
runway.

On the way to takeoff your taxi may also cross the runway you will depart from. Tower
clears you across it first. That is not your takeoff clearance: taxi on to the hold short
and wait for it.

### Leaving the runway beside another one

Some parallel runways are so close that you cannot stop between them. When you have
slowed down after landing, Tower tells you *"hold short of runway one six right"*. Read it
back, and stop before that runway's hold line when you turn off. If you leave on the other
side, there is nothing to stop for.

### Radar contact after takeoff

In the United States and the United Kingdom, Departure says *"radar contact"*
(*"identified"* in the UK) and gives you your climb or heading, without your
position. You are told where you are if the controller did not see you leave the
runway, and at fields in other countries.

In the United States, Approach also leaves out your position when Center handed
you over on your assigned code. If your first call to Center asks for a level,
*"radar contact"* comes in front of the answer: *"radar contact, climb and maintain
flight level three five zero"*.

Some departure procedures publish no altitude to climb to. On those, Departure gives you a
climb when you check in. Others stop at a low altitude, and as you come near it Departure
gives you more: *"climb and maintain seven thousand, expect higher from Miami Oceanic"*. Climb
to that altitude and stay there until the next controller gives you higher.

### Kept lower, or off a direct, for traffic

If the climb goes through the level of somebody you would meet, you do not get it yet:

- *"radar contact, unable flight level three four zero due traffic, expect higher"*: stay at
  the level you were last cleared to.
- *"climb and maintain three thousand, expect higher"*: climb that far.

A direct can be refused the same way: *"unable direct WITNE due traffic"*. The rest of the
climb comes by itself once the traffic is clear. For a direct you asked for, ask again.

### Turned for traffic

Departure or Approach may turn you away from another aircraft:
*"traffic, eleven o'clock, six miles, four thousand, E75L, turn right heading zero five
zero"*. Turn promptly and read the heading back.

From Approach it can point you away from the airport. You are given a heading back within a
few minutes, so there is no need to ask. Departure sends you back to your route once the
other aircraft is out of the way: *"proceed direct MARCI"* or *"resume own navigation"*. Fly
the heading until you hear that, or until the next controller tells you something else.

Approach tries not to give a heading that leads you into somebody. You may stay on the one
you have for up to a few minutes, or get the new one with a climb: *"turn right heading one
zero zero, climb and maintain five thousand"*. It does not always find a clear one, so keep
looking out.

A descent can also be stopped above somebody, even one you were told about before:
*"traffic, two o'clock, one mile, ..., descend and maintain one two thousand, expect
lower"*. Level off there. The rest of the descent comes by itself.

Center can stop your climb in the same way when you are catching up with somebody above you:
*"traffic, six o'clock, one mile, ..., climb and maintain one three thousand"*. Level off
there. The rest of the climb comes by itself.

If one of you is already cleared for the approach, it is the other that is turned.

Such a warning replaces any older heading, altitude or taxi that had not been said yet.
You are given a new one afterwards, so follow the warning and wait.

### Coming down with Center

Center starts your descent without being asked. If somebody is in the way below, it may
bring you down in steps: *"descend and maintain flight level two five zero"*. Level off
there. The rest of the descent comes by itself once the way down is clear.

At a field with no Approach controller, Center brings you down to ten thousand feet, or as
low as the high ground allows, and may send you to another Center frequency on the way. If
the field has a tower, Center then guides you to the final and clears the approach. If it has
none, nobody clears you for an approach there yet.

With no arrival in your flight plan, Center may choose one for you: *"cleared direct SNDBR,
SNDBR three arrival, landing east"*. If every arrival would take you a long way round, as it
can when you first call close to the airport, you get none. You get your descent if you are
still high, and Approach guides you to the runway.

If the field changes runways while you are with Center, you may hear *"runway change, cleared
via the RNDRZ four arrival, landing west"*. It can be the arrival you already have, flown
another way at the end. Read it back, and choose the new runway in your flight computer.
Hearing nothing does not mean the runway is the same: Approach tells you which one to expect.

### Going around weather

Center lets you leave your route to go around weather. Ask once you have checked in:

- Press **Weather deviation** and choose **Left**, **Right** or **Either side**.
- Or say or type it: *"Montreal Center, Air Canada 21, request deviation left of course for
  weather"*, or *"request twenty degrees right for weather"*.

![The HUD with Center: the Weather deviation button pressed, with Left, Right and Either side under the buttons](images/hud-weather-deviation.png)

You choose the side and the heading. The controller does not see the storm cells, so you
are not given headings around them. What you get is the approval and where to go
afterwards:

- *"deviation left of course approved, when able proceed direct BOOTH"*: go around, then
  fly direct to that fix when you can. Read it back. There is nothing more to say.
- *"deviations left and right of course approved, advise when able to proceed on course"*:
  go around, and when you are back on your route press **Back on course** or say *"back on
  course"*.
- *"unable deviation right due traffic, two o'clock, niner miles, flight level three eight
  zero, advise if able deviation left"*: somebody is on that side. Ask for the other side if
  it works for you. A side with high ground you cannot be kept above is refused the same
  way.

**On an arrival you were descending via**, the deviation cancels it. You get an altitude
instead: *"deviations left and right of course approved, descend and maintain flight level
two four zero"*. Fly to that altitude, not the arrival's. The arrival is not given back by
itself, because only you know when the weather is behind you. When it is, press **Rejoin
arrival**, or say *"clear of weather, request direct"* and a fix on the arrival. You hear
*"proceed direct RECEK, descend via the CSTAL three arrival"*, and the arrival's altitudes
apply again.

Only Center does this for now. Departure and Approach do not take a request to deviate
yet.

### The altitude until you are established

An approach clearance often comes with an altitude: *"maintain niner thousand until
established on the localizer"*. It can be higher than you expect when somebody is below
you. Keep it until you are on the final, even if the glidepath is already under you.

If that leaves you too high, ask for the altitude you want: *"request seven thousand"*. Say
the number, because *"request lower"* alone gets only *"roger"*. You get as much of it as
is free, or *"unable seven thousand due traffic"*. If you cannot get down in time, press
**Unable approach** while the button is there, or else go around.

### Turned back on an approach

Being cleared for the approach is not always the last word.

- **If you fly away from the approach you were cleared for**, Approach cancels it and
  brings you round again: *"cancel approach clearance, turn right heading one zero
  zero"*. Fly the heading, read it back, and expect a new clearance later. You do not
  hear this while you are turning on or once you are lined up.
- **If you miss an approach you flew from your arrival or a fix, and tell nobody**, you hear
  the same once you have climbed and are five miles or more past the runway. Say *"missed
  approach"* yourself and you do not have to wait for it.
- **If you cannot fly the approach you were just cleared for**, because you are too high or
  past where it begins, press **Unable approach**, before or after you read it back. You
  hear *"cancel approach clearance"* with a heading, or *"roger"* and a heading a little
  later. Only the button does this: said or typed, it is not understood yet. The
  button stays for about a minute after the readback, less if you are already coming down
  the final. For an approach with a curved path (RF legs) it goes away at the readback.
- **If you are lined up but far too high**, you are not cleared. You get a heading away from
  the final and are brought back in lower.
- **If you are too close behind or beside another arrival**, Tower can send you around
  from as far as twenty miles out, and "go around, landing traffic" may be its answer
  to your first call. Go around as you would from lower down.
- **After a go-around**, the first heading from Approach comes with an altitude to climb
  to or maintain.

### Asking questions

You can ask a controller things beyond the usual calls: *"what's the weather at
Toronto"*, *"how far to the airport"*, *"what was the departure frequency
again"*. The controller answers from what that position knows.

Questions take a moment of thinking, so you will often hear **"stand by"** first
and the answer a little later. If the controller cannot help, you hear
**"unable"**, often with who can help or what to ask for instead.

Ask Center for the ATIS of a field and you hear the runways in use there. A field that
uses several is given as *"landing runways three five left and three five right, departing
runways three four left and three four right"*. When a field changes runways, everybody on
the frequency hears the new ones the same way. Your own runway is always the one your
controller gives you.

### Emergencies

Declare one the normal way (*"Mayday, mayday, mayday"* or *"Pan-pan"*). The
controller acknowledges and asks for the nature of the emergency and your
intentions.

If you know where you want to land, say so in the same call, by its identifier:
*"Mayday, mayday, mayday, request direct CYOW."* Departure or Center
clears you straight there, tells you where the airport is from you, and gives you
its controller's frequency once you are close enough to use it.

If you declare a mayday and do not say where, they tell you the nearest airport
with enough runway for your aircraft. Answer *"we'll take that"* to go there, or
name another.

## Good radio habits

- Listen before you talk. Keep calls short.
- Start with **who you are calling**, then **who you are**, then the request.
- Say numbers the radio way: *"one two thousand"*, *"one one niner point five"*.
- When unsure, ask: *"say again"* works for you too.

Next: [Settings](settings.md).
