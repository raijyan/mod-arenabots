# ArenaBrain — design & concept guide

*Canonical guiding document for the arena-bot rebuild. Supersedes the earlier
`modules/mod-playerbots/docs/arena-clean-session-brief.md`. Written 2026-07-17
from the two-day findings ledger (findings 1–165, now a post-mortem, not a
roadmap) and the reference sim.*

---

## 1. The concept

Gladiator-grade WoW-3.3.5 arena bots: a central "team master AI" that plays an
asymmetric line-of-sight / cover game — healers hug cover and peek to heal,
DPS pincer, everyone trades cooldowns around pillars. The behaviour target is
**Mike piloting**, and the executable specification is the reference sim
`sight-rays-2.html` (cat-and-mouse with LoS/cover/charge/scare/slow + a binding
AzerothCore porting brief). Port the sim; don't re-derive it.

Long-term: progress the server toward TBC so real ranked arenas open, with the
bots as something genuinely worth playing against.

## 2. Why a clean, separate module (the post-mortem)

Two days (findings 128–165) went into making a disc priest flee three warriors
around a Nagrand pillar. It never came together, and the reasons are structural,
not tuning:

- **~Half the findings were movement-AUTHORITY bugs, not geometry.** 128, 131,
  136, 150, 151, 154, 156 and the smoothing saga were all the same thing: a
  default playerbots strategy stomping a brain-issued anchor, or the anchor
  served in the wrong engine, or a freed tick inherited by `follow` /
  `dps assist` / opener-parks / the advance tail. Six distinct un-flee-gated
  fallthroughs. Extending playerbots' strategy stack means paying this tax on
  *every* behaviour, forever.
- **The casting was the other half.** Half the kit was unwired (scream, blind,
  cheap shot, EMFH, trinket each had a dead trigger path found one at a time);
  abilities were scattered across dozens of trigger/action/strategy files and
  fired in the wrong order. This is why we were reduced to reading PQR and
  Honorbuddy profiles to see how a rotation is *supposed* to be structured.
- **It was never shippable anyway.** The "mess with everything everywhere"
  approach could never have been merged upstream or shared — nobody would
  approve edits smeared across 77 module files. A self-contained module that
  the bots switch into (`.playerbots disable` / `.arenabots enable`) is the
  *only* form of this that is ever shareable. The pivot isn't damage control;
  it's the path to the thing we actually wanted.

**The one test that would have saved the two days:** prove exclusive movement
authority (a bot tracing a clean circle while attacked, brain as sole mover)
*before* any geometry work. We wrote geometry patches for two days for what was,
underneath, an authority problem.

## 3. Architecture

