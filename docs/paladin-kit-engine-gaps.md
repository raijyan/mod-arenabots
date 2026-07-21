# Paladin class pass — inventory + engine gaps (open items)

Written 2026-07-18 while fleshing out the Holy kit
(`src/casting/kits/ArenaBotsKitPaladin.cpp`, from
`docs/class-guides/wotlk-holy-paladin-gladiator-guide.md`) — the fifth
proper class after warrior/priest/hunter/rogue, and the **second healer**
(so the priest's ally-lane / dispel / save-under-CC findings recur here
verbatim — referenced by their P/N numbers, not re-minted). The
**kit-audit pass** (`docs/kit-audit-instruction.md`) was run FIRST: every
paladin ability at 80 is accounted for below — DECL, EXCLUDED, or BLOCKED,
nothing silently absent. Rank-1 heads verified against `spell_ranks` +
`trainer_spell` (TrainerId 3, the class trainer, 174 rows → 52 distinct
heads) on this core, and named from `Spell.dbc` (field 136). Talent
actives and the Forbearance/marker gate were cross-checked against the
live DBC record (fields 26/27 `ExcludeCaster/TargetAuraSpell`).

Paladin-specific findings are **PA**-numbered. Shared findings keep their
origin number (**P** priest, **W** warrior, **N** round-2). The gaps doc
is the only channel to the engine session; per finding: what the kit
cannot express, the live evidence (code line), and a fix direction.

**Build status (2026-07-18):** the paladin TU compiles clean (zero
warnings, zero errors — verified in the docker build). The shared image
is currently RED on an unrelated concurrent kit
(`ArenaBotsKitMage.cpp:713` — `GetGuardianPets` does not exist on
`Player`); that is not this pass's file. Re-run once the mage TU is
fixed for a green worldserver.

---

## The defining constraint: one school (why P8/P11 are existential here)

Every Holy Paladin spell — heals, Cleanse, Hands, Holy Shock, Hammer of
Wrath, Judgement — is **Holy school** (guide §2). A landed interrupt on
any hardcast locks the *entire kit*: there is no off-school fallback the
way the priest drops to shadow. This re-prices two findings that were
"nice to have" for the priest into **structural** ones for the paladin:

- **P8 (school-lockout planning + the flat kick-lockout stub).** The
  `KickSafe` gate below is the priest's, but behind it the paladin has
  *nothing* — a mispriced kick doesn't cost one school, it costs the
  match. `kickLockoutMs` is still the flat 4000 stub
  (`ArenaBotsPerception.cpp`), so the planner cannot reason "holy opens
  in 3.8s, live on instants until then" — and for the paladin that IS
  the survival loop.
- **P11 (fake-casting has no action class).** §10.1's fake-cast doctrine
  (bait the one live kick with a cancelled FoL at the enemy's reaction
  latency, then hardcast through the burned cooldown) is the paladin's
  *primary* way to land a hardcast into a kicker. With no
  start-then-cancel primitive it cannot fake at all; the kit lives on
  instants (Holy Shock) and eats the exposure otherwise.

No new number — these are P8/P11 with the severity dial turned to max.
Both are the paladin's tier-1 asks.

---

## Inventory (kit-audit pass, 2026-07-18)

Sources unioned: `trainer_spell` TrainerId 3 (52 distinct rank-1 heads
after collapsing rank chains via `spell_ranks`), the Holy/Prot **talent
actives** the 51/20 build grants (not trainer-taught), **Human racials**,
and the **item lane** (PvP trinket / on-use). Every row has exactly one
fate.

### DECL — in the kit (29 decls, 30 walk entries)

Holy Shock carries two walk entries on one decl (heal job + offensive
weave), mirroring the priest's Penance/SW:D dual-policy pattern.

