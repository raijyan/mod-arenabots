# Perception substrate & opening-phase movement — design note

**Status: design-only, not yet implemented.** Captured 2026-07-20. Sparked by
two live findings: (1) a stealthed rogue that always walks a straight line to
20y and holds "like a lemon" is trivially countered, and (2) our disc priest
runs to mid to shield even though it *knows* it faces one or two stealthies —
i.e. it stands in the open to get opened on. Both are the same missing idea:
**the bots do not value position and exposure.** This note defines that value
pair, the per-observer perception substrate it reads, and the stochastic
positioning layer that spends it — then applies all three to the opening phase
across three escalating tests.

North star (the real matchup we are building toward): **feral + rogue vs disc +
rogue.** As two invisible DPS our opening objective is not "run at the healer"
— it is *find the enemy rogue and Sap/Pounce them out of stealth first*, then
collapse control on the disc. Everything below is the machinery that makes that
possible.

Extends: [`positioning-and-aggression-design.md`](positioning-and-aggression-design.md)
(the effective-range stand-off contract + passive↔aggressive axis) and the
pillar / hide-nearest work ([`handoff-hide-nearest.md`](handoff-hide-nearest.md),
[`test-hide-nearest.md`](test-hide-nearest.md)), which already proved we can do
LoS-and-cover scoring at speed.

---

## The two values: position and exposure

Everything spatial reduces to two dual quantities. Every candidate position a
bot could move to is scored on both.

- **Position** — *can I do my job from here?* Distance/vector to the kill
  target, to my ally, to cover, to the objective. Good position = able to
  execute my role when the window comes: in Sap/Pounce range as the opener
  lands; in heal + LoS range of my ally; able to reach a pillar before the
  charge.

- **Exposure** — *can they do their job to me from here?* Two sub-components:
  - **Detection exposure** (matters most while stealthed / on offense): am I
    inside an enemy's stealth-detection region? For a stealthed opener, staying
    unseen *is* the game. Modelled honestly through the core's own
    `CanSeeOrDetect` (per-observer), expressed as a **gradient toward the
    detection boundary**, not just the binary — "3 yards from being seen" is
    worse position than "20 yards from being seen".
  - **Threat exposure** (matters most on defense): am I within an enemy's
    *effective offensive reach* **and** their line of sight? Standing in the
    open, in Sap/Pounce/charge range of an arc I cannot watch, is maximum
    exposure — this is precisely the priest-runs-to-mid mistake. The reach
    radius is the `EffectiveOffensiveRange` quantity from the positioning
    note; here it is read from the *enemy's* book as *my* exposure radius.

Position and exposure are duals: **position = "can I act", exposure = "can I be
acted upon".** Offense weights position up and tolerates exposure to close;
defense weights exposure down and sacrifices position to stay safe. The
passive↔aggressive scalar (positioning note, Part 2) is exactly the knob that
trades between them.

---

## Layer 0 — the per-observer visible view (the substrate)

Today `Perception` is a **shared world model** (`Refresh(Map, Roster)` builds
one `UnitTrack` table) and `RayLoS(a, b)` is a generic point-to-point query.
Per-observer visibility (`CanSeeOrDetect`) and LoS are re-derived ad-hoc at each
use site. `UnitTrack` already carries ~80% of what we need: `pos`, velocity
(`vx/vy`), `runSpeed`, `reachYd`, cc/cast clocks, `closerReady`, `stealthed`.

**The gap Mike named:** *"the engine should expose the distance, velocity,
vector, and LoS of all enemies and players to all bots that they can see."*
That is a **per-agent sensory view** over the shared model — the classic
world-interfacing / blackboard split (Millington, *AI for Games*: one truth
model, one *filter* per agent). We build it once per tick per bot and every
scorer reads it, instead of re-querying LoS everywhere.

```
struct VisibleUnit                 // one per unit THIS bot can see
{
    ObjectGuid guid; TeamId team;
    float    distToMe;             // scalar range
    Position pos; float vx, vy;    // vector + velocity (lead-intercept ready)
    float    facing;               // their orientation → am I behind them / in their arc
    bool     losToMe;              // RayLoS(me, them), resolved ONCE this tick
    float    reachYd;              // their effective offensive reach = my exposure radius
    float    detectRangeVsMe;      // range at which they'd detect my stealth (0 if N/A)
    // threat clocks carried through: closerReady, cast*, ccd*
};

struct VisibleView                 // per bot, rebuilt each perception refresh
{
    std::vector<VisibleUnit> units;      // ONLY what this bot CanSeeOrDetect
    // (future) suspected/last-known set for units that dropped out of sight
};
```

