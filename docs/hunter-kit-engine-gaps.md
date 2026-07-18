# Hunter class pass — engine gaps (pass-back to the engine session)

Written 2026-07-18 while fleshing out the third full class kit
(`src/casting/kits/ArenaBotsKitHunter.cpp`, from
`docs/class-guides/wotlk-mm-hunter-gladiator-guide.md`). The warrior
stressed weapon damage and stances; the priest stressed ally targeting
and script spells; the hunter stresses **the geometry half of the
engine**: ranged auto-attack, range-band movement, ground objects
(traps), a second actor (the pet), directional mobility, and scripted
CC calendars. Each finding below is a thing the kit **cannot express**
or a layer **cannot deliver** today; the kit is written honestly
against them (hand conditions + comments referencing H-numbers).
Findings shared with earlier passes reference their W-/P-numbers rather
than repeating the evidence.

The class-defining pair was **H1 + H2 — both landed 2026-07-18** (engine
session, same-day pass; details rewritten below as resolved-with-
remainders). The hunter bot is no longer structurally a melee bot
holding a gun; everything else refines a class those two made possible.

Positive note for the engine session — this kit already *consumes* five
prior engine slices: W2 weapon-damage projection (every shot), W3-slice
HEALTHLESS (Kill Shot), W4 ignore-aura-state lifts, P4 power fields
(Viper targeting reads `powerPct`/`maxPower` straight off the tracks),
and P7 cast identity (`castTargetGuid` drives the Feign Death
cast-cancel; `castRemainMs` drives Silencing). The feedback loop is
working.

---

## Inventory (kit-audit pass, 2026-07-18)

Exhaustive per `docs/kit-audit-instruction.md`: **nothing missing
silently.** Every ability gets one fate — DECL (in the kit), EXCLUDED
(named + reason), BLOCKED (belongs in the kit, a layer can't deliver
it, references a finding). Auto Shot and melee auto are engine-owned
servos (H1), listed but not kit rows.

Sources: the hunter trainer on THIS core (`trainer` id 7, 172 spells →
59 distinct rank-1 heads), the MM talent actives, core racials, the
item lane, the pet actor, and the actual drill character Nethanial's
spellbook (guid 8172 — see watchlist). Names + rank-1 heads resolved
from `Spell.dbc` (field 136) and `spell_ranks` on this core; do not
trust wiki ids (Steady Shot is 56641, not 34120).

### Table A — the 59 trainer heads (diffs 1:1 against `trainer` id 7)