| Ability | id | Role in walk |
|---|---|---|
| Every Man for Himself | 59752 | universal CC break (racial, `ROLE_ANSWER`) |
| Divine Shield | 642 | panic immunity wall (`ROLE_ANSWER`, stun-castable) |
| Hand of Protection | 1022 | physical-immunity save (self/mate) |
| Lay on Hands | 633 | emergency full heal (`SEM_TTD_TRIGGER`) |
| Divine Protection | 498 | rotational 50% (guide-deviation — see PA-note) |
| Hand of Salvation | 1038 | glyphed self −20% while trained |
| Hand of Freedom | 1044 | snare/root break (warrior-comp keystone) |
| Hand of Sacrifice | 6940 | 30% of mate's damage redirected to self |
| Divine Sacrifice | 64205 | party −20% wall vs enemy cooldowns (talent) |
| Aura Mastery | 31821 | 6s party kick/silence immunity (talent, `ROLE_ANSWER`) |
| Hammer of Justice | 853 | peel / cross-CC / interrupt-by-stun |
| Cleanse | 4987 | landed magic/poison/disease CC off team (`ROLE_ANSWER`) |
| Sacred Shield | 53601 | absorb on the trained target (FoL-HoT enabler) |
| Divine Favor | 20216 | guaranteed-crit weld to Holy Shock (talent) |
| Holy Shock | 20473 | instant heal **+** offensive weave (talent) |
| Flash of Light | 19750 | pressure filler heal (`SEM_HEAL_LOCKOUT_RISK`) |
| Holy Light | 635 | big heal, kick-safe window (`SEM_HEAL_LOCKOUT_RISK`) |
| Beacon of Light | 53563 | heal-splash buff, maintained on self (talent) |
| Turn Evil | 10326 | fear undead/demon pet |
| Judgement of Justice | 53407 | anti-kite speed-cap tag |
| Judgement of Wisdom | 53408 | mana battery for mana partners |
| Judgement of Light | 20271 | heal-per-hit for melee partners |
| Hammer of Wrath | 24275 | execute pressure (<20%) |
| Avenging Wrath | 31884 | +20% heal/dmg sustain window |
| Divine Illumination | 31842 | −50% cost forced-pump window (talent) |
| Divine Plea | 54428 | +25% mana lull refill |
| Concentration Aura | 19746 | default aura (pushback/silence immunity) |
| Seal of Wisdom | 20166 | set-and-forget mana seal |
| Blessing of Kings | 20217 | stamina buff on both (one per target) |

**Guide-deviation note (Divine Protection 498):** guide §4 parks it as
"not available (Prot-tree depth not taken)". That is a factual error —
DP is a **baseline** instant 50%-damage-reduction on ~1 min cd (it even
shares the 61988 Forbearance marker, verified in the DBC). For an
"unkillable heal machine" it is free survival the guide omits, so this
kit DECLs it (held back while a real emergency wants the bubble slot).
Flagged loudly per the audit's "excluded/added must be visible" rule.

### EXCLUDED — out, with reason (32)

