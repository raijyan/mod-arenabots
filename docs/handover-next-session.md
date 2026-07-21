# Handover — next (post-sleep) session

Written in the small hours of 2026-07-19 (raids ran past midnight, no sleep yet —
so "tomorrow" here means the next clean session after Mike sleeps). Stated goal:
**both teams flagged aggressive, rogue 1v1 priest to test full toolsets.**

---

## 0. Read this first — tomorrow's plan has a build dependency

"Flag both teams aggressive" is **not a switch to flip — it does not exist yet.**

- There is **no aggression / passive / temperament / momentum concept anywhere in
  the code.** The design is written (`positioning-and-aggression-design.md`, marked
  *"design-only, not yet implemented"*) but nothing is built.
- `TeamPlay::Decide` is a **16-line no-op stub** — the entire team layer (GATE 5:
  focus-calling, phase machine, DR calendar, momentum) is empty. So aggression has
  no home to live in yet, and no team-level "press the advantage" exists.

So if aggressive-teams is the goal, **step 1 tomorrow is building the aggression
scalar** (see §2). It's a well-scoped first build — a single scalar `a` that
re-weights the existing closed score registry, no new terms. Design is ready to
implement.

**Drill-harness caveat for the 1v1:** the drill currently assigns `runner → HIDE`
(flee) and `chaser → KILL`. A symmetric aggressive rogue-vs-priest duel (both
fighting to win, not one running) needs both bots on an aggressive KILL/PRESSURE
objective — either register both as chasers or add a symmetric-duel drill mode.
Worth sorting before the toolset test, or the priest will just try to kite.

---

## 1. Where we are — today's wins (all committed, base is green)

Everything below is docker-built and validated live this session:

- `3ad9f0e` **Honest stealth** — bots no longer see through stealth (per-observer
  `CanSeeOrDetect` gate in `BuildSnapshot`). **Aspect exclusive-group guard** now
  honours SpellSpecific (killed the Hawk↔Viper ping-pong).
- `525d182` **Hunter LoS deadlock** — kite now requires sight; no more 12s jiggle
  at the kite radius trying to peek a pillar.
- `4590740` **Fight-log telemetry** — per-tick `stealth`/`combat`/`pow` + `AURA`
  gain/lose events. This is what turned three fights of wrong guesses into a
  one-log root cause. Use it.
- `859afc0` **Stealth opener restored** — decide every tick while stealthed →
  Premeditation fires at range, Cheap Shot fires the instant range+LoS align.
  Validated: Premed→Cheap Shot chain live.
- `790b855` **Channels are kickable** — perception now reads the channelled slot;
  a foe's cast-state transition is a decide edge → Penance gets kicked on the
  first tick. Applies to rogue Kick + hunter Silencing Shot.

**Directly relevant to tomorrow's rogue-1v1-priest:** the rogue's stealth opener
and channel-kick both work now, so her opener → Kick-the-Penance loop should be
testable. The one thing that will still hamper her full toolset is **R2/R3.1
rear-arc** (below) — she can't reliably get behind for Backstab/Ambush.

---

## 2. Backlog — Team AI / Planning (the big one; all design-only)

`TeamPlay::Decide` is empty. Everything here is unbuilt. `arenabrain-design.md §4c`
says "re-express on the clean base; do not port the old code."

