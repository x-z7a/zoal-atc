# Traffic protocol: other pilots and AI aircraft

Status: **implemented**. Console: `internal/wire/traffic.go`,
`internal/traffic` (`~/git/atc`, `docs/architecture/traffic.md`). Plugin:
`zoal_atc::traffic` (`include/zoal_atc/traffic`, `src/traffic`) and
`src/xplane/traffic_layer.cpp`. `tools/mockconsole` speaks it for work without
a console. Everything here is additive to the `/plugin` protocol and negotiated
by a hello capability, so an aircraft that does not ask for traffic never
receives it.

## Negotiation

The aircraft adds `traffic_v1` to `capabilities` in its `hello`. The console
sends `traffic` frames only on sockets that declared it. The plugin declares it
once it has CSL models to draw with, re-dialling if they are found later.

With it the plugin declares `traffic_far_v1`: it draws only the aircraft near
the camera and keeps the rest on TCAS and in the panel's Traffic tab. The
console sends such a socket every aircraft flown around it, out to 85 NM, which
takes in the ones the pilot only hears on the radio; a socket without it is
sent 30 NM, because that client draws whatever it is sent. The frame is the
same either way. The plugin draws a model within 20 NM of the camera and lets
it go past 22 (`traffic::DrawRange`), and always draws the one tracked in the
panel.

## Console → aircraft: `traffic`

Carries what is new about the aircraft near this one; a frame may be partial.
The target array **nests**, which the client's flat key search cannot read. The
plugin reads it with `json_raw_field` + `json_array_elements` and parses each
element on its own, so the rule is: envelope keys before `targets`, and target
keys read only inside their element.

```json
{"type":"traffic","seq":1842,"server_time_ms":1764100000123,
 "targets":[
  {"id":"ai:UAL123","kind":"ai","t_ms":1764100000100,"mode_s":12648416,
   "lat_deg":37.61,"lon_deg":-122.37,"alt_ft_msl":3200,
   "heading_deg":284,"pitch_deg":2.5,"roll_deg":0,
   "groundspeed_kts":210,"vertical_speed_fpm":1500,"track_deg":283,"on_ground":false,
   "gear":0,"flaps":0.25,"speedbrake":0,"thrust":0.8,"lights":7,"render_delay_ms":0,
   "icao_type":"B738","airline":"UAL","livery":"","destination":"KSFO","callsign":"UAL123"}
 ],
 "removed":["ai:SWA9"]}
```

| Field | Meaning |
| --- | --- |
| `seq` | Per-socket counter, for diagnostics only. |
| `server_time_ms` | Console wall clock when the frame was written. The plugin estimates its clock offset from it (min-filter, see `ClockSync`). |
| `targets[].id` | Stable console track id. `participant:<flight>` for another pilot, `ai:<callsign>` for console-flown traffic. Never this aircraft's own. |
| `targets[].kind` | `participant` or `ai`. |
| `targets[].t_ms` | When this state was **true**: the participant's report time or the AI's simulated time, not the send time. Required. |
| `targets[].mode_s` | 24-bit address, passed to XPMP2 for TCAS. |
| position | `lat_deg`, `lon_deg`, `alt_ft_msl` are required; the target is skipped without them. |
| motion | `heading_deg`, `track_deg` (defaults to heading), `pitch_deg`, `roll_deg`, `groundspeed_kts`, `vertical_speed_fpm`. Velocities matter: the smoother uses them as curve tangents. |
| config | `gear` 0–1 (defaults down on the ground), `flaps`, `speedbrake`, `thrust` 0–1; `lights` bitmask nav=1 beacon=2 strobe=4 taxi=8 landing=16. |
| `targets[].render_delay_ms` | How far behind the console clock to draw the target: 0 for AI, whose samples arrive ahead of time; the smoothing delay for a pilot. Additive: absent, the plugin uses its own delay. |
| identity | `icao_type`, `airline` (ICAO operator), `livery`, `callsign`. Free text last. |
| `targets[].destination` | The field the aircraft filed to, for its tag (`B738 → KSFO`). Additive: empty or absent where nothing was filed, and a console that predates it sends none. A label only; it never changes the model. |
| `removed` | Track ids that are gone. Absence from `targets` does **not** remove a track (frames may be partial); the plugin also expires a track silent for 15 s. |

## Aircraft → console: render fields on `telemetry`

Other pilots can only draw this aircraft well if it reports more than ATC
needs. These keys are added inside the nested `telemetry` body; a console that
predates them ignores them.

| Field | Source dataref |
| --- | --- |
| `track_deg` | `sim/flightmodel/position/hpath` |
| `pitch_deg`, `roll_deg` | `.../theta`, `.../phi` |
| `gear`, `flaps`, `speedbrake`, `thrust` | `flightmodel2` deploy ratios, `throttle_ratio_all` |
| `lights` | `sim/cockpit/electrical/*_lights_on`, same bitmask as above |
| `livery` | last folder of `sim/aircraft/view/acf_livery_path` |

## No TCAS reports

The plugin reports only its own aircraft. `telemetry.traffic` is always empty
and `traffic_status` always `"unavailable"`: everything near a pilot is either
another pilot, who reports their own position, or an aircraft the console flies
itself. The aircraft XPMP2 puts on X-Plane's TCAS are therefore never echoed
back to the console.
