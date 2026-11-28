---
hide:
  - toc
---

# About

ZOAL ATC has two halves: the **X-Plane plugin** in your cockpit, and the
**hosted ATC console** it connects to.

The plugin captures your voice, transcribes it, speaks the controllers' replies
and draws the panel and HUD. It decides nothing about air traffic control.

The console is where ATC is modelled. Each controller (Delivery, Ground,
Tower, Departure, Approach, Center and Oceanic) is its own finite state
machine, with deterministic rules for every clearance and instruction it gives.
A language model only works out what the pilot meant. It never decides what a
controller says or authorises.

## How AI was used to build it

We want to be open about where AI wrote code and where it did not.

- **The plugin** was written largely with AI (Claude and Qwen3-Coder). Our
  interest is the hosted side, where ATC is modelled.
- **The console's design is by hand.** Every design, interface and contract was
  written by a person. AI was used to fill in isolated functions and their unit
  tests, inside those contracts.
- **Shared code and the business logic that crosses components** were mostly
  written without AI. Where AI did write some of it, the code went through
  extreme code review.
- **The controller state machines are formally verified** by exhaustive state
  exploration, which searches every state a flight can reach for dead ends. It
  reached about 70 million states before it ran out of disk cache and could not
  test further.

## Getting in touch

Bug reports, questions and requests to host your own console are welcome on
[GitHub](https://github.com/x-z7a/zoal-atc/issues) and
[Discord](https://discord.gg/wWbTuueRdC).