- **One brain, many bodies.** `ArenaBrain::Update()` runs on a fixed 50–100 ms
  tick for the whole match and computes orders for every bot centrally. Bots
  do not negotiate; the brain commands. (This is the sim's `think()`.)
- **Playerbots is HOOKS-ONLY reference.** It answers exactly one question: how
  do you drive a headless `Player` in this fork — issue `MovePoint`, read
  positions, cast a spell, throw a LoS ray, manage session/spawn lifecycle.
  Nothing above the hook layer is reused: not strategy, not the trigger/action
  system, not casting. Read it for call patterns; write our own everything.
- **Lifecycle: a hard AI handoff.** On arena entry the bots `.playerbots
  disable` (playerbots AI update stops) and `.arenabots enable` (ArenaBrain
  takes over). Playerbots still owns spawning and the fake session; ArenaBrain
  owns the entire decision layer while the match runs. Because playerbots' AI
  is *off*, there is no arbitration boundary to police — the whole finding-136
  bug class cannot exist.
- **Brain / engine split** (mirrors the sim exactly): the brain owns decisions
  (targets, positions, ability triggers); the core owns physical effects
  (damage, roots, cooldown ticking, collision). Orders crossing the boundary
  are idempotent coordinates + cast orders, re-issued every tick,
  unconditionally. Never issue deltas/velocities; never issue once-and-wait.

  > **Amendment — finding A1 (2026-07-17, first live orbit):** "re-issued
  > every tick, unconditionally" becomes **verified every tick, reasserted on
  > deviation**. An unconditional per-tick `MovePoint` restarts the client
  > movement spline every tick and renders as a constant stutter-step. The
  > brain instead reads back the standing physical order each tick (generator
  > type + destination) and re-sends only when the order changed, the leg is
  > nearly consumed, or the read-back deviates. Deviations are counted and
  > logged (`A:REASSERT`), turning the movement-authority invariant into a
  > measured number (§6.3) instead of a silent failure mode. The logical
  > contract is unchanged: the brain is the sole mover and its order stands
  > every tick.

## 4. The four subsystems (all behind the one brain loop)

### 4a. Movement — SAMPLE, DON'T SOLVE
No analytic geometry against pillar meshes. Generate candidate points on rings
around each cover object; score every candidate; re-evaluate every tick:

```
score = min over enemies(time-to-reach, slowed/CC'd discounted)
      - own navmesh path cost to the candidate
      - TRANSIT EXPOSURE (path segments inside an enemy charge/intercept
        window WITH line of sight, weighted by which enemy cooldowns are live)
      + hysteresis bonus for the current spot (priced in real cost, not a
        token constant)
```

- **Transit exposure is the piece every one of our scorers (142–165) lacked.**
  They scored destinations, not journeys, so a safe-looking far pillar won
  even when the run to it crossed open ground in charge range. This term turns
  a serial map-crosser into something that lurks and darts through shadow.
- **The hide point is ON the cover, touching it** (gap ≈ body radius + 0.5),
  dead opposite the velocity-led threat. Tight hug is the whole game: charge/
  intercept need mid-range **+** LoS, so hugging the stone leaves the enemy
  either in melee (too close to charge) or LoS-blocked. Sitting yards off hands
  them the window where the big hits land. (Our bot sat +1.2 and drifted to
  5.5–7.5 yd — "several yards off, maximising the charge positions.")
- **The orbit is EMERGENT.** Re-target the opposite point every tick and let
  navmesh pathing wrap the outline the short way. No servo, no station, no
  plant machinery, no opening/fight split — gates are just "the opposite point
  is far right now." All of builds 74–165 collapse into this.
- **RAYS ARE THE ONLY OCCUPIABILITY AUTHORITY on this geometry** (findings
  155/157/160). The Nagrand navmesh runs *through* the pillar footprints and
  `UpdateGroundPositionZ` returns the floor *beneath* the model — so neither
  pathing nor ground-z can reject a point inside stone. Validate candidates with
  vmap rays (a point is "inside" if approach rays from 4 sides are blocked), and
  require every move target to be visible to the mover's own eye.

### 4b. Casting — priority lists (PQR / Honorbuddy structure)
A **per-class priority list**; each entry is `{ability, usable-condition
(cooldown / resource via SpellInfo::CalcPowerCost / range / LoS / aura / DR),
target-selector, priority}`. The brain evaluates top-down each tick and emits a
CAST ORDER (spell id + target guid); the core spell hook executes it. Every
ability is exactly one list entry — nothing can be silently unwired, and one log
line says which entry fired and why the ones above it didn't. The class guides
in `docs/` (priest, frost mage, sub rogue) are the source material for these
lists.

**Gate-5 addendum (2026-07-18) — the decision engine's concurrency doctrine.**
The priority list above survives only as the `SearchDepth=0` ablation; live
casting is the depth-2 plan-line engine (`src/engine/`). Its time model must
match the game's, and the game's is: **movement is the background, not an
action**. One action frame = a movement vector + at most one GCD press + any
number of off-GCD presses (stance swaps, Charge — `gcdMs` derives 0 from DBC).
In the engine that means: MOVE/HOLD slots and moving-usable CAST/PREP slots all
bank the reposition gain (the mover keeps working underneath them); only a
STATIONARY hard cast forfeits it, which is exactly the opportunity cost the
CastBid handshake prices against the MovePlanner's stay-window. A MOVE slot is
just "no button worth pressing". Aura gates and cooldowns are CLOCKS on the
snapshot (never binary filters), so a gated cast is plannable as
`[hold(gate)>cast]` and fires on the first tick the gate confirms open.
ALL future-slot value decays with its start time (x (1 - start/horizon), B19):
anything deliverable now-or-later without a delay cost gets postponed forever
by the argmax — CC (B16), dying-heals (B18's bleed ledger), and quiet-mode
renews (B19) each rediscovered this before it became the one structural rule.

**Term-birth checklist (2026-07-18, P4 opened the registry).** The score is a
closed registry of named terms; the class kits will keep demanding new ones
(manaWar was the first; healDenial, dispel, snare chase-seconds are queued —
W5/P5). Every new term answers four questions AT BIRTH, in code review, or its
ghost costs three drill cycles like B16's did: (1) B19 — is it inside the
decayed future gain, not bolted on after? (2) B21 — does it ride firstTerms so
a filler cast can't borrow it from slot 2? (3) B16 — if its value is
deliverable now-or-later, is later worth less, and is any private clock in the
invalidation set? (4) A21 — if it rewards a future OPTION, does it scale with
the imminence of needing it? The checklist lives beside TermBreakdown in
ArenaBotsPlanLine.h.

### 4c. Targeting / CC / cooldowns — the team layer
Kept in concept from the old ArenaBrain: phase machine (OPENER→NEUTRAL→
KILL_WINDOW→TURTLE→RESET), focus selection with immunity vetoes, DR-aware CC
assignment, interrupt-token rotation, observed-only enemy cooldown ledger.
Re-express on the clean base; do not port the code.

### 4d. Difficulty — LAST
Bots start with perfect information (exact positions, cooldowns, LoS) and full
precision. Difficulty (reaction delay, information hiding, movement smoothing
back on) is deliberate degradation applied afterwards. Building polite/limited
bots first buries logic bugs under noise.

## 5. Build order (do not skip; each gate is a paid-for lesson)

1. **AUTHORITY TEST — nothing else until it passes.** One bot orbits a fixed
   point via re-issued `MovePoint` while an enemy attacks it; strategy stack
   suspended; brain the sole MotionMaster writer; every order logged with a
   runtime read-back header. Clean circle = authority proven. Stutter / park /
   snap-back = arbitration bug, and NO geometry work is permitted until the
   circle is clean.
2. **CAST TEST.** One ability cast cleanly from a priority list through the core
   hook, holding position. Proves the casting path before any rotation logic.
3. Positioning: hide-point + candidate ring scoring (destination safety only).
4. Transit exposure + cooldown-aware hold (the sim's #1 improvement).
5. Casting rotations, CC, focus — the full brain layer.
6. Difficulty degradation.

## 6. Process rules (each one cost us)

1. **Config claims are hypotheses until a log proves them.** Every fight log
   opens with a runtime read-back header (movement smoothing state, active
   strategies per bot, brain tick rate, current MotionMaster owner). "I disabled
   X" in chat counts for nothing — see the smoothing that was "turned off builds
   ago" yet still ran (its source default read `true` the whole time).
2. **Scope every toggle to the arena.** Changes ride the match lifecycle (set on
   start, restored on end), never server-wide config flips.
3. **Invariants, not prose learnings.** Assert automatically against every
   fight's JSON log: (a) each bot's ordered coordinate changes when its primary
   threat moves > ~2 yd; (b) orders re-issued every brain tick; (c) once in
   cover, pursuer→bot LoS is broken for the majority of ticks. A run that
   violates one FAILS loudly, the run it happens.
4. **Replay harness before behaviour.** Log each bot's *current ordered
   coordinate* alongside its position; "target never moved" must be a one-glance
   diagnosis. Keep the drill/replay/`flee_score.py`/watch-spectate harness — it
   is the most valuable thing the two days produced. Score against the sim as
   gold.
5. **Cheat first, humanise later** (see 4d).
6. **Findings before code on a log review.** Root-cause and agree a direction
   before implementing; do not ship "obvious" fixes straight from a log read.
7. **Name your server / authority first.** Any movement source must
   demonstrably run in the state the bot is actually in — proven by the
   authority test up front, not debugged per-behaviour.

## 7. Cleanup plan — keep vs revert

**Snapshot first, always.** Before any revert, commit the current working trees
to a `wip/arena-everything` branch in both repos so nothing is ever lost. Then:

### Core repo (`/srv/azerothcore`) — KEEP (it is not the mess)
These are separable, mostly-validated, several upstreamable. Keep them:
- `BattlegroundQueue.cpp` — skirmish matchmaking stall fix (genuine vanilla
  bug; upstream PR candidate).
- `CharacterHandler.cpp` — nested-instance eject fix (validated in-raid;
  upstream PR candidate).
- `Group.cpp` — arena party-type group fix. **Strip the TEMP-DIAG logging**;
  keep the fix.
- `Map.cpp` — linked_respawn fix (separate BWL project; upstream #25799).
- `MotionMaster.*` / `TargetedMovementGenerator.*` — movement-smoothing core
  plumbing (separate project; Mike's call whether to keep).

### Module repo (`mod-playerbots`) — SNAPSHOT then REBUILD elsewhere
The 77-file arena diff is tangled with genuine thread-safety crash fixes that
must survive. Do NOT `git checkout` it wholesale. The arena AI moves to the new
module, so mod-playerbots keeps only its genuine non-arena work (the crash fixes
per the crash-fixes notes). Catalogue below; extract nothing surgically now.

### Genuine bugs found — catalogue (re-apply cleanly later if wanted)
Mostly superseded for the arena (new module owns casting/movement), but real
bugs in playerbots for non-arena use, and clean isolated PRs someday:
- **Arena enablement the new module still needs:** bots in PvE combat are
  silently rejected from arena invites (drop combat before `CMSG_BATTLEFIELD_
  PORT`); skirmish queue escalation for reliable pops; the core queue-stall and
  party-type fixes (already kept in core).
- **Group-less healer:** `PartyMemberToHeal` iterates `GetGroup()`, so solo
  skirmish healers heal nobody.
- **Dead-ability wirings:** scream, blind, cheap shot, EMFH, prowl/stealth and
  poison-breaks-stealth each had missing or wrong trigger paths.
- **Kit mechanics facts (re-express in new casting):** Psychic Scream is a
  self-anchored PBAoE — scan BOTH target slots for immunity, and Fear Ward
  silently blocks it; EMFH must pass the lost-control cast gate; Pain
  Suppression fires on predicted time-to-die, not an hp% panic line; offensive
  filler causes a heal-school lockout.

## 8. What the two days actually bought

Not nothing. The transferable ~40% is real: the perception/map truths (§4a),
the kit-mechanics facts (§7), the harness (§6.4), the doctrine (§6), the
team-brain concept (§4c), and the hard proof that the positioning was never the
hard part — the plumbing was. The thrown-away ~60% was authority firefighting,
which the sim's porting brief predicted to the letter. That is the cost of
learning "authority first" the expensive way — and it is now written down so it
is paid only once.