| Ability | id | Fate |
|---|---|---|
| Mend Pet | 136 | DECL |
| Dual Wield | 674 | EXCLUDED — passive proficiency |
| Disengage | 781 | DECL (aiming H5) |
| Eyes of the Beast | 1002 | EXCLUDED — pet-camera novelty |
| Hunter's Mark | 1130 | DECL |
| Beast Lore | 1462 | EXCLUDED — inspect utility |
| Track Beasts | 1494 | EXCLUDED — tracking toggle, no combat action |
| Mongoose Bite | 1495 | EXCLUDED — on-GCD dead-ring melee; Raptor Strike (on-next-swing, no GCD traded) is the chosen dump, guide §7.4 "don't trade globals in melee" |
| Freezing Trap | 1499 | DECL |
| Volley | 1510 | BLOCKED — ground-target (H11) |
| Scare Beast | 1513 | DECL |
| Flare | 1543 | BLOCKED — ground-target (H11) |
| Serpent Sting | 1978 | DECL |
| Multi-Shot | 2643 | DECL |
| Raptor Strike | 2973 | DECL |
| Wing Clip | 2974 | DECL |
| Viper Sting | 3034 | DECL |
| Scorpid Sting | 3043 | DECL |
| Arcane Shot | 3044 | DECL |
| Rapid Fire | 3045 | DECL |
| Parry | 3127 | EXCLUDED — passive proficiency |
| Black Arrow | 3674 | EXCLUDED — Survival talent, not in 0/58/13 |
| Concussive Shot | 5116 | DECL |
| Aspect of the Cheetah | 5118 | BLOCKED — needs no-incoming-damage projection (H13) |
| Feign Death | 5384 | DECL (sequence H12) |
| Eagle Eye | 6197 | EXCLUDED — remote-camera novelty |
| Mail | 8737 | EXCLUDED — passive armor proficiency |
| Aspect of the Pack | 13159 | EXCLUDED — group Cheetah, in-combat daze is self-harm |
| Aspect of the Beast | 13161 | EXCLUDED — untrackable/+melee AP, PvE |
| Aspect of the Monkey | 13163 | EXCLUDED — Dragonhawk supersedes (Hawk+Monkey) |
| Aspect of the Hawk | 13165 | DECL (fallback camp) |
| Immolation Trap | 13795 | EXCLUDED — fire-dmg trap, guide §7.2 skip |
| Frost Trap | 13809 | DECL |
| Explosive Trap | 13813 | EXCLUDED — fire-dmg trap, guide §7.2 skip |
| Deterrence | 19263 | DECL (forbids-attack H12) |
| Counterattack | 19306 | EXCLUDED — Survival talent (reactive on-parry) |
| Wyvern Sting | 19386 | EXCLUDED — Survival talent (sleep CC; the one real MM loss — add if a Survival build is drilled) |
| Aimed Shot | 19434 | DECL |
| Tranquilizing Shot | 19801 | DECL (purge value H6) |
| Track Demons | 19878 | EXCLUDED — tracking toggle |
| Track Dragonkin | 19879 | EXCLUDED — tracking toggle |
| Track Elementals | 19880 | EXCLUDED — tracking toggle |
| Track Giants | 19882 | EXCLUDED — tracking toggle |
| Track Humanoids | 19883 | EXCLUDED — tracking toggle (pre-match set feeds Improved Tracking +2% — a nicety, watchlist) |
| Track Undead | 19884 | EXCLUDED — tracking toggle |
| Track Hidden | 19885 | EXCLUDED — tracking toggle |
| Aspect of the Wild | 20043 | EXCLUDED — nature-resist aspect, no rotational role |
| Distracting Shot | 20736 | EXCLUDED — taunt-redirect, nil PvP value (guide §7.1) |
| Kill Command | 34026 | BLOCKED — pet damage, needs the pet actor (H3) |
| Aspect of the Viper | 34074 | DECL |
| Misdirection | 34477 | EXCLUDED — threat redirect, no meaningful arena threat |
| Snake Trap | 34600 | BLOCKED — trap-slot arbitration (H4); dispel-fodder situational |
| Master's Call | 53271 | DECL |
| Explosive Shot | 53301 | EXCLUDED — Survival talent, not in MM build |
| Kill Shot | 53351 | DECL |
| Steady Shot | 56641 | DECL |
| Freezing Arrow | 60192 | BLOCKED — launched trap = ground-target (H4/H11) |
| Aspect of the Dragonhawk | 61846 | DECL (doctrine camp) |
| Call Stabled Pet | 62757 | EXCLUDED — stable swap, OOC, single-pet drill |

### Table B — off-trainer inventory

| Ability | id | Fate |
|---|---|---|
| Silencing Shot | 34490 | DECL (MM talent; timing H10) |
| Chimera Shot | 53209 | DECL (MM talent; rider H7) |
| Scatter Shot | 19503 | DECL (MM talent) |
| Readiness | 23989 | DECL (MM talent; calendar H9) |
| Trueshot Aura | 19506 | DECL (MM talent; raid buff) |
| Call Pet | 883 | DECL (baseline) |
| Revive Pet | 982 | BLOCKED — 10s hardcast, ~unavailable in combat (H3) |
| Feed Pet | 6991 | EXCLUDED — happiness upkeep, OOC |
| Tame Beast | 1515 | EXCLUDED — pre-game acquisition |
| Dismiss Pet | 2641 | EXCLUDED — never in arena |
| Every Man for Himself | 59752 | DECL (Human racial — gladiator standard §4) |
| Shadowmeld / other-race racials | 58984… | EXCLUDED — non-Human; **but §4 flags Shadowmeld as a real glad tool** (free cast-cancel + pre-gate stealth). The actual drill bot Nethanial IS Night Elf → the EMFH decl is dark for him; add a Shadowmeld decl if a NElf hunter is the drill standard |
| Pet Web (spider) | 4197… | BLOCKED — the 8th CC track, needs the pet actor (H3) |
| Roar of Sacrifice | 53480 | BLOCKED — crit-immunity cooldown, pet actor (H3) |
| Bullheaded | 53490 | BLOCKED — pet trinket, pet actor (H3) |
| Pet Dash/Growl/Cower/Bite/Claw | — | BLOCKED — pet baseline, pet actor (H3) |
| PvP trinket (Medallion-class) | 42292… | BLOCKED — item-answer lane (N3, priest doc) |
| On-use trinkets / engineering actives | — | BLOCKED — item lane (N3) |
| Auto Shot | 75 | ENGINE-OWNED servo (H1 resolved) — not a kit row |
| Melee auto-attack | — | ENGINE-OWNED (brain swing loop) — not a kit row |

