# TTK, Mitigation, and the Control-vs-Commit Decision — design

Status: **design-only** (nothing here is built). Companion to
`facing-and-positioning-design.md` and `positioning-and-aggression-design.md`;
this is the third pillar. Where the facing doc governs *where the body goes*
and the aggression doc governs *how hard we press*, this doc governs the
single strategic choice underneath both:

> **Can I kill this target inside the window I have — or do I control it,
> pool my short cooldowns and energy, and reset for a window when its
> defensives are down?**

Everything below exists to make that one decision honestly.

---

## 0. The failure that motivates it (rogue vs disc priest, 1v1)

Watched live: the rogue burned its Blind and its stealth opener *walking into
range*, then **broke its own Blind** with auto-attacks, leaving the priest
free to move and cast until Kidney Shot — which the priest then trinketed for
free. "Couldn't play worse if it pressed random buttons."

The correct line is not exotic. It is the textbook control opener:

1. **Sap** the priest, timed so **Weakened Soul lapses and the shield falls
   off during the Sap** — burn the defensive layer while they are locked out
   of combat.
2. **Cheap Shot** the now-shieldless, disabled priest → **Premeditation** on
   the approach → build to **5 combo points** (Premed makes 5 *guaranteed*, so
   we **pool energy** instead of entering the finisher starved).
3. **Kidney Shot.** Read the enemy trinket:
   - trinket **down** (a reopener) → **power through**: full burst inside the
     stun.
   - trinket **up** → **hedge**: hold **Blind** in reserve and re-CC the
     instant they trinket, keeping control and resetting.

Reading the code, *almost none of this is expressible today*, and the reasons
are all engine-side — the rogue writer cannot author around them:

- The beam (`EnumerateCands`) prices Blind as a raw `ROLE_CC` candidate the
  moment it is off cooldown, in range and DR-legal. The "only when dying" gate
  lives on the walk path the beam never consults → **Blind spent on sight, no
  reserve concept.**
- `UnitTrack` carries no enemy defensive auras and no enemy `ROLE_SURVIVAL`
  cooldown clock → **the shield, and every "power-through vs wait" input, is
  invisible.**
- `FoeTtdSec = hp / netDps` ignores absorb, DR and immunity → **the kill clock
  the whole decision rides on is wrong whenever a defensive is up or coming.**
- Nothing models the bot's own white swings breaking its own breakable CC →
  **"breaks its own Blind."**

---

## 1. Prior art (name it before inventing it)

This is not a novel problem; it is two well-worn ones stapled together.

- **Effective health (eHP).** Absorb and damage-reduction convert to
  *effective* HP: a 40%-DR target has `hp / 0.6` eHP; a shield adds its pool
  flat; an immunity is eHP → ∞ for its duration. Standard combat-sim maths.
  Our `SelfTtdSec` already does the flat-absorb half (B18); we have simply
  never built the *enemy* side or the DR/immunity half.
- **The TTK race.** "Can my kill clock beat their defensive/heal clock" is the
  classic burst-vs-attrition decision — fighting-game *when to commit*, MOBA
  *dive vs poke*, the "kill window." The answer is a comparison of two clocks,
  not a hp% threshold.
- **The defensive trade economy (the meta-objective).** The kill rarely comes
  from one clean window; it comes from *attrition of defensives*. Every point
  of pressure — real or merely threatened ("implied peril") — forces the enemy
  to spend a defensive. The whole game is trading **as many of their defensives
  as possible for as few (or as fast-replenishing) of your offensives as
  possible**, until they run out of answers before your next CC chain / burst
  comes back — and then someone simply *dies*. This means bursting into a
  bubble is **not always wrong**: if a cheap offensive forces an expensive
  defensive, the trade itself is the win, even with zero HP taken. The eHP/TTK
  clock decides *whether a kill is live right now*; the trade economy decides
  *whether committing is worth it even when a kill is not* — because it drains
  the pool that the eventual window is made of.
