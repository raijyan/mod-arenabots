# Arena Game Sense — Positioning, Cover & Comp Play (Phase F)

Status 2026-07-14: **F1 implemented + validated** (cover model, mark/cover/maptool
debug commands, hug flag, Nagrand table authored from 20 in-game marks — LoS math
and visual hugging both confirmed live). **F2 implemented** (posture state machine
in `UpdateHealerAnchor`; ring solver kept as no-cover-data fallback). **F3
implemented** (plan-driven opener holds via `GetOpenerAnchor`, mount-at-gates;
`plan.spread` wired for opener tangent splits). **F2+F3 validated in skirmish**
(healers pillar-park/dance; mounted pillar-line openers; over-anchoring quirk →
fixed by F4's team-weighted cover selection). **F4 implemented** (pending
skirmish): `ChooseHealerCover` (ward-reachability beats proximity; no serving
cover → drift toward the ward), `UpdateDpsAnchors` (ranged anchored to focus-side
cover tangents when LoS-less or in open ground, one vmap confirm each; melee
round LoS-breaking pillars via the near tangent; peelers exempt), comp pairing
v1 (ranged skip the healer's claimed pillar) and spread separation (8y between
spread-plan anchors — this replaced the planned anti-stack multiplier).
Deferred: DPS HUNTED dance, healer-shadows-one-cover-behind approach formation,
peel paths through cover shadow. **F4 validated in skirmish 2026-07-14 — Phase F
complete.** Next pass queue (see Live findings): kill-target quality score,
opener discipline for stealth setups, DPS retreat-to-healer, healer
cast-on-the-move discipline, rogue PvP poison loadout (wound MH / crippling
OH + maintenance supply); then the class pass proper, starting with the
rogue/priest test pair — goal: they can 2v3 the opposing team.
Successor to `arena-team-coordination.md` (phases A–E, all implemented; A–C validated).
This pass makes bots *stand in the right places*: everything A–E decides (focus, CC,
windows, peels) currently executes from wherever the bots happen to be standing —
which is usually the middle of the map, like absolute scrubs.

---

## 1. Observed failures & root causes

| Symptom (from live testing) | Root cause (verified in code) |
|---|---|
| Healer charges into the open at gates, stands there, gets wrecked | `ArenaTactics::huntEnemy` falls back to `moveToCenter()` whenever no enemy is visible — *everyone* runs to hardcoded center coords at match start. The healer-hold check only stops the healer *leading*, not standing in the open once there. |
| Healer being peeled for just stands in melee range of the warrior | Peel machinery (Phase C) assigns the peeler but gives the *protectee* nothing to do. There is no DISENGAGE directive — the healer has no concept of "someone bought me time, use it". |
| Everyone loiters mid-field between engagements | No cover model exists. The Phase C LoS solver only activates *reactively* (healer already being cast on by ranged). Default positioning is "wherever combat drifted". |
| Healer stays glued to DPS who aren't even being attacked | Healer anchor requires LoS to the "most endangered" teammate at all times. Correct doctrine: LoS to teammates is only needed *when heals are needed*; cover proximity is the default, exposure is the exception. |
| Bots swing wide around pillars instead of hugging them | `SmoothBotMovement` does this **on purpose**: `WidenCorners()` pushes path vertices away from corner obstacles (per-bot 0.5–1.1y clearance) and the wall-margin pass shoves paths up to 3y off walls (`PathSmoothing.cpp:104`, `:32`). Natural in the open world; exactly wrong when the pillar *is* the play. |
| Straight-down-mid opener for every comp | Phase E chose opener styles in the plan preset but the movement side was explicitly deferred — `plan.spread` and opener variety are recorded and unused. Only a triple-DPS YOLO comp should ever default to mid. |
| Nobody mounts at the gates — everyone jogs out on foot | `CheckMountStateAction::isUseful()` hard-blocks arenas (`bot->InArena()` in the not-useful list, `CheckMountStateAction.cpp:154`). Humans mount during gate delay unless they're stealthing. |

---

## 2. Design principles (extending A–E's)

