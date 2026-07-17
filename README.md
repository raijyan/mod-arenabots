# mod-arenabots — ArenaBrain

Gladiator-grade arena bots for AzerothCore 3.3.5a (playerbots fork): a central
**team master AI** that plays an asymmetric line-of-sight / cover game —
healers hug cover and peek to heal, DPS pincer, everyone trades cooldowns
around pillars.

The canonical design document is [`docs/arenabrain-design.md`](docs/arenabrain-design.md).
The executable behaviour specification is the reference sim
[`docs/cat-and-mouse-concept-demo.html`](docs/cat-and-mouse-concept-demo.html) —
port the sim, don't re-derive it.

## Architecture in one paragraph

**One brain, many bodies.** `ArenaBrain::Update()` runs on a fixed 50–100 ms
tick and computes orders for every controlled bot centrally. Orders crossing
the brain/core boundary are idempotent absolute state (a coordinate, a cast
order), re-issued every tick, unconditionally. Playerbots is a hooks-only
reference: it keeps owning bot spawning and sessions, but its AI is switched
*off* while ArenaBrain runs (`.playerbots disable` / `.arenabots enable`), so
there is no arbitration boundary to police. Nothing above the hook layer is
reused — no strategies, no trigger/action system, no shared casting.

## Status: build-order gate 1 — the AUTHORITY TEST

Nothing else gets built until this passes (design §5): one bot traces a
**clean circle** via re-issued `MovePoint` while an enemy attacks it, with the
brain as sole MotionMaster writer. Stutter / park / snap-back = arbitration
bug, and no geometry work is permitted until the circle is clean.

```
.arenabots enable            # target a bot (or .arenabots enable <name>)
.arenabots orbit 10 8        # all controlled bots orbit: radius 10yd, carrot lead 8yd
                             # now attack the bot and watch the circle
.arenabots status            # runtime read-back header (what is ACTUALLY running)
.arenabots stop              # halt orbits, release movement
.arenabots disable           # release the bot back to its own devices
```

## The drill — the test bench for every gate

`.arenabots drill [watch] <enemy1> [enemy2 ...] [with <ally1> ...]`

Logs on the named bots (offline names are force-logged-in with ~16s of retry
grace), conscripts them out of combat/death/taxi, forms both groups, and
creates a **sealed private arena** around exactly those characters — no
battlemaster, no matchmaker backfill. Without `watch` you play on the ally
side; with `watch` both sides are bots and you spectate via the core
spectator (`.spect spectate <name>`, `.spect leave`). Bracket comes from the
larger side, so `2v3` runs as a 3v3 skirmish.

```
.arenabots drill Peflydis Benellis Indifosh with Katalina Priestie
.arenabots drill watch Indifosh with Priestie
```

**Finding A1** (first live run): an unconditional per-tick `MovePoint` restarts
the client movement spline every tick and renders as a constant stutter-step.
Orders are therefore *verified* every tick and *reasserted on deviation*: the
brain reads back the standing generator (type + destination) and only re-sends
when the order is not standing or the leg is nearly consumed. Deviations are
counted (`reasserts` in the read-back header) — the authority invariant is now
a measured number, and it must stay 0 while no external system fights the brain.

All commands are `SEC_GAMEMASTER`. Per-order logging is `LOG_DEBUG` on the
`arenabots` category; state changes are `LOG_INFO`. See
`conf/arenabots.conf.dist` for the dedicated log-file appender.

## Process rules (each one was paid for — design §6)

1. Config claims are hypotheses until a log proves them — every state change
   prints a runtime **read-back header**.
2. Scope every toggle to the arena/match lifecycle, never server-wide.
3. Invariants asserted against logs, not prose learnings.
4. Replay/scoring harness before behaviour (`tools/flee_score.py` heritage).
5. Cheat first (perfect information), humanise later.
6. Findings before code on any log review.
7. Name your movement authority first.

## Install

Drop into `modules/` of the AzerothCore playerbots fork and re-run CMake.
No SQL, no core edits required by this module.

**Requires mod-playerbots** in the same build: the drill uses its hook layer
(forced bot login, bot identification, the world-thread operation queue) —
and nothing above it. The brain itself has no playerbots dependency.

## Docs

- `docs/handoff-hide-nearest.md` — **START HERE next session**: the hide-nearest concept-proof handoff
- `docs/module-structure.md` — the source tree map: pipeline, structural rules, gate table
- `docs/arenabrain-design.md` — design, post-mortem, build order (canonical)
- `docs/cat-and-mouse-concept-demo.html` — reference sim (open in a browser)
- `docs/wotlk-*-gladiator-guide.md` — class source material for priority lists
- `docs/arena-*.md` — game sense, stratagems, team coordination, class pass
- `tools/flee_score.py` — positional scoring harness from the previous drills
