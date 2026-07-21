# Mage class pass — engine gaps (pass-back to the engine session)

Written 2026-07-18 while fleshing out the frost-mage flagship kit
(`src/casting/kits/ArenaBotsKitMage.cpp`, from
`docs/class-guides/wotlk-frost-mage-gladiator-guide.md`, 20/0/51), with
a full inventory audit (`docs/kit-audit-instruction.md`) closing the
book first. Every spell id below is verified against this core's
`Spell.dbc` and the world DB `spell_ranks` (rank-1 heads confirmed —
Ice Barrier r1 is **11426**, not the guide's 13031 which is rank 2).

The mage is the first **pure caster control platform** in the kit set,
and it stresses the engine in places the four melee/hybrid kits did not.
Two findings are genuine showstoppers for faithful frost play (**M1**
no caster kite, and the shared **ground-target** hole); three more block
the spec's signature combos (**M2** shatter co-timing, **M3** Cold Snap,
pet Freeze). The good news up front — several things the mage needs
**already work** and should NOT be chased:

- **Absorbs are priced.** Ice Barrier / Ice Block / wards derive as
  `EffectKind::Absorb` → `selfSurvival` (`ArenaBotsDecisionEngine.cpp:703-736`).
- **Snares are priced.** Frostbolt's 50% chill →
  `SPELL_AURA_MOD_DECREASE_SPEED` → `snarePct` → `SNARE_VALUE_SEC`
  (`ArenaBotsAbilityBook.cpp:137-141`). Torment-the-Weak's snare KPI is
  reachable.
- **Usable-while-stunned self-casts work.** Ice Block carries
  `SPELL_ATTR5_ALLOW_WHILE_STUNNED` natively and the whole
  `SEM_ALLOW_WHILE_STUNNED` path (T1 → EnumerateCands → executor) passes
  it (`ArenaBotsCastExecutor.cpp:45-54`). Ice Block / EMFH fire under CC.

Numbers reference the same files the other four docs do:
`ArenaBotsDecisionEngine.cpp`, `ArenaBotsMovePlanner.cpp`,
`ArenaBotsAbilityBook.cpp`, `ArenaBotsCastExecutor.cpp`,
`ArenaBotsDirectives.h`, `ArenaBotsPerception.h`. Shared findings keep
their original owning-class number (W/R/H/P/N); mage-unique ones are
**M1–M5**.

---

## Inventory (audit 2026-07-18)

Every ability a 20/0/51 frost mage at 80 can have, each assigned one
fate: **DECL** (an `AbilityDecl` line in `MAGE_DECLS`; two are decl'd but
sit dark / legacy-only — flagged), **EXCLUDED** (no decl, reason given),
**BLOCKED** (belongs but no layer can deliver it, not even dark). All ids
verified rank-1 heads vs `spell_ranks` + `Spell.dbc`. Off-spec talents
and off-race racials self-exclude via `HighestKnownRank` (unknown →
dropped from the book) but are listed so the diff against the mage
trainer list is zero.

**DECL — 28 abilities** (the `MAGE_DECLS` table; ≤ MAX_SPECS 32):

| Bucket | Abilities |
|---|---|
| Damage / bank (§5.1-5.5) | Frostbolt (116), Ice Lance (30455), Frostfire Bolt (44614)†, Fire Blast (2136), Cone of Cold (120) |
| Control (§5.7-5.13) | Frost Nova (122), Deep Freeze (44572), Polymorph (118)‡, Counterspell (2139), Blizzard (10)◇, Spellsteal (30449)◇, Remove Curse (475) |
| Windows / mobility (§5.19-5.22, §5.8) | Icy Veins (12472), Mirror Image (55342), Blink (1953), Water Elemental (31687)◇, Evocation (12051), Invisibility (66) |
| Defensive rack (§5.14-5.18) | Ice Barrier (11426), Frost Ward (6143), Fire Ward (543), Mana Shield (1463), Ice Block (45438), Cold Snap (11958)◇ |
| Racial | Every Man for Himself (59752) |
| Upkeep (§2.6) | Ice Armor (7302), Mage Armor (6117), Arcane Intellect (1459) |

