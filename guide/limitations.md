# Limitations

ZOAL ATC is modelled on the published air traffic orders: **FAA JO 7110.65**
and the AIM in the United States, **NAV CANADA** procedures and the TC AIM in
Canada, **CAA CAP 413** in the United Kingdom, and **ICAO Doc 4444 (PANS-ATM)**
and Annex 10 everywhere else. It is still a simulation of those documents, not
an implementation of them. This page lists where it knowingly falls short, so
you can tell a limitation from a bug.

> **Not an approved operating procedure.** Nothing ZOAL ATC says is an
> operational clearance or a reference for real-world flying.

## Whose rules apply

Each airport works to its own country's standard, chosen by the country the
field is in. A centre or oceanic area uses the country of the airspace it
covers.

| Standard | Where | How well it is covered |
| --- | --- | --- |
| FAA | United States and territories | Most flown and most tested. |
| Canada | Canada | Most flown. NAV CANADA's controller manual is not public, so some wording follows what was flown rather than a document. |
| UK (CAP 413) | United Kingdom and Crown Dependencies | Wording differences built in; little flown. |
| ICAO | Every other country | Wording differences built in ("decimal", "climb to", "identified", wind in degrees and knots); little flown. |

Outside North America the **words** follow the local standard, but many of the
**procedures** underneath are still FAA or Canadian in style. Expect
differences from how a European or Asian unit really works.

## Communication

| Topic | Real world | ZOAL ATC |
| --- | --- | --- |
| Pilot's language | English, or the local language where the state allows it (Annex 10, Vol II 5.2.1.2) | You speak and type **English only**. Replies can be English, Spanish, French or Italian. |
| Speech | A trained controller understands accents and clipped calls | Your speech is transcribed by a model on your computer. Mishearings happen and are answered with "say again". |
| Blocked transmissions | Two stations keying at once are heard as a squeal | Calls are queued and answered in order; nothing is ever blocked. |
| ATIS | A recorded broadcast on the ATIS frequency (7110.65 2-9) | **No ATIS broadcast** to tune. Controllers give you the wind and altimeter directly. |
| Other pilots | Heard on frequency | Shown as text in the radio log, not heard. |
| CPDLC, SELCAL, HF datalink | Used oceanic and in parts of Europe | Not modelled. Oceanic is voice position reports only. |
| Answer time | Immediate | A question outside the usual calls takes tens of seconds; you hear "stand by" first. |

## Clearance Delivery

| Topic | Real world | ZOAL ATC |
| --- | --- | --- |
| Route | ATC may amend or reroute the filed route | The route is always **"as filed"** from your SimBrief plan. Reroutes are not issued. |
| Flight plan | Filed with the ATS authority | Read from your SimBrief OFP. Without one there is nothing to clear you on. |
| Start-up approval | Required at many European fields | Not modelled. |
| Departure release and void times | Released by the controlling facility (7110.65 4-3-4) | A fixed ten-minute void time at fields without a tower, with no real release behind it. |
| VFR | VFR departures, flight following, special VFR | A VFR departure from Delivery and the option at Tower only. No flight following, no VFR en route service. |

## Ground and Tower

| Topic | Real world | ZOAL ATC |
| --- | --- | --- |
| Runway in use | Chosen by the tower from wind, procedures and local agreements | Chosen from the airport's published runway flows and the reported wind. It can differ from the real field's choice. |
| Taxi routes | Given by Ground, who can see the field | Built from the airport's scenery taxiway network. A field with no taxiway layout gets "stand by", never an invented route. |
| Low visibility | LVP, ILS critical areas, protected zones (7110.65 3-7-5, 3-7-6) | Not modelled. Visibility does not change taxi or runway operations. |
| Land and hold short (LAHSO) | Used at some US fields (7110.65 3-10-4) | Not used. |
| Ramp and apron control | Often a separate unit with its own procedures | Pushback is approved by Ground; ramp boundaries are not modelled. |

## Radar and en route