Design rules:
- **The honest-stealth boundary lives here.** A unit the bot cannot
  `CanSeeOrDetect` is simply absent from `units` (never reactable) — the same
  rule we already enforce for `enemy.stealthed`, promoted to the view edge so
  it is impossible to violate downstream.
- **All bots, all visible units** — not the drill pair. The team logic
  (Phase 3) and the healer logic (Phase 2) read the same view the rogue does.
- **Resolve-once.** LoS and visibility are computed at view-build time; scorers
  that sample dozens of candidate positions must not each fire fresh `RayLoS`
  per unit. (Candidate-vs-world LoS is a separate, bounded query — see L1.)

This layer is the enabling piece; the two below are pure consumers of it.

---

## Layers 1–2 — stochastic tactical positioning (the "sane but random" engine)

**Domain / prior art.** "Sane but random" opening movement is *stochastic
tactical positioning under an adversary*. A deterministic approach path is a
pure strategy, and pure strategies are exploitable — game theory's answer is a
**mixed strategy**. The implementation vocabulary:

- **EQS (Environment Query System)** — the Unreal pattern. Generate candidate
  positions, score each by weighted tests, then **sample from the top-K instead
  of taking the argmax.** That one change *is* sane-but-random: top-K = sane,
  sampled = unpredictable. This is our main tool.
- **Steering "wander"** (Reynolds) — bounded random perturbation of a heading;
  the cheap degenerate case of the same idea.
- **Influence / detection maps** — represent the enemy's detection region as a
  scalar field; score positions by how far they stay out of it while still
  progressing. Our `detectRangeVsMe` is the field source.

**L1 — candidate generation.** Each decision, emit a small set of candidate
destinations: a ring at the bot's one-tick-reachable radius, plus a few biased
toward the objective bearing and toward cover. Pre-filter to *tactically valid*
(never a point that walks into detection, into a wall, or directly away from the
objective) — randomness must only ever choose *among good options*, never make a
bad one.

**L1 — scoring.** For candidate `p`:

```
score(p) =  w_pos * PositionValue(p)     // progress toward being able to do my job
          - w_exp * ExposureValue(p)     // detection + threat exposure at p (from L0)
          + w_cov * CoverValue(p)        // LoS-denial from threats (generalised pillar tech)
          + w_var * NoveltyValue(p)      // anti-readability (see below)
```

- `NoveltyValue` is the direct answer to "straight down the line is easy to
  counter": penalise continuing the exact prior bearing / the geometrically
  obvious path; reward arc variation *within* the valid set. This is what makes
  the same bot draw different paths across games without ever drawing a *bad*
  one.
- The weights are phase- and role-scaled (offense vs defense flips w_pos↔w_exp)
  and ride the passive↔aggressive scalar.

**L2 — selection.** Softmax / weighted sample over the top-K by score, seeded
per-bot-per-match. **Randomness discipline:** `urand` / `frand` from
[`Random.h`](../../../src/common/Utilities/Random.h) only — never `std::rand`
or `<random>` (project rule). Different bots draw different paths; the same bot
varies across matches; neither ever leaves the sane set.

The band-hold, the standoff-with-sight scorer, and the Shadowstep-vs-foot choice
all collapse into this one query. "In Shadowstep range → teleport" stops being a
hardwired reflex (the every-game "teleports behind you → NANI") and becomes one
more scored, sampled option — used *sometimes*, which is what makes it a threat
instead of a tell.

---

## Difficulty injection (Mike): skill = accuracy of the position/exposure estimate

The two-value model gives a difficulty axis that is more *human* than the
perception/reaction gates (the "cheating bots @ 11" perfect-info + per-play
pct-gate knobs). A less skilled agent is not slower — it **misjudges position
and exposure**, and misjudged spots are exactly what a good opponent punishes.

Implementation shape: perturb the *inputs* to the score, not the argmax.
Corrupt the agent's read of `ExposureValue` / `PositionValue` (noise scaled by
an inverse-skill factor) so a weak agent genuinely *believes* a bad plant is
fine, then commits to it. The bad plant then reads as a real, exploitable
mistake:

- Planting where it eats a **swap** (in the enemy team's collapse range with no
  peel/cover), or where it is **easy to CC** (open arc, no LoS-break to juke).
- Standing where it is **hard to safely heal** (no LoS to the ally, or in the
  open so every heal is kickable/interruptible).
- Leaving the enemy an **easy dodge / escape**: did the mage plant its sheep so
  the enemy healer only has to move **1 yard** to break LoS and dodge it?
- **Role-blindness across units:** trying to sheep the enemy healer while the
  enemy rogue is sitting in kick range of the cast — a skilled read prices the
  *other* enemy's interrupt exposure into the position; a weak one does not.