- **Cooldown baiting & option value.** High-level PvP is a loop of *force the
  defensive, then kill into the gap*. A long-cooldown counter (Blind vs a
  trinket) is worth more **held as the answer to their answer** than spent now
  — the real-options / "the threat is stronger than its execution" idea. We
  price CC by immediate `ccDenial` only; we have no reserve/option term.

The subsystem is: **build the enemy eHP/TTK model (Part A), then let two
clocks — my TTK and their next-defensive — pick a mode, and price my control
cooldowns by their option value in that mode (Part B), without breaking my own
control (Part C).**

---

## 2. Part A — the enemy mitigation model (feeds TTK)

The goal: `FoeTtdSec` tells the truth when a defensive is *up* or *imminent*,
and the decision layer can see *when* the next big mitigation lands.

### A1 — enemy defensive-cooldown clocks (perception)

The per-unit book scan at `Perception.cpp:205` already turns a foe's own
spellbook into hazard clocks (`closerReadyInSec`, `kickReadyInSec`,
`answerReadyInSec`) by role tag. It reads `ROLE_CLOSER | ROLE_INTERRUPT |
ROLE_ANSWER` and **skips `ROLE_SURVIVAL`**. Extend the same loop:

- add `defenseReadyInSec` — `min` over the unit's `ROLE_SURVIVAL` (and the
  mitigation slice of `ROLE_ANSWER`) buttons, by the identical cooldown/power
  read. Pain Suppression, Deterrence, Shield Wall, Divine Protection, Ice
  Block, Cloak of Shadows, Icebound Fortitude — all fall out of the scan the
  same way Death Grip and Pummel already do.
- this is the exact mirror of the P12 answer economy, one lane over: P12 =
  "when can he break my CC," this = "when can he blunt my kill."

No new perfect-info source — it is the same book read, one role mask wider.

### A2 — standing enemy defensive auras → mitigation (spec derivation + track)

W5 already derives effect-values off a spec at book-build (`healReductionPct`,
`snarePct`, `disarms` — `Ability.h:181`). Add the defensive family, derived the
same way from the aura effects of a `ROLE_SURVIVAL` spec:

- `absorbAmount` (SCHOOL_ABSORB) — PW:Shield, Sacred Shield, Ice Barrier.
- `damageReducedPct` (MOD_DAMAGE_PERCENT_TAKEN and school variants) — Pain
  Suppression −40%, Shield Wall, Divine Protection, Barkskin.
- `immuneSchoolMask` / `fullImmune` (SCHOOL_IMMUNITY, mechanic immunity) — Ice
  Block, Divine Shield, Cloak of Shadows (magic-only).
- `reshieldLockSec` — the **recast lockout** on an absorb (Weakened Soul, 15s).
  This is the decisive clock: an absorb shield lasts **30s** if unbroken but the
  lockout only **15s**, so a shield is *burnable* (break it inside the lockout →
  the target is exposed AND cannot re-bubble → a real kill window) or *sticky*
  (it outlives the lockout → a free, unkickable, instant re-buffer). "Stop
  feeding the bubble" is a trap without this clock: easing off a fresh shield
  just runs the lockout down for them. So the shield's value is a **timing**
  problem, priced against `reshieldLockSec` (B4), not a flat "don't hit the
  shield." Read as a specific debuff for now (PW:Shield's twin); the general
  "recast gated by a lockout debuff" concept generalises later.

Then read the **standing** instances of these on each foe into `UnitTrack`
(the observer already walks `GetAppliedAuras` for the self side; do it for
foes): `foeAbsorb`, `foeDrPct`, `foeImmuneSchoolMask`, and the remaining
duration of each so the snapshot can retire them.

Reuse note: this is also how `foeAbsorb` finally lets the *rogue* value "Sap to
strip the shield" — the input the whole opener was blocked on.

