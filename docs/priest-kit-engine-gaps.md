# Priest class pass — inventory + engine gaps (open items)

Written 2026-07-18 while fleshing out the disc kit
(`src/casting/kits/ArenaBotsKitPriest.cpp`, from
`docs/class-guides/wotlk-disc-priest-gladiator-guide.md`); pruned the
same day after engine slice 1 (`f4d8ec7..7ff6b6b`) landed and the kit
refresh consumed it; **kit-audit pass** (`kit-audit-instruction.md`)
same day added the `## Inventory` section below — every priest ability
accounted for, nothing silently missing. **Resolved gaps are removed**
— the full round-1 evidence lives in this file's git history.
P-numbers are stable (kit comments reference them); round-2 discoveries
are N-numbered. Findings shared with the warrior pass reference their
W-numbers (`docs/warrior-kit-engine-gaps.md`).

Resolved and removed, one line each for the record: **P1** spec window
(`MAX_SPECS` 32); **P2** the ally lane (heals/absorbs — remainder in
N1); **P3** script-resolved spells (Penance dual-polarity + channel
plant, PoM, Binding self-heal); **P4** the mana-war surface (track
power + `powerBurnedFrac` + value term — the kit's burn selector reads
the view); **P7** cast identity (`castSpellId`/`castTargetGuid` —
consumed by the kit's SwDeathBreak entry).

Cross-kit handoff (warrior session's lane, not touched here): Berserker
Rage wants the `ROLE_ANSWER` tag — the priest's §3.3 forcing cycle vs
warriors reads the enemy answer clock, and BR is the answer that
matters most in RP-vs-warrior.

---

## Inventory (kit-audit pass, 2026-07-18)

Exhaustive enumeration of every priest ability at 80 per
`docs/kit-audit-instruction.md`: every trainable spell (all trees,
including doctrine-omitted ones), off-spec talents, racials, and item
actions. **Every row has exactly one fate** — DECL (in the kit),
EXCLUDED (out, with reason), or BLOCKED (belongs but a layer can't
deliver). Nothing is absent. Ranked heads verified against
`spell_ranks` on this core; singles cross-checked via
`spell_script_names`. The audit added one DECL the prior pass missed:
**Prayer of Healing (596)** — §3.5 names it as the free-window group
topper and an Inner Focus weld target.

### DECL — in the kit (32 decls, 34 entries)

Two spells carry a second entry (one decl, two policies): SW:D 32379
(execute + the P7 self-break), Dispel Magic 527 (defensive CC-strip +
offensive ward-purge).

| Spell | id | Role in walk |
|---|---|---|
| Power Word: Shield | 17 | pre-shield / absorb |
| Psychic Scream | 8122 | peel / window fear (PBAoE ≥2) |
| Penance | 47540 | first response to damage (dual-polarity) |
| Flash Heal | 2061 | pressure heal |
| Greater Heal | 2060 | free-window refill |
| Prayer of Healing | 596 | free-window group topper (audit add) |
| Renew | 139 | on-the-move HoT / dispel chaff |
| Prayer of Mending | 33076 | rolling on the trained mate |
| Binding Heal | 32546 | me+mate one cast |
| Holy Nova | 15237 | stealth denial (guarded) |
| Desperate Prayer | 13908 | instant self-save |
| Divine Hymn | 64843 | once-per-game covered channel |
| Pain Suppression | 33206 | TTD<6 save (self/mate) |
| Power Infusion | 10060 | defensive-self haste |
| Inner Focus | 14751 | free-cast prefix (GH weld) |
| Shadow Word: Pain | 589 | pressure DoT (CC-deconflicted) |
| Shadow Word: Death | 32379 | execute **+** CC self-break (P7) |
| Holy Fire | 14914 | free-window holy filler |
| Smite | 585 | free-window holy filler |
| Mana Burn | 8129 | mana-war win condition / kick bait |
| Devouring Plague | 2944 | self-sustain DoT |
| Shadowfiend | 34433 | mana return (calm window) |
| Hymn of Hope | 64901 | mana channel behind a reset |
| Fear Ward | 6346 | fear pre-empt (`ROLE_ANSWER`) |
| Shackle Undead | 9484 | Lichborne-DK reaction |
| Dispel Magic | 527 | CC-strip **+** offensive ward-purge |
| Mass Dispel | 32375 | bubble strip |
| Abolish Disease | 552 | DK disease cleanse |
| Every Man for Himself | 59752 | trinket-break (`ROLE_ANSWER`) |
| Power Word: Fortitude | 1243 | stamina upkeep |
| Divine Spirit | 14752 | spirit upkeep |
| Inner Fire | 588 | armor/SP upkeep (purge target) |

### EXCLUDED — out, with reason (26)

*Low-rank / superseded (3):* Lesser Heal 2050, Heal 2054 — superseded
by Flash/Greater Heal. Cure Disease 528 — Abolish Disease does the
same job periodically.

*Utility / no arena role (5):* Fade 586 (threat drop), Levitate 1706
(slow-fall), Resurrection 2006 (no arena rez), Mind Vision 2096
(scouting), Mind Soothe 453 (PvE aggro).

*Buffs out of doctrine (4):* Prayer of Fortitude 21562 & Prayer of
Spirit 27681 — group variants; single-target upkeep covers the 2-man
team (§2) at lower cost/no reagent. Shadow Protection 976 & Prayer of
Shadow Protection 27683 — resist buffs, situational, not in §2.3.

*Baseline shadow damage the disc build knows but doctrine omits (3):*
Mind Blast 8092, Mind Flay 15407, Mind Sear 48045 — §3.2 pressure is
SW:P/SW:D/Mana Burn/Holy Fire/Smite; these are legitimate DECL
candidates if a shadow-filler is ever wanted (Mind Flay channels
stationary, Mind Sear is AoE-only).

*Off-doctrine control (1):* Mind Control 605 — guide §3.3 explicitly
parks it (novelty ledge-knock only).

*Off-spec talents — unlearnable in the 57/14 disc build, so
spellbook-gated off automatically (9):* Circle of Healing 34861,
Guardian Spirit 47788, Lightwell 724 (Holy); Shadowform 15473,
Vampiric Embrace 15286, Vampiric Touch 34914, Silence 15487, Psychic
Horror 64044, Dispersion 47585 (Shadow). **Silence would be a strong
DECL in a shadow build** — the registry's reserved spec key is where
that ordering would live.

*Passive racials (1 grouped):* The Human Spirit, Diplomacy, weapon
specializations — no cast.

### BLOCKED — belongs, but a layer can't deliver (2)

| Ability | id / lane | Blocked on |
|---|---|---|
| PvP Medallion (trinket break) | 42292, item lane | no item-active action class; item cooldowns invisible to the answer economy (**N3**). The Human flagship uses EMFH (decl'd) for the break — a non-human build needs this. |
| On-use trinkets / engineering actives | item lane | same item-lane block (**N3**); relevant only if drill gear carries them (Battlemaster's on-use heal, etc.). |

**Counts: inventory 60 = 32 DECL + 26 EXCLUDED + 2 BLOCKED.** Zero
unaccounted rows against the priest trainer + Human racials + item
lane.

---

## P5 — dispel: no value term, no dispellable-aura surface, MD immunity clash

Three distinct engine asks:

1. **A dispellable-aura read on tracks/snapshot**: which auras stand on
   each unit, their `Dispel` type, mechanic class, and worth. The kit
   hand-scans `GetAppliedAuras()` live for the legacy walk (CC off
   allies, Fear Ward purges, disease cleanses), but the engine can't
   see any of it.
2. **A dispel value term**: defensive (stopped-CC seconds — poly off
   the mate is tempo-positive every time) and offensive (enemy ward
   before our scream window, shields pre-window). Includes the punish
   model: UA carriers are never-dispel (the kit hand-guards with the
   UA rank list).
3. **Mass Dispel vs the T2 immunity veto**: MD's job is stripping
   Divine Shield/Ice Block/HoP — exactly the auras that make T2 answer
   "immune". Same shape as the warrior's Shattering Throw workaround
   (hand T1+range check, skip T2). The model wants a per-spell
   "pierces/removes immunity" bit so these stop needing bespoke
   bypasses.

## P6 — no aura-consumption events or ICD clocks (Rapture accounting)

§4.2 doctrine needs: own Rapture ICD (~12s, started when a shield is
fully consumed/dispelled/expires) and the enemy priest's, to time
shield spending and purges. The model has no concept of aura-consumed
events or internal cooldowns — nothing observes "shield broke" vs
"shield expired", and no clock exists for either side's Rapture. Fix
direction: a small aura-lifecycle event tap in perception (applied /
removed-with-reason) feeding named ICD clocks on `UnitTrack`, plus own-
side ICDs in the snapshot. The same tap is what sap-tag timing (§3.2,
tag the instant CC *ends*) and DR-window bookkeeping want.

## P8 — school lockouts still have no plannable model (remainder)

Run 18 made the silence AURA a gate clock — that half is done. Still
missing:

- Own school lockouts land as anonymous per-spell cooldowns
  (`Player::ProhibitSpellSchool` → `AddSpellCooldown`), so T1 blocks
  casting into them but the planner cannot reason "holy opens in 3.8s,
  bait shadow until then" — the §4.3 school-split/juke economy stays
  unbuildable.
- Enemy-side `kickLockoutMs` is still the flat 4000 stub
  (`ArenaBotsPerception.cpp`, "refine per-spell on demand"); per-
  interrupt lockout and range are derivable from the enemy books.
- The `SEM_HEAL_LOCKOUT_RISK` semantics bit exists and nothing consumes
  it — hard holy casts carry no lockout-exposure price.

## P9 — glyph/script-conditioned gates (save-button edition)

Pain Suppression is stunned-castable only with glyph aura 63248 — a
hard-coded core special case (`Spell.cpp`, "no other way to handle
it"). The spec's `allowWhileStunned` derives from the DBC attr alone,
so on unglyphed builds the model says yes and the oracle refuses; the
kit hand-mirrors the glyph check. The general fix is the W3/W4 family
extended to spell-script special cases: script-lifted (or script-
restricted) gates become model facts. The other half of the stunned-
save story — the legacy walk's blanket lost-control gate — is W7;
composite consequence in **N2**.

## P10 — Inner Focus has no binding primitive (remainder)

Borrowed Time now weaves in-line (`nextCastHasteMult` — resolved).
Inner Focus's binding rule (§3.5: never cast alone, always welded to
GH/MD/Hymn) still has no planner concept: the kit ships an adjacency
hack — the IF entry re-runs Greater Heal's own checks and sits
directly above GH in the walk so the pair fires across two ticks —
honest but fragile, and unavailable to the engine path. Wants: enabler
edges from a next-cast-modifier to the casts it improves, so the
search routes an expensive cast through the open charge.

## P11 — fake-casting needs an action class

§4.3.3/Appendix D is a whole doctrine (bait with Mana Burn, randomized
cancel windows, per-enemy learned kick latency, stretch mode after 2
jukes). The executor's `abortCurrent` one-shot is the mechanism, but
there is no action that *starts a cast intending to cancel*, no
per-enemy juke ledger, and no planner concept of a cast whose value is
the kick it eats. The kit deliberately does not fake today (Mana Burn
casts bait-style, un-gated by kick-safety, and eats real kicks —
priced as a win by doctrine but not by any code). Shares the
scheduled-cast primitive with **N5**.

## P12 — the answer economy: pricing and forks (remainder)

The surface is live: `ROLE_ANSWER` decls feed `answerReadyInSec` (the
kit tags Fear Ward + EMFH), and **forcing-vs-landing CC pricing now reads
it** — a disable landed while the break is up keeps only `FORCING_CC_FRAC`
of its value (baits the cooldown, never vetoed — the liveness rule holds).
Still missing: plan-level forks on answer state (§5.3.4 trinket forks —
choosing the *line* off the break, not just discounting a term), and
predictive Fear Ward (T-minus-4s of the enemy fear setup — blocked on
**N5**'s scheduled cast). The pricing is unit-level; its exact category
resolution is **N4** (no ward-vs-trinket lane dimension yet).

---

## Round 2 — new limitations (discovered consuming slice 1)

### N1 — the ally lane stops at Heal/Absorb

`EnumerateCands`' ally fan-out covers explicit-target heals/absorbs
only. Still un-enumerable at allies: **Pain Suppression on the mate**
(Buff kind — the guide's preferred PS target is the rogue), **ally
dispels** (Dispel kind — poly off the mate is priority 1 in §3.4),
**partner Power Infusion** (Buff), and movement-class friendlies
(warrior's Intervene). All remain walk-only. Also v1-documented in the
engine's own comments: ally-side aura gates are LIVE open-now reads —
no hold-for-ally-gate lines, per-target gate clocks booked.

### N2 — the save-under-CC hole is now the headline residual

Three separate residuals compound on the same doctrine: W5 (PS/EMFH
derive as Buff — no value term → the B5 gate refuses them on the
engine path), W7 (the legacy walk's blanket lost-control gate at
`PlanLegacy` — third sighting, still standing), and P9 (the glyph
lift). Net unchanged from round 1: **Pain Suppression under a stun and
EMFH out of CC cannot fire on any path.** Run-16's engine-side
evidence shows the cost is already being paid: "racial / Inner-Focus
lines riding banked motion" were the unemittable top-4 that forced the
MOVE-fallback machinery. Suggested order: W5's survival-buff term
first (PS = −40% incoming over 8s is straight selfSurvival currency),
walk per-spell gate second, both cheap.

### N3 — item-based answers are invisible to the answer economy

`answerReadyInSec` is built from **spell decls in the unit's book**.
The 3.3.5 Medallion is an ITEM — it exists in no book, so an enemy's
trinket status (the fork every §5.3.4 CC plan hinges on) cannot be
tracked at all. Only racial answers (EMFH, WotF, Berserker Rage-class)
are visible. Wants: item-cooldown reads folded into the same scan, or
an observed-cast ledger (trinket use is a visible spell cast —
42292/59752).

### N4 — one min-folded answer clock cannot express lanes

`answerReadyInSec` folds ALL tagged buttons to a single min. A priest
whose Fear Ward is down but trinket is up reads "answer ready" — the
fear-lane forcing plan cannot distinguish "his fear answer is down for
100s" (scream lands full) from "his trinket is up" (scream forces the
trinket). §3.3's answer economy prices per LANE; the clock wants a
category dimension (fear-answer / incap-answer / universal-break) —
same shape as the DR lanes the tracker already models.

### N5 — no scheduled-cast primitive (SwDeathBreak's soft spot)

The SW:D self-break entry fires when a breakable CC cast on me is
inside its final 700ms — correctness depends on a walk/pump pass
landing inside that window. There is no "arm this cast for T-minus-X"
action; the same missing primitive underlies P11 (fake-casts: start,
then cancel at a chosen moment) and §5.2's T-minus-4s predictive ward.
One scheduled-cast primitive in the executor would serve all three.

---

## Deliberately NOT gaps (checked, working)

- **Weakened Soul / shield gating**: `ExcludeTargetAuraSpell` (6788) is
  derived DBC data — `CheckAuraGates` handles it per target. The
  selector skips WS carriers so the walk picks the other mate.
- **PW:S absorb value**: `Project()` computes `SPELL_AURA_SCHOOL_ABSORB`
  base points — the engine path prices shields (the B18 absorb-pool
  machinery consumes it).
- **Own school lockout safety**: lockouts land as per-spell cooldowns
  core-side, so T1 blocks casting into them (the *planning* gap is P8).
- **Renew/DoT clipping**: the executor's wait-for-drop guard already
  implements the 3.3.5 no-clip rule; kit conditions return "ticking"
  so the walk doesn't stall on armed refreshes.
- **Self-anchored PBAoE immunity scans** (scream, nova):
  `PBAoEVictims` + `SEM_PBAOE_BOTH_SLOTS` (findings 132/132b) work
  unchanged.

## Validation status + first-run watchlist (round 2)

Not built here (build stays on Mike's side per project rule). On the
first run with the refreshed kit:

- **SwDeathBreak's first live fire** is the new headline: expect it
  only when an enemy hard-casts a fear/poly-family spell AT Priestie
  (the pair drill needs a caster opponent — warriors never trigger
  it). A break that fires but the CC still lands = the N5 timing gap
  made real; capture the CAST timestamps vs the enemy cast-remain.
- **Penance in PLAN lines** now expected (P3 resolved) — its absence
  against a hurt mate is a NEW bug, the reverse of round 1. Watch the
  channel plant: Penance while moving should stop-then-channel, not
  die SPELL_FAILED_MOVING (run-18 executor fix).
- **CAST lines with `tgt=`** on shields/heals prove the ally lane
  (run-16 telemetry). Mana Burn picks should name the fattest mana
  pool — the selector reads tracks now; divergence from live truth is
  a perception-refresh bug, not a kit bug.
- `MODEL-DIVERGE entry=PainSuppression hand=no-glyph model=ok` on
  unglyphed stunned builds — still designed evidence (P9).
- Oracle-refusal BACKOFF streaks (new machinery): a button greying
  once a second every second is a model gap wedged politely — same
  bug-report status as ORACLE-MISS, capture both.
- **Prayer of Healing** (audit add) should fire only with 2+ mates
  hurt in a kick-safe window — a solo drill never triggers it; the
  pair/2v2 drill does. A PoH into a ready kick is a walk-order bug.
- **Drill-book curation** (audit note): the flagship kit is
  spellbook-gated, so any talent the drill Priestie lacks silently
  switches its entry off — verify she actually knows Penance / Pain
  Suppression / Power Infusion / Inner Focus / Divine Spirit (the disc
  talents) and Divine Hymn / Hymn of Hope (level-80 trains). A
  conscript-generated bot on a level-58-era book would show most of
  the kit dark; if CAST-PICK is thin, check the book before the kit.

Suggested first drill: re-run the casting drill (behaviour should
reproduce plus Penance emissions), then the warrior-vs-priest pair
drill for the ally lane, then any caster-opponent drill for
SwDeathBreak and the purge/answer chess.
