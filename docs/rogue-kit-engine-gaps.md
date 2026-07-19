# Rogue class pass — engine gaps (pass-back to the engine session)

Written 2026-07-18 while fleshing out the fourth full class kit
(`src/casting/kits/ArenaBotsKitRogue.cpp`, from
`docs/class-guides/wotlk-sub-rogue-gladiator-guide.md`). The warrior
stressed weapon damage and stances; the priest stressed ally targeting
and script spells; the hunter stressed ranged geometry. The rogue
stresses **the tempo half of the engine**: stealth as a controlled
resource, positional attacks, combo points, the item lane (poisons and
trinkets), and multi-window scheduling. Each finding below is a thing
the kit **cannot express** or a layer **cannot deliver** today; the
kit is written honestly against them (hand conditions + comments
referencing R-numbers). Findings shared with earlier passes reference
their W-/P-/H-/N-numbers rather than repeating the evidence.

**Open items only** (resolved sections live in git history — R1
swing-loop stealth hold + R3.1 positional model bits landed a4c2dfb;
R15 OOC stealth camp landed with W5). Drills run the ENGINE path, so
decls and the model are the live surface; kit hand conditions only
run at depth 0. W5-run proof: stealth camps + re-stealths work (four
stealths, no auto-attack break), warmup buffs fire on util value
(`[trinket > prep:Stealth > opener]`), and the kill chain lands
(`[8643>11300]` Kidney → Eviscerate), zero MODEL-DIVERGE. Stealth and
Shadow Dance are shapeshift forms, so the B1 stance gate covers opener
legality with no new machinery.

Posture-order gotcha for the mage/druid passes (was R15's kit half):
the engine's doctrine-posture camp is the FIRST Posture-kind spec in
book order, and forms (Shadow Dance, and likely Ice Block / druid
forms) derive as Posture kind — order the camp posture first, or it
never fires. Stealth leads the rogue decls for exactly this.

---

## Inventory — every level-80 rogue ability, one fate each

Sources: rogue trainer list (world DB `trainer_spell`, TrainerId 9/10 —
32 rank-1 heads), Katalina's live spellbook (drill char, guid 8175,
collapsed to rank-1 heads via `spell_ranks`), Human racials, the
Poisons skill, and the guide's ability ledger. Rank-1 heads verified
against this core's `Spell.dbc` (parsed for names) and `spell_ranks`.
The 2026-07-18 audit pass caught one silent miss: **Every Man for
Himself was absent** — now DECL'd (the priest/hunter/warrior kits all
carry it; the rogue's own item PvP trinket stays BLOCKED under R5).

**DECL — in the kit (27):**

| Ability | id | Role in kit |
|---|---|---|
| Stealth | 1784 | posture (leads decls — doctrine camp, R15) |
| Cheap Shot | 1833 | opener stun |
| Garrote | 703 | caster opener (silence) |
| Ambush | 8676 | damage opener / Dance filler |
| Sap | 6770 | pre-fight / stealth-hunt incap |
| Premeditation | 14183 | CP on the way in |
| Backstab | 53 | main builder (behind) |
| Hemorrhage | 16511 | frontal fallback builder |
| Sinister Strike | 1752 | fallback builder (non-dagger/levelling) |
| Eviscerate | 2098 | main finisher / execute |
| Kidney Shot | 408 | window stun / premier peel |
| Kick | 1766 | interrupt |
| Gouge | 1776 | cast-stop / melee-eater (facing, model-gated) |
| Blind | 2094 | priciest peel rung (fear DR) |
| Dismantle | 51722 | disarm the melee window |
| Shadowstep | 36554 | reach the kill target |
| Shadow Dance | 51713 | the kill window |
| Tricks of the Trade | 57934 | +15% partner (DPS mate) |
| Shiv | 5938 | re-snare (dry without poisons — R8) |
| Deadly Throw | 26679 | ranged finisher-snare on runners |
| Fan of Knives | 51723 | stealth-breaker (PBAoE, true threat only) |
| Vanish | 1856 | defensive drop-targeting |
| Cloak of Shadows | 31224 | magic-wipe (enables Vanish) |
| Evasion | 5277 | anti-melee dodge window |
| Sprint | 2983 | chased gap-maker |
| Preparation | 14185 | reset (spend-before-Prep audit) |
| Every Man for Himself | 59752 | racial trinket (dying-in-CC) — **added this pass** |

**BLOCKED — belongs in the kit, a layer can't deliver it (6, all decl-less):**

| Ability | id(s) | Finding |
|---|---|---|
| Instant Poison | 8679 | R8 — item enchant lane (no weapon-poison action) |
| Deadly Poison | 2823 | R8 |
| Wound Poison | 13218 | R8 — the class's Mortal Strike (−50% healing) |
| Crippling Poison | 3408 | R8 — the snare engine (Shiv is dry without it) |
| Mind-numbing Poison | 5761 | R8 — the anti-caster OH swap (§2) |
| Anesthetic Poison | 26785 | R8 — dispel-on-hit; niche |
| Distract | 1725 | R10 — ground-target cast, no `Position` on CastOrder |
| PvP trinket (item) | 42292 | R5 — item lane (EMFH covers Humans only) |
| First Aid / bandages | (item) | R5/R8 — item + no channel-recovery action (guide §2 values it) |

(Poisons are one finding, R8, six spell rows — listed individually so
the trainer diff finds zero unaccounted; the fate is the same.)

**EXCLUDED — off-spec / off-doctrine / non-combat, with reason:**

- *Situational finishers/buffs (off-doctrine for burst Sub):*
  Rupture 1943 (anti-restealth/plate long-game; blocks OUR restealth,
  worse than Evis — returns with an enemy-stealther drill), Slice and
  Dice 5171 (throughput buff, long-attrition only), Expose Armor 8647
  (armor-debuff finisher, competes with Evis), Feint 1966 (threat drop;
  no arena value without Glyph of Feint).
- *Off-spec talent actives (Katalina carries them; not in the 18/0/53
  build):* Mutilate 1329, Cold Blood 14177, Hunger for Blood 51662,
  Envenom 32645 (all Assassination), Adrenaline Rush 13750, Blade
  Flurry 13877, Killing Spree 51690 (all Combat), Ghostly Strike 14278
  (off-build Sub talent).
