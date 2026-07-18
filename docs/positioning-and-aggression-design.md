# Positioning contract & the passive–aggressive axis — design note

**Status: design-only, not yet implemented.** Captured 2026-07-18 so the
detail isn't lost; we pick it up later. Two coupled parts:

1. **The effective-range stand-off contract** — replace the hardcoded
   kiting band (and the `ClassReachYd` threat table) with a value derived
   from the bot's own spellbook.
2. **The passive↔aggressive axis** — a temperament scalar that re-weights
   scoring for per-bot variety, ramps with team momentum to *press the
   advantage*, and (tying back to Part 1) modulates the stand-off band.

Both were sparked by the M1 caster-kite work: hardcoding 25y for the hold
band is a weak contract, and "how far do I want to stand" is really a
personality question as much as a geometry one.

---

## Part 1 — The effective-range stand-off contract

### The weak contract today

- `RANGED_HOLD_RANGE = 25` (+ `RESUME 28`, `KITE_TRIGGER 10`) are magic
  numbers in `ArenaBotsMovePlanner.cpp`. `ClassReachYd` (hunter 35 /
  casters 30 / melee 5, `ArenaBotsPerception.cpp`) is the same weakness on
  the threat-model side.
- **It is wrong even for the class it was built for.** A Hawk-Eye hunter
  ranges **41y** (35 base + 6 talent). Holding at 25 throws away *16
  yards* of safety and parks him inside charge/CC range for no benefit.
- **The mage is too close too.** Frostbolt is 30y; holding at 25 gives up
  ~3y of the margin that keeps him out of danger.
- **It cannot track the spellbook.** Hawk Eye, Enlightened Judgements
  (+30y on Judgement), Glyph of Hammer of Justice (+5y) — talent/glyph
  range mods are per-character. A constant can't see them. **PA5** (pass
  the caster to `GetMaxRange`) just made `spec.maxRangeYd` talent-accurate,
  so the data to derive from now exists.

### Domain framing / prior art

This is **kiting stand-off / preferred-engagement-range selection**. The
canonical rule across RTS unit micro and MOBA bot AI: *hold at your own
attack range minus a buffer, and retreat when the target closes it.* The
distance is always derived from the weapon/spell, never hardcoded. The
heavyweight general form is a **threat-field / EQS position query** —
sample candidate points, score each by "target stays in my range" **minus**
"enemy threat covers this point." The 1-D band-hold is the cheap special
case of that query; it is also the same problem as the **standoff-with-
sight scorer** already open on the board (the hunter pillar-game project).

### The contract

**Effective offensive range is a per-bot derived quantity, not a table.**

```
EffectiveOffensiveRange(bot) = max( spec.maxRangeYd )
                               over hostile DAMAGE abilities in bot's book
```

