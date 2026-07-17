# The WotLK Subtlety Rogue at Gladiator Level — A Complete Playbook

Target: patch **3.3.5a** arena play. Written as a behavioural specification for a bot
that plays like the best human gladiators, but with *oracle information* — exact
server-side knowledge of enemy cooldowns, energy/mana, cast states, DR timers and
positions. Human guides say "watch for", "try to track", "predict"; this guide says
**know, and act on the exact value**.

A note on numbers: every cost, cooldown and duration below is the 3.3.5 tooltip value
*after* the talents/glyphs in this build. A bot must still read live values from
`SpellInfo` (`CalcPowerCost`, cooldown fields) rather than hardcoding — talents, glyphs
and item effects modify them, and core data is the ground truth.

---

## 1. Doctrine — what a Subtlety rogue is

Subtlety is not a damage spec. It is a **tempo and control spec** that converts short,
pre-planned bursts into kills during windows where the enemy's answers are provably
unavailable. Between windows, the rogue's job is:

1. **Control** — spend the deepest CC toolkit in the game (two stun DR categories,
   an incapacitate, a fear-category disorient, a disarm, a silence, an interrupt)
   to take enemies out of the fight, one at a time, on a DR budget.
2. **Attrition** — Wound Poison's −50% healing is permanent Mortal Strike pressure;
   kicks and CC on the healer bleed the enemy mana bar.
3. **Tempo** — stealth is the reset button. A rogue who is stealthed and un-engaged
   dictates when every fight starts. Never give that up for free.

The win condition is almost never "out-damage them". It is: **stack a window** (their
trinket down + their healer in full-duration CC + our burst cooldowns up + kill target's
defensives spent) **and script 6–8 seconds of perfect offense inside it**. Everything
else in the match is preparation for, or recovery from, those windows.

Damage outside a window is only worth its side effects: keeping Wound Poison stacked,
forcing defensive cooldowns, denying drinking, building combo points. Damage that
*breaks our own or our partner's CC* is strictly negative — the single most common
non-gladiator error, and the first hard rule for a bot:
**no damaging action may land on a target under breakable CC (own team's sap, gouge,
blind, polymorph, fear about to be juked, etc.) unless the plan explicitly calls the break.**

### How to read the rules in this guide

This guide will be executed to the letter, so the letter matters. Three meta-rules
govern every "never / always / hold" below:

