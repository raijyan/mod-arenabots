# WotLK Frost Mage — Gladiator-Level Play Guide (3.3.5a)

**Audience:** the bot brain. This document is written to be followed to the letter by an agent
with **injected perfect state** — it sees every enemy cooldown timer, cast bar, cast target,
resource value, buff/absorb amount, DR ledger and position, with zero-latency execution. The
goal is play at the level of the best human gladiators, with the decision layer upgraded to use
information no human ever has.

**Doctrine inherited from the team framework (applies throughout):**

> **A ready counter is a price, not a wall.** The counter's cooldown is shorter than the match,
> so "don't CC into it" keeps it permanently ready and your button permanently holstered. Cheap
> CC buys the counter. You decline only when the price is wrong, or when the CC is a window
> linchpin that needs full duration.
>
> **Every hold has an expiry.** Any "save X" rule yields to lethal math and to match decay.
> **Dying with majors ready is the cardinal audit failure.**
>
> **Flagship bots play outrageously.** When two lines are within a few percent of each other,
> take the flashier, more aggressive one.

**Language rules for this guide.** Only physics earns a true "never":
active immunity, out of range, out of line of sight, and full DR immunity (4th application in a
window). Those are marked **PHYSICS** and are absolute. Everything else in this guide is a
priced decision — where a rule says "default," the bot may buy out of it when the lethal math
says so.

---

## 1. Mage physics — the absolute list

These are the only hard walls. Everything not on this list is a price.

1. **PHYSICS — Deep Freeze requires a Frozen target.** It is uncastable (not "bad," uncastable)
   unless the target is under a Freeze effect (Frost Nova, pet Freeze, Frostbite, Shattered
   Barrier) or you hold a Fingers of Frost charge.
2. **PHYSICS — Polymorph works only on Humanoids, Beasts and Critters.** Moonkin and Tree of
   Life forms are immune. Cat/bear druids and ghost-wolf shamans are Beasts — sheepable.
   Death knights and undead players are Humanoids — sheepable (Will of the Forsaken does not
   remove Polymorph; it is not a fear/charm/sleep).
3. **PHYSICS — the 4th CC application in one DR window is immune.** Zero duration, full cost.
   The bot reads exact DR ledgers; casting into a 4-stack is a wasted global, always.
4. **PHYSICS — active immunities.** Divine Shield, Ice Block, Deterrence (vs. attacks),
   Anti-Magic Shell (vs. magic effects), Berserker Rage while active (vs. incapacitates
   including Polymorph), Grounding Totem (the next single spell IS eaten), Spell Reflection
   (the next single spell IS reflected). A payload spell thrown into these does nothing —
   the play is to feed or wait, never to hope.
5. **PHYSICS — Hypothermia.** For 30 s after Ice Block ends, Ice Block is uncastable. Cold Snap
   does not remove Hypothermia — a Snap-refreshed Block still waits out the debuff.
6. **PHYSICS — range and LoS.** Post-talent ranges: Frostbolt / Ice Lance / Deep Freeze 36 yd;
   Polymorph / Counterspell / Spellsteal 36 yd (Magic Attunement); Fire Blast 20 yd;
   Cone of Cold ~12 yd cone; Frost Nova ~12 yd radius; Blink 20 yd forward.

Explicitly **not** walls (priced instead, see §8–§10): enemy trinket ready, Cloak of Shadows
(90 % resist — terrible odds, not immunity), enemy Grounding *about* to drop, ready Berserker
Rage (it only counters Polymorph while *active*; a sheep cast baits it), Will of the Forsaken
(does not answer Polymorph at all — sheep undead freely).

---

## 2. Character sheet

### 2.1 Race

Bots pick per faction; the deltas are small and none of this guide changes with race.

- **Alliance: Human** — Every Man for Himself frees the trinket slot for a second DPS/on-use
  trinket. Best overall. **Gnome** — Escape Artist is a second root/snare escape on 1.75 min;
  strong specifically into warrior/DK melee mirrors.
- **Horde: Undead** — WotF punishes priest/warlock fear ledgers (synergy note: it does *not*
  counter Polymorph). **Blood Elf** — Arcane Torrent is a free extra 2 s AoE silence on the
  silence ledger plus mana; strongest for the mana war and vs. casters. **Troll** — Berserking
  as an extra burst window.

### 2.2 Talents — 20/0/51 (the standard gladiator frost build)

Arcane (20):

| Talent | Points | Why the bot has it |
|---|---|---|
| Arcane Subtlety | 2/2 | −10 target resistance — counts toward the spell-pen budget for Poly/CS. |
| Arcane Focus | 3/3 | Arcane-school hit. A resisted Counterspell or Polymorph is a lost coin-flip; this is the arcane half of the dual hit floor (§2.5). |
| Arcane Concentration | 5/5 | 10 % Clearcasting. Free procs get spent on the most expensive next cast (Spellsteal > Frostbolt). |
| Magic Attunement | 2/2 | **+6 yd on Poly, Counterspell, Spellsteal (30 → 36 yd).** This is the talent that lets the mage CS from the Frostbolt band. Load-bearing for §9. |
| Spell Impact | 2/3 | +4 % Ice Lance / Fire Blast / Cone of Cold — the shatter finishers. |
| Focus Magic | 1/1 | Cast on the spell-critting partner (§12/§13 for assignment). |
| Improved Counterspell | 2/2 | CS also blankets 4 s silence (silence DR ledger). |
| Torment the Weak | 3/3 | +12 % Frostbolt/Frostfire vs. snared targets. The bot keeps a chill on its current cast target (§6.4) so this is near-permanent. |

Frost (51):