(PA5-accurate, so Hawk Eye's hunter reads a true 41.) Then:

- `holdRange   = effectiveRange − MARGIN`      (hug your own ceiling)
- `resumeRange = effectiveRange − smallMargin` (re-approach only when the
  target has nearly walked out of your range)
- the inner **kite trigger** stays the danger bound (enemy too close).

This does **both** things the critique asks for, for free:

- **Maximizes the damage window** — you sit at the far edge where your
  nuke still lands.
- **Out-ranges every enemy tool shorter than your ceiling** — the hunter's
  41y ceiling drops him into the 30–41 "safe donut" outside a mage's
  sheep; the mage's 30y ceiling puts him as far as he can be and still
  connect. This is **emergent**, not an explicit "out-range the CC" term:
  farther is strictly better for a ranged bot, and your ceiling is the
  farthest you can be and still deal damage. Explicit enemy-CC reasoning
  only changes the answer in cases you can't reach anyway (a range mirror),
  where "be as far as possible" is still correct.

### The symmetric half — enemy reach

`ClassReachYd` prices a 41y hunter as a 35y threat, so our bots misjudge
that same donut from the *receiving* side. Fix it symmetrically: **derive
an enemy's threat radius from *their* book's max hostile range** (the enemy-
book scan already runs for the answer clocks — the hook exists). Then both
sides stop being constants: *my* stand-off derives from my ceiling, *their*
danger radius from theirs.

### Nuances to bank

- **Band from the threat, range to the focus.** In 1v1 these collapse
  (target = danger). In 2s/3s they diverge: keep the *focus* inside your
  range (so your nuke lands) while keeping the *most-dangerous melee* at ≥
  your safe radius — a two-constraint problem the 1-D band can't fully
  honor. This is the pull into the EQS/threat-field scorer (same project as
  W9's second hostile lane and the hunter standoff work). Ship the derived-
  ceiling band first; note this as the reason we'll eventually need the
  scorer.
- **Damage-range vs control-range tension.** Your ceiling is your *damage*
  range. Shorter control tools (Wing Clip, Counterspell 30, Frost Nova 0)
  are used opportunistically, not as a reason to hold closer. Frost Nova
  being a melee PBAoE is a panic tool, not a hold anchor.
- **Margins.** Hysteresis + juke tolerance. Radial approach changes range
  more than lateral juke; the margin covers the latter. The kite trigger
  can derive from the enemy's effective melee/closer reach.

### Implementation sketch (when picked up)

- Add `EffectiveOffensiveRange(Player*)` (book max hostile-damage range;
  hunter fallback to the ranged-weapon range for Auto Shot).
- Replace `RANGED_HOLD_RANGE/RESUME` with the per-bot derived hold/resume
  in the band-hold branch of `PlanChase`.
- Replace `ClassReachYd` with the enemy-book derive feeding
  `UnitTrack.reachYd` / `Foe.reachYd`.
- Keep the dead-ring / kite trigger; optionally derive the inner bound from
  enemy reach.
- Self-contained; strictly improves the hunter *and* the mage; the right
  foundation under the standoff-with-sight scorer.

---

## Part 2 — The passive↔aggressive axis

### The idea

A tunable scale from **passive** to **aggressive** that changes ability
scoring. Uses:

- **Per-bot variety.** Set bots along the scale so a roster isn't uniform —
  one plays it safe, another hunts.
- **Momentum / press the advantage.** When a team begins to tip the
  balance, the team AI ramps aggression to close the round out instead of
  letting it reset. This is the clean formulation of the earlier stalemate-
  resolver "coin-flip skill ramp": we ramp *aggression*, not raw skill.
- **Positioning (ties to Part 1).** A passive bot plays safely at maximum
  range; an aggressive one pushes closer to trap opponents and deny escape
  room.

### Domain framing / prior art

- **Utility-AI temperament / personality**: a scalar that biases utility-
  consideration weights (Dave Mark, *Behavioral Mathematics for Game AI*).
  Formally it is **risk-seeking vs risk-averse utility shaping** —
  aggressive weights the upside (kill potential) and discounts the downside
  (own risk); passive inverts it.
- **Aggression/caution knob** in RTS/MOBA bots: shifts the engage/disengage
  threshold along one dial.
- **Momentum / "press the advantage"**: dynamic aggression scaling with
  perceived win-probability — kin to dynamic difficulty adjustment and the
  game-theoretic "when ahead, press and simplify; when behind, take
  variance."

### How it maps onto our engine

**Crucial constraint: the term registry stays closed.** The engine already
scores each candidate as `Weighted()` over the fixed ~10-term registry.
Aggression is **one scalar `a`** that *re-weights existing terms* — it never
spawns a new term:

- **Aggressive** → ↑ kill value, ccDenial / CC-forcing, pressure & utility;
  ↓ `selfSurvival`, `powerReserve`, safe-move bias.
- **Passive** → the inverse (survival, reserve, safe positioning up; commit
  down).

So `a` maps to a small set of per-term weight multipliers, applied inside
`Weighted()`. **Bounded envelope, liveness preserved:** the survival weight
is scaled, never zeroed — an aggressive bot *commits*, it does not suicide
(same liveness discipline as P12's "forcing CC is discounted, never
vetoed").

### Positioning coupling (ties Part 1)

Aggression modulates the stand-off band directly:

```
holdRange = EffectiveOffensiveRange(bot) − MARGIN − a · PUSH_DEPTH
```

- **Passive** hugs the ceiling: maximum range, extra margin, safe.
- **Aggressive** pushes *inward* toward the opponent to cut escape angles
  and pin against terrain, accepting the added risk — a mage that sits at
  ~20y instead of ~28y to deny the juke lane.

In the eventual EQS scorer, `a` is the weight on the zoning / deny-escape
value versus the bot's own safe-radius term — the same trade, one layer up.

### Baseline + momentum (per-bot AND per-team)

```
effectiveAggression = baselineTemperament (per-bot, static — roster variety)
                    + momentum            (per-team, dynamic — from advantage)
```

- **Advantage signal ("tipping the balance").** Aggregate team TTD
  differential + kills + CC/cooldown-state edge + numbers advantage. Needs
  **hysteresis** so it doesn't oscillate at the crossover.
- **Behaviour.** Ahead → momentum ramps aggression → bots push in, commit
  cooldowns, cut escapes → the round closes (the anti-stalemate goal).
  Optional (open question): down-ramp to turtle, or take a variance play,
  when behind.

Per-bot baselines enable **team asymmetry** (a cautious healer alongside an
aggressive kill-target); the momentum component is shared across the team.

### Architecture / where it lives

Natural fit for the **difficulty / personality layer** and the
`FilterPerception` / `FilterOrders` seams already designed. The scalar is
owned there and read by:

- the engine's `Weighted()` (term re-weighting),
- `MovePlanner` (the band push),
- `TeamPlay` (updates the momentum component from the advantage signal).

### Cautions

- Closed term registry; bounded weight envelope; survival never zeroed
  (no suicide).
- Momentum needs a **stable advantage metric + hysteresis**.
- **Observability**: log the current aggression (baseline + momentum) so a
  drill can explain *why* a bot pushed (`aggression=0.8 (base 0.3 + momentum
  0.5)`), the same way ORACLE-MISS / CC-PASS make the scorer legible.

### Open questions for when we pick this up

- The exact per-term weight-multiplier mapping (needs tuning against drills).
- The precise advantage metric and its hysteresis band.
- Relationship to the difficulty "skill" caps (`ccChainDepth`,
  `stratagemTier`): is aggression **orthogonal** to skill, or a facet of the
  same profile? (Leaning orthogonal — a low-skill bot can still be
  aggressive; they compose.)
- Does momentum ever down-ramp (turtle / variance when behind), or only
  press when ahead?
