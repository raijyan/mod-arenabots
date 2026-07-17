# HANDOFF — the hide-nearest concept proof (start here)

*Written 2026-07-17 for the clean session. Read this, then
[module-structure.md](module-structure.md) (the tree/rules map), then skim
[arenabrain-design.md](arenabrain-design.md) (the canon). The executable
behaviour spec is [cat-and-mouse-concept-demo.html](cat-and-mouse-concept-demo.html)
— **port it, don't re-derive it**.*

## The mission (Mike's words)

> I trigger an arena queue with 1 vs 1-3 bots, they enter and wait in the
> holding area, when the match starts the 1 will execute our hide nearest
> strategy and attempt to stay away and out of LoS at the nearest pillar. Our
> chaser/s will simply try to get into melee with our runner.
> We're expecting: vs one bot guaranteed never getting in melee. vs three
> bots: potential to get cut off.
> There's no combat or complexity for now, just proving the concept that we
> can ACCURATELY control the movement of the bots in an arena as per my mock
> up example that was coded in JS.

This is gate 3 scoped to the sim's core loop, **pulled ahead of the gate-2
cast test by Mike's explicit call** — movement-control proof first, casting
later. No combat, no kits, no team play.

## Current state (all committed in this repo, branch `main`)

- **Gate 1 PASSED live**: `.arenabots enable` + `.arenabots orbit 10 8` traces
  a clean circle. Finding A1: orders are *verified every tick, reasserted on
  deviation* (never blind per-tick re-sends — they restart the client spline
  and stutter). `reasserts` in the READBACK header is the authority metric;
  it must be 0 when nothing external fights the brain.
- **Drill works**: `.arenabots drill [watch] <enemies...> [with <allies...>]`
  logs on named bots and creates a sealed private arena (no matchmaker, no
  backfill). `.spect spectate <name>` (core command) provides the camera.
- **Skeleton in place** (commit `34c75c4`): per-match `ArenaBrain` +
  `BrainMgr` (drill brain + per-match map, `OnArenaStart/End` stubs),
  pipeline dirs (perception/movement/casting/difficulty/harness), all
  compiling placeholders. `MoveExecutor` carries the live A1 loop.
- mod-playerbots is CLEAN (the old arena diff is extracted; snapshot branch
  `wip/arena-everything` in that repo holds everything historical).

## The spec: what the sim does (mirror this exactly)

From the reference sim (`think()` at 20Hz; our brain tick = 100ms):

| Sim | Ours |
|---|---|
| `computeBlueTarget()` — one hide point per blocker, scored | Runner's per-tick destination (MovePlanner or a drill-scoped planner) |
| `hidePointFor(b)` — point on blocker outline **dead-opposite the threat** | Hide point ON the pillar ring, opposite the **velocity-led** nearest chaser |
| score = min hunter time-to-point − own travel cost (+ hysteresis for current cover) | Same three terms. NO transit exposure yet (gate 4) — "cut off vs 3" is expected and fine |
| `steer()` walks the blocker outline | **Don't port** — navmesh pathing wraps the pillar (porting brief); the emergent orbit comes from re-targeting the opposite point every tick |
| yellow hunter: `order = blue.pos` every tick | Chasers: MoveOrder = runner's current position, re-planned every tick. That's ALL they do |
| Never-caught vs one same-speed chaser is EMERGENT | Expect exactly that; no special code |

## Implementation order