- **Aggression / passive axis** *(design ready — likely tomorrow's first build)* —
  single scalar `a` re-weighting the closed registry: aggressive ↑kill/ccDenial/
  pressure, ↓selfSurvival/powerReserve; passive inverts. Sub-parts:
  - Per-bot **baseline temperament** (roster variety).
  - **Momentum / press-the-advantage** — per-team dynamic ramp when ahead (ramps
    *aggression*, not skill; the reformulated anti-stalemate idea).
  - **Advantage signal** — team-TTD differential + kills + CC/cooldown edge +
    numbers, **with hysteresis**. Exact metric is an open question.
  - **Band coupling**: `holdRange = EffectiveOffensiveRange − MARGIN − a·PUSH_DEPTH`
    (needs §3's effective-range contract to be real for the clean version).
  - **Observability**: log `aggression=0.8 (base 0.3 + momentum 0.5)`.
  - Open questions: orthogonal to difficulty skill-caps (leaning yes); does
    momentum ever down-ramp (turtle when behind) or only press when ahead.
- **Phase machine** — GATES→OPENER→NEUTRAL→KILL_WINDOW→TURTLE→RESET (`MatchPhase`
  enum exists; `Decide` does nothing with it).
- **Focus selection / target-calling** with immunity vetoes.
- **DR calendar / DR-aware CC assignment** *(= rogue R7 / hunter H9)* — cross-target
  chains, fear-lane contract, incap budget, `ccDrSchool` unwritten, 18s team reset.
- **Interrupt-token rotation** — cross-bot kick assignment (so two kickers don't
  both burn on the same cast).
- **Observed-only enemy cooldown ledger** — perception-side enemy CD tracking that
  the team layer reads.
- **Second hostile lane (W9 / N4)** — `Directive.ccAssignment` never read, so no
  "CC the healer while killing the target." Grouped with the threat-field scorer.

---

## 3. Backlog — Movement

- **R2 / R3.1 rear-arc** *(Tier 1, rogue-existential, relevant to tomorrow)* — no
  movement objective puts the rogue behind a facing target, and the engine still
  proposes frontal Backstab instead of vetoing it (falls back to Hemorrhage). This
  is Mike's deferred "movement session." Cheapest high-value lever = R3.1 (consume
  the positional bits so frontal positionals are vetoed).
- **Effective-range / standoff contract** *(design-only, Part 1)* —
  `EffectiveOffensiveRange(Player*)` = max hostile-damage range from the book
  (reads a Hawk-Eye hunter's true 41y); replace the hardcoded `RANGED_HOLD_RANGE=25
  / RESUME=28 / KITE_TRIGGER=10` and the `ClassReachYd` table with derived values;
  symmetric enemy-reach derive. Foundation under the scorer below.
- **Standoff-with-sight / EQS threat-field scorer** *(design-only, the pillar game)*
  — sample candidate points, score "target stays in my range" minus "enemy threat
  covers this point." The 1-D band-hold is the cheap special case. Needed because
  the **band-from-threat vs range-to-focus** two-constraint problem (keep focus in
  nuke range AND most-dangerous melee at ≥ safe radius) can't be honoured by 1-D.
- **Transit-exposure term** *(gate 4, not built)* — score journeys not just
  destinations (path segments in an enemy charge/intercept window with LoS,
  weighted by live cooldowns). Until this exists, "cut off vs 3 chasers" is expected.
- **Hide-nearest gate 3** *(partially built)* — HIDE/KILL branches + hide-ring
  scoring exist; the per-tick perception / RayOccupiable / CoverData / FightLog
  wiring is the open work (`handoff-hide-nearest.md`).
- **M1 strafe** *(low urgency)* — `MoveOrder.facing` unwritten, so instants don't
  fire while repositioning. Band-hold kite itself already landed.
- Bot movement smoothing is **deliberately disabled** (corrupts arena precision) —
  don't re-enable without Mike asking.

---

## 4. Backlog — Rogue (her own to-do list)

Landed already: stealth hold, R13 combo-point model (both halves), R18 family,
stealth opener, channel-kick. Open:

- **R2 / R3.1** rear-arc — see §3 (Tier 1, existential).
- **R3.2** — `EquippedItemClass` (dagger req) not derived; sword rogue's builders
  refused unexplained.
- **R3.3** — `ONLY_STEALTHED` (Sap) + Sap's target-out-of-combat rule not derived;
  engine will blind-plan Sap in combat.
- **R5** *(load-bearing)* — item lane invisible: own PvP trinket, enemy trinket/CD
  visibility, bandage channel-recovery. *(= shared N3.)*
- **R6** — offensive window scheduler (Vanish/Dance/Prep multi-tick plans) has no
  owner; includes R6.a predictive pre-empt of instant AoE CC (Psychic Scream).
- **R7** — CC/DR calendar *(= team-AI §2)*.
- **R8** — no poison reasoning (Wound healDenial, Shiv snare value, matchup select);
  wants a real in-combat item-use lane.
- **R13 remainder** — **kit-side:** gate Sinister Strike off when daggers equipped
  (writer's job, correctly not touched — it's the non-dagger fallback). R13.3
  CP-on-focus-as-snapshot-field (swap forfeits points) is engine-side.
- **R14** *(Tier 2, cheap)* — no breakable-CC damage embargo; beam plans damage
  into its own Blind/Gouge.
- **R16.2** *(Tier 2)* — energy pooling/reserve is walk-only; beam has no reserve
  policy for interrupt/peel.
- **R17** *(low)* — builder choice is raw-damage-only, can't see Hemo's debuff
  *(= W5 family)*.
- **R18 remainder** — contextual silence value (Garrote silence ~0 vs non-caster);
  decision-forcing trinket-trap bonus *(ties R7)*.
- **R20 / R20.a / R21 / R22** — reactive-dodge (no "hostile missile in flight"
  signal), Vanish-as-opener-denial, Rupture-as-anti-restealth, between-tick
  Vanish-reopener. All need R6/R16/perception-intent work.
- **`MAX_ENABLES=4` cap** — five specs want the stealth enabler edge; Premeditation
  silently gets none. Harmless today.

---

## 5. Backlog — Mage (lots, as expected)

Kit exists; these are mostly engine gaps. Mage is unbuilt-heavy because of kiting +
CC + proc management.

- **M1** strafe *(low)* — see §3.
- **M2** shatter co-timing / "ghost charge" — no primitive to co-time an instant to
  a hard cast's release *(shares N5 scheduled-cast)*.
- **M3** Cold Snap cooldown-reset edge missing (derives as value-less Buff).
- **M4** *(Tier 3)* — no "Frozen" target-aura mask gate + no FoF/Brain-Freeze
  proc-consumption model (Deep Freeze / shatter is hand-only today).
- **M5** — offensive self-buffs (Icy Veins, Mirror Image, Invisibility) price zero
  in combat *(= W5 family)*.
- Shared it now consumes: **R10/H11** ground-target (Blizzard, pet Freeze) —
  *Tier 1*; **H3** pet lane (Water Elemental Freeze 33395) — *Tier 1*; **W9** second
  lane (off-focus sheep) — *Tier 2*; **P5** Spellsteal has no
  `STEAL_BENEFICIAL_BUFF` mapping (invisible); **P8** enemy school-lockout stub;
  **R14** breakable-CC embargo (mage flavour — must exclude freeze/root); **R7/H9**
  DR calendar; **N3** item/Mana Gem lane.

---

## 6. Backlog — Hunter

Landed: H1 Auto Shot servo, H2 band-hold. Open:

- **H3** *(Tier 3)* pet lane — a quarter of the class: pets invisible to perception,
  no pet orders, no pet ability book.
- **H4** *(Tier 2)* traps invisible — no perception of trap objects, no trap geometry
  in movement.
- **H5** *(Tier 2, anti-melee spine)* Disengage — directional backward leap the
  executor can't aim; needs face-then-leap.
- **H6** *(Tier 4)* buff/debuff/purge value family — Aimed Shot 50% heal debuff,
  Tranq Shot dispel, aspects, Deterrence all price zero *(= W5)*.
- **H7** Chimera sting rider (core script fork); **H8** proc gates; **H12**
  Deterrence action-forbidding + FD→trap multi-step; **H13** Cheetah daze-avoid;
  **H14** sting exclusivity (same class of bug as the aspect fix — derive
  spell-group exclusivity; cheap).
- Shared: **H9** DR calendar *(= R7)*, **H10** interrupt timing *(= R12)*, **H11**
  ground-target *(= R10)*.

---

## 7. Backlog — Warrior / Priest / Paladin (the other kits)

Guide-complete kits; these are the open engine gaps.

**Warrior:** W5 (value-term family — *Tier 1 headline, unblocks a lot*), W6
(equipment-swap: Shield Wall/Block dark), W3-remainder (CasterAuraState derive),
W9/W10/W11/W12 (Shattering Throw needs pierces-immunity bit), W7 (legacy
lost-control gate).

**Priest:** P5 (dispel value + surface), P6 (aura-lifecycle/ICD clocks — Rapture),
P8-remainder (school-lockout model), P9 (glyph-conditioned gates — Pain Suppression),
P10 (Inner Focus binding primitive), P11 (fake-cast action class), P12-remainder
(answer-economy plan forks), **N1-N5** (ally-lane beyond Heal/Absorb, save-under-CC
composite, item answers, layered answer clock, scheduled-cast primitive).

**Paladin:** PA1 (Beacon splash — *Tier 1*), PA2 (mutual-lock CD lookahead +
Forbearance mirror), PA6 (damage-redirection two-bar coupling), PA7 (cancel-aura
action class), PA8 (aura/seal exclusive groups — same family as the aspect fix), PA9
(Aura Mastery kick-gate-lift), PA10 (anti-synergy buff self-cost — BoP disables melee
partner), plus shared P8/P11/N1-N5. **P8 school-lockout is existential** for a
one-school class.

---

## 8. High-leverage shared primitives (fix once, unblock many)

These recur across nearly every kit. Prioritise by breadth:

| Primitive | Unblocks | Note |
|---|---|---|
| **W5 value-term family** (Buff/debuff/purge/snare/disarm/self-buff pricing) | W5, H6, M5, R17, P-buffs, PA10 | Biggest single lever; also fixes save-under-CC (N2) |
| **N3 item lane** (own + enemy trinkets/on-use) | R5, N3×4, mage Mana Gem, hunter | Load-bearing for answer economy |
| **N5 scheduled-cast** ("arm at T-minus-X") | P11, M2, PA, R6, SwDeathBreak, predictive ward | Underlies fake-casts + co-timing |
| **R7/H9 DR calendar** (team-brain CC ledger) | rogue, hunter, mage, all | Lives in TeamPlay (§2) |
| **P8 school-lockout model** | priest, paladin (existential), mage | Own + enemy lockout clocks |
| **Ground-target `CastOrder.Position`** | R10, H11, mage Blizzard, Flare/Volley/Distract, pet Freeze | Small, wide |
| **R11 class/role on tracks** | 3 consumers, cheap | Healer/caster/DPS proxies |
| **W9/N4 second hostile lane** | warrior, mage, priest, all | CC healer while killing target |

---

## 9. Open questions / watch-items

- **Honest-stealth vs detection:** in fight-4-1784426110 the priest SW:P'd the
  rogue at ~3.5y. That is *correct* — stealth detection legitimately reveals a rogue
  that close (`CanSeeOrDetect`), so the opener window is genuinely tight. Not a bug.
  Just know the rogue's stealth will break at close range against a priest.
- **The 4-CP Kidney** Mike flagged is likely combo-point-gen RNG in her current
  setup, not an engine miss — worth a glance but not a finding yet.
- **Rogue drill gear:** confirm she's 80 + daggers + poisons for the full-toolset
  test, or half her kit won't enumerate.
- **Regression benches** (`tools/regression_casting.py`, `regression_hide_nearest.py`)
  parse OLD-engine logs — they can't validate runtime changes. Real validation is
  the drill + reading every bench line.

---

## 10. Suggested sequence for tomorrow

1. **Build the aggression scalar** (§2) — it's the gate to the stated goal and it's
   design-ready. Start with per-bot baseline temperament + the `Weighted()` re-weight;
   momentum/advantage-signal can follow.
2. **Sort the drill symmetry** so a rogue-vs-priest duel is both-aggressive, not
   runner-flees.
3. **Run the rogue-1v1-priest toolset test.** Expect: stealth opener → Kick the
   Penance → CC chain. The gap you'll hit is **R2/R3.1 rear-arc** (Backstab from the
   front) — that's the natural next fix and it doubles as Mike's movement session.
4. Then pick from §8 (shared primitives) by breadth — **W5** is the highest-leverage
   single build.