### Counts

**77 kit-relevant abilities = 32 DECL + 32 EXCLUDED + 13 BLOCKED.**
(Plus Auto Shot + melee auto = 2 engine-owned servos, not kit rows.)
Table A (trainer 59) = 25 DECL + 6 BLOCKED + 28 EXCLUDED = 59 ✓; the
32 DECLs match the kit's 32 decls exactly (Table A 25 + Table B 7).
`inventory == decls + excluded + blocked` — **the audit is closed:
zero unaccounted trainer rows.**

Derivation checked while auditing (a hand-mirror-of-derivable fact
would itself be a finding): **aspects are NOT engine Postures.**
`EffectKind::Posture` derives only from `SPELL_AURA_MOD_SHAPESHIFT`
(`ArenaBotsAbilityBook.cpp:103`); aspects apply stat auras → they read
as `Buff`, so the "doctrine camp = first Posture decl" / shapeshift-
form camp machinery never engages for them. Aspect camping is entirely
hand-driven (Dragonhawk→Hawk fallback), validated below against
Nethanial who lacks Dragonhawk. So aspect decl ORDER is cosmetic to
the engine — no camp bug from Viper preceding Hawk in the fold.

---

## H1 — RESOLVED 2026-07-18 (Auto Shot lives; the servo was unnecessary on our core)

Landed: the brain's KILL swing loop is class-aware
(`IsRangedAutoFighter` = hunter + ranged weapon). Ranged fighters latch
the victim without the melee charge (`Attack(focus, false)`), arm
`CURRENT_AUTOREPEAT_SPELL` (spell 75) toward the focus and re-aim it on
focus swaps, and hold facing through the shot arc with the run-18
`SetInFront` machinery. The tick record's `sw`/`swt` fields sample the
RANGED loop for these bots (0x1 = repeat armed, 0x4 = in band, timer =
shot timer).

**Core finding, corrected by run-20's AUTO-MISS telemetry**: the
moving exemption in `_UpdateAutoRepeatSpell` (Unit.cpp:4096) only
keeps the repeat ARMED — the per-shot `CheckCast` still refuses
`IsAutoRepeat()` while moving (Spell.cpp, `SPELL_FAILED_MOVING`). The
guide's stutter-step is real on our core after all, and landed as a
brain-side servo: when the shot timer is ready and the shot would land
(sight + range), plant via `StopMoving` — the shot fires within the
world tick, the next brain tick resumes the path (~50ms plant per
2-3s shot cycle), the move executor forgives the re-issue.

Remainders: ammo/weapon curation is drill-side (watchlist). KPI check
(§15.6, weapon-timer utilization >90% in band) reads from the ranged
`sw` bits (0x10 pinned ready = starving; 0x20 = LoS to focus).

## H2 — RESOLVED 2026-07-18 (band-hold chase + per-class reach in the threat models)

Landed, all three deliverables in v1 form:

1. **Band-hold in the kill-chase** (KITE objective deferred — the band
   lives inside KILL): ranged self approaches only to 25y, plants with
   hysteresis (resume 28y), keeps approaching while sight is broken,
   and legs 12y back out when the target closes through 10y. Chase
   styles stay a melee vocabulary.
2. **Per-enemy reach**: `UnitTrack.reachYd` by class id (hunter 35,
   caster classes 30, melee 5 — arithmetic unchanged for melee), fed
   into `WorldSnapshot::Foe.reachYd`. Consumers: engine
   `ThreatImminence` + CC stopped-dps + stay-window contact clocks;
   movement budget clock, hide-candidate scoring, and the budget
   export — all as a LoS-gated collapse (`RANGED_CONTACT_SEC` 0.5s)
   mirroring the A18 closer-window rule. This is the run-16 fix, both
   sides.
