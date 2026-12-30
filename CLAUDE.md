# CLAUDE.md

Working brief for Claude Code in zoal-atc. Read `DEVELOPMENT.md` first, and the
matching spec in `docs/` before touching a wire protocol.

## What this is

The X-Plane plugin for the ZOAL ATC console: voice and text ATC, the panel and
HUD, and other pilots and console-controlled AI traffic drawn with XPMP2. The
console lives in `~/git/atc` and has its own CLAUDE.md, whose rules apply to any
console-side work.

## Where docs go

- `guide/`: the pilot's guide, published to GitHub Pages. Update it when
  something a pilot sees or does changes.
- `docs/`: the wire protocol specs (`traffic-protocol.md`,
  `taxi-route-protocol.md`). Not published. The README's images are the
  guide's, in `guide/images/`.
- `DEVELOPMENT.md`: building, source layout and runtime behaviour.

## Rules

- **The plugin decides nothing about ATC or traffic.** It renders what the
  console sends and reports what the sim is doing.
- **The core stays SDK-free.** Anything with behaviour goes in
  `include/zoal_atc` + `src/` outside `src/xplane`, with tests in `tests/`.
  `src/xplane` is wiring only.
- **Threading.** The traffic registry and every XPMP2 object belong to the sim's
  main thread. Network threads exchange only parsed frames and encoded strings.
- **Wire changes are additive and negotiated** (`traffic_v1`, `taxi_route_v1`).
  Mirror any change in its spec in `docs/`, and traffic changes in
  `tools/mockconsole`.
- **Pins.** XPMP2 is pinned by commit in `cmake/XPMP2.cmake`.

## Working

- `make gate` must pass before you call work done (lint, then the core tests).
  `make format` fixes formatting.
- `make plugin` must still build after any change to `src/xplane`.
- **Use qwen offload for implementation.** Claude designs: interfaces,
  skeletons, and per-file specs in `.qwen-offload/specs/`. The local qwen3
  workers write the files, and Claude verifies. Keep for yourself only design,
  cross-repo API checks and small edits.

## Manual testing

The user tests by running two X-Plane instances on one machine against the
real console (hosted, or the local one on Docker at `ws://127.0.0.1:8765/plugin`,
set via `url` in each install's `Output/preferences/zoal_atc.cfg`). Each sim
should see the other as a participant and never itself.

- Each install keeps its own `client_id` in that `zoal_atc.cfg`. When one
  install is copied from the other, delete the copy's `client_id` line, or the
  console takes both for the same aircraft.
- Both installs need CSL models: `csl_path` in `zoal_atc.cfg`, the plugin's
  `Resources/CSL`, or those of another plugin such as LiveTraffic or xPilot.
- `tools/mockconsole` (:8766) is the stand-in when no console is running.
