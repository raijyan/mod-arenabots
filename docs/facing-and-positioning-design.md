# Facing, movement & positional combat — design note

**Status: design-only, second pass (2026-07-19).** First pass got the keystone
wrong — it proposed a *turn-rate cap*, which is **keyboard-turning, i.e. the
lowest skill level**. Real players mouse-look (instant facing) and win position
with *footwork*, *strafe*, *Shadowstep*, *CC windows*, *terrain*, and above all
**the hierarchy of need** — facing is one scarce output many needs bid for, and
the exposure you accept when you commit it is the game (§6). This pass re-grounds
the whole subsystem in how it is actually played. It is the main focus for the
next stretch — and the component that lifts these bots from obviously-artificial
to player-competitive; ability choice is trivial beside it — so it must be right
before any code.

Sparked by the first both-committed 1v1 (rogue vs priest): R3.1 stops the engine
planning frontal Backstab and Backstab even lands *opportunistically* off chase
geometry — but there is **no deliberate way to get behind**, and the bots move
naively (straight-line chase, instant snap-facing, no strafe).

---

## 1. How players actually move (researched — sources §13)

- **Facing is instant and decoupled from movement.** Skilled players hold the
  right mouse button (mouse-look): the camera *is* the character's facing, turned
  instantly. **Nobody keyboard-turns** except the lowest skill tier. So a
  turn-rate cap models bad players, not good ones.
- **Movement speed depends on direction *relative to facing*, and only three
  speeds exist** (core `baseMoveSpeed`, confirmed vs Wowpedia):
  - forward / **strafe** = **7.0 yd/s** (full run),
  - **backpedal** = **4.5 yd/s** (64%, *not* boosted by speed effects),
  - walk = 2.5 (irrelevant to combat).
- **Strafe ≠ backpedal.** Strafing (A/D) moves you sideways at **full speed**
  while you face wherever the mouse points. Backpedalling (S) faces forward and
  crawls backward at 64%. **Kiting while casting = strafe away at ~90° with the
  target held in your front arc — never backpedal.** ("Moonwalk": strafe + RMB at
  an angle *looks* like full-speed backward, but is client-side cosmetic.)
- **The 180° arc is what casts need — not precise facing.** The core's facing
  gate is `HasInArc(M_PI, target)` (a 180° cone), the same arc R3.1 already reads.
  So "face to cast" just means keep the target within ±90°, which strafe-running
  maintains for free. Facing is cheap; you do not pay a turn to cast.
- **Getting behind is a reaction race + footwork, not an orbit.** Pure circling
  loses (a mouse-looking defender re-faces instantly). Behind actually comes from:
  1. **Shadowstep** — 25 yd teleport **directly behind** the target (the premier
     TBC rogue tool; Blink-follow, Feral Charge, Death Grip are cousins). Instant,
     deterministic behind.
  2. **CC windows** — a stunned/feared target *cannot turn*; walk behind and land
     positionals. Cheap Shot → behind → Backstab is the canonical opener.
  3. **Clip-through footwork** — players have **no collision with each other**, so
     you run *through* the target at an angle and flick the camera as you pass,
     ending behind. This beats the defender's **reaction latency**, not their turn
     rate.
  4. **Distraction** — in 2s/3s the defender faces *its* target, not its flanker;
     the rogue on the healer gets a free back. (Solo drills never expose this.)
- **Defenders protect their back with terrain.** A skilled defender backs against
  a wall/pillar/ledge so there *is* no behind to reach — melee's version of the
  hide-nearest cover game.

**The consequences that reshape the design:**

- **The skill/difficulty knob is REACTION LATENCY *and the hierarchy of need*,
  not turn rate.** A perfect defender (zero latency, mouse-look) tracking a 1v1
  flanker can never be out-clipped — so against it, behind comes *only* from CC,
  Shadowstep, or **being forced to face elsewhere by a competing need**. Facing is
  ONE output with MANY claimants (heal an ally, attack a target, defend a flank,
  set a movement heading); the player commits it to the highest-priority need and
  *eats the exposure elsewhere* — that exposure is the whole game (§6 is now built
  around this). That is exactly how high-level play works (Backstab uptime is
  partial; Hemorrhage/Sinister is the frontal filler — which R3.1 already falls
  to). Latency opens clip-through windows; the hierarchy of need opens the rest.