1. **Only physics earns a true "never."** Casting into an *active* immunity (bubble
   running, Berserker Rage's 10s currently ticking, Cloak up against magic), out of
   range, out of LoS, or into full DR immunity is zero value. Those are the only
   absolute prohibitions in this document.
2. **A ready counter is a price, not a wall.** "Don't CC into a ready break," taken
   literally, deadlocks: the counter's cooldown is far shorter than the match, so the
   rule keeps it *permanently* ready and your CC *permanently* holstered — you've
   disabled your own button to protect theirs. Price the trade instead. Cheap CC
   into a ready counter **buys the counter**: a ~16-energy Sap that makes a warrior
   burn Berserker Rage means every fear-category CC on your team sticks until BR
   recharges; a fear pull on ready Will of the Forsaken also locks the undead's
   trinket for 45s; a Poly that pulls trinket sets up the kill inside the next Poly.
   Decline the purchase only when the price is wrong (Blind's 2-minute cooldown to
   burn a counter that recharges in well under a minute) or when the plan *needs* the
   full duration (see the linchpin rule, §5).
3. **Every hold has an expiry.** Rules that say "save / hold / don't spend yet" yield
   to two things: **lethal math** (any cooldown that prevents a death right now gets
   spent, whatever it was reserved for) and **match decay** (a window piece still
   unspent when the match is decided was played wrong). Dying — or winning — with
   majors ready is the cardinal audit failure. A half-wasted cooldown that changes
   the outcome beats a perfectly preserved one that doesn't.

---

## 2. The build — 18/0/53 Shadowstep/Shadow Dance daggers

The canonical 3.3.5 gladiator spec. Point-for-point:

### Assassination (18)

| Talent | Ranks | Why |
|---|---|---|
| Improved Eviscerate | 3/3 | Eviscerate is the main PvP finisher (Rupture is muted by resilience and blocks restealth). |
| Malice | 5/5 | +5% crit, gateway. |
| Ruthlessness | 3/3 | 60% chance to keep 1 CP after a finisher — smooths Kidney → Eviscerate chains. |
| Puncturing Wounds | 3/3 | +10% Backstab crit — the bread-and-butter builder. |
| Vigor | 1/1 | +10 max energy (120 total with glyph). Bigger pool = bigger scripted bursts. |
| Lethality | 3/5 | +18% crit damage on builders. **Flex:** the last 3 Assassination points can move between Lethality and Remorseless Attacks. |

### Combat (0)
Nothing. (A niche variant takes Improved Gouge; the Dance build doesn't need it —
Gouge is a utility CC here, not a damage window, and points are too tight.)

### Subtlety (53)

| Talent | Ranks | Why |
|---|---|---|
| Relentless Strikes | 5/5 | 20%/CP to refund 25 energy on finishers — the engine of chain-finishing. |
| Master of Deception | 3/3 | Harder to spot in stealth. For a bot this defines the *enemy's detection radius*; keep it maxed so your approach geometry beats their reveal range. |
| Opportunity | 2/2 | +20% Backstab/Ambush/Garrote damage. |
| Dirty Tricks | 2/2 | +5 yd range and −50% cost on **Blind and Sap**. Blind at 30 yd is a defensive spell; Sap at 15 yd changes opener geometry. |
| Initiative | 3/3 | 100% extra combo point on Ambush/Garrote/Cheap Shot — openers start at 2–3 CP. |
| Improved Ambush | 2/2 | +50% Ambush crit. Dance Ambushes crit nearly always with Puncturing-style stacking. |
| Elusiveness | 2/2 | **−60s Vanish, −60s Blind, −30s Cloak of Shadows.** Vanish/Blind at 2 min, Cloak at 60s. The whole defensive economy runs through this. |
| Serrated Blades | 3/3 | Armor bypass on all attacks + Rupture value. **Flex:** swap to Honor Among Thieves 3/3 in RMP (see §14). |
| Preparation | 1/1 | The second life. Resets Vanish, Sprint, Evasion, Shadowstep (+ Dismantle/Kick/Blade Flurry with glyph). |
| Dirty Deeds | 2/2 | **Cheap Shot 60→40, Garrote 50→30 energy**, and +20% special damage vs targets below 35% — a built-in execute. |
| Master of Subtlety | 3/3 | +10% damage for 6s after leaving stealth (Vanish/restealth openers, *not* Dance itself). |
| Deadliness | 5/5 | +10% AP. |
| Premeditation | 1/1 | +2 CP from stealth, 20s CD, 30 yd. Openers start at 4–5 CP. |
| Cheat Death | 3/3 | Survive a killing blow at 10% HP, −90% damage taken for 3s, 60s ICD. This is *the* anti-cleave talent and the anchor of defensive planning. |
| Sinister Calling | 5/5 | +15% Agility, +5% Backstab/Hemorrhage. |
| Waylay | 2/2 | Ambush/Backstab apply a 50% snare — passive uptime tool; every Backstab re-snares. |
| Shadowstep | 1/1 | 20s CD (talented), 25 yd teleport behind target, +70% move speed 3s, +20% damage to next Ambush/Garrote. The mobility spine of the spec. |
| Filthy Tricks | 2/2 | −3 min Preparation, −10s Shadowstep/Premeditation, −10 energy Tricks/Distract. |
| Slaughter from the Shadows | 5/5 | **−20 energy on Backstab and Ambush** (both ~40 energy) — this is what makes Dance windows land 4+ Ambushes. |
| Shadow Dance | 1/1 | 6s (8s glyphed), 1 min CD: Sap, Garrote, Ambush, Cheap Shot, Premeditation usable out of stealth. The kill window. |

**RMP variant:** Serrated Blades 3/3 → **Honor Among Thieves 3/3** (combo point every
time a party member crits, 1s ICD). With a frost mage and shadow-hybrid priest critting
constantly, the rogue sits at 5 CP nearly permanently — Kidney Shot on demand is worth
more than Serrated Blades' armor bypass. In double-DPS-less 2v2 (rogue/healer), keep
Serrated Blades.

### Glyphs

| Slot | Glyph | Effect / reason |
|---|---|---|
| Major | **Shadow Dance** | 6s → 8s. One extra global's worth of window every minute. Non-negotiable. |
| Major | **Preparation** | Prep also resets **Dismantle, Kick, Blade Flurry**. A second Dismantle + second Kick inside one fight is a full extra peel-and-lockout cycle. Non-negotiable in arena. |
| Major | **Vigor** | +10 max energy → 120 pool. A pooled Dance opens with Premed + CS + 2 Ambushes before regen even matters. (Alternatives seen at high rating: Glyph of Cloak of Shadows −40% physical during Cloak vs double-melee; Glyph of Hemorrhage in sword variants. Default: Vigor.) |
| Minor | **Vanish** | +30% move speed for 2s on Vanish — helps both escape and vanish-sap repositioning. |
| Minor | **Distract** | +5 yd range. Distract is a real tool (see §7). |
| Minor | **Blurred Speed / Safe Fall** | Map-dependent afterthoughts. |

### Weapons, poisons, stats

- **Main hand: 1.8-speed dagger, Wound Poison.** All specials (Backstab, Ambush,
  Hemorrhage) scale off MH; 1.8 is the slowest PvP dagger speed and hits hardest per
  special. Wound Poison on the fast-proccing specials keeps the −50% healing debuff
  (15s) effectively permanent on the kill target.
- **Off hand: 1.4-speed dagger, Crippling Poison.** Fast OH = many poison procs =
  the 70% snare never falls off in melee. **Shiv** force-applies the OH poison — it is
  the "re-snare NOW" button, and swapping a Mind-Numbing OH vs caster teams
  (cast speed −30%) is a legitimate pre-match adaptation.
- Poison selection is per-*matchup*, not fixed: double-caster with no healer → consider
  Mind-Numbing OH; everything else → Crippling OH. Wound MH is universal (healing
  reduction wins arenas). Use item-ID/spell-ID based selection, not name matching —
  3.3.5 item data has broken rank entries (e.g. the known bad Crippling II item).
- **Stats:** 5% special hit (~164 rating) → **resilience to ~900–1100** → attack power
  → crit / armor pen. Resilience is the license to stay on a target during their window;
  a glass rogue forfeits every even trade.
- **Bandages count.** First Aid works in arena: 8s channel, heals a third of your bar,
  60s Recently Bandaged debuff. Gladiators bandage behind pillars during enemy CC
  downtime or while the enemy team is themselves CC'd. A bot should treat "safe 8s
  channel available + Recently Bandaged absent" as a standing recovery option.

---

## 3. Mechanics reference (the physics the plays are built on)

### Energy and combo points
- 120 max energy (Vigor + glyph), regen 10/sec, unaffected by haste.
- Talented costs: Backstab ~40 · Ambush ~40 · Cheap Shot 40 · Garrote 30 ·
  Hemorrhage 35 · Kidney 25 · Eviscerate 35 · Kick 25 · Gouge 45 · Blind ~13 (Dirty
  Tricks) · Sap ~16 · Shiv (base 20 + OH speed) · Dismantle 25 · Shadowstep 0.
  **Read live via `CalcPowerCost` — never hardcode.**
- Combo points live **on the target**. A swap loses them (Ruthlessness refunds one on
  finisher only). Plan finishers before swaps; with HAT this constraint nearly vanishes.
- **Pooling doctrine:** outside a window, float 60–90 energy. Full energy = wasted
  regen; empty energy = no answer when the window or the emergency arrives. Enter
  every planned Dance/Vanish window at ≥90; enter defensive phases at ≥50 (Kick 25 +
  Gouge 45 must always be affordable).

### Stealth
- Stealth movement −30% (Camouflage untaken; accept it), detection is a
  level/angle/distance cone — enemies see you later from behind. A bot with real
  positions should compute the actual detect radius per enemy and path outside it.
- **Vanish** breaks combat targeting and grants stealth; damage *already in the air*
  (a cast finishing, a ranged auto) can break it — cast Vanish when no projectile/cast
  is inbound (oracle knowledge makes "vanish-eaten-by-a-dot" a solved problem: don't
  vanish while dotted unless it's purely defensive).
- Enemy DoTs (SW:P, rogue poisons on you, warlock dots) make restealth impossible —
  symmetric warning: our own priest partner's SW:P on an enemy rogue denies *their*
  vanish (see §13).

### Positional rules
- **Backstab and Ambush require being behind the target** (server-side facing check).
  Perfect-information bots should orbit to the rear arc during stuns/casts as a
  standing micro-behaviour; a stunned target cannot turn.
- **Gouge requires the target to be facing you**; it breaks on any damage.

### The 3.3.5 diminishing-returns table (memorize; this is the CC economy)

Same category on the same target: 100% → 50% → 25% → immune. The DR window resets
**~15–18s after the last effect of that category ended** (plan on 18s for "wait for
fresh"; the server value is exact and a bot should read the real timer).
DR applies per *target*, per *category*.

| Category | Abilities that matter in arena |
|---|---|
| **Opener stuns** (own category!) | Cheap Shot, feral Pounce |
| **Controlled stuns** | Kidney Shot, Deep Freeze, Hammer of Justice, Shadowfury, Concussion Blow, Intercept/Charge stuns, Bash, Intimidation |
| **Incapacitates** | **Sap, Gouge, Polymorph, Freezing Trap, Repentance, Hungering Cold, Hex, Shackle, Wyvern Sting** |
| **Fears** | **Blind**, Fear, Psychic Scream, Howl of Terror, Intimidating Shout, Scare Beast |
| **Controlled roots** | Frost Nova, Entangling Roots |
| **Disorients** | Scatter Shot, Dragon's Breath |
| **Cyclone** | itself only |
| **Silences** | Silence, improved-CS/Garrote silences (separate from everything above) |

The five rules that fall out of this table (these ARE gladiator play):

1. **Cheap Shot and Kidney Shot never DR each other.** CS (4s) → Kidney (up to 6s) is
   ~10 seconds of stun from one class. That chain is the core kill window.
2. **Sap, Gouge and Polymorph all fight over one DR.** Sap → Gouge is half duration;
   a mage sheeping your sap target wastes both. Cross-target them or space them 18s+.
3. **Blind is a *fear*.** It DRs with Psychic Scream and warlock Fear. With a priest
   partner, Blind and Scream on the same target must be ≥18s apart or on different
   targets. Blind also **breaks on damage** — it's a CC of last resort or a scripted
   full-duration hold, never something you dot through.
4. **Kidney Shot and Deep Freeze share DR.** With a mage, stagger them (CS → Deep →
   half-Kidney is sometimes still correct inside a kill window — but *know* it's half).
5. **DR is per-target.** The cleanest chains put each category on a different enemy:
   Sap the healer (incap), CS+Kidney the kill target (two stun categories), Blind the
   third (fear). Nothing overlaps; everything runs full duration.

---

## 4. Ability ledger — every button and its law

Costs/CDs are talented values (see §3 note about live reads).

| Ability | Cost / CD | DR | Law |
|---|---|---|---|
| **Cheap Shot** | 40 / — | Opener stun | 4s stun, 2+1 CP (Initiative). Stealth/Dance only. The default opener on kill targets and the mid-Dance re-stun. |
| **Kidney Shot** | 25 / 20s | Controlled stun | 1s + 1s per CP (6s at 5). Spend it at 5 CP inside kill windows or as the premier peel. A cheap 1–2-CP Kidney is a peel, a cast-stop or a trinket-pull — spend it when those seconds are themselves the value; reserve 5-CP Kidneys for kill windows. |
| **Sap** | ~16 / — | Incapacitate | ~10s on players, breaks on damage, target must be out of combat. The tempo weapon: pre-fight saps, vanish-saps, stealth-hunting enemy rogues. A ready self-break (warrior's Berserker Rage) *reprices* a sap, it doesn't ban it — meta-rule 2 and §5's sap discipline; only an *active* immunity is a true no. |
| **Gouge** | 45 / 10s | Incapacitate | 4s, breaks on damage, needs target facing you. The emergency button: eat a melee's momentum, interrupt-without-Kick (it stops casts by incapacitating), create a bandage/heal gap. Respect its DR link to Sap/Poly. |
| **Blind** | ~13 / 2 min | **Fear** | 10s disorient, breaks on damage, 30 yd (Dirty Tricks). Three sanctioned uses: (a) full-duration hold on the healer during a kill window when incap DR is spent, (b) defensive stop on a killer (enemy rogue mid-Dance, warrior in Recklessness), (c) trinket-pull on a healer pre-window. Coordinate with priest Scream (shared DR). |
| **Garrote** | 30 / — | Silence cat. (its silence) | Opener from stealth/Dance: bleed + **3s silence**. The *correct* opener on casters — a silenced mage/priest/healer opener beats a CS opener (stun DR is more precious than silence DR, and the bleed denies their restealth… and yours: don't Garrote a target you plan to Sap later). |
| **Ambush** | ~40 / — | — | The damage opener/Dance filler. ~+50% crit talented, behind-only, stealth/Dance only. Shadowstep-buffed Ambush is the hardest single hit in the kit. |
| **Backstab** | ~40 / — | — | Main builder, behind-only, re-applies Waylay snare. When you can't get behind, Hemorrhage (usable frontal) is the fallback builder — but at gladiator level with movement control you are almost always behind. |
| **Eviscerate** | 35 / — | — | Main finisher. 5-CP Evis inside Dirty Deeds' sub-35% window is the execute. |
| **Slice and Dice / Rupture** | — | — | Situational. SnD only in long attrition vs teams you can't burst; Rupture only to deny enemy rogue/druid restealth or on plate in long games. Both are usually worse than Kidney/Evis. |
| **Kick** | 25 / 10s | Silence cat. (lockout) | 5s school lockout. The single most valuable button vs healers — see §7 interrupt doctrine. |
| **Shiv** | ~20+ / — | — | Guaranteed OH poison application, never crits, cheap. The re-Crippling button on targets trying to leave, and the poison applicator during Dismantle (disarmed *them*, not you). |
| **Dismantle** | 25 / 60s | — (disarm) | 10s disarm. Melee-window deleter: a Dismantled warrior/DK/enemy rogue during their burst is a dead cooldown. Glyphed Prep gives a second one. |
| **Shadowstep** | 0 / 20s | — | Teleport-behind + 70% speed + next Ambush/Garrote +20%. Uses, in priority: (1) reach a kill window target instantly, (2) reach a partner being trained (step to *their attacker*), (3) escape (step to a distant friendly/pet/totem-ranged target — in arena, step targets are limited; plan pathing). Free energy — it is never wrong on cost, only on cooldown economy. |
| **Shadow Dance** | — / 60s | — | 8s of stealth-openers without stealth. THE kill window. Full checklist in §8. |
| **Preparation** | — / ~5 min (Filthy Tricks) | — | Resets Vanish, Sprint, Evasion, Shadowstep (+ Dismantle, Kick with glyph). **Spend-before-Prep rule:** don't press Prep while Vanish/Sprint/Evasion/Shadowstep are still available — burn them first (the "prep-burn" doctrine) — *except* when the reset itself is the emergency and waiting to spend the others would cost the fight (meta-rule 3). Prep converts one fight's worth of defensives into two. |
| **Vanish** | — / 2 min | — | Dual-use, and the *plan* must declare which: **Offensive vanish** = restealth → Master of Subtlety +10% → Premed → new opener (usually vanish-sap on the healer → full re-opener on the kill target). **Defensive vanish** = drop targeting mid-enemy-burst (deletes a warrior's Recklessness swing, a chaos bolt in the air is the danger — time around inbound casts/projectiles). One press, one *declared* job — a half-defensive, half-offensive Vanish usually achieves neither; but if a defensive Vanish survives unbroken, upgrading it into a Premed-Sap or fresh opener afterwards is free. Oracle info decides which job the match state needs. |
| **Cloak of Shadows** | — / 60s | — | Wipes magic debuffs + 90% spell resist 5s. Pre-emptive vs scripted magic bursts (mage deep-shatter you can see coming, spread SW:P before vanish), reactive vs dots-blocking-restealth or a UA/dot stack. At 60s CD you cloak nearly every enemy caster window. |
| **Evasion** | — / 3 min | — | +50% dodge 15s. Anti-melee window. Timing preference, not prohibition: it earns most *after* the enemy's setup stun is spent (a stun ridden out under Evasion wastes those seconds), so when their stun is about to be forced anyway, let it land first. But Evasion obeys meta-rule 3 — 15s minus a 4s stun still dodges 11s, and dying with Evasion ready is the worst version of this trade. |
| **Sprint** | — / 3 min | — | Mobility burst; glyph-vanish covers short gaps, Sprint covers pillar-to-pillar rescues (the ward-rescue play: unstealth → Shadowstep the healer's attacker → Sprint the remainder). |
| **Tricks of the Trade** | ~5 / 30s | — | Partner's next damage +15% for 6s. In RM(P): Tricks the mage on every planned shatter window. Free win-more; macro it into window scripts. |
| **Premeditation** | — / 10s (talented) | — | +2 CP at 30 yd from stealth/Dance. Press it *on the way in*, every opener and every Dance. |
| **Distract** | ~20 / 30s | — | Turns enemies (out of combat) — deniably turns a healer away from your opener path, delays a gate-rush by turning runners. Also reveals your general position; use with intent. |
| **Deadly Throw / Fan of Knives** | — | — | DT: ranged finisher-snare on fleeing low-HP targets. FoK: stealth-breaker vs enemy openers when you *know* (oracle) a stealther is in the radius. |
| **PvP trinket** | — / 2 min | — | See trinket doctrine, §10. |

---

## 5. The opener — scripted, not improvised

The opener is decided **before the gates open**, from enemy comp knowledge, and
adjusted at first contact from oracle reads. The pieces:

**Pre-gate:** apply poisons, 120 energy, decide sap target + kill target + opener type,
position assignments with partners (who takes which arc).

**Sap discipline (the tempo coin-flip):**
- Sap the *enemy healer* by default: it buys a free 10s window on a DPS.
- Sap conditions (oracle-checkable): target reachable outside their team's detect
  umbrella; no partner plans Polymorph on that target inside 18s (shared DR); our
  team can convert the CC time (in position, cooldowns up). A ready self-break
  (Berserker Rage on warriors — on this core it breaks Sap) doesn't forbid the sap,
  it **reprices** it (meta-rule 2): ~16 energy for one enemy global plus the counter
  burned is usually still profitable, and deliberately good when a partner wants that
  counter gone — BR down means fear-category CC sticks until it recharges. What a
  breakable sap must never be is the **linchpin**: don't build a kill window on 10
  seconds the target can cancel. Trinket, likewise, is fine to pull with Sap — but
  the plan has to survive the pull.
- **Sap is an intercept, not a chase.** Hold a position between your healer and the
  victim's path; never trail a moving target across the map while your team is engaged
  — a sap that lands 8 seconds late costs more than it buys. If the intended victim
  enters combat, prune the plan instantly and convert to the opener.
- Vs enemy stealthers: **stealth-hunt**. With oracle positions, path to the enemy
  rogue/feral and open with Sap *on them* — winning the mirror stealth war usually
  decides the match. (Both teams' openers hinge on who is revealed first.)

**Opener selection on the kill target:**

| Target class of kill target | Opener | Why |
|---|---|---|
| Caster / healer | **Garrote** | 3s silence > 4s stun on a caster; saves opener-stun DR for a later Dance CS; bleed tax on their casting. |
| Melee / hunter | **Cheap Shot** | Stun beats silence on non-casters; 3 CP instantly. |
| Anything during a scripted team burst | **Shadowstep → Ambush** (+then CS) | Maximum damage front-load when partners supply the CC. |

**The standard solo-kill opener script** (vs a DPS, healer sapped):
Premed (→2 CP) → Shadowstep → Cheap Shot (→5 CP, 4s stun) → Backstab →
Kidney (fresh stun DR, ~5–6s) → Backstab/Evis → *by now Sap is ending; re-evaluate*.
That is ~10 seconds of stun on the kill target and 40–60% of a resilience-geared
health bar **without any cooldowns spent**. Dance is still up. That matters: **the
opener is free; the Dance is the kill.** Don't spend Dance to open unless the plan is
a gate-rush blitz with partner CC pre-committed.

**Opener holds:** while a legal sap is still pending, the team holds damage (no autos,
no dots) — one white swing converts a 10s sap into 4s of nothing. Release the hold the
moment the sap lands or becomes illegal. Never auto-attack out of your own stealth in
the gate phase.

---

## 6. Builder loop and energy law (between windows)

- Default action behind an enemy you're allowed to hit: **Backstab** (re-snares via
  Waylay). Can't reach the rear arc: **Hemorrhage** if specced pressure matters, else
  reposition — at this level, "can't get behind" means "target is turning with me",
  which a stun or partner root fixes.
- 5 CP outside a window → bank a **Kidney** for the next peel/window if within 20s of
  needing it, else **Eviscerate**.
- Maintain **Wound Poison on the kill target and the healer's likely heal target**
  (usually the same). Maintain **Crippling on whoever wants to leave you** — Shiv on
  demand.
- **Float 60–90 energy at all times outside scripted windows.** The bot rule: before
  any discretionary special, check `energy_after >= 45` (Kick 25 + margin) unless in a
  declared window. Never be the rogue who can't Kick the Greater Heal because he
  Backstabbed twice.
- Sub-35% is where enemies spend trinkets and defensive walls. Pushing a target there
  *outside* a window is fine — a forced wall is a ledger win your next Dance gets
  scheduled against (their wall recharges in 3–5 minutes; your window comes every
  60s). What's not fine is *chasing* the kill without control: don't spend window
  pieces (Dance, Vanish, your stun-DR budget) or overextend positionally on an
  uncontrolled sub-35 push. Pressure freely; commit inside windows.

**Interrupt doctrine (the healer lock):**
- Kick is held for **the heal that matters**, not the first cast you see. With oracle
  cast-state knowledge: Kick real casts only — a bot never bites fake-casts, which
  deletes the healer's main counterplay to interrupts.
- 5s school lockout: a Kicked holy paladin/priest is dead-school; follow immediately
  with damage, that lockout IS a mini-window.
- Rotation with partner interrupts (mage CS, priest—none): **ledger the lockouts.**
  Kick (10s CD) + mage Counterspell (24s) can cover alternating casts; assign: rogue
  kicks heals, mage CS's the *escape/CC* casts (poly, fear, cyclone), with one
  planner ensuring two interrupts aren't spent where one provably lands (see §14).
- No Kick available? **Gouge stops casts** (incap—mind the DR), **CS/Kidney stop
  casts**, **Blind stops casts**. Stopping a 2.5s heal with a stun you needed anyway is
  fine; burning Blind on a Flash Heal is a losing trade.

---

## 7. Movement, pillars and stealth tempo

- **Rear-arc orbit** is a standing behaviour: during every enemy stun/cast/channel,
  slide to the back arc for Backstab (they can't turn while stunned).
- **Pillar law (offense):** your kill target should be fought *away* from their
  healer's line of sight whenever the healer is CC'd or positioned wrong — drag fights
  around corners in the direction that lengthens the healer's path.
- **Pillar law (defense):** when trained, fight *on* a pillar edge: break LoS from
  casters each time their cast starts (oracle: you see the cast begin — step out of LoS
  before it completes; a bot can do this with perfect timing every single cast, which
  functionally deletes enemy caster damage while trained).
- **Stealth tempo:** un-engaged + stealthed = you are winning the clock. If the match
  state is bad (partner drinking, cooldowns down), *do nothing visible*. Deny the
  enemy team a target. Re-engage on your schedule. Stealth tempo is a luxury of a
  stable board, though: while your healer is being trained, your next global belongs
  to the rescue — and the best rescue often *comes from* stealth (an opener Cheap
  Shot on the trainer beats an unstealthed walk-in). Hiding to wait for a better
  moment while the healer's TTD burns is the failure mode.
- **Drink denial:** an enemy healer who drops combat to drink eats a Deadly Throw /
  FoK / re-opener within the first seconds. With oracle mana reads, deny drinks
  exactly when their mana is the win condition, and *allow* them (stay hidden) when
  you want the clock (their DPS partner exposed).
- **Disengage protocol (team reset):** healthy-stalemate resets — the team disengages
  behind LoS together, holds attacks, restealths what can restealth, forces the enemy
  to either chase into your re-opener or bleed the clock. Cancel the reset the moment
  the enemy commits to a chase on one member.

---

## 8. Shadow Dance — the kill window, as a checklist

Dance is not a damage cooldown; it is **8 seconds during which every opener rule is
suspended**. Sap, Garrote, Cheap Shot, Ambush, Premeditation — on anyone, from combat.

**Entry checklist (all oracle-checkable; a Dance that fails it is not a *kill* window —
see Dance cadence below for spending it as a control window instead):**
1. Kill target's **trinket status known and accounted for** (down, or the script
   includes pulling it with the first CS and re-stunning after).
2. Kill target's relevant **defensives down or covered** (bubble/BoP → needs priest MD
   or a different target; Ice Block → wait or force it first; Pain Suppression/
   Barkskin timers known).
3. **Enemy healer controlled for ≥5s of the window** — sapped-by-Dance (yes: Dance
   lets you Sap mid-combat if the healer is out of combat — rare; usually it's
   partner CC: fear, poly, HoJ) or dead-zoned behind a pillar with Crippling.
4. **Own energy ≥ 90**, ideally 110+; CP plan known (Premed off CD).
5. **Partner burst aligned** (Tricks of the Trade pre-cast on the mage; priest ready
   to cover the retaliation).

**The window script (vs 4s-stun DR fresh):**
Tricks partner → Dance → Premed → **Cheap Shot** (4s, opener DR — fresh even if you
CS'd the *opener* 15+s ago... it DRs only with itself/Pounce) → Ambush → Ambush →
**Kidney** (controlled-stun DR) → Ambush/Backstab → Eviscerate as they exit stun in
execute range. Two Ambushes ≈ 80 energy; Vigor pool + Relentless refunds + 8s of regen
(80) fund the whole script at ~200 effective energy.

**Mid-window adaptation (oracle):** the instant a defensive fires (PS, bubble, wall,
Dispersion, Blessing of Sacrifice), **stop spending specials** — pool, keep autos
rolling, hold the rest of the window's energy for the second after it expires. Never
Ambush into a 90% damage reduction. If the target dies early or is unkillable, spend
the remaining Dance seconds on a **Sap/Garrote of the healer** — a free silence or CC
that no other class can generate mid-combat.

**Dance cadence:** 1-minute cooldown means Dance is not sacred — an 80%-quality window
now beats a 100% window that never comes. A Dance into an unCC'd, trinket-up healer is
a 0% *kill* window — don't call it one. But if a real window can't be assembled before
the next Dance would be off cooldown anyway, spend this one for control value instead
of hoarding: a mid-combat Dance-Sap or Garrote-silence on the healer, or a burst that
forces the wall you want gone before the true window. Per meta-rule 3, the only
strictly wrong Dance is the one still unspent when the match is decided.

**Vanish as the second Dance:** offensive Vanish → Master of Subtlety +10% → Premed →
Sap healer → CS kill target is nearly a full extra window on a 2-min cooldown, and
Prep resets it. A gladiator rogue generates **4–5 opener-grade windows per long fight**
(opener, Dance, Vanish, Prep-Vanish, second Dance).

---

## 9. CC chain cookbook

Budgeted, per target, DR-clean:

**Full solo lockdown of one target (~20s):**
CS 4s (opener) → Kidney 6s (stun) → Gouge 4s (incap; needs facing, stop damage) →
Blind 10s (fear; stop damage). Four categories, zero overlap. Cost: Blind + Gouge
committed — reserve this for "healer must not exist for 20 seconds" plans.

**Kill-target stun weave (damage allowed):** CS → damage → Kidney → damage →
(18s later) CS again full. Opener stuns and controlled stuns alternate forever if you
space each category 18s+.

**Cross-target spread (the RMP special):** Sap healer (incap) pre-fight → CS+Kidney
kill target (stuns) → Blind third player (fear) as they answer → mage sheep = **illegal
on the sapped target for 18s** (shared DR) — sheep the third player *instead of* Blind,
or the healer after sap-DR fades. Someone on the team tracks (the bot: knows) every
target's four DR timers; no CC is cast into half-duration unless the plan says
"half is enough".

**Peel chains (defense, priciest last):** Crippling/Shiv → Gouge → Kidney →
Dismantle (vs melee) → Blind. Spend cheap first; Blind on a DPS is a defensive
emergency, a scripted window hold, or a deliberate counter/trinket pull (meta-rule 2)
— not a rotational button.

---

## 10. Trinkets, defensives, and the art of dying slowly

**PvP trinket doctrine (yours):** trinket breaks one CC, 2 min. Rules:
- Don't trinket a stun the math says you survive — eat the CS, keep the trinket for
  the Kidney/Deep Freeze the ledger says can follow. Trinket the first stun when it
  *is* the lethal one, or when no follow-up CC exists and the trapped seconds cost
  the match (your healer dying while you spectate).
- Always trinket instantly when: our healer cannot answer (CC'd/oom/dead-zoned) AND
  incoming damage during this CC is lethal-or-forces-Prep. Oracle math makes this
  exact: `damage_in_flight × cc_remaining > effective_hp_buffer` → trinket.
- Trinket **into** an action: trinket → Cloak/Vanish/Gouge in the same reaction, not
  trinket → stand there.

**Reading the train (you are the kill target):**
- Crippling everything in reach, Evasion when ≥2 melee are actually swinging (not
  before — with oracle info, when their stun-setups are spent), Dismantle the scariest
  weapon, Gouge the off-target melee, kite through partner (peels), pillar every
  caster cast, bandage in every gap, Cheat Death as the planned floor — your healer
  plays *around* Cheat Death: it's 3s of near-immunity they can pre-cast into.
- **Fight-or-flight rule:** if your TTK on the enemy kill target is meaningfully
  shorter than your own TTD, *do not retreat* — finishing the kill is the defense.
  Retreat only when the math says you die first.
- **Retreat geometry:** retreat legs bend **toward your healer** and their heal range,
  face-locked (backpedal splines/strafe so Backstab/Gouge/autos remain live) — never a
  straight flee away from the team.

**Ward rescue (healer is dying):** everything after your healer dies doesn't matter.
Healer TTD critical + 2 on them → unstealth if needed, **Shadowstep the attacker**,
Sprint the rest of the gap, Kidney/Dismantle/Blind the biggest hitter, body-block the
doorway. Spend anything — Blind, trinket-equivalent plays, the Dance itself — the
window you're saving them for doesn't exist if they're dead.

---

## 11. Target selection — TTK math, not habit

The kill target is a *continuously re-evaluated* output, not a gate decision:

- Score each enemy by **realistic time-to-kill** (their EHP through resil/armor/
  defensives-remaining ÷ our available burst) **minus their team's time-to-answer**
  (healer's CC state, range, mana, school lockouts).
- **"Kill the healer" is a strategy, not a reflex.** It's correct when the healer's
  TTK is within ~10s of the best DPS TTK (they're undergeared/oom/exposed) or when
  the comp starves without them (double-healer). Vs a 26s-TTD paladin with two
  squishy DPS, the paladin is the *CC target*, not the kill target.
- **Snipe rule:** any non-healer whose death no healer can currently answer
  (TTK ≤ ~8s, healer CC'd/LoS'd/oom) overrides all standing plans. Kill what is
  killable *now*.
- **Swap discipline:** a swap announcement means the whole team's next global is on
  the new target — half-swaps (rogue swaps, mage finishes old cast into old target)
  are how windows die. Combo points bias against swapping one global early; HAT
  removes the bias.
- **Mana is a kill condition.** Vs teams whose only win condition is their healer's
  mana, the entire mid-game is: Wound on their heal targets, Kick every real cast,
  CC the healer *off* drink, and win the 5-minute game. Subtlety is the best spec in
  the game at losing no resources while the enemy loses all of theirs.

---

## 12. The oracle addendum — what "beyond human" changes

Concrete rules a perfect-information bot enforces that humans only approximate:

1. **Cooldown ledger, exact.** Every enemy trinket, defensive, Berserker Rage, Ice
   Block, bubble, WotF timestamped. Windows are *scheduled* against this ledger,
   never guessed. Corollary: the ledger **prices** CC, it does not forbid it
   (meta-rule 2). CC into an *active* immunity is zero and genuinely banned; CC into
   a *ready* counter is a purchase, and burning the counter is often the point (Sap
   eats Berserker Rage → fear-category CC sticks until BR recharges; a fear pull on
   ready WotF also locks the undead's trinket 45s; Poly pulls trinket → kill inside
   the next Poly). Decline the purchase when the price is wrong (2-minute Blind for
   a sub-minute counter) or when the plan is a linchpin needing full duration.
2. **Cast-state truth.** Kick/Gouge only real casts — fake-casting, the healer's main
   tool against rogues, does nothing to you. Conversely: you never need to fake-cast,
   but your *casting partners* do — cover their real casts by CC'ing the interrupter
   (Kidney the kicker as the mage's Poly goes out).
3. **DR timers, exact.** Every CC lands at a *known* duration. Plans that need a
   full 10s Blind wait out the 18s or re-target; plans that only need 3s spend half-DR
   knowingly.
4. **Energy/mana omniscience.** Pool to the exact threshold the script needs; start
   windows the tick the enemy healer's mana can't cover the answer; deny drinks the
   second they start.
5. **Stealth detection math.** Path around every enemy's true detect radius; win every
   mirror-stealth hunt via exact positions (this is the single biggest oracle edge —
   the enemy rogue is simply visible to you).
6. **Projectile/cast awareness for Vanish.** Vanish only when nothing in flight will
   break it (or when eating the break is the plan).
7. **Positional perfection.** 100% Backstab uptime on stunned/casting targets; LoS
   broken on the frame enemy casts start; body-blocks placed on actual pathing.
8. **No wasted globals on impossibles.** Never cast into out-of-range, out-of-LoS,
   immune, or DR-immune — every rejected cast a human discovers by trying, the bot
   knows beforehand.
9. **Team-brain CC deconfliction.** All partner CC (poly/scream/fear/deep) is
   scheduled through one planner so DR conflicts (§3's five rules) are structurally
   impossible, and damage-holds around breakable CC are automatic for all three
   players — no DoT is ever applied to a current or *planned* CC victim.
10. **Human-likeness is a difficulty dial, not a goal.** Play outrageous by default;
    degrade (reaction latency, imperfect ledgers) only as an explicit difficulty
    preset.

---

## 13. Priest synergy (Rogue/Priest 2v2 and the priest third of RMP)

Assume Discipline (3.3.5 arena standard: PW:S, Penance, Pain Suppression,
Power Infusion, Mana Burn, Mass Dispel, Psychic Scream, Fear Ward).

**The one hard DR rule: Blind and Psychic Scream share fear DR.** The team brain
schedules them: Scream is the priest's *defensive* AoE peel; Blind is the rogue's
*scripted* single-target hold. Same target ⇒ ≥18s apart, or accept half. Default
assignment: Scream answers melee stacking on the priest; Blind holds the healer in
kill windows. When both are needed on the same enemy healer, **Blind first (full 10s),
Scream later** — a half-duration Scream still peels; a half-duration Blind kills the
window.

**What the priest gives the rogue:**
- **PW:S + Penance while trained** — the rogue's §10 defensive kit plus external
  absorbs makes rogue-training a losing enemy plan; Pain Suppression is scheduled
  against the enemy's scripted burst (oracle ledger shared).
- **Fear Ward** pre-empts warlock/priest fear openers — cast pre-gates and re-applied
  predictively against fear-comp cooldown timers, not reactively.
- **Dispel Magic (offensive and defensive), exact:** defensive — Poly/Fear/Nova roots
  off the rogue's partners instantly (Blind is not magic — trinket only); offensive —
  strip Fear Ward *before* a planned Scream, PW:S off enemy priests before windows,
  freedom/HoP off paladins mid-chain. With oracle aura reads every dispel is the
  right dispel; enemy buff-stacking to hide the real target is nullified.
- **Mass Dispel eats Divine Shield.** The RMP paladin-killer: Dance window → paladin
  bubbles → MD → **Kidney** (his stun DR is fresh — you saved it knowing the bubble
  was coming) → kill. Schedule MD cast time inside the stun on the healer.
- **SW:P on enemy stealthers.** A dotted rogue/feral cannot restealth or vanish
  cleanly — one global from the priest deletes the enemy rogue's §8 economy. Standing
  order vs stealth comps: keep SW:P on the enemy rogue whenever he's targetable *and
  no friendly CC plan on him exists* (the no-DoT-on-CC-victims law outranks this).
- **Mana Burn is the win condition vs healer teams.** The rogue's job: create dead
  air for 2.5s Burn casts — Kidney/CS the enemy interrupter, hold the enemy healer in
  CC that Burns don't break (stuns — burn freely; **do not** burn into Sap/Gouge/Blind
  unless server-verified that Mana Burn's drain doesn't break them — test on
  AzerothCore and encode the result). Burn windows are scheduled like kill windows:
  enemy healer LoS'd or CC'd, melee off the priest.
- **Power Infusion** goes on a caster partner (mage in RMP), never the rogue.
- **Holy Nova / dots vs enemy openers:** priest pre-emptively Novas gate-rush stealth
  openers into visibility when oracle position data says a stealther is in radius —
  their opener dies before it starts.

**What the rogue gives the priest:**
- The full §9 peel ladder, pre-assigned: Crippling uptime on the priest's attacker at
  all times (Shiv on demand), Gouge → Kidney → Dismantle → Blind escalation, doorway
  body-blocks, and the §10 ward-rescue play (Shadowstep *to the attacker*, not to the
  priest).
- **Casting cover:** the priest's Penance/Greater Heal casts are covered by stunning
  or Gouging the enemy interrupter *as the cast starts* — with a shared brain, the
  priest simply doesn't cast into live interrupts; the rogue removes them first.
- **Drink windows:** the rogue's stealth tempo (§7) manufactures out-of-combat time —
  vs a passive enemy, rogue restealths, priest drinks to 80%, match restarts on your
  terms. The rogue holds attacks so the priest's combat actually drops.

**RP 2v2 game plan in one line:** survive the opener with Ward/PW:S/peels, bleed their
healer with Wound+Kick+Burn while losing nothing, then one clean §8 Dance with Scream
covering the answer — most games end on the second or third window, or on an empty
enemy mana bar.

---

## 14. Mage synergy (Rogue/Mage 2v2 and the mage third of RMP)

Assume Frost (Deep Freeze, Shatter, Ice Block, Cold Snap, Counterspell, Polymorph,
Frost Nova, Icy Veins).

**The two hard DR rules:**
1. **Polymorph shares incapacitate DR with Sap and Gouge.** The opener plan allocates
   the incap DR *once*: if the rogue saps the healer, the mage's first Poly goes to a
   **different** target (or waits 18s). Mid-game, the rogue's Gouge and the mage's
   Poly on the same target must be scheduled, not improvised — the classic error is
   Gouge-peel into immediate re-Poly (quarter duration, then immune).
2. **Deep Freeze shares controlled-stun DR with Kidney Shot.** Kill windows choose:
   either CS → **Deep** (full 5s, shatter inside it) → Kidney at half (3s), or
   CS → **Kidney** (6s) → Deep at half — the first ordering is standard because Deep's
   shatter multiplies the mage's biggest hits. Or split targets: Deep the kill target,
   Kidney the healer. The team brain owns this DR budget exactly like §13 owns fears.

**What the mage gives the rogue:**
- **Frost Nova / Cone of Cold / pet Freeze = 100% Backstab uptime.** A rooted or
  70%-slowed target with a rogue behind it takes the full builder loop; Waylay +
  Crippling + mage slows means the kill target functionally never moves again.
- **Polymorph is the second Sap.** Every ~18s (DR-clean), the enemy healer stops
  playing for up to 10s, *and* Poly's heal-over-time is irrelevant against Wound
  Poison targets. Poly also forces trinkets on schedule — pull trinket with Poly,
  kill inside the next Poly.
- **Counterspell completes the lockout net:** Kick (10s CD, 5s lockout) + CS (24s CD,
  silence) alternate so that a healer's every real cast risks a lockout. Assignment:
  rogue Kicks heals; mage CS's utility casts *or* holds CS as the guaranteed stop when
  Kick is on cooldown. Don't spend two interrupts on a cast one provably stops —
  oracle scheduling makes single-cover reliable, so double-cover is reserved for
  casts the first interrupt might not reach (grounding effects, immunities); priced,
  not forbidden.
- **Ice Block wipes your problems too** — it forces enemy swaps that walk *into* the
  rogue's peel ladder; block timing is shared-brain scheduled against enemy burst.

**What the rogue gives the mage:**
- **Shatter setup:** the mage's damage lives inside Frozen states. Rogue CS/Kidney
  aren't Frozen states — but a stunned target *stands in* the Nova/Deep that follows.
  Script: rogue CS → mage Nova/Deep → shatter combo (Frostbolt+Ice Lance) with
  **Tricks of the Trade pre-cast on the mage (+15%)**. Tricks-before-shatter is the
  RM signature burst and should be macro-bound into every window script.
- **Interrupt cover for Poly:** enemy melee/casters who can interrupt Poly get
  Kidney/Gouge as the Poly cast starts (oracle: you see their interrupt is ready and
  in range — remove them first, then the mage casts freely).
- **Evocation/drink cover:** rogue manufactures the same dead air as §13 — CC the
  enemy team's reach players, LoS the rest, mage Evocates/drinks on schedule.
- **Peels are symmetric:** mage Novas the rogue's train; rogue Gouges/Dismantles the
  mage's train; Blizzard/FoK reveal enemy stealth openers on the mage.

**RM 2v2 game plan in one line:** Sap or stealth-hunt at gates, chain incap DR on the
healer (Sap → *18s* → Poly → Poly…) while the kill target eats Nova-anchored builder
pressure, then converge one §8 Dance with a Deep-shatter inside the same 8 seconds —
RM kills through healers rather than starving them.

**RMP (all three):** the openers compose — Sap healer (incap), Garrote-silence or CS
the caster DPS (opener stun), priest positions for MD/Scream, mage pre-casts Poly on
the third *as sap ends* (fresh target, no DR). First swap is scripted off the enemy
trinket ledger; Tricks + shatter + Dance land on whoever's answer-matrix is emptiest.
RMP loses to nothing when its CC calendar is clean — every loss traces to a DR
collision or an uncovered healer cast, which is precisely what a shared-brain bot
team cannot commit.

---

## 15. Appendix — verify-on-server list

Encode from live core data, not from this document: all energy costs
(`SpellInfo::CalcPowerCost` — talent-modified), all cooldowns (glyph/talent-modified),
sap/poly/blind PvP durations, the DR reset window AzerothCore uses (~15–18s), whether
Mana Burn's drain breaks Sap/Gouge/Blind on this core, Waylay/Wound/Crippling exact
percentages, and stealth-detection radii. Where this guide and the core disagree, the
core is right.
