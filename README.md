# mod-arenabots — ArenaBrain

> ### ⚠️ Extremely early testing prototype
>
> This is a research prototype, not a release. It is published so the work is
> visible and so drill logs can be shared — **not** because it is ready to run
> on anything you care about. Expect it to be broken.
>
> - Nothing here is stable: file layout, config keys, commands, and the
>   decision-engine vocabulary all still change between sessions.
> - It has only ever been exercised in a **sealed private drill arena** on a
>   local dev realm, with hand-picked bots at hand-picked levels. It has never
>   been run on a live realm, with players, or at any kind of scale.
> - Whole classes are unimplemented; the five that exist (rogue, priest,
>   warrior, hunter, paladin) each ship with a documented list of the things
>   the engine still gets wrong — see `docs/*-kit-engine-gaps.md`.
> - There are no tests beyond a couple of ad-hoc replay/scoring scripts, no
>   upgrade path, no support, and no promise that any given commit compiles
>   against your core.
> - Crashes are expected and are how most bugs have been found so far.
>
> If you want working arena bots today, use
> [mod-playerbots](https://github.com/liyunfan1223/mod-playerbots). This module
> exists to find out whether a *centrally planned* team can play the pillar
> game properly, and that question is still open.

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

## Where it actually is

Roughly: a bot can be driven, can see, and can decide — badly, and only in a
drill.

- **Movement authority** (gate 1) — passed. The brain is sole MotionMaster
  writer; deviations are counted, and the count stays 0.
- **Perception** — line-of-sight / cover sampling, a visible-view layer that
  refuses to let a bot react to something it cannot see, and an observed-only
  enemy cooldown ledger.
- **Casting** — a decision engine that scores candidate casts from
  class-neutral terms (control, damage, denial, utility, resource) over
  per-class ability declarations. Five kits exist: rogue, priest, warrior,
  hunter, paladin.
- **Movement, phase 2** — an EQS-style position scorer for approach / hold /
  guard. In progress, and the current source of most breakage.
- **Team play** — focus target, DR-aware CC assignment, interrupt tokens. The
  layer above it (a director owning phase and assignments) is designed, not
  built.

Everything is validated the same way: run a drill, read the fight log, fix
what the log shows. There is no other bench.

### Gate 1 — the authority test

One bot traces a **clean circle** via re-issued `MovePoint` while an enemy
attacks it. Stutter / park / snap-back = arbitration bug. Still the first
thing to run when movement looks wrong:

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

- `docs/module-structure.md` — **START HERE**: the source tree map — pipeline, structural rules, gate table
- `docs/arenabrain-design.md` — design, post-mortem, build order (canonical)
- `docs/cat-and-mouse-concept-demo.html` — reference sim (open in a browser)
- `docs/*-kit-engine-gaps.md` — per class, the open list of what the engine still gets wrong
- `docs/*-design.md` — in-flight designs: perception/opening movement, positioning
  and aggression, facing, TTK mitigation and control
- `docs/handoff-hide-nearest.md`, `docs/handover-next-session.md` — session handoffs
- `docs/arena-*.md` — game sense, stratagems, team coordination, class pass
- `docs/class-guides/` — class source material for priority lists
- `tools/` — replay/scoring harnesses (`flee_score.py`, `regression_hide_nearest.py`)