Because the error is in the *estimate*, the same scorer, weights, and sampler
drive every skill tier — only the input noise changes. High skill = clean
read, tight top-K; low skill = noisy read, occasionally a genuinely bad but
*committed* plant. (Ties to the passive↔aggressive scalar: temperament and
skill are separate dials — an aggressive *weak* agent overcommits to exposed
spots, an aggressive *strong* one takes calculated exposure.)

---

## The opening phase, in three tests

Delivery roadmap. Each test adds one building block and is validated live before
the next.

### Test 1 — Rogue: timed, non-direct Sap approach (offense)

The interception primitive ([`ArenaBotsKinematics.h`](../src/movement/ArenaBotsKinematics.h))
already answers *when* to arrive (close-time vs the shield clock). This test adds
*how to get there*: an EQS approach that

- arrives at Sap range **as the window opens** (not ASAP — position valued
  against the clock, not the distance),
- stays outside the priest's `detectRangeVsMe` until commit (exposure
  dominates until the last moment),
- and **does not walk the lane** (`NoveltyValue`), using cover on the way.

Emergent shape: a curved, cover-using, just-in-time approach — replacing today's
"sit at 20y, then straight-line in". First concrete goal: run this with
Shadowstep gated *off* so we are exercising the foot-approach and Sap timing,
not the teleport.

### Test 2 — Healer: sane opening position (defense)

The disc priest *knows* it faces one or two stealthies (roster is visible at the
gate). Running to mid to shield is standing in the open to be opened on. The
same scorer, defensive weighting:

- **exposure dominates** — minimise threat-exposure: hug cover / a wall so no
  unseen Sap→open can come from an arc it cannot watch; do not stand in the
  arena's centre;
- keep LoS + heal range to the ally (position floor);
- accept worse "central" position to buy safety.

This is the *dual* of Test 1 — identical values, opposite sign on the
exposure/position trade. Two opening-phase building blocks (offense-position and
defense-exposure) in place after this.

### Test 3 — Team sweep (feral + rogue)

Two stealthed DPS moving as a pair (Mike will play a stealthed feral druid to
observe the rogue). The team objective adds two coupling constraints plus a
search:

- **Spacing (min-separation):** stay far enough apart that a single AoE — the
  disc's, a mage's, or a hunter's Flare/Trap — cannot pull *both* out of
  stealth at once.
- **Coordination (max-useful-separation):** stay close enough that a coordinated
  opener lands in the same window (both arrive on the target near-
  simultaneously).
- **The sweep = counter-stealth search.** The real objective as two invisible
  DPS is to **locate the enemy stealth DPS (their rogue) and Sap/Pounce them out
  of stealth first**, then collapse on the disc. So the opening game is *search
  under partial observability* (area coverage): sweep the likely-hiding
  positions — cover, pillars, the spots *we* would hide — while managing our own
  exposure, resolving a "suspected enemy position" belief as we go.

Start Test 3 with the spacing + coordination formation (cheap, reads straight off
L0's ally + enemy entries), then layer the search belief on top. The counter-
stealth belief set is the natural home for the L0 "suspected / last-known" units
that fall out of sight.

---

## How it connects to what exists

- **Pillar / hide-nearest** — proof the LoS + cover scoring runs at speed; `CoverValue` is its generalisation into the EQS score.
- **Interception primitive** (`ArenaBotsKinematics.h`) — the *timing* half of Test 1; EQS is the *path* half.
- **Positioning & aggression note** — `EffectiveOffensiveRange` feeds `ExposureValue`'s threat radius (enemy reach = my exposure); the passive↔aggressive scalar re-weights `w_exp` vs `w_pos`.
- **Honest-stealth `CanSeeOrDetect` gate** — promoted from a use-site check to the L0 view boundary, so it cannot be violated downstream.
- **`urand`/`frand`** — the only randomness source (project rule).

## Open questions for redline

1. **First-cut scope:** build the full L0 visible-view now (pays off for every
   later movement system — the stated end goal), or just enough detection-aware
   sampling to make Test 1's approach non-readable and defer the general
   substrate? (Leaning L0-first: Tests 2 and 3 both need it anyway.)
2. **Candidate density vs cost:** how many sample points per decision, at what
   refresh rate, before LoS raycasts hurt the tick. The resolve-once rule and a
   modest ring (8–16 points) should keep it cheap, but it wants a budget.
3. **`NoveltyValue` memory:** per-bot heading history length — how many prior
   bearings to penalise before variation reads as *erratic* rather than
   *unpredictable*.
4. **Detection model fidelity:** is `CanSeeOrDetect` (binary, honest) enough as
   a gradient source via distance-to-boundary, or do we want the underlying
   stealth-level-vs-detection arithmetic exposed for a smoother field?