3. **Band pricing**: a ranged self's stay-window measures enemy entry
   into the 8y dead ring, not contact.

Remainders (open, small): transit/arc SAMPLES still price ranged
enemies via the sight term only, not as cutters (destination scoring
does — watch whether leg-level pricing is ever the binding gap);
book-derived reach refinement (class table is the model today); the
30-41y vs-caster band (v1 holds 25 against everyone); dead-ring
cause-tagging for the §15.1 KPI.

## H3 — no pet lane (a quarter of the class)

The guide runs the pet as a second bot (§7.5): Web is the eighth CC
track, Roar of Sacrifice cancels an enemy burst window, Bullheaded is
the pet's trinket, Master's Call needs service range, and a dead pet
deletes all of it. Today no layer knows pets exist:

- **Perception tracks players only** — pets are invisible to the
  threat model and the movement scorers (they are also the standing
  suspicion for the A1 reassert flags in runs 16-18: Carrion shoves
  bots off their splines and nothing can see him).
- No pet orders in `Directive`/`BotOrder`; the pet runs core/playerbot
  default AI (guide doctrine is passive-at-heel, sent in only for
  kill windows, Web deliveries, and Master's Call service — the
  default AI does roughly the opposite).
- No pet ability book: Web/RoS/Bullheaded/Dash have no decls, clocks,
  or value.

The kit ships only the player-side buttons (Master's Call, Mend Pet,
Call Pet, Scare Beast targeting enemy pets via live scan). The pet
lane is its own drill cycle, like the ally lane was — suggest pairing
it with the first hunter-vs-melee band drills, where RoS/Web decide
legs. Pet tracks in perception are the prerequisite for everything
else and independently fix a movement-bench irritant (A1 authority).

## H4 — traps are invisible ground state

Four separate holes, one object class:

1. **No perception of trap objects** — own armed trap (position, arm
   state, remaining lifetime) is unreadable, so one-trap-at-a-time
   arbitration in the kit is a cooldown proxy (`FrostTrap` yields
   while Freezing is off cooldown) and a Freezing dropped into an
   empty lane can be silently overwritten.
2. **No trap geometry in movement** — the §7.2 deliveries are all
   walks: scatter-trap (carry the trap to the disoriented healer),
   kite-trap (drop where the *pursuit path* goes — the A18 intercept
   prediction applied to a ground point), FD-trap. The kit can only
   express "victim already at my feet".