### 1. Playerbots AI suspension (the authority precondition — do this FIRST)
PlayerbotAI has **no existing pause flag** (verified). Add the minimal patch
to mod-playerbots: a `bool` + setter on `PlayerbotAI` (tag the hunk
`// ARENABOTS:` so it's greppable), early-return at the top of
`PlayerbotAI::UpdateAI` (src/Bot/PlayerbotAI.cpp — the real tick entry).
Then implement `Bridge::SuspendPlayerbotAi/ResumePlayerbotAi`
(src/harness/ArenaBotsBridge.cpp) to flip it. **Prove it before any
geometry**: suspended bot stands inert while attacked; brain orbit on a
suspended bot in the arena = clean circle, reasserts=0. If reasserts > 0,
fix suspension — do not touch geometry (the two-day lesson).

### 2. Match lifecycle
- Drill (src/harness/ArenaBotsDrill.cpp) already knows the created arena +
  both rosters. Have it register the pending match with BrainMgr:
  instance id → {runner guid(s) = "with" side, chaser guids = enemy side}.
- Register an `AllBattlegroundScript` in src/ArenaBotsScripts.cpp:
  `OnBattlegroundStart(bg)` → if pending drill match: create the match brain,
  Suspend AI on every listed bot, Adopt them, set roles. (Holding area works
  free: suspension happens at start; before that playerbots just stands at
  the gate. If bots wander pre-gate, suspend at `OnBattlegroundAddPlayer`
  instead.) `OnBattlegroundEnd/Destroy` → Release all, Resume AI, drop brain.
  (Hooks verified to exist: AllBattlegroundScript.h:69/126/133.)
- Roles via the existing `Directive::objective`: runner = `HIDE`,
  chasers = `KILL`. TeamPlay stays no-op — the drill sets directives once.

### 3. Perception minimum (src/perception/)
- `Perception::Refresh`: track both rosters' positions + measured velocity
  (position delta across ticks — the sim's `blue.vx/vy`).
- `RayLoS`: `Map::isInLineOfSight` at eye height (~2.0f above position;
  check core signature for LineOfSight checks — VMAP::ModelIgnoreFlags and
  the collision height enum).
- `RayOccupiable`: 4 approach rays from ~2yd out at eye height (≥3 blocked =
  inside stone) AND the point must be visible to the mover's own eye. This
  is NOT optional even for the concept test — the Nagrand navmesh runs
  THROUGH pillar footprints and ground-z returns the floor beneath the
  model, so only rays can reject an in-stone candidate (findings 155/157/160).
- `CoverData`: author the Nagrand (559) pillar table. The old module's
  authored coordinates are in the mod-playerbots snapshot:
  `git show wip/arena-everything:src/Ai/Arena/ArenaCoverData.cpp` (run in
  modules/mod-playerbots). Pillars are SQUARE — the table is centre+radius
  hints; the true surface per bearing comes from a vmap probe ray toward the
  centre (proven pattern), hide gap ≈ body radius + 0.5 (tight hug ON the
  stone — sitting yards off is the old bug).
- If `CoverFor(mapId)` is nullptr (non-Nagrand arena), log loudly and fall
  back to plain keep-away. Mike's DB likely still has the Nagrand-only
  rotation SQL applied; confirm the drill map is 559 in the first run's log.

### 4. The two behaviours (src/movement/ArenaBotsMovePlanner.cpp)
- Branch on `Directive::objective`:
  - `KILL` (chaser): `MoveOrder.dest = runner's tracked position`. Done.
  - `HIDE` (runner): candidates = hide point per pillar (opposite the
    velocity-led nearest chaser, surface-probed, RayOccupiable-validated,
    ring-sample fallbacks if the exact point fails) + score with the sim's
    three terms + current-cover hysteresis; emit best as MoveOrder.
- The executor needs no changes — verify-reassert already handles re-issued
  targets. Watch one thing: the executor's leg-refresh distance currently
  reads `order.orbitLead` (default 8.0) — sensible for planner legs too, but
  confirm it reads well for short hide-point adjustments (a 1-2yd tighten
  must not be swallowed; floor is `max(2.0, lead*0.4)`).

### 5. Instrumentation (prove it with numbers, not vibes — doctrine §6)
- Wire `FightLog` minimally (src/harness/ArenaBotsFightLog.cpp): JSON-lines
  to `env/dist/logs` (or the module log dir); header (READBACK per bot +
  tick rate) + per-tick records: each bot pos, ordered dest, mmType,
  reasserts, and for the runner: distance to nearest chaser + LoS-to-each-
  chaser bools (server-side truth, cheap — 1-3 rays/tick).
- Extend `tools/fight_report.py`: melee-uptime % (nearest chaser ≤ 5yd),
  average/min distance, LoS-broken %, reassert totals. Gold reference from
  the old drills: Mike piloting ≈ 0.85 avg LoS-broken, 5.8yd mean from
  pillar; bot melee uptime vs 1 chaser must be ~0%.

## Success criteria

- **vs 1 chaser**: melee uptime ≈ 0% for the whole match (the sim guarantee),
  LoS broken the majority of ticks once at cover, movement renders smooth
  (no stutter-stepping), `reasserts = 0` every bot, every match.
- **vs 3 chasers**: runner plays correctly (tight hug, opposite-point
  rotation, moves between pillars when scored better) and may get cut off —
  expected without gate-4 transit exposure. Record it; don't fix it yet.
- A run that shows parks / snap-backs / statue behaviour is an AUTHORITY
  problem (suspension or a mover we missed), not a geometry problem. The
  READBACK header + reasserts tell you which. Findings before code.

## Test procedure

```
.arenabots drill watch <Chaser1> [Chaser2 Chaser3] with <Runner>
.spect spectate <Runner>          # camera; .spect leave to exit
# match starts → brain takes over both sides automatically (step 2)
.arenabots status                 # READBACK per bot mid-match
# afterwards: python3 tools/fight_report.py <fight log>
```
Known-good drill bots from previous sessions: Peflydis, Benellis, Indifosh
(chasers) / Priestie (runner). Regression before anything else, after the
first build: the plain `.arenabots orbit 10 8` circle must still be clean.

## Repo/infra state notes

- This module repo: standalone git (`main`). Core repo branch `Playerbot`
  carries uncommitted-but-snapshotted keeper patches (queue fix, eject fix,
  Group party-type, linked_respawn, dormant smoothing) — don't touch.
- mod-playerbots branch `improved-areans` + its `wip/arena-everything`
  snapshot: historical source of truth (old cover data, old drill variants).
  The suspension flag in step 1 is the ONLY new playerbots edit allowed —
  keep it tiny.
- Builds: Mike runs `docker compose down && docker compose up --build`.
  ccache is now 20GB (compose arg) — first build after a cache wipe is slow,
  subsequent ones a few minutes. Don't build unless asked; Mike builds.
- The gate ordering amendment (movement proof before cast test) is Mike's
  call, 2026-07-17 — update module-structure.md's gate table when this lands.