1. **Cover is a first-class object.** The brain gets a per-map table of cover
   cylinders (pillar center, radius, height). Everything else — anchors, approach
   routes, kiting — is computed *relative to cover*, with the existing vmap LoS
   solver as ground-truth validation. The blind ring-sampling solver stays as the
   fallback for maps without authored data.
2. **Exposure is need-driven.** Default posture for a healer (and largely for
   casters) is *behind/beside cover, out of enemy LoS*. You step out because a
   teammate needs a heal you cannot deliver from cover — and you step out the
   minimum distance, then step back. "In LoS of my team" is not a standing
   requirement; "able to get LoS within ~2s" is.
3. **Movement directives complete the loop.** A–E bends *ability* priorities;
   this pass bends *position* the same way: brain publishes anchors per member
   every think, actions move bots there through the normal engine (never direct
   drive).
4. **Tight when it matters.** Cover-seeking moves suppress the smoothing pipeline's
   widening/wall-margin passes. Human players hug the pillar pixel-tight; bots
   should too (keep the fuzz/turn animation — only clearance changes).

---

## 3. Workstream F1 — Cover model & Nagrand mapping

**Data model** (`src/Ai/Arena/ArenaCoverData.{h,cpp}`):

```cpp
struct ArenaCover
{
    Position center;
    float radius;       // cylinder approximation; pillars are close enough
    float height;       // 0 = infinite (Nagrand pillars); low walls later
};

struct ArenaMapCover
{
    std::vector<ArenaCover> covers;
    // per BG-team spawn side (matched via GetTeamStartPosition, same trick
    // moveToCenter uses): the "home" cover to key openers off
    uint8 homeCover[2];
};
// keyed by map id: 559 Nagrand, 562 Blade's Edge, 572 RL, 617 DS (respect
// existing RV exclusion)
```

**Collection workflow** (Nagrand first, `AiPlayerbot.Arena` map restriction stays
until this lands):