### A3 — effective-HP TTK (snapshot)

`WorldSnapshot::Foe` gains `absorb`, `drPct`, `immuneUntilSec`. `FoeTtdSec`
becomes an eHP clock instead of `hp / netDps`:

```
// immunity is a very high DR, NOT an infinite gate — see below.
drEff       = fullImmuneSec > 0 ? IMMUNE_DR : drPct   // IMMUNE_DR ~0.95, not 1.0
effIncoming = netDps * (1 - drEff)              // DR blunts the incoming
eHp         = hp + absorb                        // absorb is a flat pool above the bar
ttd         = eHp / max(effIncoming, ε)
```

**Immunity discounts the kill clock; it does not hard-gate it.** An earlier
draft made an immune target's TTK `BIG` (uncomputable) so the engine would
always flip to control. That is wrong for the trade economy (§1): an immunity
is the single most *expensive* defensive on the board, so **forcing it, or
bursting to make them pop it, is often the highest-value play** — you cannot
win a trade for a cooldown you never make them spend. A heavy discount
(`IMMUNE_DR ≈ 0.95`) keeps the target scored as "barely killable right now" so
the engine still *considers* pressure into it (and the forcing value in §3.B4
prices the trade), instead of treating it as a wall to hide from. The same
logic applies, softer, to a fresh shield or a live Pain Suppression: blunt the
kill clock, do not zero the will to pressure.

`Advance(dt)` retires `fullImmuneSec`, bleeds `absorb` before `hp` (the B18
pattern, now on the foe), and lets `drPct` expire on its own clock — exactly
the machinery `selfAbsorb`/`selfCcSec` already use. Beyond a window the
extrapolation is fiction (same `MARCH_LEAD_CAP` honesty rule).

### A4 — the fork: two clocks pick the mode

