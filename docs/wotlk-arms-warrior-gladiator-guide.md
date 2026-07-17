# WotLK Arms Warrior — Gladiator-Level Arena Guide (3.3.5a)

Audience: the ArenaBrain bot. This document describes how the best human warriors played
3.3.5 arena, then extends every section with **perfect-information directives** — the plays
that become available when the pilot has instant, injected knowledge of the true game state
(enemy cooldowns, cast events, DR timers, resource values) that no human could track exactly.

The warrior is the most *stateful* melee in the game: three stances, two weapon sets, and a
resource that is earned mid-fight rather than regenerated. Playing one at gladiator level is
less about a rotation and more about running four concurrent jobs and knowing which one owns
the current global.

---

## 1. Class identity and win conditions

The community consensus (and it is near-universal) is that an arena warrior is four bots in
one body, in priority order:

1. **MS bot.** Mortal Strike's 50% healing debuff on the kill target at 100% uptime is the
   single highest-value contribution. Matches are lost to MS gaps more than to damage gaps.
2. **Pressure bot.** Constant swing + bleed + Overpower pressure forces the enemy healer to
   cast into your interrupts/reflects and burn mana. A warrior standing still is doing nothing;
   a warrior in melee range is always doing something.
3. **Damage-soak bot.** High armor, Defensive Stance, and a shield make the warrior the best
   damage sponge in the game. Top warriors spend large fractions of hard matches (Drazaer's
   3.3.5 guide says up to ~70% vs. counter-comps) in 1H+shield Defensive Stance, converting
   incoming damage into rage.
4. **Peel bot.** Charge, Intercept, Intervene, Hamstring root procs, Piercing Howl,
   Intimidating Shout, and Disarm make the warrior a first-class bodyguard when the enemy
   trains the healer.

**Win condition, distilled:** land a kill inside a coordinated window (all CC on the enemy
healer's escape tools spent or DR'd, MS rolling, one gap closer banked) — usually in the
first 60 seconds against soft comps — or grind the long game by never dying, never dropping
MS, and letting the healer-mana war decide it.

**Loss conditions to defend against:** being kited rage-starved at range (frost mage), being
CC-chained while the partner dies (rogue/spriest openers), and tunnelling damage into a
target whose healer is free-casting.

---

## 2. Talent build — 57/14/0 Arms