1. New debug subcommand: **`.playerbots debug arena mark <label>`** — logs
   `map, x, y, z, label` at your position to `playerbots.arena` INFO and appends
   to a `arena_marks.log` in the server dir. Nagrand has **4 square-ish pillars**:
   per pillar, mark the 4 flat-side midpoints standing nose-against-the-wall
   (`nagrand-p1-n/e/s/w`) + 1 corner (`nagrand-p1-c`). Flats fit the tight
   hug circle (body offset included for free); the corner gives the overhang
   for the LoS radius (square column ≠ cylinder — use tight radius for hug
   anchors, corner-ward radius for `CoverBreaksLoS`, vmap confirm backstops).
   Safety: **`.playerbots debug arena maptool on`** freezes every arena bot's
   AI (no attacks, no movement, match can't end) so the mapper can walk freely;
   toggle during the gate countdown or before queueing, `off` (or bare
   `maptool` to toggle) when done.
2. Session tooling fits a circle to the 4 edge marks (center + radius — do the
   math offline, no in-game estimation).
3. Sanity command: **`.playerbots debug arena cover`** — prints the table's
   covers for your map, your distance to each edge, and whether each breaks LoS
   between you and your current target (validates authored data against vmap).

**Geometric helpers** (pure math + one LoS confirm, all cheap):

- `NearestCover(map, pos)` → cover + distance-to-edge.
- `TangentPoints(cover, from, to)` — the two hug points where a path from
  `from` rounds the cover toward `to`.
- `OppositePoint(cover, threat, margin)` — point on the far side of the cover
  from a threat, `margin` off the surface (~1.5y: hugging, not clipping).
- `CoverBreaksLoS(cover, a, b)` — segment-vs-cylinder test, then one
  `Map::isInLineOfSight` confirm before publishing an anchor built on it.

**Pillar-hug movement**: a `hug` flag threaded through the cover-move path
(`MoveTo` variant or a positional flag the smoothing pipeline can read) that
skips `WidenCorners` + wall-margin for that spline while keeping per-bot fuzz
and animated turns. Scope: arena cover moves only — open-world smoothing is
untouched.

✔ Accept: marks collected and table authored for Nagrand; `cover` debug output
matches reality; a bot ordered to an `OppositePoint` visibly hugs the pillar
within ~1.5y instead of arcing 3y+ wide.

---

## 4. Workstream F2 — Healer doctrine (the marquee fix)

Replace the reactive healer anchor with an always-on **posture state** per healer,
recomputed each think:

```
COVERED   — default. Anchor = OppositePoint(nearest cover, most-threatening
            enemy). Not in enemy LoS. Peek only if a heal is needed.
EXPOSED   — a teammate needs healing (their healthPct below threshold or
            pressure rising) AND no covered spot reaches them: anchor = the
            minimal-exposure spot (existing ring solver, now seeded with cover
            tangent points instead of blind rings). Return to COVERED when the
            heal need clears.
HUNTED    — enemy melee within ~10y targeting the healer, or the healer is the
            enemy focus (their brain's directives aren't visible; use
            attackers-on-me from the pressure model): anchor = far tangent of
            cover, rotating as the melee rounds it (the classic pillar dance).
            While a peel assignment protects me, commit harder: run the full
            half-circle — that is what the peel bought.
DRINKING  — RESET phase: anchor = OppositePoint from last-seen enemy position,
            then the existing drink action.
```

- Wire `HUNTED` to the peel system: the protectee of an active peel gets a
  DISENGAGE anchor automatically (fixes "rogue peels, priest stands there").
- Openers: healer's approach anchor is the friendly-side pillar tangent — they
  never path through open mid (see F3).
- The COVERED-posture "peek" uses cast-time awareness: step to the LoS spot,
  cast, step back — v1 is just anchoring on the LoS spot only while a heal
  target exists, which produces the in/out shuffle naturally.

✔ Accept (Nagrand skirmish): healer spends neutral time at a pillar, not
mid-field; steps out only when someone actually needs heals; when a warrior
trains them, they pillar-dance and *move* during peels; drinks happen behind
cover.

---

## 5. Workstream F3 — Openers & approach routes

Kill the unconditional `moveToCenter` charge:

- `huntEnemy`'s no-enemy-visible fallback becomes plan-driven:
  - **PILLAR_WAIT** (default for any comp with a healer): team advances to own
    pillar's *enemy-side tangent* and holds; stealthers scout ahead (existing);
    engage cue = enemy seen by anyone (existing focus machinery takes over).
  - **FLANK_ADVANCE** (spread/caster plans): approach along the map edge via
    the pillar tangent chain rather than mid.
  - **RUSH** (no-healer YOLO comps only): current behavior, straight in.
- Approach formation reuses Phase 1's cohesion (regroup-on-healer) but anchored
  to the route, with the healer trailing at the last cover point, DPS at the
  next tangent — nobody stands in the open between pillars.
- Wire `plan.spread` at last: a multiplier (or anchor offsets) penalizing
  movement that stacks teammates within ~8y when the plan says spread.
- **Mount up at the gates**: relax the `InArena()` block in
  `CheckMountStateAction::isUseful()` — allow mounting while out of combat with
  no enemy contact (gate delay + approach), dismount handled by the existing
  combat dismount. Stealth classes (rogue, feral with a stealth opener plan)
  stealth instead of mounting, matching current scout behaviour.

✔ Accept: at the gate, only a triple-DPS team runs down mid; healer comps roll
out along the pillar line; spectating the opener looks like a real 2s opener,
not a soccer kickoff.

---

## 6. Workstream F4 — DPS positioning & comp interplay

- **Ranged DPS**: neutral-phase anchor at max-range cover edge (tangent point
  with LoS to the focus), not open mid. When focused by melee, same HUNTED
  dance at lower priority (they can also just root/nova — class pass item).
- **Melee DPS**: mostly unchanged (on target), but when the focus breaks LoS
  behind a pillar, round it via the *tangent* (tight) rather than the wide
  PathGenerator arc; and when told to peel, path through cover shadow, not
  open mid.
- **Comp pairing rules** (data on the plan preset, small start):
  - healer+melee: melee engages first, healer shadows one cover behind.
  - healer+caster: caster claims the second pillar so healer LoS and caster
    LoS demands don't fight over one cover.
  - double-caster: spread anchors (F3) + cross-pillar positioning.
- Interplay with the class pass (separate session): psychic scream wiring,
  frost nova on HUNTED, blind usage will all *land* better once positioning
  puts bots in the right spots — do this pass first.

✔ Accept: nobody idles >3s in open mid during NEUTRAL; ranged bots shoot from
cover edges; a spectated 2v2 reads as four players who know where the walls are.

---

## 7. Noted for later — callouts & CC-chain plans (class-pass fodder)

Raised 2026-07-13 after live skirmishes. Not a Phase F workstream, but the
brain-side hooks land here so it's recorded here.

- **Callout quality**: current callouts spam low-value info ("peeling for X" on
  repeat) while missing the calls a human shot-caller makes. Introduce priority
  tiers: major defensive CDs and who received them ("Pain Suppression on the
  warrior"), major CC landed/broken (blind, fear, sheep), enemy trinket spent.
  Throttle/demote peel chatter. The existing per-brain callout throttles are
  the plumbing; this is a content + priority pass.
- **Trinket ledger**: the Phase D `enemyCdLedger` already tracks watched
  cooldowns — extend it with per-enemy "trinket used at T" (and eventually the
  bots' own PvP trinket support, already flagged). Nearly every CC-chain
  decision keys off trinket state.
- **CC-chain plans** (reactive sequencing across teammates — the big list):
  - Priest fears → enemy trinkets it → rogue blinds; call the blind *before*
    committing so the team doesn't waste overlap.
  - Rogue blinds, vanish is up, target has no trinket → call "sap after
    blind", vanish → sap → re-open. Full CC extension when the ledger says
    it's safe.
  - General shape: chains are ordered CC across *different* teammates gated on
    trinket state + DR (`DrAllows` already handles the DR half); the brain's
    `ccAssignments` become a short scripted sequence rather than one-shot
    assignments.
- Expect this list to grow per-class during the class pass — entries are being
  collected in `arena-stratagem-catalogue.md`; the landing spots (ledger,
  callout channel, ccAssignments) are all existing brain structures.

### Live findings from the F2/F3 validation skirmishes (2026-07-14)

- **Both validated**: healers pillar-park in neutral, dance when trained,
  openers roll out along the pillar line mounted. Working as designed.
- **Over-anchoring** (the "to a fault" bug): cover selection is
  `NearestCover(healer)` only. Melee can zone a healer across the map — the
  doctrine keeps them perfectly safe at a pillar where they're strategically
  useless (observed: enemy holy paladin stranded far side, out of heal range,
  would have been better rejoining the team's pillar). F4 fix: score covers by
  *team utility* — anchor must keep the ward within heal range (or the nearest
  cover that does), distance-to-healer only as tie-break; when HUNTED, prefer
  dancing at a pillar that still serves the team so each rotation drifts
  homeward rather than deeper into exile.
- **Naive first target vs triple DPS** (hunter/sub/disc vs ret/warr/rogue: brain
  opened on the *ret paladin*): with no enemy healer and everyone at full
  health, `UpdateFocus`'s sort ties on every tier and falls through to
  distance-to-centroid — the paladin was simply closest. `SQUISHIEST_DPS` is a
  misnomer: no squishiness metric exists. Fix (kill-target quality score on the
  Candidate): armor-class tier (cloth<leather<mail<plate) weighted by OUR
  damage profile (physical-heavy team devalues plate hard), plus a
  defensive-kit tax (unspent bubble when we lack Mass Dispel, block, etc. —
  ledger knows what's been burned). Correct pick in that match: the rogue.
- **Saps never happen**: PILLAR_WAIT breaks the moment anyone sights an enemy —
  the focus machinery engages the whole team mid-map, and sap needs an
  out-of-combat target. The healer follows because the healer-hold only wants
  a mate *ahead*. Fix: opener discipline — while a stealthed teammate is alive
  and a sap/opener plan is on, the team keeps holding (engage cue becomes: sap
  landed / stealth broke / enemy engaged US / timeout ~20s). Brain already
  knows who's stealthed via the roster scan.
- **F4 validated 2026-07-14.** Two follow-ons from that skirmish:
  - **DPS retreat to the healer**: an endangered DPS (DEFEND-flagged / trained)
    currently fights where it stands, forcing the healer to chase into danger.
    Brain-level: give the flagged DPS a retreat anchor toward the healer's
    claimed cover (bring the fight to the heals, shrink the healer's exposure)
    — fits the existing dpsAnchors machinery; peel exemption logic applies.
  - **Healer cast-on-the-move discipline**: healers should weave instants
    (renew/shields/HoTs) while repositioning and recognize when they're safe
    enough to stand still and turret cast-time heals. Mostly class-pass
    (movement-aware spell choice per healer class); small brain assist
    possible: expose "am I safe to turret" (COVERED + no HUNTED pressure) for
    the class logic to read.
- **HUNTED dance ignored ranged threats — FIXED 2026-07-14 (pending build)**:
  observed live: disc priest under melee+ranged pressure, safely out of the
  ranged's LoS, danced around the pillar *toward* the ranged DPS into open
  ground — even with a peel incoming. Root cause: HUNTED's dance step was
  computed from a single enemy (`danceFrom` = the melee hunter);
  OppositePoint/nearer-tangent never consulted `rangedThreats` (only
  EXPOSED scored those). Fix in `UpdateHealerAnchor`: all three dance
  candidates (both tangents + opposite point from the melee) are now scored
  by ranged-threats-still-blocked first (vmap `losBetween`), then peel
  preference for the full rotation, then travel distance. No ranged threats
  → identical to old behavior.
- **Rogue poison loadout is PvE-flavored** (spotted 2026-07-14): the bot rogue
  runs Deadly/Instant. In PvP Deadly is actively harmful — its DoT ticks break
  the team's CC (saps, blinds, traps) — and without Wound Poison there's no
  healing-reduction pressure on the enemy healer. Standard arena loadout:
  **Wound Poison main-hand, Crippling Poison off-hand**. Two parts: (1) PvP
  gating on the poison-choice logic (arena/BG → wound MH + crippling OH;
  PvE keeps current picks); (2) supply — bots don't carry the reagent items,
  so the maintenance/consumable path must hand them the right poisons (same
  shape as ammo supply). First item of the rogue class pass.

## 8. Risks & notes

- **Movement vs casting churn**: anchors must respect cast state (the Phase C
  reposition already sits below critical heals; keep that ordering for all new
  anchors) and need hysteresis (~2-3y deadband) or healers will jitter at the
  pillar edge.
- **PathGenerator arcs**: tangent waypoints shorten paths but the navmesh may
  still round corners wide — the hug flag work in F1 is what actually fixes
  visual hugging; validate early with one bot before building F2 on top.
- **Smoothing exception scope**: keep the no-widen flag narrowly scoped to
  arena cover moves; the open-world feel of `SmoothBotMovement` is already
  validated and shouldn't regress ([[bot-movement-smoothing]] pipeline).
- **Two healers / no cover maps**: BE bridge and DS waterfall aren't cylinders —
  the model handles Nagrand/RL cleanly; BE/DS get their own cover entries later
  (BE pillars under the bridge do fit; the bridge itself is F-later).
- **Perf**: all cover math is constant-time table lookups + the existing
  throttled LoS confirms; strictly cheaper than today's blind 24-point ring.
- **Difficulty hook** (parked with the rest of tuning): positioning discipline
  is a natural knob — casual bots wander mid, cutthroat bots pillar-hump — but
  build it uniform first.

## 9. Suggested execution order

F1 (cover model + mark tooling + hug flag) → collect Nagrand marks in-game
(10 minutes with the new command) → F2 healer doctrine → F3 openers → F4 DPS
polish. F1+F2 alone likely kill the three worst "scrub" behaviours; F3 is the
visible wow; F4 is fit-and-finish.