† Frostfire Bolt fires **only** as the Brain Freeze instant (self-proc
`57761`, hand-read — M4/proc family).
‡ Polymorph targets the healer/off-focus via the **second hostile lane**
(`ccAssignment`) which the engine never reads — **W9**, legacy-only.
◇ decl'd but blocked-in-a-remainder (sits dark or legacy-only):
Blizzard → ground-target (R10/H11); Spellsteal → no steal effect/value
(P5); Water Elemental → summon works, the pet **Freeze command** is a
separate BLOCKED row (H3); Cold Snap → no cooldown-reset model (M3).

**EXCLUDED — 34 rows:**

*Off-school baseline (fire/arcane spells a frost build does not press):*
- Fireball (133), Scorch (2948), Pyroblast (11366), Flamestrike (2120),
  Blast Wave (11113), Dragon's Breath (31661), Living Bomb (44457) — fire
  school / fire-talent; frost casts Fire Blast + BF-Frostfire only.
- Arcane Explosion (1449), Arcane Missiles (5143), Arcane Blast (30451),
  Arcane Barrage (44425) — arcane nukes; Barrage is a deep-arcane talent.

*Armors superseded / off-spec:*
- Molten Armor (30482) — fire-crit PvE armor; Frost Armor (168) —
  low-level, superseded by Ice Armor. (Ice + Mage armor are the decl'd
  posture pair.)

*Situational / PvE buffs:*
- Arcane Brilliance (23028) — group version of Arcane Intellect (same
  slot); Dampen Magic (604) / Amplify Magic (1008) — PvE mitigation
  knobs; Detect Magic (2855) — vestigial.

*OOC utility (not a combat action the walk fires):*
- Conjure Food (587), Conjure Water (5504), Conjure Refreshment (42955),
  Conjure Mana Gem (759), Ritual of Refreshment (43987), Slow Fall (130),
  Teleport/Portal spells (city set, grouped) — pre-match / non-combat.

*Talent absent on 20/0/51 (self-excludes via spellbook):*
- Presence of Mind (12043) — arcane tier-5, unreached by the 20-pt frost
  arcane spread; Arcane Power (12042) — 40-arcane, impossible in-build.

*Racials (race-gated; flagship is Human → EMFH is the decl):*
- Will of the Forsaken (7744, Undead) — a `ROLE_ANSWER` decl on Undead;
  note it does NOT answer Polymorph (guide §1.4). Arcane Torrent (28730,
  Blood Elf) — silence+mana, an INTERRUPT/RESOURCE decl on BE. Escape
  Artist (20589, Gnome), Berserking (26297, Troll), Blood Fury (33702,
  Orc), Stoneform (20594, Dwarf), Shadowmeld (58984, NElf), Gift of the
  Naaru (59545, Draenei) — off-race.

*Not fireable actions:*
- Passives — Shatter, Ice Shards, Permafrost, Improved Blizzard, and the
  proc auras **Fingers of Frost** (44544 / talent 44543-44545),
  **Brain Freeze** (57761 / talent 44546-44549), **Frostbite** (12494),
  **Shattered Barrier** (55080). Not decl'd; FoF and Brain Freeze are
  **read** as gate inputs (hand `HasAura`, M4), never fired.

**BLOCKED — 2 rows:**
- **Water Elemental Freeze (33395)** — the pet-commanded, **ground-
  targeted** AoE root that is the entire FoF/Shatter setup engine (§5.8).
  Cannot be decl'd (not in the mage's own spellbook) and needs BOTH a pet-
  command lane (**H3**) and a dest-target order (**R10/H11**). The single
  biggest capability the mage is missing that the guide leans on.
- **On-use trinket / Mana Gem item / Battlemaster's** — the item lane
  (**N3**, now the fifth class to hit it). Cannot be decl'd; the §10.3
  mana gem is a line item in the mana budget and is invisible.