- *No arena use:* Pick Pocket 921, Pick Lock 1804, Detect Traps 2836,
  Disarm Trap 1842 (ground trap-object; no object perception + marginal).
- *Passives (not pressable):* Dual Wield 674, Parry 3127, Safe Fall
  1860, The Human Spirit 20598, Diplomacy 20599, Mace Spec 20864, Sword
  Spec 20597.
- *Non-combat (professions / riding / cooking / fishing / mounts /
  the GM `Charm (Possess)` 530 artifact in the drill book):* one bucket,
  no arena relevance.

**Counts:** trainer heads (32) + off-spec/racial/poison additions
reconcile to **27 DECL + 9 BLOCKED rows (7 findings) + EXCLUDED**
(4 situational + 8 off-spec + 4 no-use + 7 passive + non-combat
bucket). Zero rogue combat abilities are unaccounted; the only items
not individually rowed are the profession/riding/language spells,
bucketed by design. Re-audit trigger: any new trainer entry, or a
level-80 drill char whose book adds rows Katalina's level-60 one lacks.

---

## R2 — no rear-arc movement objective (the headline)

Backstab, Ambush and Garrote carry the core's
`SPELL_ATTR0_CU_REQ_CASTER_BEHIND_TARGET` (SpellMgr.cpp:3548-3590);
Gouge carries `REQ_TARGET_FACING_CASTER`. The guide's §7 standing
micro-behaviour — orbit to the rear arc during every enemy stun/cast
(a stunned target cannot turn) — has no movement vocabulary: PlanChase
closes to contact and plants wherever the path ends, which against a
target that faces its attacker is the frontal arc ~always.

W5-run evidence (engine session, confirmed): stealth at t=455, first
clean Ambush not until t=633 — ~9s of circling — with the log
littered with `result=57 NOT_BEHIND` (Ambush/Backstab) and
`61 NOT_INFRONT` (Gouge): stealthed, in range, but no rear-arc
objective puts her behind, so she orbits hoping to stumble into the
back arc, the stealth window bleeds, and she opens late.

The cold opener no longer depends on R2 (Ambush was gated out of it;
a control rogue opens with Cheap Shot, no facing requirement). But R2
is worse than "sustained-loop DPS optimization" — it is **existential
for her entire in-combat life**, and a smoke-break drill proved it:

**Post-W5 drill (fight-1-1784389209, Katalina vs a juking Peflydis):**
after her first stealth opener broke stealth, she spent ~50s unable to
land a hit. She DID reach melee repeatedly (min 2.34y) WITH line of
sight — so it is not a reach/LoS problem at the contact point — yet
her only in-combat offense is facing-gated and she never converted:
**8× Backstab `result=57 NOT_BEHIND`, 5× Gouge `result=61
NOT_INFRONT`**, zero Hemorrhage, Cheap Shot planned once all match.
The failure chain, all compounding:

1. Out of stealth in combat, her stealth-only openers (Cheap Shot /
   Garrote / Ambush / Sap) are ALL locked out — so the control
   opener that carried the "no-facing" mitigation is unavailable the
   moment she is engaged.
2. That leaves Backstab and Gouge, both facing-gated (R2) — refused
   every time the target faces her, which mid-combat is ~always.
3. The engine keeps PICKING Backstab (higher projected damage) over
   Hemorrhage (frontal, would land) and never falls back, because
   enumeration doesn't veto the refused positional cast (R3.1
   remainder — the single cheapest lever here: veto frontal Backstab
   and Hemorrhage wins by default, giving her real pressure with no
   rear arc at all).
4. The opener economy never recovers: restealth is OOC-only (can't in
   combat) and the kit's Vanish is gated to dying (R6 — the OFFENSIVE
   restealth-Vanish that re-opens a stalled fight needs the scheduler).
   So she cycles brief restealths and idles.

Deliverables, smallest first: (1) a **rear-arc offset** in the KILL
chase destination (approach the focus's back hemisphere instead of
the raw contact point — the target's facing is on the live unit); (2)
the **stunned/casting → slide-behind** micro-move (the window where
the orbit is free); (3) facing-aware contact scoring so "behind" is
priced, not just reached. This is the movement session's A-family;
pairs naturally with the standing A1/A22/A24 flags. NB even before
the rear arc lands, **R3.1's enumeration veto (below) buys most of the
pressure back** by routing her to Hemorrhage — do that first.

## R3 — cast-gate facts still missing from model/engine

1. **Engine enumeration doesn't consume the positional bits (now
   tier-1 by evidence)** — `reqBehindTarget`/`reqTargetFacing` are
   arc-checked in CheckT2 (walk path), but the beam's candidate
   enumeration has its own gates and still proposes frontal Backstab.
   The W5 drill (see R2) made this the difference between pressure and
   a 50s smoke break: 8 NOT_BEHIND + 5 NOT_INFRONT refusals, zero
   Hemorrhage, because the engine picks the refused Backstab over the
   frontal builder and eats the 1s backoff instead of falling back. A
   live-arc (or snapshot-facing) veto in enumeration makes Hemorrhage
   win by default — most of the lost pressure recovered with no rear-
   arc movement at all. This is the cheapest high-value fix on the
   list. Pricing "will be behind after this MOVE" is
   R2.3's job.
2. `EquippedItemClass` — Backstab/Ambush/Mutilate require a dagger in
   the main hand; a sword-carrying drill rogue gets every builder
   refused (`SPELL_FAILED_EQUIPPED_ITEM_CLASS`) and no layer can say
   why. Same derivation family; also a drill-curation watchlist item.