3. **Arm-time model** — ~1s on mid-Wrath cores but **verify against
   our core in the drill harness** before scripting timings (the
   guide's explicit caveat).
4. **The damage embargo channel** — trap-break discipline (no partner
   dot/pet auto inside 2s of a planned trap) is team-brain; the kit's
   own side (no trap onto a dotted victim, `FocusFireGuard`'s cc-hold,
   Multi-Shot's cc-splash guard) is done.

KPI (§15.4): mean effective trap hold; team-broken traps <2s counted
separately and driven to zero.

## H5 — Disengage is a directional leap the executor cannot aim

Disengage fires **backwards along facing**. Mid-kite the chaser is
behind us, so a naive press leaps *into* him; the kit therefore gates
on the threat being in our frontal arc, which mid-kite is rare — the
button is mostly dark until the executor learns the two-step: face the
threat (the run-18 `SetInFront` direct-orientation write works
mid-move), then leap. The landing point is projectable
(`Projection.selfPosAfter` / `EffectKind::Movement` already exist for
Charge); pricing wants the §7.3 rule: leap when
`enemy closers available == 0` (the kit reads `closerReadyInSec`
already) or `landing band ≥ working band` or the leap crosses our
Frost Trap. This is the anti-melee spine of the class — first
engine-slice candidate after H1/H2.

## H6 — the buff/debuff/purge value family is still missing (= W5, third class)

Now blocking three classes at once:

- **Aimed Shot's 50% healing debuff** is job #2 of the class (§1) and
  prices as plain weapon damage — the healDenial term W5 named is now
  needed by warrior MS *and* hunter Aimed, and drills already run
  against a live healer (Priestie).
- **Tranquilizing Shot** is W5's dispel-with-no-value-term on the
  offensive side (HoP > PW:S > Freedom > enrages priority is exactly
  the "which aura is worth a global" question). The kit fires on any
  purgeable aura — correct-ish, unranked.
- Scorpid's −hit, Hunter's Mark, Trueshot, aspects, Deterrence: all
  `Buff` kind, all zero.

## H7 — Chimera Shot's sting rider is a core script (P3 family)

W2 prices Chimera's 125% weapon damage, but the rider —
refresh-the-active-sting, **Viper: refund 60% of drained mana to us**
(the engine that wins attrition mirrors, §10.2), **Scorpid: 10s ranged
DISARM** (the seventh DR track and the scripted anti-melee defensive,
§12) — lives in the core's Chimera script. Same fix direction as
Penance: resolve the script fork at book build, per active-sting
state. Until then the disarm play and the drain-refund economics are
unplannable; the kit fires Chimera on cooldown (guide default) so the
cost is unpriced upside, not wrong behaviour.

## H8 — proc gates (= W3-full)

Improved Steady Shot (gate Aimed up to 2s behind the proc, §10.1.2),
Concussive Barrage (autos daze — a foe-side clock once H1 lands),
Rapid Recuperation (mana inside Rapid Fire windows). None modeled;
the kit fires Aimed on cooldown per the guide's default, so the loss
is efficiency, not correctness. Same shape as Overpower's TfB gate —
the oracle-refusal backoff nets whatever leaks.

## H9 — the CC calendar has no owner (§8/§11)

Seven mostly-independent DR tracks is the class identity, and the kit
can only be *locally* legal: each CC entry reads its own DR clock
(`QueryClocks.drLevelNow ≤ 1`, the ≥50%-duration rule). What nobody
owns yet:

- **Cross-track chains**: silencing → scatter → trap → concussive as a
  scheduled script (~18s of one-enemy-deletion using four tracks,
  §8), interleaved with partner CC on the fifth and sixth.
- **Readiness doubling** (§11): press only after both charges of the
  window's CC plan map onto legal DR. The kit's interim is a crude
  ≥3-signature-cooldowns-spent count.
- **Forcing-vs-landing pricing** (P12's answer clocks — landed): CC
  onto a live trinket priced as "forces trinket" only when a
  different-track follow-up is ready.
- The 18s per-category reset timers as a shared team calendar
  (`docs/arena-team-coordination.md`'s job; the hunter is its best
  client).

## H10 — interrupt timing: completion − ε

§9's rule change: fire Silencing at `completion − ε` so a cast that
cancels early costs us nothing and a cast that doesn't is silenced
100%. The legacy walk fires on `castingNow` immediately (fine against
current drill bots — they don't juke); the engine's interrupt term
plans on castingNow too. What's missing is a **hold-until-clock
emission** for interrupts — the B16 hold machinery exists for aura
gates; the interrupt flavour (hold while `castRemainMs > ε`) doesn't.
With it, "Silencing ready + LoS" becomes the §9 denial zone for
enemy healers, worth more than any single landed silence. School
choice (spend it on heal-school casts) reads `castSpellId` (P7 ✓)
but nothing looks up the school yet.

## H11 — ground-targeted casts unsupported

`CastOrder` is spell + unit guid; Flare and Volley need a destination.
Both omitted from the kit entirely (anti-rogue/anti-stealth tech).
Low priority until stealth opponents enter drills — but it is the
second consumer of ground-point casting after H4's trap geometry, so
worth designing them together (a `Position` on CastOrder).

## H12 — action-forbidding states and multi-step sequences

- **Deterrence** (5s: cannot attack, can move, must face the threat):
  the model doesn't know casts are forbidden during it — the engine
  will plan shots mid-Deterrence and eat oracle refusals at 1s
  backoff cadence for the duration. The facing mandate has machinery
  (`MoveOrder.facing`) but nothing drives it from an aura state.
- **Feign Death** consequences (dropped from enemy targets, combat
  drop) and the FD → *untargeted* → calm-trap-place sequence (§7.3
  job 2) is a 2-3 step plan with state between steps — beyond the
  beam's action vocabulary. The kit ships FD's cast-cancel (P7-driven,
  fires at completion − ε) and dead-ring-escape jobs only. FD has a
  resist chance: the executor's idempotent order loop re-plans
  naturally, but nothing *reads* the resist to re-prioritize.

## H13 — Aspect of the Cheetah needs a no-incoming-damage projection

Omitted from the kit: the daze-on-hit proc is catastrophic self-CC,
and the safe-use condition (`P(hit in next 2s) ≈ 0`, guide §7.3) needs
a projectile/incoming-damage model no layer has. Parked with the
P(hit) difficulty-layer family — same clock, other direction.

## H14 — sting exclusivity is invisible to the model

One sting per target is core-enforced (spell group); the kit guards it
by scanning own stings (`OwnStingOn`) before Serpent/Viper/Scorpid.
The model has no "exclusive slot" concept, so the engine path can plan
`[Serpent>Viper]` on one target — two casts, one surviving aura. Small
today (Viper targets are usually not the focus); becomes real when the
mana war matters. Cheap fix candidate: derive spell-group exclusivity
into `AbilitySpec` and treat a held slot as an aura gate on the other
stings.

---

## Suggested triage (my read; Mike decides)

- **Tier 1 — existential:** ~~H1 + H2~~ **landed 2026-07-18**; validate
  on the first hunter drill before anything below.
- **Tier 2 — the anti-melee spine:** H5 (Disengage aiming), H4 items
  1-2 (trap visibility + drop-on-path), H12's Deterrence gate.
- **Tier 3 — own drill cycle:** H3 (pet lane — pairs with perception
  pet tracks, which independently fix the A1 authority flags).
- **Tier 4 — with a healer opponent in the drill:** H6 (healDenial +
  purge terms — unblocks warrior MS too), H9 (calendar), H10, H7.
- Opportunistic: H8, H11, H13, H14.

## First-run watchlist (whoever builds first)

- **Conscript needs a ranged weapon** equipped (and ammo!) or every
  shot oracle-refuses `SPELL_FAILED_NO_AMMO`/equip errors — same
  drill-bot curation class as Benellis's missing MS rank.
- **The drill bot Nethanial (guid 8172) is a level-60 Night Elf** with
  a WotLK-era book — audited his `character_spell` directly. He KNOWS
  most of the kit (Aimed r6, Chimera, Silencing, Steady, Readiness,
  Trueshot, Deterrence, Disengage, Aspect Viper, Freezing r3) but is
  **MISSING four decl'd buttons: Scatter Shot, Kill Shot, Master's
  Call, Aspect of the Dragonhawk** — so the scatter→trap CC chain, the
  execute, the anti-root answer, and the ideal camp aspect are all
  dark on him. The kit's Hawk-fallback correctly covers the missing
  Dragonhawk (he has Aspect of the Hawk r6 — validated the fallback
  design). And he is Night Elf, so **the EMFH decl never fires for
  him** (his racial is Shadowmeld, not in the kit — see inventory).
  Curation before the first real drill: teach Scatter/Kill Shot/
  Master's Call/Dragonhawk, or accept the dark buttons and read the
  gaps as curation, not kit bugs. `no-focus`/`unknown`-style holds on
  those four are expected until curated.
- Steady Shot decl resolves from **56641** (rank-1 head on our core;
  34120 is rank 2) — a `MODEL-DIVERGE`-free zero-cast Steady is a
  rank-chain bug, not a policy hold.
- H1/H2 landed: expect the hunter to hold ~25y, kite legs when closed
  on, and shoot on the run (our core exempts Auto Shot from the moving
  interrupt). A hunter walking to melee or white-swinging air now IS a
  bug. Check the ranged `sw` bits: 0x1 absent = repeat never armed,
  0x10 stuck = timer ready but facing/range eating shots.
- Hide-side behaviour vs CASTER opponents will shift (reachYd 30 —
  candidates in a caster's sight now price as contact-now): watch the
  first mixed-team drill for over-hiding and re-tune
  RANGED_CONTACT_SEC if she hugs stone against low-threat casters.
- Traps: verify arm time on our core (H4.3) from the fight log the
  first time one lands.
- Aspect entries: watch for a Viper↔Dragonhawk metronome around the
  15%/35% hysteresis (the run-14 stance-metronome shape, aspect
  flavour — the two-threshold gap should prevent it; confirm).
- Scare Beast enumerates only via live scan; `no-beast` all match vs
  petless drill teams is correct.