**Counts: 64 inventory rows = 28 DECL + 34 EXCLUDED + 2 BLOCKED.**
Grouped rows (teleports, off-race racials, passive pool) state their
boundary inline; every individually-castable flagship ability is
enumerated. Zero mage abilities unaccounted.

---

## M1 (remainder) — caster kite lands, but no strafe-on-the-move

The band-hold now covers casters: `WantsRangeBand(bot)` (ranged-auto OR a
caster whose book carries a hostile hard cast reaching ~28 yd) gates the
hunter's H2 machinery, so a frost mage holds ~25 yd, kites on contact and
no longer drives into melee (`ArenaBotsPerception.cpp` `IsCasterKiter` /
`WantsRangeBand`, `ArenaBotsMovePlanner.cpp` PlanChase band branch).

What is still open is the **strafe**: guide §7's "strafe, never pure
backpedal, and keep casting while repositioning". `MoveOrder.facing` (the
strafe field, `ArenaBotsDirectives.h:74`) exists but no planner writes it,
so the mage's instants (Ice Lance, Fire Blast — already `usableMoving`-
priced, `ArenaBotsDecisionEngine.cpp:561`) do not yet land while it repos-
itions, and hard casts don't bid the stay-window against a strafe path.
Fix direction: write `MoveOrder.facing` on the band-hold order (lateral
relative to the threat) and thread it through the move executor, so
instants fire on the move and a hard cast prices the stillness it needs.

## M2 — shatter co-timing (the ghost charge) has no primitive

Guide §6.1/§6.2: the kill is a Frostbolt whose **crit eligibility
snapshots at cast release**, with Ice Lance / Deep Freeze / BF-Frostfire
fired in the **same tick** so all resolve inside the Frozen state (two–
three ~75% crits in <1.5 s). The engine is strictly one CAST order per
emission; the executor fires one spell and returns while
`UNIT_STATE_CASTING` (`ArenaBotsCastExecutor.cpp:32-36`). Depth-2 lines
model **sequential GCD slots** (`[a>b]` = a cast then a GCD later), not
two spells co-timed to one release moment. The only same-frame second
press is the melee `onNextSwing` rider (`ArenaBotsDecisionEngine.cpp:289`)
— an auto-attack rider, not a queued instant.

**Fix direction:** either (a) a cast-completion hook that arms a chosen
instant to fire within ε of a hard cast's release, or (b) model the
Shatter snapshot as a value bonus — an instant fired within one batch of
a frost cast's release against a target that WILL be frozen at impact
gets the shatter crit multiplier priced in — so the beam prefers the
co-timed pair without needing a real second executor slot. Without this,
the frost kill is only ever the slow sequential version; the "single
highest-value mechanical upgrade injected execution buys" (guide §6.2) is
left on the table.

## M3 — Cold Snap resets frost cooldowns; no reset model

Cold Snap (11958) resets Ice Block, Ice Barrier, Icy Veins, Water
Elemental, Frost Nova and **Deep Freeze** (guide §5.18/§10.4) — the
class's whole double-spend economy (double Block, double pet, Deep II).
The enabler/clock model understands only **stance-grant** and **power-
generation** edges (`ArenaBotsAbilityBook.cpp:261-275`); there is no
"this cast resets those casts' cooldowns" edge, so Cold Snap derives as
a value-less Buff and **never fires on the engine path**. The kit gates
it by hand (fire only when Block or Deep is on CD and usable now), and
the cardinal audit line — *dying with Cold Snap unspent while Block sat
on cooldown* — is only catchable in legacy mode.

**Fix direction:** a reset edge — Cold Snap enumerates when ≥1 of its
reset targets is on cooldown AND that target's value-now is high (Block
while dying, Deep with the focus frozen). Price = the value of the reset
button, brought forward by its remaining cooldown. Small, self-contained,
and it is the only way the §10.4 doctrine lives on the engine path.

## M4 — the "Frozen" gate + FoF/Brain Freeze proc-consumption model

Two coupled holes that make Deep Freeze and the shatter economy hand-
only:

1. **No mechanic-class target-aura gate.** Deep Freeze is uncastable off
   a Frozen target (PHYSICS, §1.1) — a **root or freeze mechanic** on the
   victim. `CheckAuraGates` reads only a single-id `TargetAuraSpell` /
   `ExcludeTargetAuraSpell` (`ArenaBotsAbilityBook.cpp:512-526`) and
   `targetAuraState` for HEALTHLESS bars (`...DecisionEngine.cpp:375-384`).
   There is no "target under mechanic-mask X" gate, so the kit hand-reads
   `HasAuraWithMechanic(ROOT|FREEZE)` (legacy-only — `EnumerateCands`
   never calls kit conditions). Same shape as **R3** (cast-gate facts).
2. **No proc-consumption model.** Fingers of Frost (44544, "next spell
   treats target as frozen") and Brain Freeze (57761, "next Frostfire
   instant + free") are the exact shape of `HasIgnoreAuraState`
   (`ArenaBotsAbilityBook.cpp:352-359`, the Sudden-Death/TfB lift) — a
   self-proc that LIFTS a target-state gate. But there is no generic
   "self-proc Y satisfies target-frozen for the next cast" path, and
   Brain Freeze's **cast-time/cost override** (instant + free) has no
   model at all. This is the **W3-full / H8** proc-gate family, mage
   flavour.

**Fix direction:** (a) derive a mechanic-mask target gate (the kit
already carries `FROZEN_MECHANICS`); (b) extend the IGNORE_AURASTATE-style
lift so FoF satisfies the frozen gate for one cast, and consume-on-use
clocks so the beam knows the charge is spent; (c) a cast-time/cost
override read from Brain Freeze so BF-Frostfire projects as the instant
it is. FoF also needs to feed the **Shatter crit** into `Projection.
critChance` even when the victim carries no root aura (verify — see
watchlist).

## M5 — offensive/combat self-buffs (Icy Veins) price zero (= W5, mage flavour)

`selfBuff` earns `SETUP_VALUE_SEC` **only out of combat**, one-shot
(`ArenaBotsDecisionEngine.cpp:797-798`). The mage's window primers have
**no in-combat term**: **Icy Veins** (+20% haste + pushback immunity —
the §8.3 burst primer), **Mirror Image** (damage + threat scramble),
**Invisibility** (targeting reset). The engine will never press them; the
kit fires them on hand triggers (real death clock / pressure window). This
is the W5 / R17 / H6 buff-value family, in its **combat-cooldown**
flavour: a haste/damage window wants throughput-seconds (extra casts over
its duration), and pushback-immunity specifically wants "hard casts that
complete under melee contact that otherwise wouldn't" — the hidden half
of the Icy Veins tooltip and the whole reason it is a **defensive** cast-
through tool too (§5.19).

---

## Shared findings the mage is a new consumer of

- **R10 / H11 — ground-targeted casts.** Blizzard (channel at a ground
  point) and the pet Freeze circle have no dest-target order field
  (`CastOrder` is spellId + unit guid, `ArenaBotsDirectives.h:79-91`; the
  executor's only cast site is `bot->CastSpell(target, ...)`,
  `ArenaBotsCastExecutor.cpp:132`). Blizzard sits dark
  (`BlizzardUsable` returns `"no-ground-target"`). Third/fourth consumer.
- **H3 — pet-command lane.** Water Elemental **summon** works (normal
  cast); commanding its **Freeze** (33395) is impossible — there is no
  path to make a guardian cast its own spell. Second consumer (hunter pet
  was first). Combined with R10 (Freeze is ALSO ground-targeted), the
  mage's signature root/shatter setup is fully dark.
- **W9 — second hostile lane (`ccAssignment`).** The engine enumerates
  hostiles against `directive.focus` **only**
  (`ArenaBotsDecisionEngine.cpp:318-320`); `Directive.ccAssignment` is
  read by legacy kit target-selectors, never by the engine. The mage's
  **entire §11 control lattice** (sheep the healer while the kill target
  is the focus, §12.2/§13.2) is legacy-only until this lands. For a
  control platform this is nearly as load-bearing as M1.
- **R12 / H10 — interrupt timing (completion − ε)** and **P8 — school
  lockout model.** Counterspell has the raw data (`castRemainMs`,
  `castSpellId`, `ArenaBotsPerception.h:66-72`) but two gaps: tick-
  precision only for the last-tick rule, and CS's offensive value is
  modelled as "deny this cast," never "**lock the enemy's school 8 s**"
  (the window's roof, §9.1). Enemy `kickLockoutMs` is still the flat 4000
  stub (P8). The mage is the archetypal **producer** of the lockout the
  P8 consumer-side wants.
- **P11 — the school-split bait (fake-cast) needs an action class.**
  §9.4: hard-cast Polymorph as the **arcane** visible cast to bait the
  enemy kick — if they kick it, frost is open; if they hold, the sheep
  lands. There is no action that "starts a cast intending the kick it
  eats," and no per-enemy juke ledger. Shared with the priest's P11.
- **P5 — dispel/steal value + Spellsteal has NO effect mapping.**
  Remove Curse and Spellsteal both need a dispellable-aura surface and a
  value term (defensive decurse-seconds, offensive strip-the-ward). Worse:
  `DeriveEffect` maps `SPELL_EFFECT_DISPEL` but there is **no**
  `SPELL_EFFECT_STEAL_BENEFICIAL_BUFF` case, so **Spellsteal derives no
  kind and no value at all** — invisible to the engine, not merely
  unpriced. The kit curates by a hand `STEAL_LIST` (guide §5.12).
- **R14 — breakable-CC damage embargo, mage flavour.** The kit's
  `MageFireGuard` holds damage on a target under Poly/Sap/Gouge/Fear
  (breaks on damage) but — UNLIKE the rogue's guard — deliberately does
  NOT hold on **root/freeze/stun**, because a rooted/frozen/deep target is
  exactly the shatter kill. The engine has no breakable-CC embargo of
  either flavour; the mage's needs a **class-specific mechanic set** (the
  rogue's `BREAKABLE_CC_MECHANICS` includes FREEZE, which would embargo
  the mage's own shatter window).
- **H9 / R7 — the CC calendar / DR ledger has no owner.** The four-ledger
  lattice (§11: disorient/stun/root/silence, Poly+Deep+Nova+CS spliced)
  and the root-ledger budget (§11.2: Nova/pet-Freeze/Frostbite/Shattered
  Barrier all write one ledger) are team-brain material.
  `Directive.ccDrSchool` is the half-built channel; per-target multi-
  ledger chain planning is unbuilt.
- **N3 — item lane.** Trinket + Mana Gem (above).

---

## Tier list for the engine session (what to drain first)

1. **R10/H11 + H3 — ground-target order + pet-command lane.** Together
   they light up Water Elemental Freeze (the FoF/Shatter setup) and
   Blizzard. Two structural order-model features; the mage is now the
   heaviest consumer.
2. **W9 — second hostile lane (`ccAssignment`).** The §11 CC lattice is
   the mage's identity in MP/RM/RMP; sheeping the healer off-focus is
   currently legacy-only. Shared with warrior W9 / priest N-side.
3. **M4 — frozen-mechanic gate + FoF/Brain-Freeze proc model.** Makes
   Deep Freeze and the shatter economy fire on the engine path (R3 + W3
   families, mage flavour). Medium size; high leverage on damage.
4. **M5 / W5 — combat self-buff value term.** Unblocks Icy Veins (the
   burst primer), Mirror Image, Invisibility. Shared with every class.
5. **P5 — dispel/steal surface + value, incl. the missing Spellsteal
   effect case.** Spellsteal is invisible today; Remove Curse is value-
   less. Shared with the priest.
6. **M2 — shatter co-timing.** The signature combo's full power; a value-
   bonus model (option b) is the cheaper path.
7. **M3 — Cold Snap reset edge.** Self-contained; the only way §10.4
   double-spend lives on the engine path.
8. **R12/H10 + P8 — interrupt precision + enemy school-lockout model**,
   **P11 — fake-cast action class.** The §9 juke/lockout economy. Larger,
   shared, lower urgency (CS fires usefully on the coarse gate today).
9. **H9/R7 — CC calendar owner.** Team-brain; needed for full lattice
   play but not for a single mage to function.
10. **M1 (remainder) — strafe-on-the-move.** Band-hold kite landed; only
    `MoveOrder.facing` strafe (cast while repositioning) is left. Low
    urgency — the mage kites correctly without it, just backpedals.

## Validation status + watchlist

Kit authored 2026-07-18; registered in `kits/ArenaBotsKits.cpp`
(alongside the concurrently-added Paladin kit). Docker build status:
pending (see the build step). This kit has **not** been drilled yet —
the mage is the first caster; M1's band-hold has since landed so its
movement should hold the band, but the strafe remainder is still open.

**First-drill watchlist:**
- **M1 band-hold (landed):** expect the mage to HOLD ~25y, kite-leg out
  on contact, and NOT `PlanChase` into melee. It will pure-backpedal
  rather than strafe-cast (the M1 strafe remainder) — that is expected,
  not a kit bug. A mage driving to melee reach would be a regression in
  `WantsRangeBand`/`IsCasterKiter` (verify the drill mage's book actually
  carries a ≥28y hard cast — an under-specced book with no long hard cast
  reads as melee and falls back to PlanChase).
- **Verify the proc ids live on this core:** Fingers of Frost **44544**
  and Brain Freeze **57761** must actually be the applied buff auras the
  talents grant (agent-verified vs DBC, but confirm the talent grants
  them at spec time). Deep Freeze / Frostfire will read `no-proc` /
  `not-frozen` forever if the ids are wrong.
- **Deep Freeze frozen gate:** needs a rooted target to fire — validate
  against a Frost Nova / pet-Freeze root (pet-Freeze is blocked, so use
  Nova). Expect `not-frozen` greys otherwise, correctly.
- **Counterspell last-tick:** should fire only on a real enemy hard cast
  inside the 700 ms react window, never on a non-casting foe. Confirm the
  `castingNow`/`castRemainMs` sampling is fast enough not to miss short
  casts on a 50 ms tick.
- **Polymorph second lane:** targets `ccAssignment` (or nearest off-focus)
  — legacy path only; on the engine path it will target the focus (W9),
  which is wrong for a healer sheep. Watch that `MageFireGuard` holds
  Frostbolt/Ice Lance/Fire Blast off a sheeped target (no self-break) but
  does **not** hold them off a rooted/deep target (shatter must land).
- **Armor self-select:** Ice Armor should camp OOC with no flip-flop;
  Mage Armor reads `armored` behind it (comp swap is a gates decision).
- **Blizzard / Spellsteal / Cold Snap:** Blizzard must stay dark
  (`no-ground-target`) and never emit a CAST fail. Spellsteal fires only
  on a `STEAL_LIST` buff (legacy). Cold Snap holds unless Block/Deep are
  down and usable.
- **Shatter crit in Projection:** verify `Projection.critChance` reflects
  Shatter's +50% vs a frozen (or FoF-flagged) target — if it doesn't, the
  whole burst is under-valued even once M1/M4 land.

**Drill-bot curation (Mike's side):** the inventory assumes a properly-
specced 20/0/51 **Human** mage at 80 with Wrathful-era gear, a real frost
spellbook (Deep Freeze, Icy Veins, Cold Snap, Water Elemental, Ice
Barrier all learned), and the FoF/Brain Freeze talents. An under-specced
conscript book simply drops the unlearned decls (the spellbook is the
spec detector) — kit-fidelity KPIs need the real build. Suggested first
drill once M1 lands: 1v1 vs a melee to watch the band-hold, then the
§13 RM pair with the flagship rogue (both halves now fleshed).

**Audit closed: 64 inventory rows = 28 DECL + 34 EXCLUDED + 2 BLOCKED
(§ Inventory) — zero mage abilities unaccounted.**