3. `SPELL_ATTR0_ONLY_STEALTHED` (Sap) and Sap's target-must-be-out-
   of-combat rule — neither derived, so once R15 lets the rogue
   stealth, the engine will blind-plan Sap at in-combat targets and
   eat the refusal. The walk's SapUsable reads live `IsInCombat()`;
   the model wants both as spec facts (the combat state is on the
   track's live unit — cheap).

## R4 — verify-on-server list (first drill)

- **Dance-sap**: the core's only stealth-required check is
  `ATTR0_ONLY_STEALTHED && !HasStealthAura()` (Spell.cpp:5735). In
  Shadow Dance the form is on but the stealth AURA is not — if Sap's
  attr is set in our DBC, the guide's mid-combat Dance-sap
  (§8 checklist item 3) fails on our core. One drill cast decides it.
- **Vanish timing**: 1856 triggers the stealth aura with a delay on
  some cores — whether an instant opener off Vanish works, and
  whether the R1 re-attack race eats it first.
- §15's standing items: Mana Burn vs Sap/Gouge/Blind break behaviour,
  the exact DR reset window, Waylay/Wound/Crippling percentages.

## R5 — the item lane is invisible (= priest N3, third class, now load-bearing)

The rogue is the most item-dependent class yet, and items don't exist
to any layer:

- **Own PvP trinket** (item 42292): the §10 trinket doctrine
  (`damage_in_flight × cc_remaining > buffer → trinket into an
  action`) has no button. NB the racial half (Every Man for Himself)
  IS now decl'd — so Human rogues have a CC-break, but non-Humans
  have none until the item lane exists.
- **Enemy trinkets/defensives**: §8's checklist item 1 — "kill
  target's trinket status known" — is the №1 gate on every window,
  and enemy item cooldowns are exactly what the P12 answer clocks
  can't see (kits tag spells, not items).
- **Bandages / First Aid** (§2: an 8s channel that heals a third of
  the bar, a standing recovery option behind pillars). Needs the item
  lane AND a channel-recovery action ("safe 8s + Recently Bandaged
  absent" → bandage) that no layer expresses.

## R6 — the window scheduler has no owner

The class generates 4-5 opener-grade windows per fight (opener,
Dance, Vanish, Prep-Vanish, second Dance) and every one is a
multi-tick PLAN, not a button: offensive Vanish is
restealth → Master of Subtlety → Premed → sap → re-opener; the Dance
checklist wants trinket/defensive ledger reads and partner burst
alignment; the Dance cadence rule (spend a non-kill Dance for control
value rather than hoard it) and meta-rule 2's counter-purchases
(sap-eats-Berserker-Rage pricing) are value judgements over the R5
ledger. The kit ships the encodable slices (energy ≥ 90, focus in
reach, healer controlled-or-far) and the DEFENSIVE halves of
Vanish/Cloak/Evasion; the offensive scripts need the scheduler. This
is `docs/arena-game-sense.md` territory — the rogue is its richest
client and should drive its design.

### R6.a — worked example: DODGING (not breaking) an instant AoE loss-of-control

The clearest high-value instance of the pre-empt gap, and it generalises
to every instant AoE CC (Priest Psychic Scream, Warrior/DK fears, Druid
Roar). Psychic Scream is **instant, 8yd radius on the priest, ~30s CD** —
so it has **no cast bar to Kick** (R12 can't touch it) and the only ways
to beat it are anticipatory. The correct-cheapest ladder:

1. **Positional dodge (free).** The bubble is centred on the *priest*, not
   on us. When we are not training the priest, stepping to >8yd while
   Scream is up makes it whiff for zero resources. No movement term
   expresses "the priest's Scream is up and I'm in its radius → melee
   value drops below a 9yd step-out" — the inverse of the hunter range-band.
2. **Pre-Cloak (saves the trinket).** Cloak of Shadows is 5s magic
   immunity on a ~1min CD; dropped ~½s *before* the scream, the fear never
   applies. This is the R6 pre-empt: it needs the priest's Scream cooldown
   (R7 calendar) plus the burst-context read that says "now."
3. **Trinket/EMFH (last).** The blunt 2min break — spent only when caught
   flat, because the trinket wants to stay alive for their Kidney/HoJ.
   This is the R18 trinket economy in mirror: don't burn a 2min answer on
   a fear a 1min Cloak or a free side-step would have beaten.

**What the kit has vs what it can do:** all three buttons are decl'd, but
wired reactive, and a dodge is predictive. `CloakUsable`
(`ArenaBotsKitRogue.cpp:342`) only fires *after* `magicDebuffs >= 2` (or
dying) — a lone scream is one magic debuff, so it won't even reactively
Cloak it unless we're already dying, and by then we've been feared out of
position. **Net: the bot can break a scream, wastefully; it cannot dodge
one.** Dodging needs (R7) an enemy-CC calendar so the scream is *seen
coming*, and (R6) a pre-emptive answer path that spends Cloak / steps out
*before* the loss-of-control lands rather than after `UNIT_STATE_LOST_CONTROL`
is already set. Same two dependencies as the rest of R6/R7; this is just
their highest-frequency, most-legible payoff.

## R7 — the CC calendar has no owner (= H9, second class)

§3's five DR rules are the class identity, and only per-entry
legality exists (`drLevelNow ≤ 1`). Cross-target chains (Sap healer →
CS+Kidney kill target → Blind third, nothing overlapping), the
Blind↔Psychic-Scream fear-lane contract with the priest (§13: Blind
first full, Scream later), the Sap↔Gouge↔Poly incap budget, and the
team-side damage embargo on breakable-CC victims all need the shared
calendar. `Directive.ccDrSchool` exists and nothing writes it. The
kit's own hands are clean (RogueFireGuard checks the actual breakable
mechanics — note for other kits: `track.ccd` as a fire-hold is WRONG
for a rogue, a Kidney-stunned target is the kill window).

## R8 — poisons: no weapon-enchant lane (the silent half of the damage)

Wound Poison is the class's Mortal Strike (§1 job 2) and Crippling is
its snare engine — both are ITEM-applied temporary enchants, and no
layer can apply items to weapons. Consequences: the healing-debuff
war never starts (W5/H6's healDenial term has nothing to price), the
70% snare doesn't exist, and Shiv is a dead global (the kit gates it
behind the snare scan so it only fires where Crippling would matter —
expect `snared`/`not-fleeing` holds all match).

**Harness half LANDED (2026-07-19):** `BrainMgr::CurateRoguePoisons` applies the
PvP control set at warmup adopt — **Wound (MH, rank-by-level) + Crippling (OH)** —
overriding the playerbots' PvE set (Instant MH + Deadly OH). It casts the poison
spell with the weapon as item target (core temp-enchant path, no hardcoded enchant
ids), while playerbots are suspended so it sticks. So drills now have the right
poisons; Shiv/Crippling snare and the Wound healing-debuff are live to test.
**Still open (engine-side):** the model has no *reasoning* about poisons — no
healDenial term to price Wound (W5/H6), no snare value driving Shiv, and no §2
matchup selection. Plus the **higher-difficulty Mind-numbing cheat** (apply MN vs
casters with no real dagger-swap — a bot isn't bound by "do they have a 2nd OH")
is a future difficulty knob on the same curation hook. Engine-side still wants a
real item-use action lane (shared with R5's trinket press) for in-combat reapply.

## R9 — stealth-aware movement

Beyond R2's rear arc: approach pathing outside enemy **detect radii**
(the single biggest oracle edge, §12.5 — the core's stealth detection
math is mirrorable from `Unit::CanSeeOrDetect`), the −30% stealth
speed in every arrival clock, sap-as-intercept positioning (hold
between healer and path, never trail — §5), the team disengage/
restealth protocol (§7), and the ward-rescue sequence (unstealth →
Shadowstep the ATTACKER → Sprint → body-block, §10 — a 3-step plan
with state, H12's family; also needs ally-lane targeting for
step-to-attacker, R11). None have vocabulary today; the kit ships
Stealth as a bare out-of-combat posture press and Shadowstep as
focus-reach only.

## R10 — ground-targeted casts (= H11, second consumer)

Distract is the third ground-point cast (with Flare/Volley) the
`CastOrder` model cannot express. Same design once: a `Position` on
CastOrder. Low priority — but the §7 drink-denial and gate-turn plays
are free wins once it exists.

## R11 — tracks carry no class/role

Three proxies in this kit exist only because `UnitTrack` has neither
class id nor role: the enemy healer = fattest-live-mana-pool (wrong
against ret/enhancement/boomkin comps), the Garrote caster-opener
check = `powerType == MANA`, and Tricks of the Trade can't recognise
a mage mate (mana user = assumed healer, so `no-dps-mate` against the
actual RMP partner). Perception reads live `Player*`s every refresh —
`getClass()` onto the track is a one-liner; book-derived roles can
follow. Cheapest fix on this list with three consumers waiting.

## R12 — interrupt timing: completion − ε (= H10, second class)

Kick wants the same hold-until-clock emission Silencing Shot asked
for, plus heal-school preference via `castSpellId` school lookup.
Unchanged shape; now two classes deep, and the rogue adds Gouge as
the no-Kick fallback whose incap lane makes a WRONG interrupt choice
cost the Sap budget (the pricing needs R7's calendar).

## R13 — combo points as a resource (per-CP scaling + accrual + efficiency + generation LANDED)

**Landed:** per-CP scaling in Project (Kidney duration, Eviscerate damage),
CP accrual across plan slots (`foe.comboPoints` marched by the beam), and now
BOTH halves of CP-as-resource: (1) **finisher efficiency** — a finisher's CC
value scales by `cp / FINISHER_EFFICIENT_CP`, so the greedy depth-2 beam
builds CP instead of firing a 1-CP Kidney (the "very short KS" bug); and (2)
**generation value** — a builder that adds a point on the kill target earns
`CP_GEN_VALUE_SEC` of stored finisher-progress, so the resourceCost/energy
term picks the efficient generator (Sub's Hemorrhage over Sinister Strike —
same point, far less energy). KIT-SIDE remainder (writer, not engine): gate
Sinister Strike OFF when daggers are equipped — it is the non-dagger fallback
builder, and a dagger Sub should build with Hemorrhage/Backstab. Historical
open items below are largely resolved by the above; retained for context:

`DecisionEngine.cpp:328` already skips `needsComboPoints` specs at
0 CP with the TfB-class IGNORE_AURASTATE lift — no `NO_COMBO_POINTS`
refusals in the drills. What is missing, run-22-evidenced:

1. **Per-CP value scaling in Project** — Eviscerate's damage and
   Kidney's duration (1s + 1s/CP) both scale with the pool the core
   computes in its effect/aura handlers, not in `CalcValue`/
   `GetMaxDuration`, so Project prices a 5-CP Eviscerate as a ~1-CP
   one. Run 22: Eviscerate never won a slot (Backstab always
   out-scored it); run 21 it fired only inside a Kidney line. The
   execute (sub-35 5-CP Evis, the guide's kill button) cannot be
   planned at its real weight.
2. **No CP accrual across plan slots** — enumeration reads live CP
   once, so `[Backstab>Eviscerate]` is unplannable at 0-2 CP even
   though slot 1 grants the points (evidence: `[11281>11281]` planned
   repeatedly, `[11281>11300]` never). CP wants to be snapshot state
   the builder's Advance increments (+1, +2 for openers via
   Initiative — talent-readable), the finisher's gate/value reads
   marched.
3. CP-on-focus as a track/snapshot field generally (Ruthlessness
   refund, swap pricing — combo points live on the TARGET, a swap
   forfeits them: the §3 swap-discipline cost is unpriceable today).

## R14 — NEW: the engine has no breakable-CC damage embargo

The guide's first hard rule (§1: "no damaging action may land on a
target under breakable CC") is enforced by the kit walk
(`RogueFireGuard`, mechanics-based) — but the walk doesn't run in
drills; the beam does, and no term or veto knows CC breaks on damage.
Run-22 evidence, both runs: `[2094>11281]` — **Blind then Backstab
into the Blind**, planned as one line (10s of fear-lane CC bought for
~13 energy and cashed out for one builder), and `[1776>11281]`
(Gouge → Backstab, same sin on the incap lane). This also poisons
partner economics the moment team drills start (priest Scream + our
autos, SW:P on a sap plan — §13's no-DoT-on-CC-victims law).

Fix direction: the model already derives `mechanicMask` per spec and
the snapshot carries foe `ccSec` — what's missing is the breakable
flavour on the FOE side (which mechanics the running CC has; a
marched `ccBreakable` bool + remaining) and a hostile-damage veto (or
strongly negative term) against such a foe while the CC has value
left. The mirror decision — deliberately calling the break (the plan
converts a sap into an opener) — is R6's scheduler call; the default
must be the embargo. Note for the other kits: the warrior/hunter
`FocusFireGuard` holds on ANY `track.ccd`, which for stun-lane
classes is wrong in the other direction (a Kidney-stunned target is
the window) — the engine-side fix should be mechanics-typed from the
start, not `ccd`-blanket.

## R16 — the energy pooling law (§6) is walk-only

The W5-run showed 85 `NO_POWER` builder failures. Two separate causes,
one theirs, one a kit→engine gap:

1. **Executor stale-power read (theirs — flagged by the engine
   session):** the pump fires builders the snapshot's power gate
   should have blocked, suggesting the executor re-checks against a
   stale energy value. Restealth NOT refunding energy is correct
   3.3.5 mechanics, not a bug — don't chase it.
2. **The §6 reserve law never crosses to the engine (kit→engine
   gap):** `PooledEnough` (energy_after ≥ 45 outside declared windows,
   so Kick/Gouge stay affordable — "never be the rogue who can't Kick
   the Greater Heal because he Backstabbed twice") is a HAND condition;
   the beam has a can-I-afford-it power gate but no reserve POLICY, so
   it dumps energy on builders and is then dry for the reactive
   interrupt. Same shape as every walk-only policy (the warrior's rage
   reserve would be the twin). Fix direction: a per-spec "reserve N of
   power P for ROLE_INTERRUPT/ROLE_PEEL" term, or a snapshot
   pooling-floor the builder's Advance prices against — the value the
   guide's whole §6 pool doctrine turns on.

## R17 — builder choice is raw-damage only (= W5 debuff-value, rogue flavour)

The kit ships three builders — Backstab (behind), Hemorrhage
(frontal, Sub), Sinister Strike (frontal floor, now decoupled for
progressive levelling). The engine chooses among them on projected
DAMAGE alone, so it cannot see **Hemorrhage's damage-taken debuff** —
a team damage-amp that matters most in exactly this triple-DPS melee-
cleave comp — and already picks Sinister Strike over Hemorrhage when
SS's raw number is higher (it cast 11294, not Hemo, in the smoke-break
drill). Same W5/H6 buff-debuff-value family: no term prices "this
builder also amps the team / denies healing." Until it exists, both
frontal builders are interchangeable damage and the Hemo debuff uptime
is incidental. Low priority (any builder makes CPs); noted so the SS
decoupling doesn't read as a silent doctrine regression.

## R18 (remainder) — control team-value: Part 1 landed; contextual silence + the chain-trap remain

Part 1 (the team-enabling stun value) **landed as R18.1**: a HARD stun/root
on the kill target now earns `ccSec × KILL_ENABLE_PER_DEALER_SEC × contact
dealers` (self + allies in reach of the held foe), gated on `!ccBreakable`
so a breakable CC — Blind/fear/sap — earns none (hitting it breaks it), and
discounted by the P12 answerFactor. This is what makes Cheap Shot the
control opener instead of a bleed, and it sidesteps the R2 rear-arc storm
for openers (Cheap Shot needs no positional). The per-dealer weight is the
open tuning knob.

**R18.1a (marginal lockdown) LANDED:** CC is now priced by `max(0, ccSec −
foe.ccSec)` — the marginal lockdown beyond the CC already on the target — on
both the defensive ccDenial and the team-enable, so the chain self-sequences
(Kidney ~0 during Cheap Shot, full value as it expires) and re-CCing a held
target adds nothing. It reused the beam's already-marched `foe.ccSec`, so no
R7 read was needed; the one open refinement is per-CC-type granularity (a
hard stun over a breakable fear is under-credited by the lumped clock —
R7's job).

**R18.1b (breakable CC on the focus) LANDED:** she was opening the priest
with Blind — at the opener her allies were not yet in reach, so Cheap Shot's
team-enable was thin (1 dealer) and Blind's raw 10s + peel utility edged it.
A breakable CC on the kill target is now suppressed (you break it the instant
you damage your own focus), so a hard stun opens; off the focus breakable CC
keeps its peel value. Two log observations remain, and BOTH are existing
open items, not new: a **very short Kidney** on a target she can't build CP
on (Backstab NOT_BEHIND from the front → low-CP finisher — **R2**, the
rear-arc chase), and a **reopen Kidney that still overlaps** Cheap Shot by
~1s (the marginal discounts the overlap but the non-overlap tail still beats
building CP and deferring to a seamless chain — that seamless-chain / CP-as-
investment value was **R18 Part 2**, now LANDED (below).

**R18 Part 2 (chain seam) LANDED:** a hard stun landing while the kill target
still has more than `CHAIN_SEAM_SEC` (~1 GCD) of hard stun left is treated as
stacking — its CC value is suppressed — so the greedy per-tick choice builds
combo points until the seam and lands a full Kidney AS Cheap Shot expires
(the seamless CS→KS chain, not the ~1s overlap). Only the CC-value is gated,
so a mage's Deep Freeze — whose worth is shatter DAMAGE on a held target —
still fires on its kill term; the intended shatter overlap is untouched.
`foe.ccSec` supplies the current hard-stun remaining, so still no R7 needed.
The DECISION-FORCING bonus proper (the CS→KS trinket trap is worth *more*
than its lockdown seconds because it forces a trinket call) is the layer on
top and ties to the DR calendar (R7) — not yet built. One further model gap
stands:

1. **Silence value must be contextual, not flat.** Garrote's silence is
   ~0 against a non-caster (a warrior) and against a caster with no
   cast to deny; today it is priced the same everywhere, so Garrote
   out-values Cheap Shot on targets where the silence does nothing. The
   track already carries `powerType` (P4) and `castingNow`/`castSpellId`
   (P7) — enough to gate silence value to "a mana target actively
   casting something worth stopping."

Also landed alongside R18.1b: a breakable CC on the focus is no longer flatly
zeroed — if the focus is CASTING, Blind keeps its value as an emergency
interrupt (Mike's exception). The "only when no other interrupt is left" and
the coordinated-swap read (trinket-on-healer → swap → Blind the healer while
you burst the partner) are the interrupt-economy / team-brain layer (R7).

## R19 (remainder) — stealth opener timer landed; cover-aware stand-off open

**Landed:** a stealthed rogue below an opener's energy no longer sits on the
target to be AoE'd out of stealth (the Psychic-Scream-eats-the-opener sin).
PlanChase holds at `STEALTH_STANDOFF_YD` (outside Scream + detection) and
times the approach to energy, arriving as the opener comes online. **Open:**
the stand-off is distance-only — it does not yet break LoS behind cover
while it waits (a pillar-shadowed hold would be safer still), and the opener
cost is Cheap Shot's flat 60 rather than the cheapest known opener from the
book. Both are refinements, not blockers.

## R20 — the reactive-dodge window is projectile-only; instant-dodge is a dead client artifact

Verified by a core read (Mike asked which classic clutch vanishes survive
server-authority here — they varied by client version). The whole answer
turns on one gate at `Spell.cpp:3955`: a spell gets a server-side in-flight
window **only if `SpellInfo::Speed > 0`** (a travel-time missile). Instants
resolve atomically in the cast tick. So:

**REAL and reproducible here — Vanish/Cloak vs a missile in flight.** For
`Speed > 0` casts the hit result is re-evaluated at IMPACT, not locked at
cast:
- Vanish's `EFFECT_2 = SPELL_EFFECT_SANCTUARY` stamps `m_lastSanctuaryTime`
  (`SpellEffects.cpp:4097`); `Spell.cpp:2599-2602` then absorbs an in-flight
  hostile missile launched before that stamp — the core comment literally
  reads *"Vanish dodging a Frostbolt in flight."* It also interrupts any
  spell being cast **at** the rogue (`SpellEffects.cpp:4066-4092`).
- Cloak's school immunity re-checks at `Spell.cpp:2985` → `SPELL_MISS_IMMUNE`
  on the in-flight missile; evade/non-attackable re-check at `:3035`.
- So "Vanish/Cloak an incoming Aimed Shot / Chaos Bolt / Frostbolt (esp.
  mid-shatter)" is a **legitimate** clutch the bot has the flight time to
  land. This is the reactive twin of R6's predictive pre-empt: R6 spends
  *before* the button; R20 spends *during the flight*.

**DEAD here — do NOT design any of these (they were client-prediction /
latency artifacts):**
- Vanish/Cloak an **instant** (Death Coil, Blind, Counterspell/Kick, HoJ,
  most stuns): `Speed == 0` → immediate path, both impact re-checks are
  Speed-gated and skipped, effect lands the same tick as the cast. Zero
  reactive window. Only *prediction* beats them (Vanish must already have
  resolved — the 400ms post-Sanctuary absorb at `Spell.cpp:2605` rewards a
  pre-emptive Vanish, not a reactive one). "Vanish the Blind you saw cast"
  is impossible on this core — **and note this is NOT a latency argument
  a server-side bot could sidestep.** An instant resolves *inline inside
  the caster's `Spell::prepare()` call stack*: `Spell.cpp:3676-3677`
  (`if (!m_casttime …) cast(true);`) drives `PREPARING → effect applied →
  FINISHED` with no yield. `SetCurrentCastedSpell` populates
  `m_currentSpells` in `PREPARING` at `:3651`, but 25 straight-line
  statements later it is FINISHED — no other unit's AI runs in that gap,
  so a bot's `UpdateAI` never observes a pending instant; it sees only the
  already-applied end state. There is also no server-side spell queue
  (no `m_pendingSpell`/`QueueSpell` anywhere in `src/server/game/`) and
  `UpdateSessions` runs before `MapMgr::Update` (`World.cpp:1204` <
  `:1231`), so a player's instant is fully resolved before any bot AI ticks.
  The window is closed by construction, for humans and bots alike.
- **Shadowstep-beats-Blink:** both instant, each teleport commits atomically
  via `NearTeleportTo` in its own tick (`SpellEffects.cpp:4719-4732`); ticks
  serialise, so there is no "land before the mage." Gone.
- Note for the defensive lane: **Vanish removes only roots + snares**
  (`spell_rogue.cpp` 18461 purge), NOT DoTs or fear — so Vanish is not a
  scream answer either (confirms R6.a's Cloak/step-out ladder).

### R20.a — the target/range dimension: deny the CheckCast, don't dodge the effect

From a Woundman-vs-Reckful rogue-mirror tape (Mike): Woundman "vanishes a Cheap
Shot" and Sprints out into stealth while Reckful spams Fan of Knives just out of
range. It looks like a counterexample to "instants can't be dodged" — it is not,
and pulling it apart gives us a real primitive our core CAN reproduce.

Cheap Shot never reached its inline resolution: a melee instant still has to pass
`Spell::CheckCast(true)`, which `prepare()` runs at `Spell.cpp:3516` **before** it
calculates cast time and long before the inline `cast(true)` (`:3676`). On failure
it `finish(false)`s and returns at `:3534` — no effect. `CheckCast` includes
`CheckRange` (`Spell.cpp:6027` → `SPELL_FAILED_OUT_OF_RANGE`, `:7136`) and target
validity (visible/attackable). So Woundman didn't nullify the stun packet — he
**made himself an illegal target for it**: Vanish drops him to stealth/untargetable
(and its Sanctuary interrupts spells being cast *at* him, `SpellEffects.cpp:4066`),
and Sprint displaces him out of melee range. Cheap Shot fails `CheckCast`, not its
damage roll.

Two consequences for us:
1. **On our core this is a PRE-EMPT, not a reaction** — same rule as the rest of
   R20. Woundman's Vanish/Sprint must resolve *before* the attacker's
   `prepare()→CheckCast` runs; then the opener fizzles on target/range. The retail
   tape only *looks* reactive because latency let his late Vanish still beat the
   late-arriving Cheap Shot on the server tick (the exact seam that is ~0 here) —
   he even names it: "how far movement speed placed him when the server tick
   registered the event." Post-resolution there is still no undo.
2. **The GOAL is fully reproducible, latency-free** — deny the opener + kite the
   follow-up. The "sits in stealth while Fan of Knives whiffs" half needs no
   latency at all: once stealthed and Sprinting, the short-range follow-up fails
   `CheckRange` on authoritative position. This is a genuine doctrine primitive:
   **Vanish+Sprint as a contact/range break that denies a melee follow-up** — you
   don't dodge the effect, you stop being a legal target when it validates. It
   generalises past the rogue to anything that drops targetability or displaces
   (Blink, Ice Block target-drop, Displacer, LoS breaks): a targeted/melee instant
   dies at `CheckCast` if the target is gone/out-of-range/unseen when it fires.

Kit/engine consequence: the pre-empt lane (R6/R7) should treat Vanish+Sprint (and
LoS/displacement generally) as an *opener-denial* answer, priced by the opener it
voids (a denied Cheap Shot = the whole CS→KS lockdown, R18.1, never starts), not
just as a survival cooldown. Perception needs "enemy is a stealthed rogue whose
opener is imminent / a melee is winding up" — the same R7 intent signal the Blind
pre-empt wants.

**What's missing to USE the projectile half:** perception has no "hostile
missile in flight aimed at me/ally" signal. The reactive dodge needs the view
to expose in-flight hostile missiles (caster, target, spellId, impact-at-ms —
the data exists in `Spell::m_delayMoment`/`timeDelay`) plus a defensive lane
that spends Vanish/Cloak when a high-value missile will land on a low-ttd
self before a cheaper answer can.

**The instant half is NOT forbidden — it is built differently (this is a
difficulty-scaling system; superhuman is the product, "turned up to 11").**
You cannot *react* to an instant (the effect is applied inline before any bot
AI runs, above), but you can *pre-empt* it, and that is exactly how you get a
tunable "vanish 1-in-N Blinds / Neilyo read":
- **Privileged intent** — the bot is server-side and cheating by design, so
  it can KNOW the Blind is coming: vs a bot opponent, read the enemy AI's
  intended cast directly; vs a human, predict from the R7 CC calendar (Blind
  off CD + setup pattern). Either feeds a "Blind imminent on me" signal.
- **Probability gate = the difficulty knob.** `roll_chance_i(vanishBlindPct)`
  decides whether to pre-emptively Vanish this time so it resolves BEFORE the
  Blind (the 400ms post-Sanctuary absorb, `Spell.cpp:2605`, rewards exactly
  this). `10` = a once-in-ten god read; `90` = oppressive; `0` = doesn't know
  the tech. Same mechanism spans the whole difficulty range.

**Universal difficulty primitive (all three lanes):** perfect information +
a tunable probability of acting on it. Projectile dodges, cast-interrupts,
and instant pre-empts each get their own `pct` knob for "how often the bot
pulls the god-tier play." The reactive/predictive split is only an
*implementation-path* distinction (reactive lane for projectiles/casts;
throttled pre-empt lane for instants), never a cap on what the bot may do.

## R21 — DoT value flips sign on intent (Rupture in the mirror): anti-restealth vs breaks-my-own-CC

Surfaced from rogue-mirror doctrine (Mike): the SAME bleed is +value or −value
depending on what YOU plan to do next — a dependency the value model has no term
for.

**LIVE-CONFIRMED (2026-07-19, Mike, on-server test):** a landing hostile damage
tick breaks stealth. A level-53 elite's poison popped a *fresh* Vanish on its
**first landing tick**, with NO grace — the 3s damage-immunity is a 4.0.1 (Cata)
addition, correctly absent on our 3.3.5a core. Two facts fell out of the same
test: (1) the break is per-*landed* tick — a resisted tick (that 53 vs a 60 misses
often) does not break stealth, but in even-level arena every tick lands; (2) a DoT
does **not** hold you in combat — Mike dropped combat between ticks with 20s of
poison left and re-stealthed via the Stealth *button* (out-of-combat), so
"Rupture keeps them in combat" is wrong — the button is usable between ticks, but
a subsequent landing tick breaks that re-stealth too.

*Mechanism correction (two prior static reads were BOTH wrong — trust the live
test, not the grep):* stealth does NOT break via interrupt flags — the stealth
auras (1784 = `0x23C04`, 11327 = `0x3C04`) do not carry `TAKE_DAMAGE`. The real
break is `Spell.cpp:3105` — `RemoveAurasByType(SPELL_AURA_MOD_STEALTH)` on any
hostile non-positive hit; a landing DoT tick empirically routes through this too
(the `!m_triggeredByAuraSpell` guard there did NOT exempt the poison, contrary to
my earlier read — likely the creature poison is a periodic-*trigger*-spell whose
per-tick hit is a normal spell hit). The exact tick routing is empirically
settled, not fully traced; the in-game result is authority.

- **Rupture ON the enemy = deny their restealth.** A ticking bleed strips their
  Stealth/Vanish on the next tick — the exact rule our own `VanishUsable`
  respects (`"dotted" → hold`). Against an enemy stealther this is high value:
  the DoT is worth the *reset it denies*, not its own damage. (This is the
  mirror-image of the enemy denying OUR restealth — R6's offensive-Vanish plan.)
- **Rupture OFF = so I can Blind/Sap.** My own bleed tick **breaks my own
  breakable-CC** (a landing damage tick breaks Blind/Sap, the same rule R14
  embargoes). I cannot CC a target I am bleeding. So if the plan is Blind/Sap,
  Rupture must be absent *first* — a pre-emptive don't-apply, earlier in the
  timeline than R14's don't-hit-a-CC'd-target embargo.

So Rupture's sign is a function of the *planned* CC window (R7 calendar): suppress
it when a Blind/Sap is scheduled on that target, favour it when the job is
restealth-denial. Reverses the kit's Rupture **exclusion** — the inventory note
said it "returns with an enemy-stealther drill," and this is that trigger: when a
rogue-mirror drill exists, Rupture becomes a *conditional* DECL (dark unless the
foe is a stealther AND no self-CC is planned on it), not a permanent exclusion.
Needs: (a) an anti-restealth value term (DoT on an enemy-stealther priced by the
reset denied), (b) R7 must expose "I have a Blind/Sap planned on this target" so
the same term goes negative, (c) R11's class-id on tracks (only a stealther makes
the anti-restealth value real). No kit change today (no mirror drill); captured so
the exclusion is not read as final.

## R22 — the offensive between-DoT-ticks Vanish-reopener needs a tick clock + pre-spent-energy reservation

Also mirror doctrine (Mike), **LIVE-CONFIRMED 2026-07-19**: while dotted you can
still Vanish → restealth → Cheap Shot **in the gap between two DoT ticks** (ticks
~2-3s apart; the next *landing* tick strips the restealth — break path
`Spell.cpp:3105`, no 3s grace on 3.3.5a) — **but only if the opener's energy is
already pooled when you Vanish.** Vanish with <60 energy = you restealth and the
next tick breaks it before Cheap Shot comes online: the reset is wasted. This is
a real, high-skill play our model cannot express on two counts:

1. **No incoming-periodic-tick clock on self.** The window is "time to next
   inbound DoT tick ≥ Vanish + Cheap-Shot execution." Nothing tracks *when* the
   next tick of an aura on self lands (the data is in the `AuraEffect` periodic
   timer). Needed for the timing gate — and it is the same clock R20.a's
   range-break and the defensive Vanish want.
2. **Energy must be RESERVED before the enabler is spent.** R16's reserve term
   guards live power for Kick/Gouge; this is stricter — the reopener energy must
   be pooled *at Vanish time*, i.e. a precondition on spending Vanish itself, not
   on the follow-up. "Don't Vanish-for-reopener unless CheapShot is affordable
   the instant I restealth."

Current `VanishUsable` refuses Vanish while `SPELL_AURA_PERIODIC_DAMAGE` is
present (`"dotted"`) — **correct and now live-validated** for the *defensive*
Vanish (a standing DoT's next landing tick eats a panic restealth) but it
blanket-blocks this *offensive* between-ticks reopener.
The split: defensive Vanish holds while dotted; offensive Vanish fires while
dotted IFF (between-ticks gap ≥ open time) AND (opener energy pooled). This is an
R6 scheduled multi-step play (Vanish→restealth→open) with an R16-plus energy
precondition and a new tick-clock perception input. Gated hard — a mistimed
reopener burns a 3-min Vanish for nothing.

---

## Suggested triage (my read; Mike decides)

- **Tier 1 — existential:** **R18 Part 1 (control team-value) LANDED
  (R18.1)** — Cheap Shot now wins the opener by the team-damage it
  enables; validate live then tune the per-dealer weight. Then **R3.1
  enumeration veto** (cheapest lever — vetoes
  frontal Backstab so Hemorrhage lands; the difference between real
  pressure and a 50s smoke break, no movement work). Then R2.1
  (rear-arc chase offset) — the sustained-loop fix that lifts
  Backstab/Ambush above the Hemorrhage floor.
- **Tier 2 — cheap correctness:** R14 (breakable-CC embargo — it is
  actively wasting Blind/Gouge in today's drills), R13.1-13.2 (per-CP
  value + marched CP), R16 (energy reserve term — the W5-run NO_POWER
  spam, once the executor stale read is ruled out), R11 (class id on
  tracks), R8-interim (harness pre-applies poisons).
- **Tier 3 — with drills running:** R4 verifications, R2.2-2.3
  (slide-behind + facing-priced contact), R3.2-3.3, R12.
- **Tier 4 — the schedulers & perception:** R6 (window scheduler —
  design driver), R7 (CC calendar, shared with hunter H9), R5 proper
  (item lane), R20 (in-flight-missile perception → reactive Vanish/Cloak
  dodge; plus the throttled instant pre-empt — "vanish 1-in-N Blinds" —
  as a difficulty knob, built on R7 intent + a `pct` gate, NOT a reaction).
  R20 also carries the *universal difficulty primitive*: privileged info +
  a tunable act-on-it probability, one `pct` knob per god-tier play.
- **Tier 5 — the rogue mirror (needs an enemy-stealther drill first):**
  R20.a (Vanish+Sprint opener-denial, priced by the opener voided),
  R21 (Rupture sign-flip: anti-restealth vs breaks-my-own-CC — un-excludes
  Rupture conditionally, on R7 + R11), R22 (offensive between-DoT-ticks
  Vanish-reopener: tick-clock perception + pre-spent-energy reservation,
  on R6 + R16). All three want the incoming-periodic-tick clock on self,
  and none are validatable until a rogue-vs-rogue drill exists.
- Opportunistic: R9, R10, and the `MAX_ENABLES`=4 cap (five specs want
  the stealth enabler edge — CS/Garrote/Ambush/Sap/Premeditation — so
  Premed, last in decl order, silently gets none; harmless today).

## Drill watchlist (refreshed — runs 21/22 findings folded in)

- **Katalina is under-levelled**: `book: built 21 specs (26 decls,
  spellbook 162)` + Backstab r8/Evis r8 caps her around 60 — the five
  missing specs are the level-trained ones (Deadly Throw 64, Cloak of
  Shadows 66, Dismantle 71, Tricks 75, Fan of Knives 80). The
  defensive block and both R5-adjacent buttons don't exist for her.
  Level 80 + **daggers MH/OH** (R3.2) + **pre-applied poisons** (R8)
  + the 18/0/53 build is the curation ask.
- **Opener is now Cheap Shot / Garrote, never a cold Ambush** (the
  AmbushUsable gate). The W5-run "stealth at t=455, first Ambush
  t=633" circle should collapse to a Cheap Shot on the tick she is in
  range (1833, no facing needed). A cold `8676` (Ambush) opener on an
  UN-controlled target is now the bug; an Ambush only after a stun
  lands (focus ccd) or in Shadow Dance is correct.
- Stealth camps validated (R15 ✓): 1784 PREP camp at gates, no
  auto-break through the approach. R4's Dance-sap / `ONLY_STEALTHED`
  and Sap-at-in-combat-target refusals (R3.3) are now testable.
- **R14 signature to confirm gone after the embargo**: `[2094>` or
  `[1776>` lines with a damage follow-up on the same target.
- Eviscerate planning frequency is the R13 KPI: today it only rides
  Kidney lines (run 21) or never (run 22); per-CP value should make
  sub-35 5-CP Evis the winning slot it is in the guide.
- `no-dps-mate` on TricksOfTheTrade all match vs a priest partner is
  correct (R11); a fired Tricks on the priest would be the bug.
- Frontal-arc dwell is the R2 KPI — Backstab landed chasing (behind a
  runner) but refused in standing fights (57/61); Hemorrhage carrying
  standing-fight damage is the signature, not a kit fault.
- Finisher refusals `NO_COMBO_POINTS` should NEVER appear (run-15
  engine gate + walk hand gates) — one means the combo target and
  the focus diverged (GetComboPoints is target-keyed).
- Blind/Gouge `dr:deep` refusals in priest-partner drills are the
  fear/incap lanes working; log them, don't lift the gate.
