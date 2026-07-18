# Warrior class pass — engine gaps (pass-back to the engine session)

Written 2026-07-18 while fleshing out the first full class kit
(`src/casting/kits/ArenaBotsKitWarrior.cpp`, from
`docs/class-guides/wotlk-arms-warrior-gladiator-guide.md`); pruned the
same day after engine slice 1 (commits f4d8ec7..7ff6b6b) and the kit's
toolset refresh; then a full inventory audit
(`kit-audit-instruction.md`, same day) closed the book — every 80-warrior
ability now has a fate below, and the audit surfaced one genuinely-missed
baseline button (**Revenge**, now decl'd). **Resolved and removed from
this doc:** W1 (MAX_SPECS 32), W2 (weapon-damage projection through the
real melee pipelines), W4 (Juggernaut in-combat Charge via
`HasIgnoreAuraState`), W8 (cast identity: `castSpellId` +
`castTargetGuid`). W-numbers are stable — kit comments and memory
reference them — so removed numbers are not reused.

Each remaining finding is a thing the kit **cannot express** or the
engine **cannot price** today; the kit is written against these honestly
(hand conditions + comments referencing the W-numbers), so nothing here
is speculative — it all surfaced from the code. Numbers reference:
`ArenaBotsDecisionEngine.cpp`, `ArenaBotsWorldSnapshot.h`,
`ArenaBotsProjection.cpp`, `ArenaBotsAbilityBook.cpp`,
`ArenaBotsCastPlanner.cpp`, `ArenaBotsCastExecutor.cpp`.

---

## Inventory (audit 2026-07-18)

Every ability a 57/14/0 arms warrior at 80 can have, each assigned one
fate: **DECL** (an `AbilityDecl` line — some also blocked-in-a-remainder
below but still sit in the book), **EXCLUDED** (no decl, reason given),
**BLOCKED** (belongs but no layer delivers it, can't even sit dark). All
IDs verified rank-1 heads against this core's `Spell.dbc` (49839 recs).
Talents outside the flagship spec and off-race racials self-exclude via
`HighestKnownRank` (unknown → dropped from the book) but are listed so
the diff against the trainer list is zero.

**DECL — 34 abilities** (the `WARRIOR_DECLS` table, all searchable since
W1):

| Bucket | Abilities |
|---|---|
| Stances | Battle Stance (2457), Defensive Stance (71), Berserker Stance (2458) |
| Closers/mobility | Charge (100), Intercept (20252), Intervene (3411)† |
| Damage (§7) | Mortal Strike (12294), Overpower (7384), Execute (5308), Revenge (6572)‡, Rend (772), Heroic Strike (78), Heroic Throw (57755), Shattering Throw (64382)†, Sweeping Strikes (12328), Bladestorm (46924) |
| Snare/CC | Hamstring (1715), Piercing Howl (12323), Intimidating Shout (5246) |
| Interrupts | Pummel (6552), Shield Bash (72)† |
| Cooldowns/defense | Recklessness (1719), Retaliation (20230), Berserker Rage (18499)†, Enraged Regeneration (55694), Shield Wall (871)†, Shield Block (2565)†, Spell Reflection (23920)†, Disarm (676) |
| Resource/shouts | Bloodrage (2687), Battle Shout (6673), Thunder Clap (6343), Demoralizing Shout (1160) |
| Racial | Every Man for Himself (59752) |

† decl'd but blocked-in-a-remainder (sits dark): Intervene → W11/N1;
Shattering Throw → W12; Shield Wall/Block/Bash + Spell Reflection → W6;
Berserker Rage → W13 (+W5/W7).
‡ Revenge is the audit's new decl and the live W3-remainder example
(see below).

**EXCLUDED — 27 rows:**

*Doctrine/build (baseline actives the flagship does not use):*
- Slam (1464) — guide §7: skip in PvP (cast time).
- Cleave (845) — Heroic Strike is the single-target rage dump; Sweeping Strikes owns the cleave slot.
- Whirlwind (1680) — Berserker-stance AoE superseded by Bladestorm for arms (a fury/cleave button).
- Sunder Armor (7386) — PvE armor/threat tool; negligible vs resilience, guide omits.
- Mocking Blow (694) — single-target taunt; players aren't forced, no arena use.
- Taunt (355) — taunt; no player-arena use.
- Challenging Shout (1161) — AoE taunt; no arena use.
- Commanding Shout (469) — same slot as Battle Shout (kit maintains Battle Shout).
- Victory Rush (34428) — requires a killing blow; in 2v2 the KB ends the round.

*Talents absent on 57/14/0 (self-exclude via spellbook):*
- Bloodthirst (23881), Death Wish (12292), Heroic Fury (60970) — Fury, past the 14-pt investment.
- Shield Slam (23922), Devastate (20243), Concussion Blow (12809), Shockwave (46968), Last Stand (12975), Vigilance (50720), Warbringer (57499) — Prot tree.

*Racials (race-gated; flagship is Human → EMFH is the decl):*
- Will of the Forsaken (7744, Undead) — would be a `ROLE_ANSWER` decl on an Undead build.
- Escape Artist (20589, Gnome) — snare/root break; an answer decl on a Gnome build.
- Blood Fury (20572, Orc), Berserking (26297, Troll) — offensive racials, fold into the §11 burst on those races.
- Stoneform (20594, Dwarf), Shadowmeld (58984, Night Elf), and the remaining race actives (Gift of the Naaru, etc.) — off-race, off-meta for arms.

*Not fireable actions:*
- Passives — talent passives, weapon specs, Deep Wounds, and the proc auras Taste for Blood (60503) / Sudden Death (52437) / Juggernaut (64976). Not decl'd; the three procs are **read** as gate inputs (Overpower/Execute lifts, W3-slice), never fired.

**BLOCKED — 1 row:**
- On-use trinkets / Battlemaster's / racial-slot on-use / engineering actives — the item lane. Cannot be decl'd (not spellbook casts the kit can gate). Shared finding **N3** (priest doc: item-based answers invisible to the answer scan). The §4 second-trinket (Battlemaster's health / damage on-use) and §11 burst-trinket both live here.

**Counts: 62 inventory rows = 34 DECL + 27 EXCLUDED + 1 BLOCKED.**
Off-race racials and the passive pool are grouped rows (boundary stated
inline) — every individually-castable flagship ability is enumerated.

---

## W3 (remainder) — non-health caster aura states stay oracle-and-backoff (now live via Revenge)

The W3 slice derived HEALTHLESS_20/35 *target*-aura-states (Execute, off
the advanced snapshot bar) and the combo gate (Overpower) with their
IGNORE_AURASTATE proc lifts. Still underived: **caster aura states** —
`CasterAuraState = DEFENSE` (1). The audit made this concrete:
**Revenge** (6572, DBC-verified `CasterAuraState=1`, `Stances=0x20000` =
Defensive) is now decl'd, so the gap has a live button instead of a
hypothetical.

Two consequences the engine session should weigh:

1. **Emission**: on the engine path Revenge enumerates whenever it's in
   range and Defensive stance is (or will be) held; the DEFENSE proc
   gate is invisible, so an un-proc'd Revenge oracle-misses
   `SPELL_FAILED_CASTER_AURASTATE` and the 1s backoff greys it. By
   design (the W3-slice comment: non-health states are the oracle's job)
   — but it is a recurring low-rate miss, not zero.
2. **Speculative dance**: because Revenge *requires* Defensive form, the
   book auto-wires the enabler edge Defensive Stance → Revenge. With the
   proc gate invisible, `ModelUsable(Revenge)` returns exactly `"stance"`
   when in Battle, so the served-sibling logic can dance into Defensive
   for a Revenge that then can't fire. Disarm/Intervene already make
   Defensive dance-capable, so this is not a new class — but it is a
   wasteful edge until the fix.

Fix shape: same as the slice — derive `CasterAuraState` into the spec;
where snapshot-readable (DEFENSE is a live proc, not predictable) gate at
enumeration, else keep the oracle+backoff. Critically, once `CheckT1`
returns `"aurastate"` (not `"stance"`) for an un-proc'd Revenge, the
speculative dance disappears for free.

## W5 — the buff/debuff effect class has NO value term

`EvalAction` prices: damage → killProgress, heal/absorb → selfSurvival,
CC → ccDenial, interrupt → ccDenial, closer teleports → killProgress,
posture/resource → PREP machinery, power burn → manaWar (P4). Everything
deriving as `EffectKind::Buff` has **no term at all**, and the B5 gate
therefore refuses it. For a warrior that's most of the class:

- **Mortal Strike's −50% healing debuff** — job #1 in the guide (§1: "MS
  bot", matches are lost to MS gaps). Since W2 the engine picks MS for
  its weapon damage alone — the debuff, the actual job, still prices
  zero. Suggest a `healDenial` term: enemy healing throughput on the
  kill target × 50% × debuff duration, in the shared seconds currency.
- **Snares** (Hamstring, Piercing Howl daze, Thunder Clap attack-speed):
  `MOD_DECREASE_SPEED` is not in `IsCcAura`, so they derive as Buff —
  zero value. The guide KPI "kill target snared >90%" is unreachable on
  the engine path. Suggest pricing in **chase-seconds**, the currency
  closers already use (B3): runSpeed delta × duration × pursuit
  relevance.
- **Disarm** (`MOD_DISARM`): victim's weapon DPS removed for 10s — a
  partial version of the CC term's stoppedDps, applied to foe netDps.
- **Self-buffs**: Recklessness, Sweeping Strikes, Shield Wall (-60%),
  Berserker Rage (fear immunity), Spell Reflection, Retaliation, Battle
  Shout. Each is an effect class (damage multiplier / extra-target /
  incoming multiplier / immunity window / reflect) — they likely want a
  small per-class hook rather than one generic "buff" number.
- **Dispel** still has no term either (priest side agrees).

This is the memory-rule check ("every new effect class needs a VALUE
TERM") run against the warrior kit: **six effect classes, zero terms.**
The single biggest remaining ask for the class.

## W6 — no equipment-swap action (half the class, §5)

2H ↔ 1H+shield swapping is doctrine ("the shield set is not optional
equipment; it is half of the class"). There is no action class for it:
kits can only cast spells. Consequently Shield Wall, Shield Block, Shield
Bash, and shield-side Spell Reflection are permanently dead for the 2H
arms warrior — the kit gates them honestly on `Player::GetShield()` so
they read `no-shield` instead of oracle-spamming.

Also: neither T1 nor T2 checks `EquippedItemClass`, so if a shield spell
ever passes the hand gate the model says "yes" and the oracle rejects
`EQUIPPED_ITEM_CLASS` — noisy, not wedging. Fix wants: (a) a weapon-set
swap action (off-GCD, resets swing timer, ~1.5s ability lock, timed to
the swing per §5), (b) `EquippedItemClass` derived into the spec as a
gate, (c) the swap priced by what it unlocks (enabler edges: shield →
Shield Wall/Reflect, exactly the stance-dance machinery generalized).

## W7 — the legacy walk's blanket lost-control gate

`PlanLegacy` early-returns on `UNIT_STATE_LOST_CONTROL`, so in legacy
mode no entry can fire while CC'd — the exact shape of finding 135
(EMFH), one layer up. It blocks the warrior's EMFH entry and the
Berserker Rage fear-break (W13 blocks the latter on the engine path
too). Fix: the legacy walk adopts the executor's per-spell gate —
ideally the same derived-spec consult W13 asks for, so it's written
once. Note also the game rule: stances can't be swapped while feared, so
BR only breaks fear if the warrior is *already* in Berserker — pre-fear
posture anticipation (enemy fear imminence is already a ledger clock) is
a planner feature worth booking.

## W9 (remainder) — the second hostile lane (ccAssignment)

The ally lane landed (W9/P2) for heals/absorbs — see W11 for its
utility-kind remainder. Still missing entirely: hostile spells enumerate
against the directive **focus only**. Cannot express:

- **Kick/CC the healer while killing the target** (§10 "one interrupt is
  always reserved for the enemy healer"; §8 IS-cower the healer at their
  pillar). `Directive.ccAssignment` exists but the engine never reads it.

Fix: a second hostile lane fed by `ccAssignment` — kick/CC candidates
enumerate against it as well as the focus.

## W10 (remainder) — real swing-timer / rage-income clocks

W10-lite landed: a queued swing-rider is not a candidate, and a pressed
rider stamps a ~2s pseudo-swing clock. Still missing: the real swing
clock (HS cancel-window discipline — "cancel the HS queue if the next MS
would be starved" — and §5's swap-after-impact timing both key off it)
and any rage-income model (income reads NEVER by design; the enabler/
PREP machinery carries the economy). Low urgency.

## W11 — ally lane covers heals/absorbs only (refresh finding)

`EnumerateCands`' W9 ally branch admits explicit-target **Heal/Absorb**
kinds. Ally-target UTILITY never enumerates: **Intervene** (Movement
kind — the §13 bodyguard job and the snare-immune reposition), and the
future Hand-of-Freedom/Power-Infusion class. The kit keeps Intervene
legacy-only with a worst-net-dps ally selector. Fix: extend the ally
branch to Movement/Buff kinds with a role prior (ROLE_PEEL/ROLE_MOBILITY),
priced once W5 gives those kinds terms; Intervene's teleport half could
price today through the existing closer machinery pointed at an ally.

## W12 — Shattering Throw's lane dies to the immunity veto (refresh finding, DBC-verified)

Shattering Throw (64382) does **not** carry `SPELL_ATTR0_NO_IMMUNITIES`
(Spell.dbc: Attr0=0x00050010) — so `Unit::IsImmunedToSpell` against a
Divine-Shielded/Ice-Blocked target returns true, `Project()` vetoes
`"immune"`, and the engine's ST lane reads dead **exactly and only at
the moment the button exists for** (§7: delete the bubble at the kill
moment; the bubble-strip itself is scripted core-side on the triggered
spells 64380/65941). The kit's legacy condition already sidesteps T2
immunity deliberately; the engine path needs the same: a semantics bit
(`SEM_PIERCES_IMMUNITY`-class) or a derived "dispels invulnerability"
fact that suppresses the Project veto for this spell family.

## W13 — the immunity-purge cast lift is missing from ALLOW_WHILE_* — Berserker Rage has no live path (refresh finding, core+DBC-verified)

Core `Spell::CheckCasterAuras` allows casting UNDER a control effect
when the spell itself purges it: `SPELL_ATTR1_IMMUNITY_PURGES_EFFECT` +
the spell's `SPELL_AURA_MECHANIC_IMMUNITY` effects covering the
preventing mechanic (plus a hardcoded trinket/EMFH id list). **Berserker
Rage rides exactly this path** — it has `IMMUNITY_PURGES_EFFECT`
(Ex1=0x8000) and fear/sap/incap mechanic immunity, but **zero ATTR5
ALLOW_WHILE_* bits** (Ex5=0x0). Consequently:

- the derived `allowWhileFeared` (attrs + SEM only) says BR is NOT
  castable while feared → enumeration's control gate skips it;
- the **executor's lost-control gate reads raw DBC attrs** (not even the
  spec's SEM lifts) → it refuses the cast at the last mile regardless.

So the class's fear-break has no live path on any route (with W5 and W7
this is three independent blockers). The SEM_ALLOW_WHILE_STUNNED bit is
too coarse to patch it kit-side: it forces all three states, and BR
genuinely cannot be cast while stunned — the fix wants per-mechanic
derivation: `allowWhileFeared |= IMMUNITY_PURGES_EFFECT && mechanic
immunity ∩ {fear}`, same for sap/incap/stun analogs, mirrored in ONE
place (the spec) that the executor gate then consults instead of raw
attrs. (EMFH is fine as-is: DBC carries stunned/fleeing/confused ATTR5
bits — verified 0x00060008.)

---

## Tier list for the engine session (what to drain first)

1. **W5 — buff/debuff value terms.** The headline: MS's healing debuff
   (job #1), snares (the >90% KPI), Disarm, every self-buff, Dispel all
   price zero. Unblocks the most kit at once. `healDenial` + a
   chase-seconds snare term are the two biggest single wins.
2. **W6 — weapon-swap action.** Unblocks four decl'd-but-dark buttons
   (Shield Wall/Block/Bash, Spell Reflection) — "half the class" (§5).
3. **W13 — immunity-purge cast lift.** Small, self-contained; gives
   Berserker Rage (and future racial fear-breaks) a live path.
4. **W3-remainder — derive `CasterAuraState`.** Makes Revenge fire
   cleanly and kills its speculative-dance edge; also unblocks a future
   Revenge-heavy prot flavor.
5. **W12 — pierces-immunity fact.** One bit; unblocks Shattering Throw's
   anti-bubble lane at the exact kill moment it's for.
6. **W11 / W9-remainder — ally-utility + ccAssignment lanes.** Intervene
   and reserve-kick-for-healer; larger, shared with the priest's N1/N4.
7. **W7 — legacy blanket lost-control gate**, **W10 — real swing/rage
   clocks.** Low urgency (legacy-only / interim gate holds).

## Validation status + watchlist

Kit refresh docker-built green 2026-07-18; Revenge decl added and
re-built. Run-14/15 validated the resolved machinery live (MS at
cadence, HS at swing cadence, MODEL-DIVERGE 0). Watchlist:

- MODEL-DIVERGE should stay 0: every hand condition now mirrors a
  derived gate (needsComboPoints, targetAuraState, onNextSwing) — any
  new divergence is a real model bug, no longer designed evidence.
- Reflect stays silent ("no-shield") until W6; when a shield build ever
  runs it, verify the castTargetGuid discrimination against a partner-
  aimed cast (the fake-cast-immunity claim).
- Berserker Rage: expect zero fires on every path (W13 + W5 + W7). Any
  BR cast in a log means one of those moved without the doc updating.
- Revenge (new decl): expect legacy-path fires only in Defensive soak
  with the DEFENSE proc up. On the engine path expect occasional
  `SPELL_FAILED_CASTER_AURASTATE` ORACLE-MISS + backoff, and watch for
  speculative Defensive dances (both W3-remainder). Zero fires in a
  pure-Battle-stance fight is correct.
- Snare KPI (§14, >90% uptime) is only reachable in legacy mode until
  W5 — engine-path Hamstring/Piercing Howl still price zero.
- Drill-bot curation (Mike's side): conscript spellbooks are
  level-58-era ranks and Benellis knows no Mortal Strike rank at all;
  the inventory assumes a properly-specced 57/14/0 human at 80 — an
  under-specced drill bot's book simply drops the unlearned decls (the
  spellbook is the spec detector), so kit-fidelity KPIs need the real
  build.

Suggested next drill: 2v2 with the disc priest (§13.2 — both halves now
fleshed), watching the ally lane (Intervene stays legacy-only, W11) and
the manaWar term interplay.

**Audit closed: 62 inventory rows = 34 DECL + 27 EXCLUDED + 1 BLOCKED
(§ Inventory) — zero warrior abilities unaccounted.**