- **The primitive we lack is decoupled facing + direction-priced movement**, not
  a turn limiter. Everything else (kite, strafe-hold, rear-seek, strafe-peel) is
  built on it — and it is *the* component that separates player-quality bots from
  obviously-bad ones (ability choice is trivial next to this).

---

## 2. Prior art / domain framing

- **Pursuit–evasion is the wrong lens for the *facing* part.** With instant
  mouse-look there is no bounded-turn (homicidal-chauffeur) constraint. The right
  lens is a **reaction-latency tracking game**: the defender is a controller with
  a delay tracking a fast lateral target; the attacker exploits the delay.
- **Fighting-game footsies / spacing** — occupy the angle/space their attention
  can't cover; the rogue's clip-through is an angular whiff-punish.
- **Action-combat backstab** (Souls ripostes) — "behind" is a discrete state with
  a payoff, *created* by movement + stagger (our CC), contested by facing.
- **Reynolds steering** — arrive/strafe/orbit for the movement realisation; we
  already use these for hide-nearest and band-hold. Terrain-back defense reuses
  the cover system.

Lesson: the interesting play is **creating** the behind-state (footwork, CC,
Shadowstep, distraction) and **denying** it (tracking, terrain), not standing in
an orbit.

---

## 3. What the core gives us (surveyed)

- **Facing:** `SetInFront`/`SetFacingToObject` set orientation instantly
  (mouse-look equivalent). `SetFacingToObject` is stationary-only; a moving facing
  override comes from the spline.
- **Direction-priced movement is native:** `MotionMaster::MovePoint(id, x,y,z,
  …, float speed, float orientation, …)` takes a **speed** and a **final
  orientation**; `MoveSplineInit::SetVelocity(v)` overrides leg speed;
  `SetFacing(target|angle|point)` holds a facing while moving;
  `SetOrientationFixed` pins orientation along the path; `MoveBackwards` /
  `MovePointBackwards` exist. So we can emit a **strafe leg** (move to a point at
  7.0 while `SetFacing(target)`) or a **backpedal leg** (move away at 4.5 facing
  the target) — the client animates each correctly.
- **Cast facing gate is 180°** (`HasInArc(M_PI, …)`), and avoidance is
  **two-sided** (same core lines, read from both ends): players can't dodge from
  behind (`Unit.cpp:3030`), nobody parries/blocks from behind (`:3065`). So being
  **behind your target** strips *their* avoidance (offense ↑), and keeping an
  **attacker in your own 180° front** lets *you* dodge/parry/block *them* (defense
  ↑ — meaningful incoming-damage reduction vs a melee). These two pulls compete
  for the same facing. A *stunned* victim already loses avoidance regardless of
  arc (`:3394`) — so during a stun, behind = the positional-ability requirement
  only, and facing a stunned attacker buys no defense.
- **No collision between players** — clip-through movement is literally legal.
- **No native reaction latency** — ours to model (delay before a bot re-faces a
  newly-flanking threat). This is the humanisation surface.

---

## 4. Architecture — three layers, in dependency order

The design boundary holds: **the planner decides WHERE + a facing INTENT; the
Humaniser decides HOW it is emitted** (which of the three speeds, strafe vs
backpedal spline, when to re-face under latency). Never the reverse.

### Layer A — decoupled facing + direction-priced movement (the keystone)

The primitive the whole subsystem stands on. Extend `MoveOrder` with a **facing
intent** independent of the destination:

