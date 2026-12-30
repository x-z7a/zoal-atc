# Other traffic plugins

ZOAL ATC brings its own traffic, so it **does not work alongside another
traffic source**: X-Plane's own AI aircraft, LiveTraffic, or the aircraft an
online network client such as xPilot, swift or X-IvAp puts around you. Turn
them off while you fly with ZOAL ATC.

## Controllers cannot see them

The plugin reports only your own aircraft. Nothing another plugin draws reaches
ATC, so a controller cannot call that traffic, sequence it or separate you from
it. It can clear you onto a runway another plugin's aircraft is landing on, or
line you up behind one it does not know is there. Those aircraft also ignore
ZOAL ATC: they taxi, take off and land on their own schedule. Earlier versions
did read that traffic off TCAS. Controllers could only warn about aircraft they
could never move, and a busy field became a stream of traffic alerts, so it was
taken out.

## Only one plugin can hold TCAS

X-Plane gives its AI aircraft slots, the ones TCAS and other add-ons show, to
one plugin at a time.

- ZOAL ATC asks for them when its traffic starts. While it holds them,
  **X-Plane's own AI aircraft are not drawn**, because the console's traffic
  replaces them.
- If another plugin took them first, ZOAL ATC's traffic is still drawn outside
  the window but is **not on your TCAS**. The panel's **Traffic** tab says
  *"Not on TCAS. It is held by …"* and names the plugin. Disable that plugin,
  and ZOAL ATC takes the slots the moment it lets go, with no restart.
  ![The panel's Traffic tab listing the console's aircraft, with the warning "Not on TCAS. It is held by LiveTraffic. Disable that plugin to see this traffic there."](images/traffic-tcas-held.png)
- If ZOAL ATC holds them, a plugin that asks after it is the one left without
  TCAS, and usually says so in its own way.

## Two skies at once

With both running, you see two unrelated fleets in one place. The console's AI
flights are a past day's schedule replayed at today's time, so the same airline
flight can appear twice, once from each plugin. Only the console's aircraft
talk to ATC.

## Sharing models is fine

If ZOAL ATC has no CSL models of its own, it uses the ones LiveTraffic, xPilot
or IVAO already installed. It only reads those folders, so the other plugin is
not affected, and it does not have to be running. To use a folder of your own,
see [Aircraft models](panel-and-hud.md#aircraft-models).

Next: [About](about.md), including how AI was used to build ZOAL ATC.