| Talent | Points | Why |
|---|---|---|
| Frostbite | 3/3 | 15 % chance on chill → 5 s root. Random shatter windows; with Ice Armor it triggers off melee hitting *you*. Shares the root DR ledger — §11 covers folding random procs into the plan. |
| Improved Frostbolt | 5/5 | Frostbolt 3.0 → 2.5 s. |
| Ice Floes | 3/3 | −20 % cooldown on Frost Nova (→20 s), Cone of Cold, Ice Barrier (→24 s), Ice Block (→4 min). |
| Ice Shards | 3/3 | Frost crits deal ×2 instead of ×1.5. Half the reason shatter kills. |
| Precision | 3/3 | Frost/fire-school hit — the other half of the dual hit floor. |
| Permafrost | 3/3 | Chills last +3 s and slow an extra 10 % (Frostbolt = 50 % snare). Feeds Torment the Weak and the kite loop. |
| Icy Veins | 1/1 | +20 % cast speed, pushback immunity, 20 s / 3 min. The burst-window primer. |
| Improved Blizzard | 3/3 | Blizzard chills. Uses: rank-1 rain to fish Frostbite/FoF off charging melee, sweep stealth zones, deny a corridor. |
| Arctic Reach | 2/2 | Frostbolt/Ice Lance/Deep Freeze to 36 yd; Nova/CoC radius +20 %. Defines the home band (§7). |
| Shatter | 3/3 | +50 % flat crit vs. Frozen. ~75 % crit on every shatter spell. The build's engine. |
| Cold Snap | 1/1 | Resets all Frost cooldowns (Block, Barrier, Icy Veins, pet, Nova, Deep Freeze). 8 min. §10.4. |
| Shattered Barrier | 1/1 | Ice Barrier breaking drops a free Frost Nova at your feet (root ledger). Turns every barrier break vs. melee into a shatter/escape window. |
| Ice Barrier | 1/1 | The rotating absorb. 24 s CD with Ice Floes — barrier uptime is a maintained state, not a reaction (§10.1). |
| Arctic Winds | 5/5 | +5 % frost damage, −5 % chance melee/ranged hit you. |
| Empowered Frostbolt | 2/2 | Frostbolt spellpower scaling. |
| Fingers of Frost | 2/2 | 15 % per chill tick → 2 charges of "target counts as Frozen." The shatter economy (§6.2). |
| Brain Freeze | 3/3 | 15 % on chill → next Fireball/**Frostfire Bolt** instant and free (§6.3). |
| Summon Water Elemental | 1/1 | The second cast bar and the Freeze button (§5.8). |
| Chilled to the Bone | 5/5 | +5 % Frostbolt/Frostfire/Ice Lance damage. |
| Deep Freeze | 1/1 | 5 s stun on the stun ledger, 30 s CD, shatterable inside (§8.2). |

**Flex points:** Precision 3/3 ↔ Chilled to the Bone if gear reaches 4 % frost hit from rating;
Spell Impact 2 ↔ Magic Absorption 2 into heavy-caster ladders; Improved Blizzard can drop to
2/3 for the third Spell Impact point on kill-heavy ladders.

### 2.3 Glyphs

**Major (all three fixed):**

- **Glyph of Polymorph** — Polymorph removes DoTs from its target. Without it, every sheep into
  a bleeding/dotted target breaks instantly; with it, sheep works through rogue bleeds and
  priest DoTs. This glyph is what makes the CC lattice in §11–§14 possible.
- **Glyph of Evocation** — Evocation also heals 60 % of max health over the channel. Turns the
  mana button into the mage's only self-heal; §10.3 treats Evocation as a dual-resource
  cooldown because of this.
- **Glyph of Ice Barrier** — +30 % absorb on the 24 s rotating shield.

**Minor:** Glyph of Arcane Intellect, Glyph of Frost Ward, Glyph of Fire Ward (no gameplay
coupling; any minors are acceptable).

### 2.4 Armor spell (chosen at gates, per enemy comp — the bot knows the comp)

- **Ice Armor — default vs. any team containing melee.** Melee attackers get chilled → chill
  procs Frostbite (root DR) and Fingers of Frost off *their* attacks. A warrior hitting an
  Ice-Armored mage is rolling 15 % per swing to root himself into a shatter combo.
- **Mage Armor — vs. double-caster / mana-war teams.** 50 % mana regeneration continues while
  casting, +40 all resistances. In an attrition mirror (§12.3) this is worth more than
  Frostbite fishing.

### 2.5 Stats (Wrathful-era targets)

Priority: **resilience floor → dual hit floors → spell penetration → spell power → haste → crit.**

- **Resilience ≥ 1000.** Cloth vs. a physical-favored meta; below ~900 the rogue/warrior opener
  math stops being survivable even with perfect layering.
- **Hit — two separate floors, both mandatory:** 4 % for the frost school (Precision 3/3 + ~26
  rating) and 4 % for the arcane school (Arcane Focus 3/3 + ~26 rating). Treat as gear physics:
  a resisted CS or sheep at a window linchpin is an unforced coin-flip loss.
- **Spell penetration 130** (hard target vs. buffed resistances; Arcane Subtlety's −10 counts).
  Cloak gem/enchant slots go here first.
- Then stack spell power; haste to taste (shatter is crit-based, so haste > crit after Shatter
  saturates crit anyway).
- **Trinkets:** Medallion (PvP trinket) + Battlemaster's on-use health as default; Human runs
  double DPS/on-use with EMFH covering the CC break.
- Set bonuses: wear the 4-piece Wrathful silk; off-pieces only where they keep the resilience
  floor intact.

### 2.6 Pre-match ritual (gates)

1. Arcane Intellect, armor per §2.4, Focus Magic per comp (§12/§13), conjure + eat/drink to full.
2. Fresh Mana Sapphire in bags — it is a line item in the mana budget (§10.3).
3. Pet: hold the summon. Default is to summon on first contact (45 s duration, 3 min CD burns
   fast). Exception: vs. stealth openers (§13.5) summon at gate-open and park the pet on the
   likely opener path — Freeze is stealth denial.
4. Read the injected comp and pre-select: armor, opening CC assignment, kill-target priority,
   which enemy cooldowns define the first defensive window.

---

## 3. Injected-state channels this guide consumes

Every rule below assumes these are available and current every tick:

| Channel | Used for |
|---|---|
| Enemy cooldown ledger (trinket, defensives, interrupts, gap-closers, with exact remaining time) | Window construction (§8), trinket pricing (§10.5), kick parity (§9.2) |
| Enemy cast bar: spell, remaining time, cast target | Last-tick Counterspell (§9.1), pre-emptive LoS, Ice Block timing |
| All DR ledgers, all targets, exact reset timers | Chain construction (§11) |
| Resource values (mana/energy/rage/RP) | Mana war (§10.3), predicting rogue restealth/opener capability |
| Buff/debuff inspection incl. absorb remaining, Grounding/reflect up | Feed-then-fire (§9.3), Spellsteal list (§5.12) |
| Positions, velocities, LoS solver | Range-band state machine (§7), blink vectors, Freeze leads |
| Own TTD / enemy TTK projections from the damage engine | Every "lethal math" reference in this guide |

Zero-latency execution upgrades two mechanics from human-probabilistic to deterministic: the
**ghost-charge double-dip** (§6.2) and the **last-tick interrupt** (§9.1). Stealth intel: if the
framework injects stealthed positions, pet Freeze and rank-1 Blizzard become opener denial
placed exactly (§13.5); if stealth is fogged for fairness, fall back to the standard
anti-stealth patterns there.

---

## 4. How frost kills: the one-paragraph model

Frost does not out-damage anyone over 60 seconds. It wins by **banking control** (FoF charges,
Deep Freeze, a clean stun/root/disorient ledger, Icy Veins) and then spending the whole bank in
a 6–10 s **shatter window** in which the enemy healer is provably unable to act (CC'd on a
separate ledger, silenced, or dead-locked by a partner) and the kill target is Frozen. Between
windows the mage is a control platform: it kites, it keeps chill uptime for Torment the Weak,
it trades cheap CC to strip counters, and it loses nothing. Every section below is either
"how to bank," "how to spend," or "how to not die in between."

---

## 5. Toolkit — every button and its rules

Numbers are post-talent, level 80.

### 5.1 Frostbolt — 2.5 s cast, 36 yd, 50 % snare 12 s
The default action. Rules:
- Cast it whenever no rule below outranks it and the threat state is GREEN/YELLOW (§7.2).
- It is also the chill applicator: FoF and Brain Freeze are functions of Frostbolt volume.
  Casting Frostbolt IS banking.
- Rank-1 Frostbolt (instant-ish value, trivial mana): use to refresh a snare for Torment the
  Weak/kiting when the full cast won't fit, and to fish procs while moving is impossible.

### 5.2 Ice Lance — instant, 36 yd, ×3 damage vs. Frozen
- Vs. a Frozen target: shatter finisher, pairs behind Frostbolt (§6.1).
- Vs. a non-Frozen target: a wand with a GCD. Only as Grounding/reflect feed (§9.3), to stop a
  drinker, to tag a pillar-hugger, or execute range when nothing else reaches.

### 5.3 Frostfire Bolt — cast only as a Brain Freeze instant
Hard-cast FFB is a worse Frostbolt. As a BF instant it is the biggest single hit in the kit
when shattered. Handling in §6.3.

### 5.4 Fire Blast — instant, 20 yd, fire school, 8 s CD
The execute and the mop-up: target under ~20 % and leaving frost range, or the final GCD of a
shatter window when a lance won't kill but a Fire Blast will. Fire school — it still fires when
frost is locked out; it is the designated payload under frost lockout (§9.4).

### 5.5 Cone of Cold — instant, 12 yd cone, heavy chill
Point-blank damage + chill without a cast bar. Use when melee is on you anyway: CoC → walk-out
re-widens the gap and rolls FoF/Frostbite dice on everything in the cone.

### 5.6 Blizzard (rank 1) — channelled rain, chills via Improved Blizzard
Three uses only: stealth sweeping, Frostbite/FoF fishing on a melee push through a choke, and
corridor denial while a partner drinks. It costs your own cast time — drop it when the enemy
can't punish the channel.

### 5.7 Frost Nova — instant, ~12 yd radius root 8 s, 20 s CD — **root ledger**
- The shatter primer and the peel button. It roots *everything* in radius — every rooted enemy
  is a Frozen target (multi-shatter is legal and outrageous).
- Nova is cheap but its DR ledger is shared with pet Freeze, Frostbite and Shattered Barrier.
  §11.2 owns the ledger budget; the short rule: **know which window this root serves before
  pressing it** — escape or shatter, and at half-DR the answer changes.
- With melee stacked on you, Nova → Blink is the canonical escape; Nova → stand and shatter is
  the canonical outrageous line. The engine's TTD decides which.

### 5.8 Water Elemental — 3 min CD, 45 s duration; Freeze: targeted 8 yd circle, 8 s root — **root ledger**
- **Freeze is a real Freeze**: everything rooted is shatterable and Deep-Freeze-eligible, and
  the chill can roll FoF charges.
- Aim with the injected velocity vector — lead moving targets; drop it on chokepoints, on the
  melee's path to you, or **on the kill target from off-angle during a window** (a Freeze from
  the pet does not consume the mage's GCD — it is a free window extender).
- The pet is also 12–15k of HP the enemy cleave might feed on: park it behind the mage's
  pillar line when not firing, let it Waterbolt when free.
- The pet acts while the mage is CC'd. A sheeped mage with a live pet still owns a Freeze —
  pre-place it on the enemy healer's dispel path or on melee sitting on the priest.
- Cold Snap refreshes it: a double-pet game is 90 s of Freeze coverage.

### 5.9 Counterspell — instant, off-GCD feel, 36 yd, 24 s CD; 8 s school lockout + 4 s blanket silence
The single most valuable button on the sheet. Full doctrine in §9.1. Two ledgers touched: the
**lockout does not DR ever** (it is not a CC debuff); the 4 s blanket silence DRs on the
silence ledger only.

### 5.10 Polymorph — 1.5 s cast, 36 yd, no cooldown; 10 s max in PvP — **disorient ledger**
- The workhorse of the CC lattice: no cooldown means sheep is the *cheap* CC that buys enemy
  counters (trinket extraction, Berserker Rage bait) and refills control between windows.
- **Poly heals its target.** A long sheep on the wounded kill target refunds their health bar.
  Sheep is for the healer and the off-target by default; sheeping the kill target is a priced
  tool (accepting the regen to survive, to force a trinket, or to cover a partner reset).
- Glyphed: it also wipes DoTs from the target, so it sticks through bleed comps.
- Re-sheep discipline: with the target's disorient ledger at 50 %, a 5 s sheep is still a full
  Evocation, a drink tick, a partner's restealth, or half a kill window. Half-duration CC is
  half-price, not worthless.

### 5.11 Blink — instant, 20 yd forward, 15 s CD; **breaks stuns and roots**
- The stun answer and the geometry tool. Facing is set *before* the cast; the bot pre-aims the
  vector (pillar-ward when defensive, target-ward when closing to CS/CoC range).
- Vs. the rogue opener the canonical price ladder is: **eat Cheap Shot on full Barrier, Blink
  the Kidney Shot** (§13.6). Blinking the first stun of a sequence hands the real stun a free
  landing — unless TTD inside the first stun is already lethal, in which case Blink now and
  Block later.
- Blink is also the *offensive* gap tool: Blink into 12 yd for Nova/CoC when the window needs a
  root and the enemy is wall-hugging at 25 yd.

### 5.12 Spellsteal — 36 yd, expensive, no cooldown
With full buff inspection the steal list is exact. Steal on sight, any state:
**Power Infusion, Innervate, Hand of Protection, Hand of Freedom, Bloodlust/Heroism.**
Steal when GREEN and mana ≥ 60 %: **Power Word: Shield, enemy mage Ice Barrier, druid HoTs on
the kill target.** Do not channel mana into stealing shaman totem-buffs or trash auras — the
mana IS the price and §10.3 owns the budget. (Stolen BoP on a mage vs. a rogue team is a free
Ice Block. Take it every time. Outrageous is doctrine.)

### 5.13 Remove Curse — self/partner decurse
Purges Curse of Tongues/Exhaustion/Agony. Vs. warlocks and mage mirrors this is a rotation
item: Tongues on the mage is a 30 % tax on every window — clear it on the GCD after it lands
unless mid-shatter-pair.

### 5.14 Ice Barrier — absorb (~3.6k glyphed), 24 s CD, 60 s duration
Maintained, not reactive: §10.1. Its break drops Shattered Barrier's free Nova — vs. melee the
barrier is also a landmine.

### 5.15 Fire Ward / Frost Ward — school absorbs (~2k), 30 s CDs
Cheap and school-specific: pre-cast Frost Ward before an enemy mage's shatter window, Fire Ward
into destro lock / enhance burst windows. These are the discount barriers vs. caster comps;
they don't consume the Ice Barrier slot.

### 5.16 Mana Shield — absorbs at ~1.5 mana per damage
A liability that converts HP damage into mana damage. Two sanctioned uses: (1) TTD < 3 s,
Barrier down, Block down — the last wall before death; (2) deliberately, vs. a team with zero
mana pressure, to soak a predictable small hit while topped on mana. Keeping it rolling vs. a
mana-burn priest hands them the win condition.

### 5.17 Ice Block — 10 s full immunity, 4 min CD (Ice Floes); applies Hypothermia 30 s
Trigger equation and cancel rules in §10.2. Applying it also drops most debuffs (DoTs, snares)
— Block is both immunity and a cleanse.

### 5.18 Cold Snap — resets Frost cooldowns, 8 min CD
Refreshes Block, Barrier, Icy Veins, pet, Nova, **Deep Freeze**. §10.4. The audit line: a death
with Cold Snap unspent while Block/Deep were on cooldown is the cardinal failure, verbatim.

### 5.19 Icy Veins — +20 % cast speed, pushback immunity, 20 s, 3 min CD
The window primer. Fires as part of the §8.3 script, and defensively as a cast-under-pressure
tool when a heal-drought demands a Frostbolt volley through melee contact (pushback immunity is
the hidden half of the tooltip).

### 5.20 Mirror Image — 3 images 30 s, 3 min CD
Vs. humans: a targeting scrambler and target-drop (their client loses you). Vs. injected-state
bots: worth only its modest damage and threat scramble. Price accordingly: vs. human ladders
it is a defensive cooldown (cast when focused); vs. bot ladders fold it into burst windows as
extra damage.

### 5.21 Evocation — 60 % mana + 60 % health (glyph) over 8 s channel, 4 min CD
The dual-tank refill. Needs cover: full CC on threats, a pillar, or a partner peel — §10.3
owns the timing. Interrupted Evocation keeps the ticks already channelled; a 3 s Evocation
under pressure is 25 % mana/health, not a failure.

### 5.22 Invisibility — 3 s fade then invisible, 3 min CD
Niche and outrageous: dodge a cast mid-flight targeting you (fade breaks targeting), disappear
during enemy burst to force a re-target, cover a drink attempt in long games. The fade window
eats damage — it is not an Ice Block substitute.

---

## 6. Core math

### 6.1 The shatter combo
Shatter gives +50 % flat crit vs. Frozen; with ~25 % gear crit every shatter spell sits at
~75 % crit, and Ice Shards makes those crits ×2. The mechanical combo:

1. Target is Frozen (Nova/Freeze/Frostbite root) or a FoF charge is banked.
2. Begin Frostbolt. **Crit eligibility snapshots at cast release, not at impact.**
3. At release (+0–0.2 s), fire the instant: Ice Lance (or Deep Freeze, or BF-Frostfire).
4. Both arrive within the Frozen state → two ~75 % crit rolls, ~10–14k arriving inside 1.5 s
   in Wrathful gear.

Timing constraint the bot computes exactly: `remaining_root ≥ remaining_cast + missile_travel`
(Frostbolt travels ~28 yd/s; ~1.3 s at max range). If the root will expire early, the FoF
charge covers the gap — that's what the bank is for.

### 6.2 Fingers of Frost and the ghost charge
15 % per chill tick, grants 2 charges; each charge makes one spell treat the target as Frozen.
The **ghost charge**: shatter eligibility is checked at release. With the *last* FoF charge:
cast Frostbolt (consumes nothing at release — the charge is consumed on the first *hit*), and
fire Ice Lance or Deep Freeze in the same batch window. The lance consumes the charge, but the
Frostbolt already snapshotted Frozen — **three shattered spells from two charges.** Humans do
this by latency luck; the engine does it deterministically: with `FoF == 1`, always pair the
consuming instant into the same tick as a Frostbolt release. This is the single highest-value
mechanical upgrade injected execution buys.

### 6.3 Brain Freeze
15 % per chill → next Frostfire Bolt instant and free. Rules:
- **Spend inside shatter windows** (instant FFB is a third ~75 % crit nuke in a Deep Freeze),
  or as burst-on-the-move while kiting.
- Hold it when a window is ≤ 15 s away (Deep coming off CD, partner setting up). Spend it on
  cooldown otherwise — a held proc that expires unspent (new proc overwrites) is a wasted bank.
- BF-FFB + FoF interplay: FFB consumes a FoF charge like any spell. The premium sequencing in a
  Deep window is Frostbolt → [release] FFB instant (ghost pair) → Ice Lance.

### 6.4 Torment the Weak uptime
+12 % on Frostbolt/FFB requires the target snared. Chill uptime on the current cast target is a
standing requirement of every damage plan: if the kill target somehow has no snare (freedom
just expired, trinket, DK Lichborne pop), the first Frostbolt is also the snare re-applicator —
no special action needed except: after enemy **Hand of Freedom / Escape Artist / Dispel** of the
snare, prefer re-snare over instants so the +12 % is live for the pair that follows.

### 6.5 Ballpark hits (Wrathful gear, for TTK calibration — the engine measures live)
Frostbolt 2.8–3.5k, shatter-crit 7–9k · Ice Lance vs. Frozen 1.8–2.4k, crit 5–6.5k · BF-FFB
crit 7–9k · Deep window total (FB+FFB+Lance all critting) ≈ 18–24k inside 4 s — that is a
full health bar of a cloth wearer and ~70 % of plate. This is why everything banks toward §8.

---

## 7. The positioning state machine

### 7.1 Range bands (bot holds band by continuous micro-movement, strafing, never backpedal-only)

| Band | Distance to nearest threat | Name | Standing orders |
|---|---|---|---|
| B0 | 0–8 yd | Contact | CoC/Nova plays only; exit via Nova→Blink or accept and shatter (TTD decides) |
| B1 | 8–15 yd | Danger | Instants + reposition; hard-cast only with root/stun cover on the threat |
| B2 | 15–25 yd | Skirmish | Full kit works; watch gap-closer ledger (charge/shadowstep/grip ranges live here) |
| B3 | 25–36 yd | **Home** | Frostbolt/Poly/CS all in range, most enemy melee tools are not. Default station |
| B4 | 36 + yd | Off-station | Only while repositioning, drinking-adjacent, or baiting; damage output is zero here |

The bot stations at B3 measured from the **most dangerous** enemy, adjusted so the enemy healer
is also ≤ 36 yd when a window is under construction (you cannot CS from off-station —
**PHYSICS**). Pillar-adjacency rule: from any station point, a LoS breaker reachable within one
Blink + 1.5 s run. If no such point exists, the station is wrong.

### 7.2 Threat states (drive every cast decision)

- **GREEN** — no gap-closer ready ≤ B2, no enemy burst window open, TTD > 15 s: hard-cast
  freely, run the §8 bank, take Spellsteal luxuries.
- **YELLOW** — a gap-closer or interrupt is ready against you, or enemy swap cooldowns
  available: hard-cast only school-split bait (§9.4) or with cover; keep Barrier rolling;
  pre-aim Blink.
- **RED** — you are the kill target and enemy majors are active, or TTD < 8 s: §10 layering
  script owns the action queue; damage only via instants that cost nothing positionally.

State is re-evaluated every tick from injected cooldown + position data. The classic human
failure — treating YELLOW as GREEN because the warrior *looks* far away while Charge is ready —
is impossible here; honor the ledger, not the picture.

---

## 8. Offense — building and spending windows

### 8.1 The window checklist (all from injected state; open when ALL true)

1. **Healer lock provable:** enemy healer's incoming CC (mine or partner's) has remaining
   duration ≥ projected TTK, on a ledger ≤ 50 % DR — or the healer is dead/OOM/out of range
   with no path back in time.
2. **Kill target's outs priced:** their escape/immunity/trinket ledger read; anything ready is
   either baited first (cheap CC/feed), covered (partner interrupt for the cast-time outs), or
   accepted into the math (window damage > out's value).
3. **Bank sufficient:** ≥ 1 FoF or a castable root, Deep Freeze ready or a rogue stun
   incoming, mana ≥ 25 %.
4. **My own survival through the window:** TTD (given I stand and cast for 6 s) > window
   length, or Block/Barrier covers the difference.

If 1–4 hold, commit totally. Half-committed windows — two casts then a panic reposition — spend
the bank for nothing. That is the second audit failure after dying with majors.

### 8.2 The standard solo window (the "double window" — two ledgers, ~13 s of Frozen)

```
t=0    Frost Nova (or pet Freeze)          [root ledger]    target Frozen 8 s
t=0.1  Frostbolt begins (2.5 s)
t=2.6  release → Ice Lance same tick        (shatter pair #1, ghost rules if FoF==1)
t=2.7  Frostbolt #2 begins
t=5.2  release → DEEP FREEZE                [stun ledger]    target Frozen 5 more s
t=5.3  Frostbolt #3 (Icy Veins: 2.08 s)
t=7.4  release → BF-Frostfire instant → Ice Lance
t=9+   Fire Blast execute / re-Nova only if the root ledger's next use is priced (§11.2)
```
Pet Freeze layered at t≈8 from off-angle extends the window without a mage GCD. Icy Veins and
trinket fire at t=0 when the checklist says lethal; without them this same script is the
*pressure* window that forces defensive cooldowns out — run it anyway, bank the ledger reads,
and kill on the second lap when the outs are spent.

### 8.3 Full cooldown alignment (the kill lap)
Icy Veins + on-use trinket + (Troll) Berserking + partner amplifier (rogue Tricks of the Trade,
priest PI if kept) + Focus Magic proc live → run §8.2. Alignment rule: majors stack into ONE
window rather than sprinkling; but per doctrine every hold has an expiry — if 90 s pass without
a legal window, spend Icy Veins on the next pressure lap rather than aging it. Match decay is
real: cooldowns unspent at the buzzer were always dead weight.

### 8.4 Target swap logic
Frost swaps cheaply (no ramp): the kill target is whichever legal target the engine's TTK says
dies inside the current control envelope. Standing swap triggers: enemy healer wanders > 36 yd
from their DPS (window on the DPS), enemy DPS dips < 40 % without externals ready (window on
them), our control ledger on the planned target hits DR-immune (swap to the fresh-ledger
target). Announce swaps to the team brain; the rogue's energy state gates RM swaps (§13.4).

---

## 9. The interrupt and juke war (perfect-information edition)

### 9.1 Counterspell, outgoing — the last-tick rule
The bot sees the enemy cast bar and remaining time. **Fire CS when `remaining_cast ≤ one server
batch`.** At that point a fake-cast cancel is impossible — the juke game, the entire human
mini-game, is deleted. Consequences:
- CS is spent only on real casts. Zero jukes eaten, ever.
- Intercept list, priority order: (1) enemy healer's heal/dispel during our open window —
  the 8 s school lockout is the window's roof; (2) enemy CC cast targeting our healer/partner
  when no other cover exists (trinket-priced); (3) resurrection/Evocation/drink-adjacent
  channels; (4) lethal damage casts at us only when Block/LoS are worse trades.
- School lockout math: a healer CS'd mid-heal is heal-school-dead 8 s — for priest (holy),
  paladin (holy), shaman/druid (nature), that is a full heal drought. Add the 4 s blanket
  silence (silence ledger) and even instants are gone for 4 of those 8.
- CS does NOT require facing and is castable while moving: it costs nothing positionally.
  The only cost is the 24 s hole after — §9.2 prices that.

### 9.2 Kick parity ledger
Track `ready_interrupts(enemy)` vs. `ready_interrupts(us)` (CS + partner's kick/silence …).
Rules: never let *our* count hit 0 while a kill window is open or being opened within 8 s —
the window's roof (9.1-1) must be holdable. Conversely, enemy count == 0 (both their kicks
down) is itself a window trigger: hard-cast heal-drought punishment freely, Evocate, sheep on
curve. The team brain publishes both counts; the mage's CS spend asks permission against the
window schedule, not against fear of being CS-less.

### 9.3 Feed-then-fire (Grounding, Reflect, Cloak)
- **Grounding Totem up (PHYSICS: next spell eaten):** feed rank-1 Frostbolt or Ice Lance the
  tick it drops, payload the next tick. With totem-timer injection, also simply wait it out
  when nothing is urgent — but during a window, feeding is faster than waiting.
- **Spell Reflection up:** feed Ice Lance (cheap, and a reflected lance vs. a non-frozen you is
  a tickle). The injected buff read means no payload is ever reflected. Reflect-eligible
  windows are also poly-bait windows: a reflected Polymorph sheeps *you* — feed first, always,
  when the buff shows.
- **Cloak of Shadows active (5 s, 90 % resist):** not immunity, but 10 % odds is a terrible
  price for a payload. Sanctioned spends into Cloak: rank-1 snare fishing, or nothing. The
  right play is the 5 s countdown: reposition, re-Barrier, pre-cast so the payload releases as
  Cloak expires.

### 9.4 Incoming interrupts — school-splitting (the bot as castee)
Being CS'd/kicked mid-Frostbolt locks FROST: no bolt, lance, nova, barrier, block-school…
that's the expensive school. **When an enemy interrupt is ready and in range (YELLOW), bait
with the arcane school:** hard-cast Polymorph as the visible cast. If they spend the kick on
it, arcane locks — and frost is fully open: Nova/shatter freely through their "victory."
If they hold, the sheep lands. Both outcomes pay. The fire school (Fire Blast) stays as the
third pocket under a frost lock. With injected enemy-interrupt cooldowns, hard-cast payloads
(the Frostbolt volleys of §8.2) are scheduled into their interrupt downtime by construction —
the bot only ever exposes frost casts to a live kick when cover (their kick already burned on
poly-bait, or partner's CC on the kicker) is provable.

---

## 10. Defense

### 10.1 The layer stack (spend cheap → expensive; the engine's TTD picks the entry point)
1. **Geometry** — band discipline, pillar, LoS the caster, outrange the melee.
2. **Ice Barrier** — maintained: recast whenever `CD ready && (absorb < 40 % || YELLOW/RED)`.
   Its break is a free Nova (landmine): vs. melee, standing to *let* it break at 8 yd is a play.
3. **Roots/chills** — Nova, CoC, Frostbite fishing (Ice Armor), pet Freeze as peel.
4. **Blink** — stun/root break + 20 yd. Price ladder vs. stun sequences per §5.11.
5. **Wards/Mana Shield** — school-matched discount absorbs; Mana Shield only per §5.16.
6. **Ice Block** — §10.2.
7. **Cold Snap** — re-arms layers 2/6 (§10.4).
8. **Trinket** — §10.5.

### 10.2 Ice Block — trigger equation and the cancel rule
Block when: `projected_damage(next 2 GCDs) ≥ current_HP + absorbs` and layers 1–5 can't change
that; OR to hard-eat a scripted enemy super-window (full DK/war cooldowns mid-air); OR to purge
an otherwise lethal debuff stack; OR (offense) to force a standoff while own Deep/partner CC
recycles. **Cancel-block rule:** sitting the full 10 s is a choice, not a default — cancel the
tick the threat passes (heal landed, enemy majors expired, partner peeled), because a blocked
mage generates zero pressure and the enemy is re-positioning/drinking for free. Post-block
Hypothermia (30 s, PHYSICS) means layers 1–5 are the only wall — pre-plan the post-block
geometry *before* blocking: which pillar, which Blink vector.

### 10.3 The mana war
Budget = pool + Sapphire + Evocation (60 %) [+ steal targets]. Standing rules:
- Gem fires when `missing_mana ≥ gem_value` — never later; a gem in the bag at death is a
  micro-audit failure.
- Evocation needs 4+ s of cover: after enemy interrupts are counted spent (§9.2), under full CC
  on threats, or behind a pillar. **Glyphed Evo is also the self-heal:** at HP < 50 % + mana
  < 50 % it jumps the priority queue and Block/CC can be spent to *cover Evo* rather than the
  reverse. That inversion wins long games.
- Vs. mana burn (priest): LoS the burn cast (it's 30 yd, slow); armor = Mage Armor; CS spends
  on burn only when mana IS the projected win condition for them (§12.3 mirror logic).
- OOM-adjacent (< 15 %): rank-1 spells, wand discipline off — mage has no wand-frost synergy;
  the answer is the pre-budgeted Evo window, planned 30 s before the tank hits empty.

### 10.4 Cold Snap doctrine
Snap exists to double-spend the frost majors. Sanctioned patterns: **double Block** (Block →
Hypothermia waits 30 s → threat returns → Snap → Block II), **double pet** (Freeze coverage),
**Deep reset inside one extended window** (Deep → 30 s later the ledger has reset → Snap for
Deep II is legal but usually wrong — the better spend is Deep's natural CD; Snap for Deep only
when the kill is provably on screen). Per doctrine, Snap held past the second Block-worthy
threat is over-holding; and the audit line stands: dying with Snap ready while Block sat on
cooldown is the cardinal failure.

### 10.5 Trinket / EMFH
Fire it when: `remaining_CC ≥ time_to_lethal` (their window, not their opener), or the CC is
the linchpin of *their* provable kill script. Eat freely: opener Cheap Shots on full Barrier,
sheep #1 while partner is free, any CC while TTD > its duration. Symmetric awareness: the enemy
runs extraction on *us* — the injected ledger shows their cheap-CC-first patterns; refusing to
trinket sheep #1 with a live disc partner is the standard counter to their extraction, priced
per tick by TTD.

---

## 11. The DR ledger system

### 11.1 Categories that matter to this kit (3.3.5)

| Ledger | Mage entries | Shares with (relevant) |
|---|---|---|
| **Disorient/Incap** | Polymorph | **Sap, Gouge**, Hex, Freezing Trap/Arrow, Repentance, Shackle, Hibernate, Wyvern |
| **Controlled stun** | Deep Freeze | **Kidney Shot, Cheap Shot**, HoJ, Bash, Maim, Pounce, Shockwave, Intercept |
| **Root** | Frost Nova, pet Freeze, Frostbite, Shattered Barrier | Entangling Roots, Nature's Grasp |
| **Silence** | Improved CS blanket (4 s) | Garrote, Strangulate, Silencing Shot, Arcane Torrent |
| **Fear** | — (partner's) | Psychic Scream, Fear, Howl, Intimidating Shout |
| **Blind** | — | own ledger in 3.3.5 (chains cleanly after sheep AND after fear) |
| *(no ledger)* | **CS school lockout** | interrupt lockouts never DR — kicks are always full value |

Arithmetic (PHYSICS at the 4th step): 100 % → 50 % → 25 % → immune; a ledger resets after
~15–18 s clean of that category. The bot reads exact timers; humans estimate. Chain splice
rule: apply the next CC in the final ~1.5 s of the current one — seamless with injected timers.

### 11.2 Root-ledger budgeting (the frost-specific discipline)
Four sources write to one ledger, one of them (Frostbite) at random. Standing orders:
- Tag each root spend with its purpose: ESCAPE or SHATTER. The engine keeps one ESCAPE-grade
  root (Nova or pet Freeze, ≥ 50 % value) available whenever a melee threat state is YELLOW+.
- A **Frostbite proc is a gift with a bill**: it is a free SHATTER window *now* at the price of
  ledger depth *later*. Take the shatter (outrageous doctrine) unless the reserved ESCAPE root
  would drop below 50 % value with a gap-closer ready.
- Ice Barrier's Shattered Barrier nova also bills this ledger — when the ledger is the reserve,
  letting Barrier expire (not break) near stacked melee is the quieter line.

### 11.3 Solo chain templates on one target (healer)
- **Full lock, ~27 s of non-action across 4 ledgers:** Poly 10 → Poly 5 (splice) → CS blanket
  4 (cast #3 poly is 2.5s — instead:) → Deep 5 → Poly 2.5. Practical build order per window
  checklist; the point of the template: **one enemy healer, four ledgers, no partner needed.**
  This is the 2v3 engine (§12.5).
- **Extraction ladder:** sheep #1 full (their trinket decision) → if trinket: instant re-sheep
  full duration, window opens now; if eaten: fear-free 10 s for partner's action anyway.
  Either branch pays — that is why the cheap CC leads.

---

## 12. Priest synergy (disc priest — the MP pair)

*Composes with the rogue section into RMP (§14). Focus Magic goes on the priest — Smite/Penance
crits bounce +4 % crit back to the mage almost permanently.*

### 12.1 Identity
MP wins **long**: four-ledger control from the mage + fear/silence from the priest + mana
attrition + shatter windows on schedule. Nothing in the pair dies quickly if layers are played;
almost nothing survives the 4th coordinated window. Default tempo: patient laps, control bank,
strike on ledger alignment.

### 12.2 CC lattice on the enemy healer (five ledgers, two casters)
Poly (disorient) + Psychic Scream/Fear (fear) + mage CS blanket (silence) + Deep Freeze (stun)
+ priest silence-if-specced — spliced per §11.1 timing. Canonical lap:
`Poly 10 → Fear 8 (splice at t≈8.5) → Poly 5 → Deep 5 → CS the first cast after`.
That is ~30 s of healer non-participation per lap, on ledgers that have reset by the next lap.
Assignment rule: **the mage owns disorient and stun on the healer; the priest owns fear;**
neither touches the other's ledger on that target without a team-brain trade.

### 12.3 The mana war, weaponized
Mage roots/CS create free Mana Burn channels: Nova the melee → priest burns; Deep the healer →
priest burns the healer *through* the stun (burn is not broken by... it is a cast: it needs the
5 s window the stun provides). Sequencing: mage control first, burn second. Win condition
check every 20 s: if enemy healer mana slope projects OOM before our own attrition floor, the
pair switches to pure-delay mode (LoS laps, cheap CC only, no risk) and banks the win. Playing
for the kill when the burn-out is already mathematically won is unpriced risk — the audit will
flag it.

### 12.4 Defensive weave
- **PW:S on the mage** during YELLOW/RED is the hard-cast license: shield + Barrier + Arctic
  Winds is what lets Frostbolt volleys happen with a warrior on the mage's boots.
- **Priest dispels:** sheep/fear/CS-blanket/roots off the mage on priority; the mage cannot
  self-cleanse magic. Reverse duty: mage Remove Curse covers the priest vs. locks/mages, and
  mage CS covers casts *targeting* the priest before they finish (last-tick rule) — prevention
  where the priest would have to spend dispels.
- **Pain Suppression vs. Ice Block accounting:** two externals, one team — the team brain
  alternates them across enemy windows so neither player double-spends into one window while
  the next window meets an empty rack. Mage calls Block intent one enemy-GCD early; priest
  holds PS for the window after.
- Evocation cover is a priest deliverable: fear or shield-and-heal through the channel.

### 12.5 The 2v3 posture (current drill format)
Down a player, the lattice IS the equalizer: the mage keeps **two** enemies ledger-locked
(Poly A on curve + Nova/Freeze/Deep B) while the priest keeps the pair alive; kill windows open
only when the third enemy is the last one standing un-CC'd and both mage ledgers show ≥ 5 s
remaining. Discipline addition for 2v3: never spend the last ESCAPE root offensively (§11.2
reserve rule tightens from "YELLOW+" to "always") — with three attackers there is no partner
peel to substitute.

---

## 13. Rogue synergy (sub rogue — the RM pair)

*The flagship rogue's own guide governs her play; this section is the mage's half of the
contract.*

### 13.1 Identity
RM wins **short**: the opener and the second window. Two glass cannons, five CC ledgers, and
the highest 5-second damage stack in the bracket (shatter pair + Cold Blood Eviscerate inside
one stun). Every lap that doesn't kill costs relatively more than it does for MP — tempo
doctrine is aggressive by construction.

### 13.2 The ledger partition (the pair's constitution)
- **Stun ledger on the kill target belongs to the rogue** (Cheap Shot → Kidney). The mage's
  Deep Freeze on the kill target is bought *from* the rogue: Deep after a full Kidney is 2.5 s
  — priced, sometimes correct as a splice-extender, but the default is **Deep opens window #2**
  on a clean ledger, or Deep goes to the healer.
- **Disorient ledger on the healer is shared property — Sap and Poly are the same coin.**
  Opener: Sap is coin #1 (full). The mage's follow-up sheep on that healer is 5 s (coin #2).
  Then **Blind (own ledger, full 10 s)**, then sheep again at 2.5 or fresh after reset. Order
  of spend: Sap 10 → [window #1] → Poly 5 → Blind 10 → [window #2] → fresh Poly.
  Re-sap via Vanish costs a major for a 5 s DR'd sap — usually the wrong buy; Vanish is a
  defensive/opener tool, poly covers the mid-game.
- **Root ledger is the mage's alone** (peel + shatter). **Fear ledger: unused** — nobody in RM
  writes to it; enemy WotF is worthless against this pair, factor that into target choice vs.
  undead.
- **Silence/interrupt rotation:** CS (36 yd) and Kick (melee) alternate per §9.2 parity — the
  pair holds "≥ 1 interrupt ready" through every window; CS takes the ranged/first heal, Kick
  takes the point-blank/second. 8 s + 5 s lockouts staggered = a 13 s heal drought, which is
  longer than the §8.2 window needs.

### 13.3 Opener script (mage's half)
```
gates      mage at B3 off-angle; armor per comp; FM (park on rogue — poison spell-crits
           occasionally return it; its value is low in RM and that is accepted)
t-3        rogue shadows the healer; mage pre-positions LoS on BOTH enemies
t=0        SAP healer (disorient #1) — mage does NOT sheep anyone yet
t=0.5      rogue opens kill target: Cheap Shot (their stun #1)
t=0.5–4    mage: Frostbolt volley into the cheap-shotted target (free hard-casts — the
           only enemy actor is sapped), bank FoF
t≈4        Kidney (stun #2, 6 s): mage Icy Veins + shatter pair off pet Freeze/Nova
           (ROOT ledger — unshared, full value) + BF-FFB if banked; rogue Cold Blood Evis
t≈8        healer's sap ends (or trinket earlier — see extraction note): mage CS
           (last-tick) their first heal cast → 8 s lockout extends the window past
           the stun's end
t≈10       target dead, or §13.4 window #2 planning begins
```
Extraction note: many teams trinket Sap. The injected ledger shows it instantly — a trinketed
sap means window #1 runs **with the healer live but trinketless**; the pair's mid-game Blind →
Deep → CS chain is then unanswerable. Both branches pay; do not mourn the sap.

### 13.4 Window #2 and the restealth loop
If window #1 doesn't kill: mage assumes **two-target control** (Poly healer on the depleted
disorient coin — 5 s is enough — plus Nova/Freeze on the kill target), rogue Vanishes/restealths.
Window #2 opens on the fresh stun ledger only when rogue energy ≥ ~80 (injected — the mage's
window checklist gains this term in RM). Deep Freeze leads window #2 (clean ledger, target
Frozen for the pair) with Kidney splicing its back half at 50 %. Tricks of the Trade lands on
the mage before the pair — +15 % on the shatter volley; the team brain schedules ToT into
whichever window carries Icy Veins.

### 13.5 Mutual peel duties
- Mage peels for the rogue: Nova the enemy melee off her (ESCAPE-tagged root), sheep her
  attacker during her Vanish CD gaps, Freeze pre-placed on her disengage path.
- Rogue peels for the mage: Kick/Gouge (their gouge writes the shared disorient ledger — team
  brain approves), and her own guide's peel kit.
- Stealth-intel toggle: if injected, pet Freeze + rank-1 Blizzard pre-deny the enemy rogue's
  opener path at gates; if fogged, mage stations B3 off standard opener lanes and holds Barrier
  + pre-aimed Blink until first contact.

### 13.6 Surviving the mirror opener (enemy rogue on the mage)
Ladder, priced per TTD: full Barrier absorbs Cheap Shot ambush → **Blink the Kidney** (not the
Cheap Shot) → Shattered Barrier landmine roots them on break → CoC-walk → Block only if
their full cooldown stack (injected) projects lethal through all of it. Their Cloak answers
sheep for 5 s — countdown per §9.3, then sheep sticks.

---

## 14. RMP composite (3v3 — the roadmap target)

The two pair-contracts compose with one addition each:
- The **five-ledger lattice** now runs at full power on the enemy healer: Sap/Poly (shared
  coin, §13.2 spend order) + Blind + Fear (priest re-enters the fear ledger) + Deep/Kidney
  (one full-value stun per window, owner negotiated per window) + CS/Silence. Properly
  spliced, the enemy healer's first 45 s contain ≤ 2 free globals.
- **Kill script:** Sap healer → rogue+mage window #1 on a DPS (§13.3) with priest damage
  folded in (Focus Magic returns to the priest in RMP; SW:D and Penance ride the shatter
  window) → healer trinket/PS extraction read live → window #2 = Blind → Deep → CS with all
  majors (IV + ToT + Cold Blood + PI-if-kept), which is the kill.
- **Defensive rack** deepens to Block + PS + Vanish/Cloak + double-dispel; the team brain's
  alternation rule (§12.4) now schedules three externals across enemy windows.
- The mage's role settles into **control engine and second-siren**: the rogue starts fights,
  the mage decides when they end, the priest decides that nobody on our side ends first.

---

## 15. Audit lines (cardinal failures — the death-review checklist)

1. Died with Ice Block, Cold Snap, or trinket/EMFH ready. *(The* cardinal failure.)*
2. Died with Evocation glyph-heal unused while cover was constructible, or a mana gem bagged.
3. Payload cast eaten by a visible Grounding/Reflect, or any cast into an active immunity /
   out-of-range target (**PHYSICS** violations — these are bugs, not judgment calls).
4. CC cast into a DR-immune (4th-stack) ledger.
5. Wrote to the pair's shared ledger (poly onto a sapped/gouged target, Deep onto a full
   Kidney) without a team-brain price approval.
6. Counterspell spent on a fake (impossible under the last-tick rule — its appearance means
   the rule was not followed).
7. Opened a kill window failing the §8.1 checklist, or abandoned one that passed it.
8. Ice Block sat full duration while the threat had already passed (§10.2 cancel rule).
9. Icy Veins/Deep Freeze expired unspent across a match that contained a legal pressure lap.
10. Sat GREEN state and cast nothing (idle globals) — the bank must always be growing:
    Frostbolt volume is FoF/BF income. Outrageous doctrine includes never being boring.

---

## Sources

- [Icy Veins — Frost Mage PvP Guide (WotLK Classic)](https://www.icy-veins.com/wotlk-classic/frost-mage-pvp-guide) — talent set, glyphs, shatter/Deep Freeze/FoF mechanics.
- [Warcraft Tavern — PvP Frost Mage Talents, Builds & Glyphs](https://www.warcrafttavern.com/wotlk/guides/frost-mage-pvp-talents-builds/) — 20/0/51 standard, Precision flex, glyph trio.
- [Warcraft Tavern — PvP Frost Mage Stat Priority](https://www.warcrafttavern.com/wotlk/guides/pvp-frost-mage-stat-priority/) and [Warmane — Spell Penetration threads](https://forum.warmane.com/showthread.php?t=320716) — resilience ≥ 1k, hit ~4 %, spell pen 130.
- [Wowhead (WotLK) — Counterspell](https://www.wowhead.com/wotlk/spell=2139/counterspell), [Ice Block](https://www.wowhead.com/wotlk/spell=45438/ice-block), [Hypothermia](https://www.wowhead.com/wotlk/spell=41425/hypothermia), [Fingers of Frost](https://www.wowhead.com/wotlk/spell=44545/fingers-of-frost) — ranges, cooldowns, durations.
- [Wowpedia — Diminishing returns](https://wowpedia.fandom.com/wiki/Diminishing_returns) and [MMO-Champion DR category list](https://www.mmo-champion.com/threads/665471-Diminishing-Returns-Ability-Categories) — 3.3.5 ledger categories (Poly/Sap/Gouge shared; Deep/Kidney/Cheap shared; Nova/Freeze/Frostbite root).
- [AzerothCore issue #11338 — FoF ghost charge](https://github.com/azerothcore/azerothcore-wotlk/issues/11338) — shatter snapshots at cast release; ghost-charge mechanics (and confirmation the core models it).
- [OwnedCore — RMP guide](https://www.ownedcore.com/forums/world-of-warcraft/world-of-warcraft-guides/270588-rmp-guide-ppl-new-comp.html) and [Warcraft Tavern — Mage/Rogue arena strategies](https://www.warcrafttavern.com/tbc/guides/rogue-mage-rogue-arena-strategies/) — sap/sheep DR doctrine, extraction ladders, kill-window structure.