- `faceGuid` / `faceAngle` — what to look at (mouse-look target), or "face heading"
  (default, today's behaviour).
- realised in the executor/Humaniser by choosing the spline form + speed from the
  angle between **movement heading** and **facing**:
  - heading within ~±60° of facing → forward, 7.0;
  - heading ~lateral → **strafe**, 7.0, `SetFacing(target)`;
  - heading ~away (within the 180° behind cone) → **backpedal**, 4.5.
- facing itself is applied **instantly** (mouse-look) but **gated by reaction
  latency** `facingSettleMs` (a bot does not re-orient the tick a flanker crosses
  its arc); 0 = perfect, higher = more human/exploitable.
- emission gated like the A1 move loop (only re-send facing/leg past a threshold)
  so we don't restart the client spline every tick.

Observable on its own: bots strafe to hold facing, kite at full speed, and
backpedal (slowly, correctly) when they must.

### Layer B — real kiting & melee-hold on the primitive

Rebuild the movement branches to *use* A:

- **Caster/ranged kite (M1 solved):** strafe away at 7.0 with the target in the
  180° arc → instants fire on the move; hard casts still plant, but the reposition
  no longer forfeits facing. Replaces the backpedal-shaped `SetFacing` kite.
- **Melee hold:** hold at reach *in the target's current back arc if it is
  reachable*, strafing to stay there as the target turns — not planting wherever
  the chase ended.
- **Honest clocks:** the movement budget prices backpedal legs at 4.5, strafe at
  7.0 — the kite/kill windows finally reflect real speeds.

### Layer C — creating & denying "behind" (the original R2)

Attacker — get behind by the *real* means, in priority order:

1. **Gap-closer-behind** — if Shadowstep/Feral-Charge/etc. is in the book and
   ready, use it to land directly behind (deterministic; the highest-value opener
   into a positional builder). New kit-role tag + engine use.
2. **CC-window rear move** — while the target is stunned/feared (frozen facing),
   MovePlanner routes to the back arc and holds; the positional builder becomes
   legal (R3.1 veto lifts). This is where most 1v1 Backstabs come from.
3. **Clip-through footwork** — an angled through-the-target path that ends behind,
   worth attempting in proportion to the target's modeled reaction latency
   (mostly vs weaker/distracted defenders). Never a perpetual orbit.
4. **Distraction (team)** — seek the back of a target facing its *own* target.

Defender — protect the back (the §6 hierarchy in action; all cost offense-facing):

1. **Track-to-face** the flanker within `facingSettleMs` when defense outbids
   offense (out of range on my own target, or taking hard flank damage). Realised
   as a **strafe** leg — keep the heading, swing facing to the flanker (the
   warrior worked example).
2. **Self-peel while moving** — strafe on the intended heading while facing back
   to land a slow/incap on the chaser (the rogue worked example); buys the back
   without surrendering the heading.
3. **Target-switch** — when flank damage dominates, the arbitration flips focus to
   the flanker (a directive/focus change, not just a facing change).
4. **Terrain-back** — prefer a hold with a wall/pillar behind, removing the back
   with no facing commitment at all — the cheapest defense (melee cover map).

Reads R3.1's `selfInArc`; couples with the aggression band-push (aggressive
pushes for the back and accepts exposure; passive holds the safe front against
terrain). The attacker/defender lists are the two ends of the §6 hierarchy, not
separate systems.

---

## 5. Reaction latency — the skill knob that replaces turn-rate

`facingSettleMs` (already on the Humaniser Profile) is the single humanisation
dial for the whole positional game:

- **0 ms** = frame-perfect mouse-look tracking. In 1v1 the defender can never be
  out-clipped; behind comes only from CC / Shadowstep / distraction. (The
  "cheat-first" top of the ladder.)
- **> 0 ms** = a human re-orient delay; the larger it is, the more clip-through
  footwork and fast lateral juking win position. This is where difficulty tiers
  live — a weaker bot gets flanked, a stronger one holds facing.

It also *is* the cast-facing cost (§1): with instant mouse-look and a 180° gate,
the only time facing delays a cast is when the target is fully behind you and you
must flick to re-acquire — a `facingSettleMs`-sized delay, not a turn. No separate
cast-facing subsystem needed; fold it into the same latency clock next to
`specGateSec` when we get to casting.

---

## 6. The hierarchy of need — facing as a scarce resource (the value core)

**This is the heart of the subsystem.** Facing is ONE output; several needs bid
for it every tick, and the bot commits it to the highest-value bidder and accepts
the exposure the losers create. That accepted exposure — the back you turned to
someone, the arc you couldn't hold — *is* what the opponent plays against. The
existing `positionDeficit` (`pos`) term becomes the arbiter; each need is a bid.

**The competing bids (per bot, per tick):**

- **Offense-facing** — the 180° arc on my kill/cast target. A ranged DPS or caster
  *must* hold it to attack a healer, which turns some flank toward melee.