The 3.3.5 PvP tree is famously static ("VERY static, with very little difference between
warriors"). The standard is **57 Arms / 14 Fury / 0 Prot**.

### Arms (57)

| Talent | Points | Why |
|---|---|---|
| Deflection | 5/5 | +5% parry; you live in melee. |
| Improved Rend | 2/2 | +20% Rend damage; feeds Taste for Blood. |
| Iron Will | 3/3 | −15% stun/charm duration. Flex (see below). |
| Tactical Mastery | 3/3 | **Mandatory.** Retain up to 25 rage across stance swaps; the entire stance-dance engine runs on this. |
| Improved Overpower | 2/2 | +50% Overpower crit chance; with Impale this is your hardest hit. |
| Anger Management | 1/1 | Passive rage trickle; keeps you above zero while kited. |
| Impale | 2/2 | +20% crit damage on specials. |
| Deep Wounds | 3/3 | Bleed on crit; breaks enemy stealth restealth attempts, ticks through pillars. |
| Two-Handed Weapon Specialization | 3/3 | +4% 2H damage. |
| Taste for Blood | 3/3 | Rend tick → Overpower proc (9s window, 6s internal cooldown). Your damage metronome. |
| Sweeping Strikes | 1/1 | Cleave windows; doubles Bladestorm value on stacked enemies. |
| Weapon Specialization | 5/5 | **Match the weapon**: Mace Spec (armor pen) for maces, Sword Spec (extra-attack proc) for swords, Poleaxe Spec (crit) for axes/polearms. Wrathful Greatsword → Sword Spec. |
| Weapon Mastery | 2/2 | −50% chance for your attacks to be dodged: protects Overpower economy and rage. |
| Improved Hamstring | 3/3 | 30% chance on Hamstring to root 5s. Your on-demand peel/root engine. |
| Second Wind | 2/2 | Stun/root on you → 10 rage + 10% health over 10s. Turns enemy CC into fuel. |
| Mortal Strike | 1/1 | The class. |
| Strength of Arms | 2/2 | +4% Strength and Stamina, +4 expertise. |
| Juggernaut | 1/1 | **Charge usable in combat** (cooldown +5s → 20s); next Slam/MS after Charge +25% crit for 10s. Doubles your closer count. |
| Improved Mortal Strike | 3/3 | MS cooldown 6s → 5s, +10% damage. |
| Unrelenting Assault | 2/2 | Overpower cooldown 5s → 3s, +20% damage, and **Overpower on a casting player cuts their magic damage/healing 50% for 6s** — a second healing debuff vs. casting healers. |
| Sudden Death | 3/3 | Chance on hit to enable Execute at any health (keeps 10 rage). Flex — some cut it for Commanding Presence or deeper utility, but the burst spikes it enables are how kill windows convert. |
| Endless Rage | 1/1 | +25% rage from damage dealt. |
| Bladestorm | 1/1 | The 90s cooldown around which offensive windows are scripted. |

Remaining ~2–3 points are **flex**: Trauma 2/2 (bleed amplification), Improved Charge
(opener rage), or topping Iron Will. Community splits here; nothing above is negotiable.

### Fury (14)

| Talent | Points | Why |
|---|---|---|
| Armored to the Teeth | 3/3 | AP from armor — notably still strong while wearing the shield. |
| Cruelty | 5/5 | +5% melee crit. |
| Booming Voice | 2/2 | Shout duration/radius (Demoralizing Shout upkeep vs. cleaves). |
| Piercing Howl | 1/1 | **10 rage, no cooldown, 10y AoE 50% daze.** The anti-rogue/anti-druid button and your snare when Hamstring can't connect. |
| Blood Craze | 3/3 | Small self-heal on being crit; adds up across a long soak. |

A known variant is 60/11/0 (drop Blood Craze, push the freed points into the Arms flex
talents). Treat 57/14/0 as the default.

---

## 3. Glyphs

**Major (3 slots):**

| Glyph | Status | Effect / reason |
|---|---|---|
| Glyph of Mortal Strike | Mandatory | +10% MS damage. |
| Glyph of Rending | Mandatory | +6s Rend duration (15s → 21s). Keeps Taste for Blood cycling through stuns, blinds, and LoS gaps without re-Rending. |
| Glyph of Bladestorm | Default 3rd | Bladestorm cooldown 90s → 75s. More offensive windows per match. |
| Glyph of Hamstring | Alternative 3rd | +10% root chance on Hamstring (stacks with Improved Hamstring → 40%). Take into heavy-kite matchups. |
| Glyph of Overpower | Alternative 3rd | Overpower also procs off parries — vs. melee cleaves. |
| Glyph of Sweeping Strikes | Alternative 3rd | Removes SS rage cost — vs. stacked double-melee. |

**Minor:** Glyph of Charge (+5y Charge range → 30y), Glyph of Bloodrage (no health cost),
Glyph of Battle or Glyph of Command (whichever shout you maintain).

**Bot note:** glyphs are static per match, but the 3rd major is comp-dependent. If loadout
swapping between matches is available, select Hamstring-glyph vs. mage/druid teams,
Overpower-glyph vs. warrior/rogue/DK cleaves, Bladestorm-glyph otherwise.

---

## 4. Race, gear, stats

- **Race:** Human is the gladiator standard — Every Man for Himself replaces the PvP trinket,
  freeing a slot for a second trinket (on-use Battlemaster's health or a damage proc/on-use).
  Horde-side: Orc (stun-duration resist + Blood Fury) with axes/Poleaxe Spec.
- **Set:** Wrathful Gladiator's plate, minimum 4/5 set. Weapon: Wrathful Gladiator's
  Greatsword (Shadowmourne where obtainable is simply the best weapon in the game).
- **Off-set (carried, hot-swappable):** a fast 1H (Wrathful Gladiator's Slicer/Quickblade)
  plus Wrathful Gladiator's Shield Wall. The shield set is not optional equipment; it is half
  of the class.

**Stat priority:** `5% hit (164 rating) → Resilience floor → ArP or Strength → Crit ~30%`.

- **Hit 5% is non-negotiable** — a missed MS or Pummel loses games.
- **Resilience:** 800–900+; the accepted hard floor is ~700. Below that you are the kill target.
- **Two accepted offensive builds:** *Strength build* (survivable, standard) or *ArP build*
  (kill-power, wants ≥40% passive armor penetration before it beats Strength; note Battle
  Stance itself grants +10% ArP in 3.3.5). ArP builds trade a couple of PvP pieces for PvE
  ArP pieces and are only for teams that can protect the warrior.
- **Crit** ~30% raid-buffed is the community benchmark. **Haste is a dead stat** — rage
  income, not swing count, is the constraint, and no ability scales with it.
- **Enchants of note:** Berserking (weapon) *or* **Titanium Weapon Chain** (+28 hit,
  −50% disarm duration) — take the chain into rogue/warrior/priest disarm comps; Blade Ward
  is inferior to both. Standard armor enchants otherwise (resil/stam/AP).
- **Gems:** Str/resil hybrids to socket bonuses, Relentless Earthsiege Diamond meta.

---

## 5. The stance machine

Everything below is gated by this table. Internalize it as a state machine: most "warrior
skill" is choosing the right stance transition at the right global.

| Stance | Passive | Key exclusive abilities |
|---|---|---|
| **Battle** | +10% armor penetration | Charge (Juggernaut: in combat), Overpower, Mocking Blow, Retaliation, Shattering Throw, Shield Bash¹ |
| **Defensive** | −10% damage taken, −10% damage dealt | Disarm, Intervene, Revenge, Shield Wall¹, Shield Block¹, Taunt, Shield Bash¹ |
| **Berserker** | +3% crit, +5% damage taken | Intercept, Pummel, Berserker Rage, Whirlwind, Recklessness |

¹ requires the shield equipped. Spell Reflection: Battle **or** Defensive stance + shield.

**Rules of the machine:**

- **Tactical Mastery caps retained rage at 25 per swap.** Pool ≤25 before a planned swap;
  rage above 25 must be spent (MS/Ham/HS-queue) *before* the stance change or it is deleted.
- Stance swaps are off the GCD and instant, ~1s internal swap cooldown. Sequences like
  Battle→Berserker(Intercept)→Battle are routine and should be scripted, not improvised.
- **Weapon swaps** (2H ↔ 1H+shield) are allowed in combat, reset the swing timer, and lock
  abilities for ~1.5s. Swap *immediately after* a main-hand swing lands so nothing is lost.
- Default living stance is **Battle** (ArP + Overpower + Charge). Berserker is a place you
  *visit* — enter for Intercept/Pummel/Berserker Rage/Recklessness and leave. Defensive with
  shield is the *survival posture* you commit to under focus.

**Perfect-information directives:**
- The bot always knows its exact rage: pre-spend to ≤25 on the same tick a swap decision is
  made — zero rage should ever be lost to Tactical Mastery overflow, a leak even gladiators
  accept occasionally.
- Time weapon swaps to the swing timer exactly (swap in the dead window right after impact).
- Never sit in Berserker while targetable by spell CC you could Overpower or reflect from
  Battle; the +5% damage taken is only rented for the duration of one ability.

---

## 6. Rage economy

- **Income:** melee swings (slow 2H = big chunks), damage taken (soaking is fuel — Defensive
  Stance with a shield still banks rage for the counter-window), Anger Management trickle,
  Second Wind on stun/root, Charge (+15), Bloodrage (+20 over time, on demand).
- **Bloodrage discipline:** use it *in combat* to fix an ability-specific shortfall (e.g. 5
  rage short of MS on cooldown), not as an opener ritual — burning it pre-gates buys nothing
  and costs health while the enemy opener lands.
- **Spending priority when rage-rich (>60):** queue Heroic Strike (it is an on-next-swing
  attack, off the GCD) *while* keeping MS/OP/Execute funded. **Cancel the HS queue** if the
  next MS would be starved by it — HS-clipping MS is the classic rage-management error.
- **When rage-poor (<30):** MS > Overpower (5 rage, huge value) > Hamstring upkeep. Never
  spend below the cost of the next scheduled MS.
- Execute with Sudden Death keeps 10 rage — an SD Execute is safe even at mid rage.

**Perfect-information directives:**
- Maintain a rage *budget ledger*: MS due in X s costs 30, planned Intercept costs 10 +
  stance-swap cap 25 → compute spendable surplus each tick and dump exactly that into
  HS/Cleave. Humans approximate this; the bot should be exact.
- Anticipate income: an incoming enemy burst window (visible via their cooldown state) means
  rage surplus is coming — pre-spend confidently before soaking.

---

## 7. Offensive toolkit and priority

Numbers below are 3.3.5 with the standard build.

| Ability | Cost | CD | Notes |
|---|---|---|---|
| Mortal Strike | 30 | 5s | 50% healing debuff, 10s. **On cooldown, on the kill target, always.** |
| Rend | 10 | — | 21s glyphed. Feeds Taste for Blood; breaks stealth/vanish attempts via ticks. |
| Overpower | 5 | 3s | Only after target dodge or TFB proc (9s window, 6s ICD). Cannot be dodged/blocked/parried; ~50%+ crit with talents. vs. a *casting* player: −50% magic damage/healing 6s (Unrelenting Assault). |
| Execute | 15+ | — | <20% target HP, or any HP on Sudden Death proc (keeps 10 rage). |
| Heroic Strike | 15 | on-swing | Rage dump only; off-GCD; cancel-queue management per §6. |
| Slam | 15 | — | Skip in PvP (cast time) except as a free-cast filler when target is CC'd beside you and everything else is on CD; Juggernaut's +25% crit window prefers MS anyway. |
| Bladestorm | 25 | 75s glyphed | 6s of whirlwinds; **immune to snares, roots, and loss-of-control while channeling** — but you can be *disarmed* mid-storm and you cannot cancel other abilities into it. |
| Sweeping Strikes | 30 | 30s | Your next melee swings also strike a second nearby enemy. Pair with Bladestorm/MS when two enemies are within 5–8y — e.g. hitting a rogue standing on their healer. |
| Recklessness | — | 5m | Berserker stance: next 3 specials +100% crit, +20% damage taken 12s. The scripted burst topper: Reck → Battle → MS/OP/Execute all crit. |
| Retaliation | — | 5m | Battle stance, 12s auto-counterattacks vs. melee. Niche anti-cleave. |
| Shattering Throw | 25 | 5m | 1.5s cast, Battle stance: **removes Divine Shield / Ice Block / Hand of Protection** and −20% armor 10s. Exists to delete the paladin bubble at the kill moment. |
| Heroic Throw | — | 60s | 30y ranged hit — drink denial, totem snipe, tag before pillar. |
| Thunder Clap | 20 | 6s | AoE attack-speed slow — upkeep vs. melee cleaves while in Defensive. |
| Demoralizing Shout | 10 | — | −~410 AP, AoE. Cheap damage reduction vs. melee/hunter/DK teams; Booming Voice makes upkeep cheap. |

### Priority list (kill target in melee range, Battle stance)

1. Mortal Strike if off cooldown (never delay >0.5s for anything but a scripted burst).
2. Overpower if proc/dodge window active (especially vs. a target mid-cast → UA debuff).
3. Execute if Sudden Death proc or target <20%.
4. Rend if missing or <3s remaining (do not clip a healthy Rend).
5. Hamstring if target unsnared (see §9 movement).
6. Heroic Strike queue if rage surplus per §6 ledger.

Deviations from this list are *always* driven by §§8–10 (defense, interrupts, movement) —
those jobs preempt the damage job, in the priority order of §1.

**Perfect-information directives:**
- Track the enemy's dodge events exactly: every dodge = free Overpower even without TFB.
- Sudden Death and TFB procs are visible the instant they occur — consume within one GCD;
  proc waste is a measurable KPI.
- Schedule Bladestorm only when ≥1 of: (a) kill window open (healer CC'd/locked out), (b)
  you need the CC-immunity to escape a scripted CC chain the enemy is about to start (their
  cooldown ledger tells you), (c) two enemies stacked with Sweeping Strikes available, (d)
  enemy defensive dispel/disarm unavailable. Never Bladestorm into a rogue/priest/hunter with
  disarm/Dismantle off cooldown — the bot knows; humans guess.
- Shattering Throw is *pre-aimed*: when the enemy paladin's health and your burst arithmetic
  predict a bubble, begin the 1.5s cast as the bubble goes up, not after a human "oh, bubble"
  reaction. Same vs. Ice Block with the mage's block still off DR of your kill window.

---

## 8. Defensive toolkit

| Ability | Cost | CD | Notes |
|---|---|---|---|
| Defensive Stance + shield | swap | — | −10% damage taken, +armor/block. The posture, not a cooldown. |
| Shield Wall | — | 5m | −60% damage 12s. Requires shield+Def. Answer to a scripted enemy burst (Reck-warrior, AR/KS rogue, DK gargoyle+CDs). |
| Shield Block | 10 | 60s | +100% block chance/value 10s; enables Revenge spam vs. melee. |
| Spell Reflection | 15 | 10s | Battle/Def + shield; reflects the next single spell within 5s. See reflect table below. |
| Disarm | 25 | 60s | Def stance, 10s. Deletes an enemy melee's burst window. |
| Intervene | 10 | 30s | Def stance: charge to ally, absorb next melee/ranged attack. A closer *and* a peel; also a free reposition that ignores snares. |
| Berserker Rage | — | 30s | Berserker stance: breaks and immunizes Fear/Sap/Incapacitate for 10s. |
| Enraged Regeneration | 15 | 3m | 30% health over 10s. Use early in a soak, not as a death rattle. |
| Intimidating Shout | 25 | **2m** | 8y: **targeted enemy cowers in place 8s** (does not run), up to 4 others flee. Shares fear DR. Both a peel and a kill-window opener. |
| Second Wind | passive | — | Their stun/root = your heal+rage. Changes the math on eating CC deliberately. |

### Spell Reflection priority table

Reflect is 15 rage on a 10s cooldown — it is *not* precious; what is precious is reflecting
the right spell. Approximate value order:

1. **Polymorph / Fear / Hex / Cyclone** — full CC returned to sender ends their setup and
   often opens your kill window.
2. **Hammer of Justice / Deep Freeze** — reflected stuns are kill windows.
3. **Repentance, Psychic Scream (projected), Death Coil, Silence** — high-value utility.
4. **Nukes** (Frostbolt, Lava Burst, Chaos Bolt, Aimed-shot-adjacent magic) — damage +
   the frostbolt's snare lands on them.

Classic counterplay note: good casters *fake-cast into a warrior's reflect* — they start
Frostbolt to bait the reflect, cancel, then Polymorph. This is the single interaction where
perfect information is most transformative (below).

**Perfect-information directives:**
- **Reflect timing is frame-perfect:** the bot sees the true cast and its remaining time.
  Raise Spell Reflection inside the final ~0.4s of an incoming reflectable cast — after any
  human could fake-cancel in reaction. Fake-casting, the strongest anti-warrior mind game in
  3.3.5, simply stops existing.
- Reflect only casts whose *current target is you*; the bot knows true targets, so no wasted
  reflects on casts aimed at the partner.
- Pre-swap: reflect needs shield+correct stance. When the enemy caster's CC becomes available
  (their DR ledger) and they are in cast-range facing you, pre-position the shield.
- Disarm is timed to the enemy's *actual* burst activation (their Recklessness/Killing
  Spree/pillar of frost buff application event), not to a human read of "he looks aggressive".
- Shield Wall / Enraged Regeneration decisions come from the death clock: projected incoming
  DPS over the next 5s vs. current health and partner's healing throughput. Fire them when the
  projection crosses lethal, which is earlier than the human panic threshold.
- Intimidating Shout's *cower* on the primary target is an 8s incapacitate that does not
  displace: cast it **on the enemy healer standing at their pillar** and they stay put — a
  pseudo-Polymorph on a 2-minute cooldown. Check fear DR ledger first (shares DR with
  warlock Fear, Psychic Scream, Howl of Terror).

---

## 9. Movement, closers, snares

- **Range bands:** melee 5y; Charge/Intercept 8–25y (Charge 30y glyphed); Heroic Throw 30y.
  Inside 8y with no target contact is the dead band — walk, don't waste a closer.
- **Snare doctrine:** the kill target is *always* snared. Hamstring (single, 50%, cheap,
  30–40% root proc) on the melee target; Piercing Howl (AoE daze, no cooldown) when they are
  about to blink/sprint/shadowstep away, when multiple enemies are stacked, or when you can't
  spare the target-facing global.
- **Closer banking (core doctrine):** Charge (Battle, in combat via Juggernaut, 20s, 1.5s
  stun) and Intercept (Berserker, 30s, 3s stun) are two independent closers. **Never spend
  the second while the first is on cooldown unless it converts a kill or saves a life.** A
  warrior with no closer banked is kitable for free; a warrior with one banked owns a 25-yard
  bubble of "you cannot leave".
- Charge and Intercept stuns share stun DR with each other and with controlled stuns
  (Hammer of Justice, Kidney Shot) — sequencing matters; see §10.
- **Intervene is a snare-immune reposition:** intervening your partner while rooted/snared
  moves you anyway. Use it to break kite patterns, not only to peel.
- **Pillar discipline:** never chase a kiter around a pillar in their direction — cut the
  other way or hold the closer and force them to re-enter LoS of their own healer. Losing
  your healer's LoS while tunnelling is how warriors die in Blade's Edge/Dalaran.
- Vs. hunters: stay glued inside the 5y minimum-shot range; the hunter's whole game is
  recreating the gap (Disengage) — save Intercept *specifically* for the Disengage landing point.

**Perfect-information directives:**
- The bot knows enemy escape cooldowns (Blink, Sprint, Shadowstep, Disengage, Ghost Wolf,
  travel form, trinket) exactly. Spend a closer only when the target cannot immediately
  refund it — or deliberately bait the escape with a walk-approach, then close on cooldown.
- Predict the landing point of Disengage/Blink from facing/velocity and pre-turn; Intercept
  during their travel arc.
- Perfect Hamstring-root tracking: reapply Hamstring the tick a root procs *fades* only if
  daze/snare gap would otherwise open; do not overwrite for zero gain (rage ledger).
- Piercing Howl the exact tick an enemy rogue opens on the partner (stealth-break event is
  visible instantly) — daze before the first Kidney global wins the peel war.

---

## 10. Interrupts, CC, and the DR ledger

**Interrupts:**
- **Pummel** — Berserker, 10s CD, 4s school lockout.
- **Shield Bash** — Battle/Def + shield, 12s CD, 6s school lockout.

Policy: one interrupt is always *reserved for the enemy healer's cast that matters* (the big
heal inside your kill window, the fear/CC on you at a critical moment). Damage-school
lockouts on casters (locking a mage's frost school) are bought with the *other* interrupt.
Note the 3.3.5a private-server folk wisdom: when running 1H+shield, Shield Bash is your
in-posture interrupt; Pummel requires the Berserker detour.

**CC chain assembly (stun DR shared: Charge/Intercept/HoJ/Kidney; fear DR shared:
Intimidating Shout/Fear/Psychic Scream/Howl; root DR: Imp Hamstring/Frost Nova/Entangling):**

A model solo chain on a healer at the kill moment:
`Intercept stun (3s) → [partner CC on second enemy] → Intimidating Shout cower (full 8s —
fear DR is a separate category from stuns) → Charge stun on re-approach (DR'd from 1.5s to
0.75s if within 15s of the Intercept stun)`.
Order fears *after* stuns or in a separate DR window; never stack two same-DR CCs
back-to-back at full duration when splitting them across DR windows doubles total lockout.

**Perfect-information directives:**
- Maintain exact per-target, per-category DR timers (15s resets). Only open a CC when it
  will land at ≥50% duration, unless burning DR deliberately to bait the trinket.
- **Trinket knowledge is absolute:** if the enemy healer's PvP trinket is down (used ≤2 min
  ago), any full-duration CC on them *is* the kill window — flag it to the team brain the
  instant it is spent.
- Interrupt policy under perfect info: **never bite a fake.** The bot reacts to the true
  cast event and can wait until the last reactable moment (cast remaining ≈ interrupt travel
  + 50ms) to commit Pummel — an enemy healer cannot juke it, and every stopped cast is real.
  Conversely, do not interrupt filler casts the healer *wants* interrupted (cheap rank
  heals cast to eat your Pummel — visible by rank/mana cost in the cast event).
- School-lockout selection is computed: if the healer is a priest mid-Greater Heal, Pummel
  locks holy — they swap to... nothing; if a shaman, expect the offhand school dance and
  hold Shield Bash for the second school.

---

## 11. Cooldown windows and scripted bursts

The offensive cooldowns are designed to be stacked into one **scripted window**, called when
the team brain declares a kill attempt:

1. Preconditions: MS debuff running, target snared, healer answered (CC'd, locked out, or
   drinking/OOM), Sudden Death or Execute range likely, closer banked.
2. `Berserker Stance → Recklessness → Battle Stance` (Tactical Mastery keeps ≤25 rage —
   pre-pool 25 exactly).
3. `Bladestorm` (if AoE/immunity valuable) **or** `MS → Overpower → Execute` under
   Recklessness — three guaranteed crits with Impale is the hardest-hitting triple in the
   game at this gear level.
4. Shattering Throw pre-armed per §7 if the answer to the burst is bubble/block.
5. Racial (Blood Fury / engineering-free slot on-use trinket) folded into step 3.

Defensive mirror: when the enemy's scripted window opens (their cooldown activations are
events, not guesses), the pre-planned answer fires *at window-open*, not mid-window:
Disarm the melee burst / Shield Wall the caster burst / Bladestorm out of the CC that
anchors it / trinket only what the death clock says is lethal.

---

## 12. Matchup notes (kill-target selection)

- **Shadow priest: the #1 kill target for any warrior team, always.** Cloth, weak mobility,
  their fear shares DR with your Intimidating Shout (coordinate, don't collide).
- **Frost mage: never open on the mage.** You will spend the match sheeped/nova'd/kited.
  Force their partner; visit the mage only with Bladestorm/closer surpluses to relieve
  pressure. Reflect owns Polymorph — make every sheep attempt a coin flip they lose.
- **Rogue:** Piercing Howl beats their mobility; Rend/Deep Wounds deny restealth; save
  Berserker Rage for the Sap attempt on you at their reset, and Disarm answers Killing
  Spree/Adrenaline Rush. Careful: Dismantle answers *your* Bladestorm.
- **Warlock:** kill target in most comps. Berserker Rage pre-empts Fear (10s immunity used
  proactively as you close), reflect Death Coil/Fear, sit on them forever.
- **Hunter:** live inside 5y; Intercept reserved for Disengage; Demoralizing Shout up.
  Watch Scatter→Freezing Trap chains — the trap is an incapacitate, so a pre-emptive
  Berserker Rage (active as you get scattered toward the trap) immunizes it; it will not
  *break* a trap that has already landed.
- **Death Knight:** never trade rage into a Blood-shielded IBF window; Disarm their weapon
  during Unholy burst (their damage is heavily weapon/pet); watch Chains of Ice — Bladestorm
  breaks it, closers ignore it.
- **Ret paladin:** soak in Defensive through wings (or Disarm — wings damage is mostly
  weapon), then kill them in the trough; they cannot kite you.
- **Enhance shaman:** purge-bot and burst-bot; disarm answers their windows too; kill target
  when trained since they are the softest melee.
- **Healers 1v1:** you do not solo-kill a Wrathful holy paladin or resto druid; don't try.
  Your job vs. healers is lockouts + MS on their partner + CC per §10.

---

## 13. Optimal 2v2 compositions

The 2v2 bracket in 3.3.5 for a warrior is: pick a healer. Double-DPS warrior comps exist
but are all-in coin flips. Ranked by consensus strength:

### 13.1 Warrior + Holy Paladin — the S-tier default

The community's verdict: the best warrior 2s comp and among the best 2s comps in the game,
period. "You'll win many of your games in the first 30 seconds."

**Why it works (synergy map):**
- **Hand of Freedom = warrior god-mode.** Your entire weakness (kiting) is deleted for its
  duration. The paladin's job in the opener is Freedom uptime on you; yours is to make every
  freed second cost them a life.
- **Hand of Protection** blanks a physical kill window — usually cast on the paladin
  themself against rogue openers. On you it also stops *your* attacks, so it is an
  emergency-only play; the bot should cancel the aura the moment the enemy burst window
  closes rather than sit out the full duration.
- **Hammer of Justice** shares stun DR with Charge/Intercept: *alternate windows.* HoJ the
  healer while your closers stay on the kill target, or HoJ-open a DR-fresh kill window
  after your Intercept stun has decayed off their DR ledger.
- **Divine Sacrifice/Sacred Shield + your Defensive Stance** makes the "kill the warrior"
  plan miserable; aura swaps answer casters.
- **Blessing of Might/Wisdom flexibility**, judgement debuffs, and paladin mana efficiency
  win every long game that your MS uptime doesn't lose.

**Game plan:** blitz. Opener: paladin pre-Sacred Shields you, you Charge the softer enemy on
gates-open, Freedom on first snare, full §11 window inside the first 30–60s while the enemy
healer's answers are all up-front-loaded. If the blitz fails, reset to soak posture — the
paladin out-manas nearly every healer, so the long game is *yours* as long as you never eat
unnecessary CC (the paladin cannot dispel themselves out of everything and has no offensive
CC besides HoJ/Repentance-less holy).

**Weaknesses / counters:** drain teams and spell-cleaves that sit on the paladin through
walls (spriest/X), and rogue/mage which out-CCs the comp start. Vs. those: warrior plays
bodyguard-first (Intervene/Piercing Howl/Disarm on the rogue), and HoJ is *held* for
defensive use.

### 13.2 Warrior + Discipline Priest — the A-tier flex

Slightly behind WarPala overall, but **better into the counter-comps** (spriest/mage,
spriest/rogue): "a much higher chance to win against the usual counter combos."

**Synergy map:**
- **Offensive priest.** Mana burn during your CC/pressure converts your MS-bot grind into a
  hard win condition: every global the enemy healer spends topping your target, the priest
  burns; you win the resource war twice over.
- **Dispel/Mass Dispel** frees you from novas, sheeps, and (Mass) even bubbles — Mass Dispel
  + your pre-armed Shattering Throw is overkill insurance against paladin teams.
- **Pain Suppression + PW:Shield + your Defensive posture** = the toughest warrior in the
  bracket. Shield-soak lets you sit aggressive in Battle far longer.
- **Fear ward + Psychic Scream:** note Scream shares fear DR with your Intimidating Shout —
  *sequence them across DR windows* (Scream opener peel → your Shout as the kill-window CC
  a DR-reset later), never together.
- Priest can **shackle? no — but SW:Death-cancel and offensive Penance pressure** round out
  swap windows.

**Game plan:** slower than WarPala. Establish MS + Rend, protect the priest's early game
(they are the opener target for every rogue comp: pre-position Intervene, Piercing Howl the
stealth-break, Disarm the Kidney window), then win minutes 2–5 via mana burn windows that
*you* create — every Intercept stun on the healer is a free burn global for the priest.

### 13.3 Warrior + Resto Druid — the A−/B+ kite-and-cyclone game

**Synergy map:**
- **Cyclone is the kill-window king:** 6s of undispellable, unhealable removal on the enemy
  healer while your §11 window runs. The druid *creates* the windows your comp needs.
- **HoTs fit the soak doctrine perfectly** — rolling Rejuv/Lifebloom while you shield-turtle
  costs the druid almost nothing and lets them stay offensive with clone.
- **No Freedom:** you must self-solve kiting (Hamstring-root fishing, glyph choice, closer
  banking discipline is stricter in this comp).
- Druid mobility means the enemy *cannot* reliably kill either of you — many wins are
  opponent-exhaustion wins.

**Game plan:** patient. You pressure and peel; the druid clones on your call (perfect-info
bot call: clone exactly when kill-target HP × incoming heal says the next 6s decide it).
Watch druid mana in very long games — you, not they, must force the enemy to spend.

### 13.4 Warrior + Resto Shaman — the B-tier utility pick

**Synergy:** Grounding Totem eats the Polymorph/Fear/HoJ that your reflect misses (two
free spell-eats per DR window between you), Tremor answers fear comps, purge strips
Freedom/shields off enemy kill targets, Earthbind helps your kiting problem. (Bloodlust/
Heroism is disabled in WotLK arenas — it is not part of this comp's value.) Weaker late-game
mana than paladin/priest; the comp wants mid-length games.

### 13.5 Double-DPS (situational, coin-flip tier)

- **Warrior + Ret Paladin:** double-human EMFH, double burst, Freedom from the ret —
  all-in on a sub-60s kill; loses any game that goes long.
- **Warrior + Unholy DK (mini-TSG):** chains + MS + double pressure; same all-in profile.
- **Warrior + Frost Mage:** shatter-adjacent control with MS — playable but the mage does
  the driving; you are the MS-bot.

These are opt-in only when the ladder/matchup-injection says the meta pocket favors blitz.

**Perfect-information directives (all comps):**
- The **kill-window declaration** should be computed, not felt: enemy healer's answer-stack
  (trinket, bubble/block/NS, dispel, positioning) is fully known — declare the window the
  tick the stack goes empty, and broadcast it to the partner brain with the DR-safe CC
  assignment (who CCs whom, in which DR category, in what order).
- **CC collision avoidance:** with a fear-partner (priest) or stun-partner (paladin), the
  DR calendar is shared state; the bot never burns a shared-DR CC inside the partner's
  active DR window — the #1 coordination error in human 2s simply never happens.
- **Mana warfare accounting:** enemy healer mana is known exactly. Swap the game plan
  (blitz ↔ grind) based on true mana curves, and deny every drink with Heroic Throw/closer
  the moment the drink cast begins.

---

## 14. Bot implementation KPIs

Measurable behaviours this guide implies — usable as drill/regression metrics:

| KPI | Gladiator benchmark |
|---|---|
| MS-on-cooldown efficiency (cast within 0.5s of ready while target in range) | >95% |
| MS debuff uptime on kill target while in contact | >90% |
| Rend uptime on kill target | >95% |
| TFB/Sudden Death proc consumption within one GCD | >95% |
| Kill target snared (Hamstring/Piercing Howl/root) uptime while alive | >90% |
| Rage lost to Tactical Mastery overflow per match | ~0 |
| Closers: ≥1 banked while not in a declared kill/peel window | >85% of match time |
| Spell Reflect: reflected casts that were real and self-targeted | 100% (no fake bites) |
| Interrupts spent on real, completed-otherwise casts | 100% |
| CC landed at ≥50% DR duration (unless declared DR-burn) | 100% |
| Time-to-reengage after CC on self ends (closer or walk decision issued) | <1 tick |
| Defensive cooldown fired before projected-lethal, not after | 100% of deaths audited |

---

## Sources

Build/glyph/stat consensus and role framing synthesized from:
- [Icy Veins — Arms Warrior PvP Guide (WotLK Classic)](https://www.icy-veins.com/wotlk-classic/arms-warrior-pvp-guide)
- [Drazaer's Arms Warrior PvP Guide 3.3.5](https://requiem-ld.forumotion.com/t1260-drazaer-s-arms-warrior-pvp-guide-3-3-5)
- [Warcraft Tavern — PvP Arms Warrior Talents & Builds](https://www.warcrafttavern.com/wotlk/guides/pvp-arms-warrior-talents-builds/)
- [Frostyboost — PvP Arms Warrior Guide WotLK Classic](https://frostyboost.com/blog/pvp-arms-warrior-guide-wotlk-classic)
- [Blazing Boost — Which WotLK Arena comps are best in 2v2?](https://medium.com/@blazingboost/which-wotlk-arena-comps-are-the-best-in-2v2-f2aaf4c2f250)
- [Warcraft Tavern — 2v2 Comp Tier List](https://www.warcrafttavern.com/wotlk/pvp-arena-2v2-comp-tier-list-rankings/)
- Ability numbers cross-checked against Wowhead's WotLK database (Intimidating Shout 2 min/8s cower; Spell Reflection 15 rage/10s; Enraged Regeneration 15 rage/3 min/30%).

Exact tuning values on this server are authoritative in `Spell.dbc`/world DB, which trump
any external source where they disagree.