*Off-spec Prot/Ret casts, out of the 51/20 Holy build (8):* Consecration
26573 (AoE, breaks CC, mana sink), Holy Wrath 2812 (undead/demon AoE
stun, niche), Exorcism 879 (ret nuke), Holy Shield 20925 & Shield of
Righteousness 53600 (require shield-block, tanking), Avenger's Shield
31935 (Grand Crusader Prot talent — unlearnable in 51/20, spellbook-gated
off anyway), Seal of Vengeance 31801 (ret/prot DoT seal), Repentance
20066 (Ret talent — **would be a strong CC DECL in a ret build**; the
registry's reserved spec key is where that ordering lives).

*Tanking / threat, no arena role (4):* Righteous Fury 25780 (threat
aura), Righteous Defense 31789 (AoE taunt), Hand of Reckoning 62124
(single taunt), Divine Intervention 19752 (sac-self-to-immune-mate +
removes self from combat — extreme novelty).

*Superseded / redundant (3):* Purify 1152 (disease+poison only — Cleanse
is the magic-inclusive superset), Judgement 10321 (legacy TBC single
judgement — superseded by the three WotLK judgements; **note:** this
trainer teaches 10321, *not* the WotLK JoL 20271 the kit decls — see
watchlist), Seal of Justice 20164 (stun-proc seal, we rarely melee).

*Matchup-swap seals/blessings — one-per-slot, defaults chosen (10):*
Seal of Light 20165 (melee-sustain swap; Wisdom default §8.3), Blessing
of Might 19740 & Greater 25782, Blessing of Wisdom 19742 & Greater 25894,
Greater Blessing of Kings 25898, Greater Blessing of Sanctuary 25899
(raid/reagent variants — single Kings covers the 2-man team), Devotion
Aura 465 & Retribution Aura 7294 (Concentration is the default aura).

*Situational resist auras (2):* Fire Resistance 19891, Frost Resistance
19888 — swapped only vs a specific school; Concentration default.

*No-cast / passive (5, grouped):* Plate Mail 750, Parry 3127
(proficiencies); Crusader Aura 32223 (mounted-only speed); Holy/Prot
passive talents (Illumination, Holy Guidance, Divine Guardian 53530,
Blessed Life…); Human passive racials (The Human Spirit, Diplomacy,
weapon specs).

### BLOCKED — belongs, but a layer can't deliver (3)

| Ability | id / lane | Blocked on |
|---|---|---|
| Shadow Resistance Aura (Aura-Mastery swap) | 19876 | **PA8** — the momentary Conc→ShadowRes swap paired with Aura Mastery vs a read fear-cast (§6.3) needs an aura-swap primitive; auras are an unmodeled exclusive self-buff group. |
| PvP Medallion (universal trinket break) | 42292, item lane | **N3** — no item-active action class; item cooldowns invisible to the answer economy. Human EMFH (decl'd) is the flagship's break; a non-Human build needs this. |
| On-use trinkets / engineering actives | item lane | **N3** — same item-lane block; relevant only if drill gear carries them (a non-Forbearance defensive on-use is §3.4 doctrine). |

**Counts: inventory 64 = 29 DECL + 32 EXCLUDED + 3 BLOCKED.** Zero
unaccounted rows against the paladin trainer (52 heads) + Holy/Prot
talent actives + Human racials + item lane.

---

## PA1 — Beacon of Light: no heal-splash routing model  ⟵ headline

Beacon copies **every heal you cast on others** to the beacon target.
The canonical state is *beacon on self, heal the partner* — so a partner
heal is worth `heal(partner) + splash(self)`, and the search sees only
the first term. Two distinct asks:

1. **Heal valuation ignores the splash.** `WorstFriendly`/the ally lane
   price a heal by its own target's bar; the second (beacon) unit it also
   tops is invisible. Partner heals are systematically under-valued vs
   self heals exactly when beacon-on-self is up. Fix direction: a
   heal-effect "also credits unit X for `min(overheal, deficitX)`" edge,
   fed by the beacon aura's stored target.
2. **The beacon flip is walk-only state.** Default self; flip to the
   partner when *we* are the trained one and self-casting (then
   self-heals splash to them). No model input decides the flip — the kit
   only *maintains* the buff on self today (`BeaconUsable`). The pump
   still works mechanically (splash is automatic in-game), so this is a
   valuation/policy gap, not a can't-function one.

Evidence: `ArenaBotsKitPaladin.cpp` `WorstFriendly` (comment marks the
blind spot), `BeaconUsable` maintains-on-self only. Related to the
priest **N1** (ally lane stops at Heal/Absorb) but deeper — it is a heal
*multiplier on a second unit*, not a second castable.

## PA2 — mutual-lock cooldowns: physics derived, lookahead missing

Verified in the DBC: Divine Shield (642) & Divine Protection (498) carry
`ExcludeCasterAuraSpell = 61988`; Hand of Protection (1022) carries
`ExcludeTargetAuraSpell = 61988`; Avenging Wrath (31884) carries
`ExcludeCasterAuraSpell = 61987`. So the **physics** of the Forbearance
web (bubble/DP/BoP mutual exclusion) and the 30s wings↔bubble lock are
**already a derived aura gate** — `ModelUsable`/`CheckAuraGates` refuse
an illegal cast correctly, no hand mirror needed (listed under "NOT gaps"
below). What's missing is the **reservation / lookahead**:

- "Don't pop wings now — a bubble-forcing window is inside 30s" (§4, the
  signature wings-vs-bubble arbitration). The kit hand-proxies it
  (`AvengingWrathUsable` refuses while *we* are dying), which is coarse.
- The Forbearance *chess* (§6.2/§12.4) — which of bubble/DP/BoP/LoH to
  spend, knowing they share the 2-min slot and the enemy's kill script —
  needs enemy-kill-window lookahead the planner has no term for.

Fix direction: a "this cast reserves button B for N seconds" edge that
the survival scorer can price against a *predicted* future need — the
same predictive machinery **N5** (scheduled cast) and §11's "bubble on
the window, not the health bar" want.

**Exception found — Lay on Hands (633) has NO DBC marker gate**
(`ExcludeCaster/TargetAuraSpell = 0`), yet it must not land on a
Forbearance carrier. The kit hand-mirrors the check (`LohVictimGuid`
skips 25771 carriers), same shape as the priest's glyph mirror (**P9**):
a script/spell-group gate that isn't DBC data and so isn't derived.

## PA3 — conditional heal riders (Sacred Shield → Flash of Light HoT)

Flash of Light on a **Sacred-Shield** target leaves a 12s HoT worth 100%
of the heal (guide §4) — FoL-on-the-shielded-mate is dramatically better
than its tooltip. `Project()` computes direct heal effects but does not
value a **proc gated by a target aura** (the HoT is a spell-script
trigger keyed on the target's Sacred Shield). So the search prices FoL
identically on shielded and unshielded targets. The kit hand-prefers the
shielded target as a tie-break (`FlashTargetGuid`), but the *magnitude*
is invisible. Same family as the priest's Borrowed Time (resolved) but
**target-conditional** rather than a self next-cast rider — the fix is a
conditional-rider term keyed on target-aura presence.

## PA4 — Judgement of Justice: speed-cap value lives in the mover, not a heal/damage term

JoJ applies "target cannot exceed 100% movement speed" — it neutralises
sprint/travel/Aspect-of-the-Pack kiting but does nothing to a
non-boosting target. Its value is entirely **anti-kite**: it lives in the
movement scorer's chaser-reconnect term (does the enemy escape our
partner?), not in a damage/heal/CC term. W5's `utility` family added
`snarePct` (a *slow*), but a **speed-cap** is a different mechanic (caps,
doesn't reduce) and its worth is conditional on the enemy *trying* to use
a speed effect. Fix direction: a speed-cap flag in the W5 utility family
+ a coupling into the movement layer's kite/reconnect pricing (a
perfect-info paladin holds ~100% JoJ uptime on a chaser — the guide's
headline bot-exploit). Today it fires on a free global at the focus with
no value model.

## PA6 — damage-redirection defensives couple two health bars

Hand of Sacrifice (30% of mate's damage → self), Divine Sacrifice (30% of
*party* damage → self) and Divine Guardian (party −20%) all **move damage
between health bars**. TTD is computed per-unit (`UnitTrack.ttdSec =
health / net dps`), so the model cannot see that casting Sacrifice
*raises the mate's TTD and lowers ours*, nor that our own TTD gates
whether the redirect is survivable. The kit fires these on coarse proxies
(mate-TTD trigger + a self-health floor so we don't redirect into our own
death). Fix direction: a redirection term that, for the projection
window, subtracts a damage fraction from the protected unit's dps and
adds it to the caster's — the same shape the death-clock already runs,
just cross-unit.

## PA7 — cancel-aura has no action class

Divine Plea (−50% healing while active — cancel the instant burst
starts), Divine Sacrifice (cancel below the safety band, §6.3), Hand of
Salvation, and dropping Divine Shield early are all **cancel-aura**
decisions. The executor can *start* a cast but cannot *remove the bot's
own buff* as an action. Consequence: the kit must gate these
conservatively (e.g. `DivinePleaUsable` only starts Plea when the team is
genuinely safe, because it cannot yank the −50% when burst lands),
leaving real value on the table (humans ride Plea aggressively *because*
they can cancel it). Fix direction: a `CancelAura(spellId)` action the
planner can schedule, priced by the state it restores.

## PA8 — auras and seals are exclusive self-buff GROUPS, not stances

The paladin has **two** orthogonal "one active at a time" self-buff
families — auras (Concentration/Devotion/Shadow-Res/…) and seals
(Wisdom/Light/Justice/…) — neither of which is a shapeshift stance
(`grantsStanceMask` is empty; they derive as `EffectKind::Buff`). So the
model has no concept of "keep exactly Concentration up" or "swap to
Shadow Resistance for 2 GCDs then back". The kit sidesteps it by
**decl'ing only one** of each (Concentration, Seal of Wisdom) — which
keeps the right one up but cannot express the Aura-Mastery Shadow-Res
swap (BLOCKED above) or per-matchup seal/aura selection. Fix direction:
a named exclusive-group id on `AbilitySpec` (like the stance group but
data-defined), so the model knows casting one displaces its siblings and
can plan a momentary swap-and-restore.

## PA9 — Aura Mastery: no "temporary kick-gate-lift" enabler window

Aura Mastery is the class's *license to hardcast into live kicks* — 6s of
party interrupt/silence immunity (§6.3). It should function as an
**enabler**: while it runs, the `KickSafe` gate is lifted and otherwise-
illegal Holy Light/FoL become legal. The `enables[]` edge concept exists
(stance→ability, generator→cost) but only for *standing* prerequisites,
not a *timed immunity window*. The kit fires AM on a coarse trigger ("a
hardcast heal is needed AND a kick is ready", `AuraMasteryUsable`) but
cannot then *route the search through the opened window*. Fix direction:
a time-boxed enabler that suppresses the `interruptRisk`/`KickSafe` term
for its duration — ties directly to P8 (the school-lockout planner).

## PA10 — buff negative-side-effect on ally output (BoP turns off a melee partner)

Hand of Protection on a warrior/rogue partner grants physical immunity
**but disables the partner's own physical abilities** — on a melee mate
it is a healer-emergency tool, never a value trade (guide §4). The ally-
buff value model has no notion of a buff that *reduces the target's own
output*; a naive scorer would happily BoP the warrior mid-swing. The kit
hand-orders BoP self-first and gates the mate branch to a dying-TTD
emergency. Niche, but it belongs on the record: friendly-buff pricing
needs a self-output-cost term for anti-synergy buffs.

---

## Shared findings the paladin also hits (no new number)

- **P5 (Cleanse: no dispellable-aura surface / no value term / UA
  guard).** Identical to the priest — the kit hand-scans
  `GetAppliedAuras()` live (`CleanseVictimGuid`), skips UA carriers, and
  the engine sees none of it. Paladin Cleanse spans magic+poison+disease
  (one each), so the surface must carry `Dispel` type per aura.
- **N1 (ally lane stops at Heal/Absorb).** Every Hand (Freedom, BoP,
  Sacrifice, Salvation), Beacon-on-partner, and Blessing-on-mate is a
  Buff/other kind the ally fan-out can't enumerate — all walk-only here.
- **N2 / W5 / W7 (save-under-CC + valueless buffs + blanket lost-control
  gate).** EMFH and the stunned-castable Divine Shield ride
  `KIT_ALLOW_WHILE_STUNNED` on the walk, but as valueless Buffs to the
  search (W5) and behind the legacy blanket lost-control gate (W7) they
  cannot fire from inside CC on the engine path — same residual as the
  priest's Pain Suppression.
- **N3 (item answers invisible).** The PvP Medallion is an item, in no
  book — a non-Human paladin's trinket is untrackable by the answer
  economy. `hasItemBreak` is the first slice; the full clock is N4.
- **N4 (single min-folded answer clock).** The paladin's answer set is
  layered (Aura Mastery = silence/kick lane; EMFH/trinket = universal;
  Divine Shield = universal but Forbearance-gated) — one folded min
  cannot tell the enemy planner which lane its setup forces.
- **N5 (no scheduled-cast primitive).** §11's "bubble on the window, not
  the health bar" and §5.2's pre-emptive answers need arm-at-T-minus-X —
  the same primitive P11 (fake-cast) and PA2 (reservation) want.
- **P8 / P11.** See the one-school section — existential here.

---

## Deliberately NOT gaps (checked, working)

- **Forbearance / bubble / wings mutual exclusion is DERIVED.** Verified
  in the live DBC: 642/498 gate on `ExcludeCasterAuraSpell = 61988`, 1022
  on `ExcludeTargetAuraSpell = 61988`, 31884 on `ExcludeCasterAuraSpell =
  61987`. `CheckAuraGates` refuses an illegal cast per target — the kit
  does **not** hand-mirror these (contrast the priest's Weakened Soul,
  same mechanism). Only the *lookahead* is missing (PA2), and only Lay on
  Hands needs a hand mirror (no DBC marker on 633).
- **DR gates** (HoJ shares Controlled-Stun DR with Charge/Kidney/Gnaw;
  Turn Evil shares Fear DR): `ModelUsable` prices `dr:*` from the derived
  `drGroup` — the §10.2 DR ledger's physics is already there.
- **Spellbook spec-detection.** Talent actives (Beacon, Aura Mastery,
  Divine Favor/Illumination, Divine Sacrifice, Holy Shock) gate on the
  bot's real book via `HighestKnownRank` — a non-Holy paladin silently
  drops them. Same mechanism as the priest's disc-talent detection.
- **PBAoE immunity scans:** n/a for the paladin (no self-anchored hostile
  AoE in the Holy kit).

---

## Tier-list triage (engine session)

**Tier 1 — the paladin cannot be itself without these:**
- **P8** (school-lockout planner + per-interrupt kick lockout/range) —
  existential for a one-school class; the whole survival loop is "which
  instants live while holy is exposed".
- **PA1** (Beacon heal-splash valuation) — the class's signature
  throughput mechanic; without it partner-healing is under-valued every
  tick beacon-on-self is up.
**Tier 2 — large value, shared machinery:**
- **P11 / N5** (fake-cast + scheduled-cast primitive) — the paladin's
  primary hardcast-into-kicker tech and the "bubble on the window" rule.
- **PA2** (mutual-lock reservation / Forbearance chess) — wings↔bubble
  arbitration and which immunity to spend.
- **P5 + N1** (dispel surface/value + ally-lane Buffs/Hands) — Cleanse
  reflex and every Hand on the partner.
- **PA7** (cancel-aura action) — Divine Plea/Sacrifice ride aggressively
  once cancellable.

**Tier 3 — refinements:**
- **PA3** (Sacred-Shield → FoL HoT rider), **PA4** (speed-cap value +
  mover coupling), **PA6** (damage-redirection TTD coupling), **PA8**
  (exclusive self-buff groups + aura swap), **PA9** (Aura-Mastery enabler
  window), **PA10** (BoP anti-synergy), **N3/N4** (item answers / answer
  lanes), and the §8.3 judgement-selection policy (Light/Wisdom/Justice
  by partner archetype — the walk defaults to Justice since all three
  share cooldown and gate identically).

---

## First-run watchlist

Not built-and-benched here (build stays on Mike's side; and the shared
image is currently red on the concurrent mage TU). On the first paladin
drill with a green build:

- **Drill-book curation is the first check.** The kit is spellbook-gated,
  so any talent/spell the drill paladin lacks silently switches its entry
  off. Verify she actually knows the talent actives (Beacon 53563, Aura
  Mastery 31821, Divine Favor 20216, Divine Illumination 31842, Divine
  Sacrifice 64205, Holy Shock 20473) and — **critically — which
  Judgement she has.** This core's TrainerId-3 teaches the legacy
  Judgement 10321, *not* the WotLK Judgement of Light 20271 the kit
  decls; JoJ 53407 / JoW 53408 *are* trainer-taught. If judgements read
  dark in CAST-PICK, the drill book's judgement ids are the first
  suspect (rank-check per the audit).
- **Beacon should sit on self and stay lit** (`BeaconUsable` → "active"
  once up). Partner heals firing while the self-beacon is up is the PA1
  behaviour working mechanically even though the value is blind.
- **KickSafe must gate every hardcast** (FoL/HoL/Turn-Evil). A Holy Light
  CAST into a ready kick is the cardinal §2 sin — capture it; it means
  the flat-lockout stub (P8) mispriced the window.
- **Divine Shield / EMFH under CC:** expect them refused on the engine
  path (N2/W5/W7) even though the walk allows them — designed evidence,
  not a bug, until W5's survival-buff term lands.
- **Forbearance chess:** watch for the derived gate refusing bubble/DP/BoP
  while the 61988 marker is up (correct), and for LoH refusing a
  Forbearance carrier (the PA2 hand mirror). A bubble *cast* while marker
  up would be a real regression.
- **`MODEL-DIVERGE`** on any entry where the hand gate and the model
  disagree — expected on LoH (hand Forbearance mirror) and the
  Aura-Mastery/kick trigger; anywhere else is a finding.
- **Judgement of Justice range (PA5 landed):** JoJ should now reach its
  talented 40y (Enlightened Judgements) and glyphed HoJ 15y. A `range:max`
  streak on JoJ against a kiter inside 40y would mean the SPELLMOD_RANGE
  isn't reaching the spec — regression, not the old base-range gate.

Suggested first drills: the solo casting drill (heal-string + Sacred
Shield + Cleanse reflexes reproduce), then the **warrior + paladin** pair
drill (the flagship §12.1 comp — Freedom-on-warrior, ally-lane Hands,
Beacon splash), then a caster-opponent drill for the kick ledger / Aura
Mastery window.