| Topic | Real world | ZOAL ATC |
| --- | --- | --- |
| Separation | Vertical, lateral, longitudinal; vectors and speed used to keep it (7110.65 5-5, Doc 4444 8.7) | **Vertical only**: 5 NM / 1,000 ft en route (2,000 ft above FL410), 3 NM / 1,000 ft in a terminal area. Vectors and speed are not used to separate. |
| Safety alerts | Traffic and terrain alerts (7110.65 2-1-6) | Traffic alerts with a climb or descent, and a low altitude warning for an aircraft about to hit the ground. |
| Terrain and obstacles | Minimum vectoring and IFR altitudes | **No published vectoring charts.** Vectors and descents are kept above X-Plane's own ground. Approach also keeps you above the published minimum sector altitude, except on its vectors in mountains, where the ground alone decides. Masts, buildings and custom scenery are not known. You remain responsible for terrain clearance. |
| Curved approaches | Cleared from the arrival or a starting fix; speeds and spacing assigned | Cleared the same way, with no speeds given for spacing. Circling approaches are not given. |
| Sectors | Each centre is split into sectors with their own frequencies | Not published anywhere, so a centre works on one frequency for its whole area. |
| Holding | Holding instructions and expect-further-clearance times (7110.65 4-6) | **Not issued.** |
| Arrival sequencing | Metering, spacing, speed control | Speed control for jets behind another arrival on the same final. No metering or holding stacks. |
| Transition altitude | Varies by country (3,000 to 18,000 ft) | Airport positions use the field's own. Centres use 18,000 ft everywhere, so a centre outside North America may say feet where a flight level is due. |
| Metric levels | Used in China, Russia and Mongolia | Not modelled. Levels are always in feet. |
| Altimeter | QNH; QFE at a few states | QNH (or inches of mercury in North America) only. |

## Oceanic

| Topic | Real world | ZOAL ATC |
| --- | --- | --- |
| Oceanic clearance | Entry point, track or route, Mach number and level before entry | **Not issued.** Oceanic takes position reports, gives levels and hands you off. |
| Separation | Procedural: time, distance and lateral by track (Doc 4444 Ch. 5, 7110.65 Ch. 8) | Not modelled. |

## Traffic and surveillance

- The traffic a controller sees is **other ZOAL ATC pilots and the console's own
  AI traffic**. The AI flights come from a real day's airline schedule, and
  they call the same controllers you do, on the radio, and do as they are told.
- When you load in at a field, departures appear at their stands from 5 to 50
  minutes before they take off, and call for their clearance one after another. A
  quiet frequency at first is normal: it gets busier as their times come.
- An AI flight that lands stays at its stand. If the schedule has a next flight
  for that aircraft, it leaves on it later, under the new callsign. A parked
  aircraft is only taken away when its stand is needed, or when there are too many
  of them.
- Controllers watch where every aircraft actually goes, not where it was told
  to go, so a deviation can be noticed.
- Traffic from **other plugins** is invisible to controllers. See
  [Other traffic plugins](other-traffic.md).

## Data

- Airports, runways, frequencies, procedures and airspace come from **your
  simulator's own navigation data**. If it is older than the real world, a
  procedure or frequency a controller gives you may be missing or different in
  your FMS. Keep your simulator's and SimBrief's AIRAC cycles current and the
  same.
- Weather is what **your simulator reports**. If you set the weather by hand,
  controllers report your weather, not the real world's.
- Controllers have no weather radar. Center approves a
  [deviation around weather](using-atc.md#going-around-weather) but cannot pick a
  heading around it for you, and Departure and Approach do not take the request yet.
- A service an airport publishes no frequency for is not staffed there. The
  controller above it works it instead (Center gives the clearance at a field
  with no tower), or nobody does. A field with no taxiway layout in its scenery
  gets no taxi routes.

## Reporting a problem

If a controller did something a published document says is wrong, tell us
which document and paragraph. That is the most useful bug report there is:
[GitHub](https://github.com/x-z7a/zoal-atc/issues) or
[Discord](https://discord.gg/wWbTuueRdC).

Next: [Other traffic plugins](other-traffic.md).