- **Heal/support-facing** — a healer's facing-required support on an ally in
  another direction commits facing there, opening its back (the rogue's invite).
- **Defense-facing** — put my most dangerous *attacker* in my 180° front so I can
  dodge/parry/block it (incoming-damage ↓) and deny its positionals (its
  Backstab). Rises in priority as offense is denied or as I take flank damage.
- **Heading** — where my feet are going (chase, kite, cover). Decoupled from
  facing by the Layer-A primitive: I can move one way and face another.

Aggression re-weights the bids (aggressive favours offense-facing and accepts
exposure; passive favours defense-facing and terrain). Difficulty degrades the
arbitration (a weaker bot mis-prioritises, re-faces late — §5 latency).

**Behind value (attacker side of the same coin):** being in the target's back arc
strips its avoidance (offense ↑) and enables positional builders; priced ~0 vs a
stunned target (avoidance already gone) and high vs a healthy attentive one.
Gap-closer-behind and CC-window-behind are the high-value routes to *earn* it.

**Terrain value (defender):** a hold with cover behind removes the back entirely —
the strongest defense-facing play, because it needs no facing commitment at all.
A melee term over the same cover map hide-nearest uses.

### Worked examples (what the arbitration must produce)

- **Warrior loses melee range on its target, rogue on its back (our bots fail
  this today — they just keep chasing, back open).** Offense-facing on the fleeing
  target now yields little (out of range); defense-facing on the rogue yields a
  lot (parry/dodge/block + deny Backstab). A skilled warrior therefore **strafes
  toward the target's direction while facing the rogue** (partial pursuit +
  defense at once — the decoupled primitive), and if the flank damage is bad
  enough, **switches target to the rogue** (a focus change the arbitration
  triggers). The heading (chase) and facing (defend) diverge — exactly Layer A.
- **Rogue in the chased position** does the mirror: it **strafes toward its
  intended heading while facing back** to land Shiv (slow) or Gouge (peel) on the
  chaser — self-peel without giving up its movement goal. Same primitive, offense
  facing backward while feet go forward.

Both examples are one mechanism: **movement heading and facing are independent,
and facing goes to whichever need wins the hierarchy.** The 1v1 "defender's
dilemma" from the first pass is just the degenerate two-bid case of this.

---

## 7. Difficulty knobs (Humaniser Profile, GATE 6)

"Cheat first, humanise later" lands precisely here:

- `facingSettleMs` — the headline knob (§5). Baseline small-but-nonzero for
  humanity; tiers scale it.
- `strafe` — a low-skill profile may *not* strafe (faces its heading, kites by
  backpedal, looks and plays worse); high-skill always strafes.
- (`turnRateCap` retained in the struct only to model the *lowest* tier —
  deliberate keyboard-turning — not used by default; default 0 = instant.)

Composes with `ccChainDepth`/`stratagemTier` and orthogonally with aggression.

---

## 8. Phased build + validation

Each phase is drill-validated (drill + read every line; static analysis is not
validation). Regression: the hide-nearest bench and the A1 orbit authority drill
must stay green — facing/strafe must add no reasserts or spline stutter.

1. **A — the primitive.** `MoveOrder` facing intent + Humaniser realisation
   (forward/strafe/backpedal speed selection, instant facing under
   `facingSettleMs`). *Validate:* a bot strafes to hold facing while moving
   laterally; backpedal legs run at 4.5; no facing stutter; orbit drill green.
2. **B — kite & melee-hold.** *Validate:* a caster strafe-kites while landing
   instants (M1); a melee holds in the target's back arc and strafes to keep it;
   movement clocks show 4.5/7.0 correctly.
3. **C — behind + self-defense.** *Validate:* rogue Shadowsteps behind into a
   builder; during a Cheap Shot the rogue walks behind and Backstabs deliberately;
   no orbit-burn vs an attentive un-CC'd 1v1 defender (falls to frontal filler); a
   warrior kited off its target strafe-faces the rogue on its back (and switches
   to it under heavy flank damage); a chased rogue strafe-peels while holding
   heading; defender prefers a terrain-backed hold.
4. **Team hierarchy + reaction-tuned footwork** — the full multi-bid arbitration
   (§6) with a healer/ranged whose offense/heal-facing exposes a flank — after
   the attacker side, with 2s.

### The skill ceiling — the acceptance target

The north star this subsystem is built to produce: **at the top ("cheat") tier,
our rogue locks down our priest and kills it 1v1 without the priest pressing a
single button — and does it *easily***. That is only possible when positioning
and the CC/kick clock interlock the way a real rogue plays it:

- **behind** for maximum damage during a **kick lockout** (school silenced →
  free Backstab window);
- **move to the front before the Kidney ends** to chain a **Gouge** as the stun
  drops — a *different* DR category, so the lockdown extends past stun DR;