This is the payload — the decision the user named. Compare **my kill clock**
(`FoeTtdSec` on the focus, under A3's honest mitigation) against **their next
mitigation clock** (`defenseReadyInSec`, plus any imminent enemy heal the ally
lane/heal-curve already estimates). It is a **three-way** call, not a binary —
the trade economy (§1) is the middle mode that a naive "kill or hide" fork
misses:

- **Commit for the kill** — my TTK ≤ (their next big defensive lands) AND no
  fresh immunity/shield sits between me and the kill. Weight `killProgress`,
  spend burst and cooldowns, stop buying `ccDenial` I do not need. This is the
  `KILL_WINDOW` phase / high `aggression`.
- **Commit to force a trade** — no kill is live, but a *cheap* offensive (a
  builder, a partial burst, even the credible threat of one) forces an
  *expensive* defensive at a favorable exchange. Still aggressive — because the
  drained cooldown is what the eventual window is made of — but the target is
  their defensive pool, not their health bar. This is where "burst into the
  bubble" is *correct*: the value is the trade, priced in §3.B4, not the HP.
- **Control / play for time** — no kill and no favorable trade on offer: an
  active immunity to wait out, a heavy DR cooldown we would burn burst into for
  nothing, a *sticky* shield that will outlive its lockout. Weight `ccDenial`
  and `holdPayoff`, **pool** short cooldowns and energy (R16 `powerReserve`,
  extended in Part B), and reset for the window when their defensives are down.
  `TURTLE`/`NEUTRAL` with the *intent to re-commit*, not a panic — the liveness
  rule (survival scaled, never zeroed) still holds.

**A breakable absorb shield is NOT a control signal.** This is the subtle trap
(and the mistake A4's first cut made): easing off a fresh shield to "stop
feeding the bubble" just runs the Weakened Soul lockout down for the priest and
hands them a free re-buffer. The correct response to a *burnable* shield is to
**break it inside the lockout** — which the honest kill clock (§A3, absorb is
eHP and chipping it is credited progress) plus the default press already drive,
and which B4 prices as *positive forcing value*. So the A4 momentum ease fires
only on true walls — immunity and heavy transient DR — never on a shield the
kill clock says is burnable in time. A *sticky* shield (burn-time >
`reshieldLockSec`) is the one absorb case that reads as control: raw burn is
futile, so strip it (Sap re-opener) or reset — also B4, using the same clock.

The engine is not choosing between "kill" and "hide"; it is running the
**attrition ledger** — spend cheap/fast-replenishing offensives to force
expensive/slow defensives, and cash the accumulated depletion the moment the
kill clock finally wins. The trade mode is what keeps constant pressure on so
that window ever arrives.

The fork does not spawn a term. It moves the **aggression scalar** already
wired through the closed registry (`positioning-and-aggression-design.md`
Part 2), so this is a new *input* to `TeamPlay::Decide`'s momentum, not a new
axis: today momentum reads only hp/numbers edge; A4 adds "is the kill clock
actually winning the race against their mitigation." A shielded, trinket-up
priest at 90% and a naked, trinket-down priest at 90% are the same to momentum
today and must not be.

---

## 3. Part B — CC and short cooldowns as reservable resources

Part A tells us *which mode*. In **control mode** the question becomes: what is
a cooldown worth **held** versus **spent**? Today: only spent (immediate
`ccDenial`). That is the "wasted Blind."

### B1 — the reserve / option-value term

Price a long-cooldown control button net of the value of holding it as the
answer to a *predicted* enemy action:

- If the enemy has a break/defensive coming online inside the horizon
  (`answerReadyInSec` for their trinket, `defenseReadyInSec` for a bubble),
  the **option value** of a matching counter held in reserve is positive and
  scales with how likely that window is to matter (imminence × whether it is
  the counter to *their* counter).
- Spending the button now must clear that reserve, exactly as R16's
  `powerReserve` makes a discretionary energy spend clear the Kick money.
  Blind spent on the walk-in fails the reserve check (its whole value is
  answering the trinket that is still up); Blind spent *in response to* the
  trinket firing passes (the reserve is now moot — the thing it guarded
  against just happened).

This completes the P12 story: P12 prices *landing* a CC (forcing vs landing
vs the enemy break clock); B1 prices *withholding* the counter to that break.

### B2 — the trinket-hedge (canonical instance)

The Kidney-Shot hedge is B1 + A1 in one line, no special case: with the
priest's trinket **up** (`answerReadyInSec ≈ 0`, `hasItemBreak`), Blind's
reserve value is high → the engine holds it. The instant the trinket fires (the
KS breaks, foe no longer `ccd`, `answerReadyInSec` jumps to ~120s), the reserve
collapses and Blind becomes the top `ccDenial` play on the now-free target →
re-CC and reset. With the trinket **down**, Blind's reserve value is ~0 → the
engine is free to commit the burst instead. The behavior the user described
emerges from the two clocks; it is not scripted.

### B3 — pool-vs-spend in control mode

Control mode (A4) raises the pooling floor: short cooldowns (Kidney at low CP,
Gouge, energy) are *held* to feed the next window rather than dribbled out.
This is R16's reserve concept, but its size is now mode-dependent — deep in
control, pool hard; in the kill window, the reserve → 0 and everything is for
sale. One knob, driven by A4.

### B4 — the forcing trade (offense priced by the defensive it forces)

The trade economy (§1) needs offensive pressure to carry value *even when it
takes no HP*, whenever it forces a defensive at a favorable exchange. This is
the offensive twin of P12's forcing-CC pricing (P12 already prices a CC that
*baits* an enemy break below a landing CC but never to zero — the liveness
rule): here a burst/builder that will make the target pop an immunity, a
shield, or Pain Suppression earns a **forcing credit** equal to a fraction of
the *drained defensive's* worth (its cooldown length × how much survival it
denies us later), minus the *replenish cost* of the offensive spent.

The exchange rate is the whole point:

- cheap offensive (fast-CD or free) forcing an expensive defensive (long-CD
  immunity/bubble) → large positive credit → commit the trade.
- expensive offensive (our own long-CD burst) forcing a cheap defensive → net
  negative → decline; that is control mode holding fire.

`defenseReadyInSec` (A1) supplies "how long the forced cooldown stays gone,"
and the eHP model (A3) supplies "how survivable they become while it is up,"
so the credit is computed from clocks the model already carries — no new
perception. Accumulated forcing credits are, literally, the attrition ledger:
the engine cashes them when A3's kill clock finally wins the race.

### B4a — the shield / Weakened-Soul economy (the rogue-vs-disc worked example)

The absorb shield is not a "don't hit it" wall; it is a **timing** problem, and
the two clocks the foundation carries — `shieldExpirySec` (how long the bubble
rides, up to 30s) and `reshieldLockSec` (Weakened Soul, 15s, during which they
cannot re-bubble) — are its whole economy. Two regimes:

**In control (the opener).** The drill priest is exploitably dumb: she waits for
the shield to EXPIRE rather than refreshing early. So the play is to make the
pre-combat shield fall off *while she is disabled and cannot act*: Sap (or a
double-Sap to extend the hold) times the CC so `shieldExpirySec` elapses inside
it, then Cheap Shot lands on a NAKED target — the full 4s stun is unmitigated
real HP. Every second afterward that she is kept from refreshing chunks more
real HP before the next ~1k barrier. And the moment she IS forced to re-bubble,
`reshieldLockSec` starts: now the correct move flips to **burst through**,
because she cannot replace it for 15s. This is how a three-shield-cast kill
collapses to one. The pricing:
  - Sap's value spikes when `shieldExpirySec` is short enough to elapse inside
    the CC (the shield dies for free during a hold you were paying for anyway).
  - damage into a shield that will break inside `reshieldLockSec` earns the
    break-in-the-lockout forcing credit (above) — the "wasted" `amt=0` is the
    price of opening the exposed window, not waste.

**Not in control.** `reshieldLockSec` becomes a *strike clock*. Shield already
down, 2s left on Weakened Soul → do NOT dump; **pool to the counter** (build
CP, pool energy), then land the hard stun (Kidney) AS the debuff expires, so the
stun bridges the reshield window. Two seconds of lockout + ~5s of stun become
one continuous unmitigated window, entered with a full resource bar. The
pricing: a finisher-stun's value is a CURVE on `reshieldLockSec` with the target
UNSHIELDED — low while the lockout has time to run (stunning early wastes the
bridge), peaking as it approaches zero. Because the engine re-decides every
tick, this curve *is* the schedule — no literal cast-scheduler primitive
needed; "pool now, stun at the counter" emerges from pricing, exactly as the
builder-before-finisher ordering does.