- run the **kick cooldown** and **stun diminishing returns** as clocks — interleave
  Gouge/Blind so the caster never gets a cast off and the stuns don't waste into DR;
- **back behind for a Vanish → Garrote** — restealth and re-open with the silence.

This is the hierarchy of need (§6) executed at mastery: facing swings behind↔front
per the *tool the next beat needs*, on a moving body, against the CC clock. The
**movement primitive (A/B/C) is the enabling half**; the full chain also needs the
CC/DR/kick scheduling already on the backlog — the offensive-window scheduler (R6),
the DR calendar (R7), kick-timing, and Vanish-as-reopener (R20/R21). Movement makes
the positions reachable; those make the *sequence* correct. Both are required for
the acceptance test.

**Testing caveat — pace:** our drill priest has **no resilience** yet, so damage
lands far faster than real 90+ arena. The "no button pressed" kill is *easier*
here than live for that reason; it is the right ceiling to aim at, but the pace
(TTD/kill-window) is inflated — a reason team-level tuning (momentum, kill windows)
stays parked until resilience and the movement basics are in.

---

## 9. Open questions + proposed defaults (to agree)

- **`facingSettleMs` baseline** — proposed ~**150–250 ms** for the default tier
  (human-plausible), **0** for the top "cheat" tier. This is the number that
  decides how often clip-through beats tracking; drill it.
- **Backpedal vs strafe selection threshold** — proposed: strafe whenever the
  target can be kept in the 180° arc while moving (almost always); backpedal only
  for near-straight-away retreats where facing must stay dead-on.
- **Shadowstep/gap-closer-behind** — model as a kit role the engine actively uses
  to open a positional window (proposed yes; it is *the* rogue behind-tool).
- **Terrain-back for the defender** — phase C or later? Proposed: a light version
  in C (prefer cover-behind holds), full melee-cover scoring later.
- **Perception additions** — enemy current facing + "is it CC'd / committed to
  another target" (for rear-opportunity reads) + own gap-closer-behind readiness.

---

## 10. Interaction with what already exists

- **R3.1 `selfInArc`** — veto stays; C makes the back *reachable* by real means
  and A/B make a reached back *usable* (strafe to hold it).
- **Hide-nearest / band-hold** — unchanged in WHERE; B reshapes emission (strafe
  kite). Terrain-back defense reuses the cover map.
- **Aggression band-push** (deferred) — composes with C.
- **Momentum** (built, tuning parked) — unchanged.
- **Bot-movement smoothing** — stays disabled; this subsystem is precise-path, not
  smoothed.

---

## 11. Summary of the correction

First pass: *turn-rate cap keystone, orbit to the rear, cast-facing as a timed
turn.* Wrong — that is low-skill keyboard play. Correct model: **instant
mouse-look facing decoupled from movement; three real speeds (7.0 fwd/strafe, 4.5
back); avoidance is two-sided (behind strips theirs, front-arc keeps yours);
facing is one scarce output arbitrated by a HIERARCHY OF NEED (offense / heal /
defense / heading), and the exposure you accept is the game; behind is created by
Shadowstep, CC windows, clip-through footwork and distraction, and denied by
tracking, self-peel, target-switch and terrain; the skill knobs are reaction
latency AND the quality of that arbitration, not turn rate; casting only needs the
180° arc.** The keystone build is the decoupled-facing / direction-priced-movement
primitive (Layer A); the value core is the hierarchy of need (§6). This is the
subsystem that makes the bots read as players.

---

## 12. Sources

- Wowpedia/Warcraft-wiki *Movement* & *Speed* (run 7.0, walk 2.5, backpedal 64%).
- Core `baseMoveSpeed` (`Unit.cpp:79`) — MOVE_RUN 7.0, MOVE_RUN_BACK 4.5.
- TBC rogue arena guides (Wowhead/Warcraft Tavern/Skill-Capped): Mutilate/Backstab
  require behind → strafe to hold position; Shadowstep = 25y teleport behind;
  kiting/movement control as a core pillar.
- Arena movement discussion (XPOff/engadget): strafe = full speed, backpedal slow,
  mouse-turn over keyboard-turn, moonwalk is cosmetic.
- Core mechanics: `HasInArc(M_PI)` cast/positional gate; behind-avoidance
  (`Unit.cpp` 3030/3065/3394); `MovePoint(speed,orientation)` / `SetVelocity` /
  `SetFacing` / `MoveBackwards`.