**Scope boundary — whose clock, whose CC (do NOT over-genericise).** Everything
here is written on the KILL TARGET's own clocks, and the reshield-denial is a
CC on the kill target. That holds only when the refresher IS the target — the
priest shielding *herself*. Kill her PARTNER and the absorb/`reshieldLockSec`
sit on the partner while the *priest* is the refresher: "deny the refresh" flips
from *stun the target* to *stun the priest*, timed to the partner's lockout —
the classic cross-target healer-lockdown. That is team-brain material and may
not genericise cleanly; if class-vs-class matchup strategy needs its own files
rather than one generic pricing, that is an accepted outcome (Mike's call).
The generic same-unit path (this section) stands regardless; the cross-target
case is explicitly out of its scope and flagged for the team layer.

**The tension to resolve when wiring this:** regime 1 says *burst a fresh shield
now* (break it inside its lockout); regime 2 says *don't blow the stun early —
time it to the expiry*. They are not in conflict once separated by state: regime
1 is "shield UP, breakable inside its lockout → press through"; regime 2 is
"shield DOWN, Weakened Soul still running → pool and bridge." The shield's
presence/absence selects the regime; the two clocks price within each. This is
the value work to design against real drill numbers before it is wired — the
foundation clocks are plumbed and logged (`def{... exp lock ...}`) so the
schedule can be read before it is priced.

---

## 4. Part C — don't break your own control

Control mode is worthless if we break our own hold. Two pieces:

### C1 — own-swing self-break model

The R14 embargo (`DecisionEngine.cpp:394`) stops a *planned spell* from
breaking a breakable CC within one line, but models nothing about the bot's own
**white swings**. Standing in melee auto-attacking a Blind/Sap/Gouge breaks it
next swing. The engine must know: a breakable CC I land is only worth its full
duration if my autos are *not* landing on that target — otherwise price it at
one swing-timer of value (near zero).

### C2 — attack-suppression as an order

When the plan is "hold this target in breakable CC" (control mode, a Sap/Blind
meant to burn a clock), the bot must **stop auto-attacking that target** — an
explicit "sheath / hold fire" order alongside the move order, the melee mirror
of the caster's plant. Without it C1 just refuses to ever land the useful CC;
with it, the control line is actually holdable.

C is small and contained but belongs here: it is the difference between "CC to
play for time" being a real option and being a trap.

---

## 5. How it composes with what exists

- **Aggression scalar / momentum** (`positioning-and-aggression-design.md`) —
  A4 is a *new input* to momentum, not a new dial. The mode it selects is
  expressed entirely through the existing `aggression ∈ [-1,+1]` re-weighting
  of the closed registry.
- **P12 answer economy / N3 trinket** — A1's `defenseReadyInSec` is the
  survival-side twin of `answerReadyInSec`; B1/B2 reuse both clocks directly.
- **R14 breakable-CC embargo** — C1 is its missing white-swing half.
- **R16 pooling** — B3 makes the reserve size mode-dependent; same mechanism.
- **W5 effect-value derivation** — A2 adds the defensive family beside the
  offensive one, same book-build pass.
- **B18 self-absorb / eHP** — A3 is the same eHP maths, applied to foes.

No new term enters the closed registry. The whole subsystem is: **new
perception inputs (A1/A2) → an honest kill clock (A3) → a mode via two-clock
comparison (A4) → mode-scaled pricing of held vs spent cooldowns (B) → not
breaking the hold the mode chose (C).**

---

## 6. Build order (proposed, for review)

1. **A1 + A2 + A3** — the mitigation model and honest eHP TTK. Keystone;
   nothing downstream is honest without it, and it is reusable for every class
   (all of them want to see enemy shields/immunities/DR). Ships value on its
   own: the rogue can finally value "Sap the shield," and every kit stops
   bursting into bubbles.
2. **A4** — wire the two-clock mode into momentum. Small once A exists; turns
   the model into a decision.
3. **B1 + B2 + B3** — the reserve/option term. Kills the wasted Blind and makes
   the trinket-hedge emergent.
4. **C1 + C2** — self-break + hold-fire. Cheapest; makes control-mode CC
   actually holdable.

Each stage is drill-validatable against the rogue-vs-disc fight, and each is
independently useful, so the order can flex to whatever the next drill exposes.

---

## 7. Acceptance

- With the priest's trinket **down**, the rogue opens Sap (shield stripped) →
  Cheap Shot → Premed → 5-CP Kidney → burst, and **kills the priest without a
  button pressed** — the user's stated bar.
- With the trinket **up**, the rogue runs the same opener but **holds Blind**,
  re-CCs on the trinket, and resets — no burst wasted into a mitigated window.
- Faced with a fresh Pain Suppression / shield / Ice Block, the engine
  **switches to control-and-pool** instead of powering through a window it
  cannot win — and re-commits when the defensive clock runs out.
- The rogue never breaks its own Blind/Sap with autos.
