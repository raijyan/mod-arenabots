# WotLK 3.3.5a Discipline Priest — Gladiator Doctrine (Bot Edition)

Target: a bot that plays a Discipline priest at the level of the best human gladiators of the
3.3.5 era, **plus** the perfect-information edge only a server-side agent has (exact cooldowns,
DR clocks, mana values, stealth positions, cast targets). Written for 2v2 with a Subtlety rogue
(RP) first, Priest+Mage (PM) second, RMP 3v3 third — matching the comp roadmap.

Standing rules for implementation:

- **Never hardcode spell costs, cooldowns, durations, or ranges.** Read them from
  `SpellInfo`/DBC at runtime (`CalcPowerCost` for costs) — talents, glyphs, and set bonuses
  modify them. Numbers in this guide are 3.3.5 doctrine values for human readers; the bot
  should treat DBC as truth. Items marked ⚠ should be verified in-core before the planner
  leans on them.
- DR is tracked **per target, per category**. The DR window on TC-family cores resets 15s
  after the last application, checked periodically — treat effective reset as **15–20s**.
- All CC plans are DR-budget plans. Casting a great spell into a diminished or wrong-lane DR
  is the #1 way strong comps lose to weak ones.

---

## 1. Role and win conditions

Discipline priest is the premier arena healer of 3.3.5 because it is the only healer whose
kit is *proactive*: absorbs applied before damage, not heals after it. You are playing three
games at once, and you must know at every moment which one is the current win condition:

1. **The survival game** — keep both players alive through enemy windows. Shields + Penance
   + Pain Suppression + positioning. You win this by *denying* burst windows, not by
   out-healing them.
2. **The control game** — Psychic Scream, Fear Ward, dispels, and Shadow Word: Death breaks
   are tempo tools. Every fear that lands during a partner's kill window converts directly
   to damage taken by the enemy healer's team.
3. **The mana game** — Mana Burn, Rapture management, Shadowfiend, drink resets. Against any
   team with a mana-dependent healer, **your true win condition is often their mana bar, not
   their health bar**. A disc priest that burns is favored in almost every long 2v2.

Priority between the games, each decision tick: survival if any friendly TTD is threatened →
control if a partner window is open or opening → mana otherwise. (This maps directly onto the
existing TTK/TTD engine: heal triage and DEFEND flags own tier 1; window plans own tier 2;
mana burn is the default filler when neither is hot.)

**What kills disc priests:** silence+stun trains they didn't pre-shield for, fear-DR wasted
before the enemy's real swap, dispellable-shield attrition vs purge classes, and OOM via
Mana Burn mirrors or over-casting Greater Heal. Every defensive rule below exists to close
one of these.

---

## 2. Build

### 2.1 Canonical talents — 57/14/0

Discipline (57):

| Talent | Points | Why |
|---|---|---|
| Twin Disciplines | 5/5 | +5% to all *instant* spells — PW:S, Renew, PoM, SW:P, SW:D, Holy Nova. Shield throughput is the spec. Preferred over Unbreakable Will: deterministic > 15% resist RNG, and the planner cannot plan around resists. |
| Improved Inner Fire | 3/3 | Bigger armor + spell power buff; it's a purge target, so more value per re-buff. |
| Improved Power Word: Fortitude | 2/2 | Flat stamina for both mates. |
| Silent Resolve | 3/3 | Your shields/Renew/PoM resist dispels. Mandatory vs priest/shaman/felhunter teams; dead weight vs no-dispel comps (flex, see 2.2). |
| Meditation | 3/3 | Regen while casting — the mana war baseline. |
| Inner Focus | 1/1 | Free cast +25% crit. Pair with Greater Heal, Mass Dispel, or Divine Hymn (see 3.5). |
| Improved Power Word: Shield | 3/3 | +15% absorb. |
| Mental Agility | 3/3 | −10% cost on instants — you live on instants while trained. |
| Improved Mana Burn | 2/2 | Faster burn = more burns per juke window and harder to interrupt. Core to the 2v2 win condition (flex vs pure-DPS teams). |
| Mental Strength | 5/5 | +15% intellect: mana pool, crit, Rapture returns, Shadowfiend returns. |
| Soul Warding | 1/1 | **Removes the 4s PW:S cooldown** (−15% cost). Enables shield-spam under train — one of the two talents that define train survival. |
| Focused Power | 2/2 | +4% damage/healing **and Mass Dispel cast −1s (→ ~0.5s)**. Turns MD into a combat-usable tool (bubble/block strips, CC mass-dispels). |
| Enlightenment | 3/3 | +6% spirit and +6% spell haste. |
| Focused Will | 3/3 | +3% spell crit; after being crit, −3% damage taken per stack (3 stacks). Passive train mitigation. |
| Power Infusion | 1/1 | +20% spell haste, −20% mana cost, 15s. Self for defense, partner for kill windows (see 3.5, §10, §11). |
| Renewed Hope | 2/2 | +4% crit on Flash Heal/Greater Heal/Penance vs Weakened Soul targets — with correct shield weaving that's ~100% uptime on your healing targets. Chosen over Grace: Grace stacks are single-target and die on every swap; a bot swaps heal targets constantly. |
| Rapture | 3/3 | Up to 2.5% max mana back when a shield is fully consumed, dispelled, or expires. ~12s ICD — **track it** (see 4.2). |
| Aspiration | 2/2 | −20% cooldown on Inner Focus, Power Infusion, Pain Suppression **and Penance**. Penance at ~8s (with glyph), PS at ~2.4min. |
| Divine Aegis | 3/3 | Crit heals leave a 30% absorb — compounds with your stacked crit talents into real extra absorb throughput. |
| Pain Suppression | 1/1 | −40% damage taken 8s, +65% dispel resist, castable **on the rogue/mage**. The save button. |
| Borrowed Time | 5/5 | +25% haste on the next cast after PW:S, and PW:S absorbs +40% of spell power. Defines the casting rhythm of the spec (see 4.1). |
| Penance | 1/1 | 3-pulse channel, heal or damage, ~8s effective CD. Your best heal-per-cast-time and a real offensive weapon. |

Holy (14):

| Talent | Points | Why |
|---|---|---|
| Healing Focus | 2/2 | 70% pushback avoidance on heals — mandatory into melee cleaves. |
| Improved Renew | 3/3 | Renew is your on-the-move heal and Rapture-independent throughput. |
| Holy Specialization | 5/5 | +5% holy crit → feeds Divine Aegis, Renewed Hope, Inspiration-free absorb throughput. |
| Desperate Prayer | 1/1 | **Instant, free self-heal.** The anti-train button while silenced/locked on holy — it is holy school ⚠ (verify castability under lockout on our core; if holy-locked it is NOT available — plan accordingly). |
| Blessed Recovery | 3/3 | After a melee/ranged crit, heal 25% of it over 6s. Passive anti-burst. |

Cut from canonical (and why): **Improved Flash Heal** (−cost/+crit is real but the five points
above buy more against trains), **Grace** (swap-hostile, see Renewed Hope note),
**Reflective Shield** (damage is not your job in 2s where Improved Mana Burn is; see flex),
**Absolution** (cheaper dispels — flex vs dispel-war mirrors), **Unbreakable Will** (RNG),
**Martyrdom** (Healing Focus covers pushback deterministically).

### 2.2 Flex pool by matchup

The last ~7 points (Silent Resolve 3, Improved Mana Burn 2, plus 2 from Healing Focus/Blessed
Recovery) are the respec dials:

- **vs double-DPS / no-mana teams** (warrior+rogue, etc.): Improved Mana Burn → Reflective
  Shield 2/2 or Improved Flash Heal. Nothing to burn; everything to survive.
- **vs dispel-heavy** (priest mirror, shaman, felhunter lock): keep Silent Resolve 3/3, take
  Absolution over Blessed Recovery if the game is a dispel-cost war.
- **vs wizard cleaves**: Holy tree swap — Healing Focus + Improved Renew (5) → **Spell
  Warding 5/5** (−10% spell damage taken). Keep 10 points pre-tier-3 so Desperate Prayer
  stays reachable.
- **Offensive/“smite” disc** exists as a 3.3.5 curiosity; it folds to competent swap teams
  and is not glad-level doctrine. Do not build the bot around it; the standard build already
  smites in free windows (§6).

### 2.3 Glyphs

Major (3):

1. **Glyph of Penance** — CD −2s. Not negotiable.
2. **Glyph of Pain Suppression** — castable **while stunned**. This is the entire point of
   the glyph slot: PS during kidney/deep is what defeats stun-window kills. Not negotiable.
3. Flex third:
   - **Glyph of Power Word: Shield** (default) — shield also heals 20% of absorb value.
   - **Glyph of Dispel Magic** — dispel heals target 3% max HP; take into dispel-war mirrors
     and PM (you dispel constantly there).
   - **Glyph of Mass Dispel** (−35% MD cost) — vs double-paladin/paladin-x where bubble
     strips decide games.

Minor: **Glyph of Shadowfiend** (5% max mana refund if the fiend dies early — insurance
against it being CC'd/killed, which good teams always do), **Glyph of Fortitude**,
**Glyph of Fading** or **Levitate**.

### 2.4 Stats and gear

- **Resilience first** until ~1000+ (Wrathful-era kits land ~1200–1400; “stack resil until
  full Wrathful, then never think about it again”).
- **Spell hit ~4%** (~105 rating) — Mana Burn, Dispel, SW:D, fears must not miss. A missed
  mana burn is 2.5 wasted seconds; a resisted scream loses a kill window.
- **Spell penetration 130** (cloak enchant + 2 gems) — beats Mark of the Wild/resist auras;
  below cap your burns and fears eat partial resists.
- Then **spell power** > haste > crit; mp5/spirit rides along with Meditation+Enlightenment.
- Meta: Insightful Earthsiege (mana proc). Trinkets: **Medallion** (2min PvP break) +
  Battlemaster's (on-use health). Human racial frees the slot for double throughput but race
  is fixed per bot — doctrine below assumes Medallion.

---

## 3. The toolkit — spell-by-spell doctrine

### 3.1 Absorb & heal kit

**Power Word: Shield** — the spec. No CD (Soul Warding); limited by mana and by **Weakened
Soul** (15s debuff — one shield per target per 15s). Rules:
- Shield the *projected* victim, not the current one. With server-side reads of enemy
  targeting/casts, pre-shield the swap target before the swap connects (see §8).
- Never let the rogue take a stun without a shield already on him.
- Keep yourself shielded any time an enemy can reach you within ~2s (that is: almost always
  vs melee comps). Shield eats sap-follow-up damage, garrote silences don't remove it ⚠
  (garrote is a bleed — shield absorbs melee but the silence lands regardless: shield does
  NOT prevent garrote-silence; do not rely on it for that).
- Weakened Soul is a *scheduler input*: the bot tracks each ally's WS timer and plans the
  next shield the moment it expires — but does not necessarily cast then (mana); it holds
  the *option*.
- Every shield cast arms **Borrowed Time** — see 4.1 for the weave.

**Penance (heal)** — highest HPS-per-second-exposed cast you have; 3 pulses, channel,
usable while moving? **No** — it channels standing. ~8s CD. Use as the *first* response to
real damage (it front-loads), keep Flash Heal for filler and Greater Heal only for
free-cast windows (kicks down / kicker out of range — §4.3).

**Flash Heal** — the bread cast under pressure. With Borrowed Time it's ~1.1s: the standard
emergency string is `PW:S → (Borrowed Time) Flash Heal` — absorb now, fast heal behind it.

**Greater Heal** — juke bait and free-window refill only. Casting GH into a ready kick at
gladiator level is a thrown game. The bot has the kick ledger; GH is legal only when every
reachable interrupt is on CD, out of range, or the cast is intended as a fake (§4.3).

**Renew** — cast while repositioning; maintain on the training victim (their arena renew
maintenance trigger already does this at LIGHT_HEAL+4). It's also dispel-bait that protects
the shield underneath (dispel eats Renew first ⚠ order is random among magic buffs — treat
as *sometimes* protecting, not always).

**Prayer of Mending** — instant, cheap, jumps on damage taken; keep it rolling on whoever
is being hit. Cast it pre-gates and re-cast whenever it's consumed and you have a GCD.

**Binding Heal** — when *you* are the one trained and the mate is also hurt: heals you+target
on one cast with Flash-Heal-class speed. This is the anti-“heal yourself or him” button.

**Holy Nova** — instant, no target, heals the party around you and reveals/damages stealth.
Uses: heal-while-moving filler (already built as heal-tank filler with CC-break guard),
stealth denial when a restealth/sap threat is inside 10y, and breaking your OWN party out
of nothing — careful: it damages enemies, so it **breaks enemy CC** near you. The CC-break
guard must check the *enemy* side (never nova next to a sapped/blinded/feared enemy) — the
existing guard covers this; keep it.

**Desperate Prayer** — instant free self-heal, ~2min. Spend it *during* stuns/silences
(it's instant but holy-school ⚠ — under a holy lockout it is unavailable; the escalation
ladder in §5 orders it before trinket for that reason when holy is open).

**Divine Hymn** — massive channel heal, once per game. Only in a fully covered window
(enemy kicks down + behind pillar + not stun-threatened) — typically after Inner Focus,
during your own scream on melee, or behind a full peel. Rarely correct; game-winning when it is.

### 3.2 Offense kit

Schools matter (see 4.3): **Holy** = Penance/Smite/Holy Fire/Holy Nova + all heals +
Dispel/MD/PW:S. **Shadow** = SW:P, SW:D, Mana Burn, Psychic Scream, Devouring Plague, Fade,
Shadowfiend.

**Shadow Word: Pain** — cheap pressure + swap-deterrent + **anti-stealth tag**. Rules
(these are the DoT/CC deconfliction rules — already partly built):
- Never on a target who is inside, or planned into, breakable CC (sap/blind/poly/scream/gouge).
- **Sap-tag**: as CC on a stealther-class target *ends*, tag with SW:P to deny
  restealth/vanish (built: sap-tag at 53). Same logic vs feral restealth.
- On the kill target always (it also pressures dispels: every dispel spent on SW:P is one
  not spent on scream/poly).

**Shadow Word: Death** — 12s CD, instant, execute-range nuke with self-backlash. Three jobs:
1. **Execute**: under ~20–25% target HP it's your kill-secure button (execute override ≤35%
   already exists for windows — SW:D is the priest's contribution).
2. **CC self-break**: the backlash damage breaks damage-breakable CC **on you**. With
   perfect cast info: when an incoming poly/fear/sap will land on you and dispel/LoS aren't
   available, cast SW:D at any enemy timed so the backlash lands *after* the CC applies —
   it breaks poly, fear, sap, blind on yourself. This is the signature glad-priest tech.
   Bot trigger: enemy hard-CC cast at ≥60% progress targeting me AND no juke/LoS option →
   queue SW:D. (Does not break stuns — nothing does.)
3. **Kick-bait/shadow filler** when holy is the school you must protect (§4.3).
   Backlash is real damage to you — don't SW:D at sub-15% own HP.

**Holy Fire / Smite** — free-window filler, holy school. Holy Fire first (bigger, DoT
component), smite behind it. Only when: no heal needed for ≥1 GCD, mana ≥ ~40%, and the
interrupt ledger says holy is safe to expose (or you *want* the holy kick eaten — never
true unless shields are banked). Already built: last-enemy all-in uses HF/smite.

**Mana Burn** — the win condition vs mana teams. ~2s cast talented, burns ~1k+ mana/cast,
shadow school. Doctrine:
- Burn whenever: nobody needs a heal within ~3s (TTD-based, already the idle-filler rule),
  you're ≥40% mana, and the target has mana worth burning (bot reads exact enemy mana —
  burn the *healer* unless a DPS's mana is the kill enabler, e.g. burning a ret's bubble
  budget or an enhancer's shocks ⚠ judgement call, healer default).
- **Mana Burn is the juke spell**: it baits kicks onto the shadow school, keeping holy
  free for heals (§4.3). Fake-casting mana burn to eat a kick is a *profitable trade even
  if you never complete a burn*.
- Vs druids: they can't be meaningfully burned below their HoT floor quickly and cyclone
  punishes the cast time — burn only in dead-druid windows (cyclone on CD, druid visible).
- Mirror rule: if their priest burns you and you can't answer (peeled off), force trades —
  scream him, SW:P him, make every burn cost a Penance of his own healing.

**Devouring Plague** — instant shadow DoT that heals you for a % of damage done. Filler on
the kill target when SW:P is up and no CC conflicts; also self-sustain while trained.
(Built with no-CC/no-hold guards; keep.)

**Shadowfiend** — melee pet returning mana per hit, ~5min CD. Cast on a target that is (a)
not about to pillar you, (b) not AoE-ing, (c) ideally CC'd-adjacent so it eats full uptime.
Use at ≤~60% mana in a *calm* window, not at 5% in a panic — a killed fiend at 5% loses the
game (glyph refunds 5% as insurance, still). Enemy teams kill or nova it: with perfect
info, send it when enemy AoE/CC is spent.

**Hymn of Hope** — channel, restores mana to party. Only behind a full LoS reset with the
rogue controlling (tug-of-war disengage windows are exactly this — bolt it onto the
existing 12s team-disengage protocol when priest mana < ~30%).

### 3.3 Control kit

**Psychic Scream** — 8s AoE fear, 30s CD, ~8y radius, shadow school, breaks on damage,
**fear DR (shared with Blind — see §4.4)**. The single most important priest cooldown to
*schedule* rather than *react* with. Every scream is one of three classes, priced
differently:
1. **Window fear** (full value, load-bearing): feared healer during a kill window = the
   win (windowPlan SCREAM — built). Requires the fear lane clean AND the target's
   fear-answer down (see the answer economy below).
2. **Forcing fear** (deliberately spent into a ready answer): cast to *burn* Berserker
   Rage / WotF / Fear Ward / Tremor and start its clock. Reduced value on the
   answer-holder is the expected, accepted price — scream is AoE so everyone else in 8y
   still eats it, and scream's 30s CD is short enough to pay again.
3. **Peel/rescue fear** (emergency): break a train on you or a dying mate (built:
   peel-or-plan, scream mate-rescue). Cast regardless of answers — a warrior spending BR
   to unbreak himself still lost a GCD and a stance while his partner stayed feared.

**The answer economy** — this *replaces* any "never scream while X is ready" rule. A veto
with no forcing path deadlocks: the answer stays ready forever and the fear lane never
opens.
- **Berserker Rage** (warrior): ~30s CD — the *same* as scream, so waiting it out never
  terminates; only forcing opens windows. BR breaks fear on use and grants ~10s immunity
  to fear AND sap/gouge/incapacitate (Berserker Stance only ⚠ read CD/mechanics from
  DBC — Intensify Rage can shorten it on fury builds). That makes BR a **shared enemy
  answer across two of our lanes**: a forced BR opens the rogue's gouge/sap window as
  much as our next scream. The cycle: forcing scream → BR burned → ~15–20s live window
  for fear+incap plans, counted from when the ~10s immunity ends. Window screams aimed
  AT the warrior still require BR-down — the forcing scream is *how it gets down*. The
  scream-vs-rage-readiness read feeds this scheduler, not a veto.
- **Will of the Forsaken** (mirrors/undead): same forcing logic, with a bonus — as of
  3.3.3 WotF shares a 45s cooldown with the Medallion ⚠ verify in-core: a forced WotF
  also delays their trinket, so force it just before a stun-lane window for a double
  spend.
- **Fear Ward**: dispel/MD it (2-GCD budget: purge → scream), or force it with a
  throwaway scream only if a second scream returns before the real window.
- **Tremor Totem** (shaman): pulses every few seconds — a scream into tremor is
  near-zero value ⚠; the totem dies to one hit (rogue's job), then scream.

Still absolute: don't scream a target the plan wants to **Blind** within 15–20s (fear DR,
§4.4) unless the scream IS the forcing spend and the blind is priced diminished; and hold
team damage before any fear you want to run its duration (hold-attack machinery — built;
scream must set it).

**Fear Ward** — single-target fear immunity buff, ~3min CD/duration ⚠. It blocks the fear
*mechanic*: enemy scream, warlock Fear/Howl, warrior Intimidating Shout. It does **not**
block Blind (disorient mechanic despite fear DR ⚠ verify on our core). It is magic —
enemies can dispel/purge/spellsteal it. Doctrine (the booked “predictive Fear Ward”):
- Default carrier: **yourself** vs fear classes (your fear eaten = their window dies).
- Switch carrier to the mage vs teams that fear the mage's burst window (PM §11).
- With the CD ledger: re-apply ~3–5s *before* the enemy fear class's known setup (e.g.
  warrior leaves stance / lock starts positioning), not on cooldown — an early ward eats a
  purge instead of a fear.

**Shackle Undead** — CC vs undead: **Lichborne DKs shackle themselves for you** (a DK who
pops Lichborne to dodge your scream becomes shackle-legal — instant tempo win), army/ghoul
control. Niche, but the bot should own the reaction: enemy gains Lichborne → shackle ready.
⚠ verify shackle's DR group in-core before chaining it with other CC.

**Dispel Magic (offensive)** — see §3.4.

*(Mind Control is technically in the kit — off-doctrine except novelty knockbacks on RoV/
Dalaran ledges; do not build around it. ⚠ park it.)*

### 3.4 Dispel kit — the real skill cap of the class

Up to 2 effects per Dispel Magic cast; Abolish/Cure Disease for diseases; Mass Dispel for
the illegal stuff. **What you can and cannot remove decides entire matchups** — the matrix
is Appendix B. Core doctrine:

**Defensive dispels (on your team), priority:**
1. **Polymorph on anyone** — instantly, always, unless UA-style punishment exists (none in
   wotlk for dispelling poly — sheep-dispel is free tempo. The enemy mage knows this; he'll
   fake-sheep to bait your GCDs — with cast-info reads you only dispel *landed* polys, never
   pre-cast).
2. **Fear/scream on the rogue during his window**, or on you.
3. **Deadly CC-adjacent magic**: Hammer of Justice is a stun (can't dispel); nova root CAN
   be dispelled — dispel the rogue/mage out of nova when a shatter threatens.
4. **Warlock package caution**: dispelling with **Unstable Affliction** present = 5s silence
   + damage on YOU. The bot sees auras server-side: never blind-dispel a lock target; strip
   UA with Mass Dispel ⚠ (MD ignores UA backlash? NO — verify; safe line is: do not dispel
   UA'd targets, heal through, or eat the backlash deliberately when silence-timing is
   harmless).
5. DK diseases off the kill victim (they fuel obliterate/pressure): Abolish Disease.
   ⚠ Crypt Fever/Ebon Plague punished dispels in some builds? — no, that's dispel-safe in
   3.3.5, but verify our core.

**Offensive dispels (purges), priority:** enemy Fear Ward (before your scream window!),
Ice Barrier/mage shields pre-shatter-window, PW:S on the enemy priest **when Rapture-timing
says it won't refund him** (see 4.2 — dispelling his shield *during his Rapture ICD* denies
the mana; dispelling right after ICD ends *pays* him), Earth Shield, Hand of Freedom on the
kill target, HoTs on the kill target during windows, Inner Fire as mana-war chip damage.

**Mass Dispel** — 0.5s cast (talented), AoE, strips what Dispel cannot: **Divine Shield,
Ice Block, Hand of Protection**. Jobs: bubble-strip to finish paladins (the kill call
becomes: burst → he bubbles → MD → he dies with wings on), block-strip in PM mirrors,
mass-remove double-CC (both mates sheeped/feared → one MD), ward-strip + fear as a 2-GCD
combo. Expensive — glyph it vs paladins.

**Cannot dispel — never waste the GCD trying:** Blind (physical), Cyclone (immune to
everything), scatter (physical), stuns/kidney (physical), bleeds/rupture/garrote, poisons
(crippling/wound — the mage or rogue handles their own), curses.

### 3.5 Cooldowns

**Pain Suppression** (~2.4min talented) — castable while stunned (glyph), castable on
partners. Fire on TTD math, not HP: projected damage over next 3s > current HP → PS now
(the DEFEND flag at TTD<6s is the built trigger; PS TTD-gating exists). Prefer PS on the
*rogue* during enemy openers (he has no armor and your shields are DR'd by dispels), on
*yourself* into stun-silence trains. +65% dispel resist while it runs — shields under PS
tend to stick.

**Power Infusion** (~96s talented) — three modes:
1. **Defensive self**: +20% haste = shield/flash spam through a train (also −20% mana cost:
   the *cheap-casting* window — the PI workload gate already prevents waste).
2. **Offensive partner**: on the **mage** for a shatter window (PM/RMP) — PI+Icy Veins
   stacks into sub-1s frostbolts. On the rogue: useless (energy, not casts) — never.
3. **Mana-war self**: PI'd Mana Burns during a dead window (cheaper + faster burns).
Do not PI into a ready purge (shaman) — it's stealable tempo ⚠ (purgeable; check).

**Inner Focus** (~2.4min talented) — free + 25% crit next cast. Weld it to the next
*expensive* cast at decision time: Greater Heal in a free window, **Mass Dispel** for
bubble strips, Divine Hymn, or Prayer of Healing. The binding rule (booked as “Inner Focus
binding”): IF is never cast alone; it's a prefix the planner attaches when it schedules one
of those spells and IF is ready.

**Trinket (Medallion)** — see §5.3.

**Shadowfiend / Hymn of Hope / Divine Hymn** — once-per-game buttons; all three want the
same thing: a *controlled* window (enemy CC spent, LoS reset, rogue in control). The
tug-of-war disengage is the natural home for all of them.

---

## 4. Core mechanics science

### 4.1 The Borrowed Time weave

After every PW:S, your next cast is 25% hasted. The optimal disc priest almost never casts
an unhasted long cast. Standard strings:

- **Pressure response**: `PW:S(victim) → Flash Heal(victim)` — the FH rides Borrowed Time.
- **Refill**: `PW:S(anyone off WS) → Greater Heal` — only in kick-safe windows.
- **Tempo**: `PW:S(self) → Mana Burn` — hasted burn, and the shield you cast was never wasted.
- **Window support**: `PW:S(rogue) → Penance(kill target)` — hasted offensive penance.

Rule: if you are about to hard-cast and Borrowed Time is not up and someone is off Weakened
Soul and you have the mana — shield first. The bot should treat Borrowed Time as a resource
with a “charged/uncharged” bit in the planner.

### 4.2 Rapture accounting

Rapture pays ~2.5% max mana when a shield is *fully consumed, dispelled, or expires* — ICD
~12s. Perfect-info play:

- Track your own Rapture ICD. When it's ready, ensure a shield is *out and being hit* —
  that's a free mana tick. When it's on ICD, shields are pure absorb; spend accordingly.
- Track the **enemy priest's** Rapture ICD in mirrors (server-side visible): purge his
  shield during his ICD (denies refund), never right after it clears (pays him).
- Damage that *fully consumes* your shield is mana income. Under heavy train + Rapture
  ready, small-shielding yourself (lower rank ⚠ rank-casting viable in 3.3.5 — verify cost
  scaling makes this worthwhile on our core) can farm the ICD. Marginal tech; park behind ⚠.

### 4.3 Schools, lockouts, and the juke game

Kick locks the *school of the spell you were casting* — and your kit splits cleanly:

| Holy school (lockout = catastrophic) | Shadow school (lockout = annoying) |
|---|---|
| ALL heals, PW:S, Penance, Dispel, Mass Dispel, Holy Fire/Smite/Nova, Desperate Prayer | Mana Burn, SW:P, SW:D, Psychic Scream, Devouring Plague, Shadowfiend, Fade |

Therefore:

1. **Never expose a holy cast to a ready interrupt.** The bot owns each enemy's interrupt
   CD ledger (Kick 10s/5s lock, Pummel 10s/4s, Counterspell 24s/8s, Mind Freeze 10s/4s,
   Wind Shear ~6s/2s, Spell Lock ~24s/6s, Strangulate 2min/5s ⚠ read exact from DBC).
   Holy hard-casts are legal only when every connected interrupter's kick is down, out of
   range (kick/pummel are melee; CS is 24y? ⚠ 30y? read range), or LoS-broken.
   **Interrupt-aware casting** (booked): kicks ready → instants only (PW:S, Renew, PoM,
   SW:P, DP, nova, SW:D); kicks down → the big casts flow. The liveness rule (§4.4)
   applies here too: instants-only is a *state you actively exit*, not a strategy — the
   shadow-school bait below is the forcing path that takes kicks down. A priest that
   neither baits nor hard-casts starves on instant throughput while the kicker holds
   forever.
2. **Bait with shadow.** Mana Burn is your designated juke spell: it *looks* mandatory to
   kick (it is a win condition) and losing shadow for 6–8s costs you almost nothing acute.
   A kicked mana burn = 8–10s of guaranteed free holy casting. The planner should price
   this as a *win*, and deliberately open burn-casts when it wants to farm the kick.
3. **Fake-cast science** (booked “stretch fake-cast”): begin a visible cast, cancel before
   the interrupt fires. Bot parameters: only fake when a ready kicker is in range+LoS+
   facing; cancel windows randomized ~250–500ms after cast-start; escalate hold time if the
   specific enemy has shown longer reaction latency (per-enemy learned juke model — the
   outrageous version reads the enemy bot's reactDelay; the fair preset learns from
   observed kick latencies). After 2 successful jukes on the same enemy, expect them to
   hold — *stretch* the third cast (let it ride to ~80%+) because held kicks kill fakes,
   not real casts.
4. **When holy-locked anyway**: SW:P/DP tick the kill target, scream if the peel is worth
   DR, SW:D self-break threats, shieldless kite to the pillar (§7), trinket only per §5.3.
   This 4–8s is the enemy's window: the bot should *pre-plan* the locked-out escape route
   every time it commits a holy cast (know where the pillar is before you cast).

### 4.4 Diminishing returns — the 3.3.5 table

Per **target**, per category: full → 50% → 25% → immune; window resets 15s after last
application (effectively 15–20s on our core-family). Hard CC vs players duration-caps at
10s. The lanes that matter (full table incl. sources — Appendix A):

| Lane | Abilities (ours bold) | Notes |
|---|---|---|
| **Fear** | **Psychic Scream**, Fear, Howl of Terror, Intimidating Shout, **Blind**, Scare Beast, Seduction, Turn Evil | **BLIND IS IN THIS LANE in 3.3.5.** Scream→Blind inside ~20s = half blind. This is THE RP planning constraint (§10.3). |
| Incapacitate | Polymorph, **Sap**, Gouge, Freezing Trap, Repentance, Hungering Cold | Sap opener burns the mage's poly DR on that target (RMP §12). |
| Controlled stun | **Kidney Shot**, **Deep Freeze**, Hammer of Justice, Bash, Maim, Shockwave, Concussion Blow, Intercept-stun, Shadowfury, Gnaw | Kidney and Deep SHARE — RMP must alternate targets or lanes. |
| Opener stun | **Cheap Shot**, Pounce | Separate from Kidney — verified in-core (CS→KS = 10s of stun on one DR budget… actually two budgets — the whole point). |
| Horror | Death Coil (lock), Psychic Horror (shadow talent — not ours) | |
| Disorient | Scatter Shot, Dragon's Breath | |
| Controlled root | Frost Nova, Freeze (WE pet), Entangling Roots | |
| Silence | CS-silence, Garrote-silence, Strangulate, Spell Lock-silence, Arcane Torrent | Silences DR *each other* ⚠ verify in-core — matters for RM silence chains on YOU. |
| Cyclone / Banish / Disarm / MC | own lanes | Cyclone: undispellable, plan around it vs druids. |
| Random (proc) stuns/roots | own lanes | Don't let proc stuns eat planned-stun DR ⚠ core-verify Frostbite mapping. |

Planner rules:
- Every CC plan names its **lane budget per victim** before it starts (the windowPlan
  SCREAM→BLIND chain must either re-order to BLIND→SCREAM, target-split, or wait out the
  fear-DR window — see §10.3 for the corrected chains).
- A diminished CC is sometimes still correct (4s blind to force a trinket = fine) — but the
  plan must *know* it's buying half-duration, never discover it.
- **Liveness rule for vetoes**: every enemy answer (trinket, Berserker Rage, WotF, Fear
  Ward, Tremor, bubble, Cloak) is a clocked resource, and every CC spend is either a
  *forcing* spend (cheap, expects the answer, starts its clock) or a *landing* spend
  (full-value, requires the answer down). Any rule shaped "never X while answer ready"
  MUST be paired with a forcing behavior that takes the answer down — otherwise it
  deadlocks: the answer sits ready all match and X never fires. (An early draft's
  scream-vs-BR veto had exactly this bug; §3.3 is the corrected form. Apply this test to
  every future rule.)
- **DR clocks are per-enemy state the bot tracks exactly** (application timestamps + count).
  The fair-info preset estimates; the flagship reads them server-side.

### 4.5 The mana game

- **State you track (perfect info):** exact mana of all 4–6 players, enemy healer's regen
  model (spirit/mp5/talents), Rapture ICDs both sides, drink state.
- **Winning burns:** each completed burn ≈ 1k+ mana for ~2s + your own cost. You win the
  war when (their healer's mana slope − your burn rate) goes terminal before your own mana
  slope does. The bot can *literally compute this* — project both mana-over-time curves;
  if yours crosses zero later, force the long game (turtle, pillar, burn windows only);
  if theirs never goes terminal (druid, replenishment comps), stop burning and play windows.
- **Your own economy:** Greater Heal only in free windows; Flash only under real pressure;
  Penance on CD when damage exists (it's your cheapest HPS); shields are priority spend but
  don't shield-spam above ~everyone-safe (WS scheduling handles this); Fiend at ≤60% in a
  calm window; Hymn behind resets; **drink protocol** (built: 81) whenever the rogue owns a
  stalemate — drink to 80%, sticky spot, hold top-ups.
- **Denial:** purge Inner Fire/int buffs pre-burn phase ⚠ marginal; scream/peel their
  evocation/fiend/drink attempts — with the CD ledger you know when their mana panic
  buttons are available and can hold the scream for the evocate.

---

## 5. Defense

### 5.1 The escalation ladder

Mapped to TTD (time-to-die under current incoming DPS — the engine exists). For any
friendly unit `U`:

| Trigger | Response |
|---|---|
| U targeted-by-swap detected (§8) | Pre-shield U, PoM U, reposition toward heal-LoS |
| U TTD < ~12s | Shield if WS free + Penance; Renew; start bending retreat toward U if I'm the victim's healer (built: Flee-at-healer) |
| U TTD < ~8s | Borrowed-Time Flash string; kidney-chain/peel requests to rogue; scream if peel-legal (§3.3) |
| U TTD < ~6s | **Pain Suppression** (glyph = even while stunned); DEFEND flag behavior (built) |
| U TTD < ~4s and PS spent | Desperate Prayer (self) / max-string heals; trinket-per-§5.3 if CC'd; ward-rescue behaviors (built: 74/89/90) |
| Me holy-locked + TTD threatened | Pillar per pre-planned route; SW:D breaks; instants; PS is castable stunned but NOT while silenced ⚠ (silence stops all casts — PS included; only trinket answers silence) |

**Anti-opener protocol (vs stealth teams)** — largely built, stated as doctrine: hold the
doorway/anchor position at gates (83/34), keep self+rogue shielded pre-contact, Fear Ward
self ~5s before expected engage, PoM out, stand at nova-safe spacing from the rogue,
holy-nova sweep only on true restealth threat inside 10y, and never chase a scouting
stealther off your pillar (93/98/99).

### 5.2 Fear Ward timing (predictive)

Already sketched in 3.3: the upgrade over human play is the **ledger-driven pre-cast**:
enemy fear CD known → ward the projected fear target (you, or the mage in PM) at T-minus
~4s. Against dispel-capable teams, ward *later* (a dispelled early ward is a wasted 3min
CD); against non-dispellers, ward on CD. Mirror special: your ward vs his scream AND his
ward vs yours — purge his ward before your window (2 GCDs: purge, scream).

### 5.3 Trinket doctrine

Medallion breaks everything; 2min CD; the enemy plans around it. Rules:

1. **Never trinket the opener** (cheap shot/first sap) as the priest — eat it, shield out.
   The kill attempt comes on the *second* stun with your trinket down if you panic it.
2. Trinket when: `(projected damage during remaining CC duration > my TTD)` AND PS/DP can't
   answer it — i.e., trinket is the *last* rung, not the first (the CC-vs-TTD math is
   exactly what the engine computes).
3. Trinket **poly/fear at full DR value only if** a mate dies inside it — otherwise sit
   diminished CC.
4. Kill-window symmetry: track *enemy* trinket status exactly. Every CC plan forks on
   trinket-up vs trinket-down (their planner's CC chains should prefer forcing the trinket
   with the cheap lane — e.g. scream — then killing inside the expensive lane — kidney).
5. After you trinket, broadcast it to the team brain: the next 2min are the enemy's
   window — posture defensively, hold the rogue's own reset buttons for it.

### 5.4 What kills you, closed-form

- **Silence+stun cross**: (CS-silence → deep) or (garrote → kidney). Answer: pre-shield +
  PS-while-stunned + never standing in silence range of both interrupters with WS on self.
- **MS + train**: warrior/hunter/rogue healing-cut trains. Answer: absorbs don't care about
  MS (shields are full-value!) — this is why disc beats MS comps that beat other healers.
  Shield-first triage vs MS is doctrine.
- **Purge attrition**: shaman/priest/felhunter eating shields. Answer: Silent Resolve, PS
  dispel-resist, Rapture-ICD-aware trading, and accepting that renew/PoM are dispel chaff.
- **OOM**: see 4.5. The bot should *never* be surprised by OOM — it can see the slope.

---

## 6. Offense and kill windows

The priest does not create windows alone; he *funds* them. Contribution stack, in order:

1. **Control**: scream the healer (full-DR, damage-held) or the peeler at window start —
   this is windowPlan SCREAM (built). Fear Ward/ward-purge handled beforehand (§5.2).
2. **PI** on the mage (PM/RMP) at window start; on self for burn-windows.
3. **Pressure**: SW:P+DP on kill target (DoT-legal per deconfliction), offensive Penance
   + Holy Fire in kick-safe gaps, wand ⚠ never (breaks own CC, holds exist — built 81).
4. **SW:D execute** at ≤~25% — the priest is often the actual killer.
5. **Snipe/execute focus discipline**: the focus engine (TTK buckets, snipe tier,
   healerWorthIt) already encodes: kill what dies, not what's traditional.

**Window checklist** (game-truth version of the built TTK≤12/healerTTD≥8/energy≥60 gate):
- Kill-target TTK under planned burst ≤ ~12s
- Enemy healer answered for that span: feared (full-DR) / kidney'd (lane free) / LoS'd /
  bubble-stripped / OOM
- Our healer (me) not scheduled to be in CC during it (their cross-CC read — §8)
- Burst CDs actually ready (dance/PI/CDs — the COOLDOWN AUDIT machinery)
- My mana ≥ the window's healing envelope

If any fails → don't half-send. Reset, burn, re-plan (tug-of-war doctrine — built).

---

## 7. Positioning and movement

- **The triangle**: at all times — (a) heal-LoS to the current/projected victim, (b) a
  pillar edge within ~1.5s of movement for the holy-lockout escape, (c) NOT within combined
  silence+stun range of two enemies while WS is on me. The built cover model (ChooseHealerCover,
  hug rules 96/97, home-pillar lock 93/99) implements (b)(c); (a) is the plant-vs-dance
  arbitration (61/65) — **planting to cast beats perfect cover**; a healer sprinting between
  pillars heals zero (the 42-impossible-flash-heals lesson).
- **Range bands**: heals 40y, Penance 30y? ⚠ (Penance/dispel 30y? read DBC per-spell —
  the bot should position at *the max range of the spell it plans next*, not a fixed number).
  Scream is ~8y — a *deliberate* dive: the scream approach run is a planned exception to
  cover rules, executed only per §3.3 and returned from immediately (built: MOVEMENT_COMBAT
  close for SCREAM plans).
- **Vs casters**: LoS-deny their kill caster while keeping heal-LoS (the cover tables);
  force them to choose between damage-LoS on the victim and cast-LoS on you.
- **Vs melee**: distance is the tool, not LoS — kite along pillar tangents (wall-centering/
  corner code), face-locked backwards retreat (Workstream M) so casts continue.
- **Map notes**: Nagrand — two fat pillars, pure triangle play, authored cover table live.
  Blade's Edge — bridge = silence/knock death zone for priests; fight underside near a ramp;
  ward the Intercept angles. Ruins of Lordaeron — tomb LoS is sticky (deep pocket): great
  for lockout escapes, terrible when you're pinned inside; graves clip pathing ⚠. Dalaran
  Sewers — boxes near spawn doors = the doorway-park home; waterfall center denies
  LoS-of-opportunity; watch knock-into-open. Ring of Valor — elevators + flame walls:
  pre-plan pillar (the moving pillars ARE the cover table); never plant on the flame line;
  openers happen at elevator-top — anti-opener protocol matters most here.

---

## 8. The perfect-information chapter (flagship doctrine)

Reads the flagship bot uses that humans approximate (fair-info presets degrade these to
inference):

| Read | Decision it feeds |
|---|---|
| Exact enemy CDs (kicks, trinkets, defensives, fears) | §4.3 casting legality; §5.2 ward timing; §5.3 CC-plan forks; window checklist CD audit |
| Exact DR clocks per enemy per lane | §4.4 lane budgets; full-vs-half CC pricing |
| Exact enemy mana + regen models | §4.5 mana-war projection; burn-target choice; evocate/drink denial |
| Enemy current cast + target + progress | Poly/fear SW:D-break timing (§3.2); *landed-only* dispels (§3.4); pre-shield the swap target before contact; juke decisions vs actual (not possible) kicks |
| True stealth positions | Anti-opener protocol; stealth-hunt sap support (72); nova sweeps only when real; **never** cover-chasing ghosts (93/98) |
| Enemy targeting/intent (TARGET_INTENT reads, 77) | Swap detection → pre-shield/PoM/pre-position; HUNTED posture correctness |
| Incoming-damage projection (TTK/TTD engine) | Escalation ladder (§5.1); triage sizing (heal = min(deficit, TTD×rate)); PS/trinket math |
| Own/enemy Rapture ICDs | §4.2 shield/purge timing |
| Enemy reaction latencies (reactDelay) | Fake-cast hold windows (§4.3.3) |

Doctrine line (established): flagship plays **outrageously** — all reads on; difficulty
presets re-introduce human error (reaction latency, DR estimation error, no-intent reads),
not different *doctrine*.

---

## 9. Matchup notes (2v2, as RP unless noted)

- **Rogue/Priest mirror**: fear-DR chess + Rapture-purge chess + mana war. Ward yourself,
  purge his, burn always; rogues trade openers — your job is winning the *priest* duel and
  keeping SW:P discipline off his sap plans. Win condition: mana.
- **Warrior/healer**: shields ignore MS → you out-economy him. Keep Fear Ward for HIS
  Intimidating Shout; run the BR forcing cycle (§3.3) — each forced BR opens ~20s where
  both your scream and the rogue's gouge/sap are live. Burn the healer; warrior can't stop
  burns alone. Win: mana, then window on the warrior with kidney+dance while his healer's
  locked.
- **Mage/x (esp. Mage/Priest)**: your poly-dispel is instant tempo; their CS is your
  nightmare — never expose holy to a ready CS. SW:D their deep-poly attempts on you. Vs PM
  mirror-side: fight over Fear Ward, burn their priest, MD their block. Cold Snap awareness:
  block twice ≈ 40s of kill-target immunity — plan windows off Cold Snap status.
- **DK/x**: Lichborne = shackle (3.3 tempo cheese, see 3.3); Strangulate is the scariest
  silence in the game for you (2min — track it; after it's spent you have a free-cast era);
  Abolish their diseases off the victim; AMS eats your scream/burn ⚠ (AMS absorbs magic —
  don't burn into it; read the aura).
- **Hunter/x (beast cleave)**: scatter/silencing-shot ledger before any big cast; your
  shields beat their sustained; kill windows on the PET are legal in 2s attrition ⚠
  (situational); Fear Ward eats nothing here (scatter isn't fear) — carry it for
  Intimidation? (that's a stun) — ward is low-value, consider mage-carry default.
- **Warlock/x**: UA discipline (§3.4.4) is the whole matchup; felhunter eats your buffs —
  Silent Resolve + PS-resist windows; kill the felhunter in free windows ⚠ (it's squishy
  and Spell Lock dies with it — legal focus target); Howl is fear-lane: your ward covers it.
- **Druid healer teams**: cyclone is undispellable and CAN target you mid-heal — track its
  range (20y) and treat druid-in-20y as a soft interrupt threat; don't burn (HoT floor +
  innervate) — win via windows on the DPS instead; scream the druid *out of tree*? (tree
  can't be feared? ⚠ tree form does not break fear — scream works; verify).
- **Double DPS** (built: 73/74/75 doctrine chain): SURVIVE_THEN_PUNISH preset — turtle
  early, absorb their CDs, then punish with full CC lanes vs no-heals. Respec note §2.2.

---

## 10. Synergy chapter I — the Subtlety rogue (RP)

The partner: 18/0/53-shape Shadow Dance sub rogue (Dirty Deeds 40-energy Cheap Shot,
Premeditation, Master of Subtlety, Preparation, Shadowstep, Hemo, dance-window burst; dance
~6s, +2s glyphed). RP identity: **control + attrition**. The rogue is the control engine and
reset engine; you are the economy engine and the fear lane. RP rarely wins in the opener —
it wins the 4th window after the enemy's buttons are gone and their healer is at 20% mana.

### 10.1 Division of labor

| | Rogue owns | Priest owns |
|---|---|---|
| CC lanes | Opener-stun (cheap), controlled-stun (kidney), incap (sap/gouge), **blind (fear lane — must be coordinated with scream, §10.3)** | Fear lane (scream), horror-free, shackle niche |
| Tempo | Openers, restealth resets, Prep economy | Mana war, dispel war, Fear Ward chess |
| Defense | Evasion/vanish/cloak self-peel; kidney/gouge peel for priest (109) | Shields/PS/heals; scream peel; SW:D self-breaks |
| Kill call | Dance windows (energy≥60, TTK gate) | Window funding: scream-on-healer, SW:D execute, SW:P/DP pressure |

### 10.2 Opener scripts (gates → first contact)

Built machinery already covers most of this (guard post 101, intercept sap 87, greedy
opener 91, doorway anchor 34/83); the doctrine it implements:

1. **Standard**: rogue scouts + saps the softest *legal* sap (not warriors with Berserker
   Rage up/ready (64a) — this veto is legitimate because it's *pre-combat*: he breaks the
   sap for free and no forcing economy exists yet; mid-fight, the §3.3 forcing cycle burns
   BR for the incap lane too — never sap-immune (64c), fresh ≤15y (64)); priest holds home
   anchor, shields out, ward up per §5.2. On sap land: **sap-tag discipline** — no DoTs, no
   nova, autos held (54.4); rogue opens the other target with premed-cheap (garrote vs
   casters ⚠ garrote-silence opener on the enemy priest/mage is often better than cheap —
   silence lane is empty; coordinate: garrote-open when the victim is a caster and the
   kill plan wants casts denied).
2. **Greedy** (91): OOC enemy walks into 10y of stealthed rogue → sap now, replan around it.
3. **Anti-rush** (84/106): they cross at the gate-bell — priest pops the opening-attacked
   latch, rogue abandons sap-chase for intercept-position (87), fight starts as a defense
   → punish with full lanes later.

### 10.3 CC chain architecture — the corrected lanes

The fear-DR fact (Blind = fear lane, §4.4) rewrites naive chains. Legal full-value chains
on ONE victim (typically the enemy healer), assuming clean DR:

- **A (“stun-first”)**: cheap [opener] → kidney [ctrl-stun] → gouge/sap [incap] →
  **blind [fear, full]** → scream [fear, HALF — acceptable as trinket-forcer or window-extender].
  Blind *before* scream when both are planned inside 20s.
- **B (“scream-late”)**: cheap → kidney → blind [full] → (wait/re-window) → scream [full,
  new fear window ≥15–20s later]. The planner times window 2 off the fear-DR clock.
- **C (“split lanes”)**: all fear-lane on the healer (scream OR blind, one each window),
  stun lanes on the kill target. Cross-target = no DR contention at all — default in
  practice: **blind is a healer-button, scream is a peel/window button, and the plan
  declares which one owns the fear lane this window** (this is the windowPlan
  SCREAM→BLIND fix: they must not both target the same victim inside one DR window at
  full-value pricing).
- **Kidney-chain** (102): CS→KS being separate lanes = up to ~10s stun on the kill target
  while the healer eats the fear lane. The priest's job during it: pre-shield rogue,
  offensive Penance/SW:D, and **hold the scream** unless the plan assigned it.

Sap mid-fight (restealth saps) burns the incap lane — fine in RP (no mage), critical to
budget in RMP (§12).

### 10.4 The mana-war script (RP's signature)

1. Rogue establishes control cycle on the DPS (or camps restealth); priest burns healer.
2. Healer pillar-hugs → rogue crosses to *shadow* him out (rogue pressure ≠ kill attempt;
   it's burn-uptime protection). Priest never chases past the triangle (§7).
3. Enemy forces engagement → turtle: shields, kite, reset (tug-of-war 12s disengage —
   built); rogue restealths (priest screams to cover vanish if needed — a diminished
   scream is legal HERE, it's not a window scream).
4. Repeat. Each cycle: their healer −15% mana, you −5% net. The TTK/TTD engine's healthy-
   stalemate detector (28s) already recognizes when this is winning.
5. Terminal phase: healer <15% mana → this IS the window: full chain A/B on the healer,
   kill the DPS through a heal-less 10s.

### 10.5 Defensive coordination

- Enemy opener on rogue: instant shield + Penance; PS at TTD<6 not at first cheap; rogue
  holds Evasion for the *stun-setup*-free moments (52) and vanishes emergencies (104).
- Enemy opener on priest (doorway pins, trains): rogue self-peel kit (109) → kidney the
  train, gouge the off-target (frontal-arc gate 57); ward-rescue ladder (74/89/90) —
  **shadowstep+cheap on the train beats running** (90).
- **Dispel me not**: rogue can't dispel; you can't remove poisons/bleeds from him. He
  Cloaks magic himself — your job is the *non-cloakable* window (physical trains): PS him.
- Restealth support: your scream, nova-hold discipline (never nova near his sap), SW:P
  hygiene (DotAllowed — built), and hold-attack compliance during his resets.

### 10.6 RP failure modes (the ledger says these have all happened)

No scream held for the window (100 — CD gate), scream into rage/ward, blind after scream
(now priced by §10.3), DoT on the sap (64 fixed), nova near CC, priest chasing scouts
(98), burning while the rogue dies (triage order §1), trinketing openers (§5.3.1),
wand-tagging drink resets (106), both mates' fear-lane spells on cooldown when the real
window opened (lane budgeting §10.3.C).

---

## 11. Synergy chapter II — the Frost Mage (PM 2v2)

The partner: 20/0/51-shape frost mage (Improved Counterspell silence, Magic Attunement
range, Focus Magic, Torment the Weak; Deep Freeze, Fingers of Frost, Brain Freeze, Ice
Barrier, Cold Snap, Water Elemental; glyphs Ice Barrier/Evocation/Polymorph). PM identity:
**five CC lanes and shatter windows** — where RP grinds, PM *locks the enemy out of the
game*: nova [root] + deep [ctrl-stun] + poly [incap] + CS [silence] + scream [fear] are
five separate lanes on separate DR clocks.

### 11.1 Standing synergies

- **Focus Magic loop**: mage puts FM on the **priest** — your constant Holy-Spec/Renewed-
  Hope crits keep his +3% crit proc near-permanent, and you get +3% crit (→ Divine Aegis).
  Rebuff after purges; it's part of the buff-audit.
- **PI + Icy Veins**: the scripted burst window (§3.5.2). PI the mage as deep lands.
- **Poly rules for the priest**: never SW:P/DP/nova a poly target or a planned-poly target
  (DotAllowed extends to mage plans — the team brain shares CC plans across classes);
  **poly HEALS the target** — the mage polys the *off*-target; your dispel tempo vs enemy
  polys is instant (§3.4.1).
- **Dispel division**: you dispel magic off him (fears! he has no fear answer — **Fear
  Ward default carrier = the mage in PM** when facing fear classes, §5.2); he removes his
  own curses (Remove Curse) ⚠ frost mage decursing self; he Blocks the unanswerable.
- **Evocation cover**: evocate = 8s channel = your scream/peel window to fund. The ledger
  knows when he needs it before he does (his mana is visible) — pre-position for the cover.

### 11.2 The PM kill window (scripted)

1. Setup: nova or WE-freeze (root lane) → **shatter** (no DR cost at all — freezes are
   roots only when they land as roots; shatter off a *frozen* target costs the root lane
   only) on the kill target.
2. Lockout: CS-silence the healer (silence lane) *or* your scream (fear lane) — the plan
   picks per DR clocks and ward status; MD the ward if needed (2-GCD budget §5.2).
3. Burst: PI+Icy Veins deep-freeze shatter (ctrl-stun lane on the KILL target — note this
   spends the same lane as a future HoJ/kidney on him, budget it) + your SW:P/Penance/SW:D.
4. Answer-denial: their trinket status forks the plan (§5.3.4): trinket up → spend the
   cheap lane first (scream), kill inside deep; trinket down → deep first.
5. Poly the off-DPS through the window (incap lane, off-target, full value).

Cold Snap doubles the mage's own defensive budget — your PS priority in PM shifts:
mage has Block×2+Barrier+Blink; **PS defaults to self** unless his stack is spent.

### 11.3 PM vs the field (deltas from §9)

- vs RP-side: their rogue must open *someone* — if it's the mage: Blink+nova+Barrier are
  the answer, your shield pre-gates on him; if you: §5.4. Their sap burns YOUR poly lane's
  victim? No — sap burns the incap lane on *whoever is sapped*: if the priest gets sapped,
  the mage's poly on that priest is halved for 20s — the brain must read enemy sap DR
  as poly-budget damage (mirror of §12's rule).
- vs warrior teams: poly-ping the warrior (he trinket-or-sits), freeze-kite forever, you
  burn; PM's cleanest matchup when played patient.
- vs druid: poly vs cyclone chess — cyclone on YOU during deep windows is their counter;
  bait it (fake-commit, mage holds deep until cyclone is spent — cast-read makes this
  deterministic).

---

## 12. RMP triangle (3v3 preview)

Everything above composes; the new discipline is the **shared DR ledger**:

- **Incap lane contention**: sap (opener) + poly (mid-game) on the same victim collide.
  Standard resolution: sap the healer at the opener; poly budget moves to a DPS; poly on
  the healer becomes full-value again 15–20s after sap breaks (the ledger tracks this
  clock explicitly — “poly-legal on healer at T+18”).
- **Ctrl-stun lane contention**: kidney + deep on the kill target collide. Resolution:
  deep is the shatter (kill target); kidney moves to the healer/peeler, OR they alternate
  windows. Never both inside one window on one victim at full price expectation.
- **Fear lane**: blind + scream still collide (§10.3) — in RMP the fear lane almost always
  belongs to *blind on the healer* (kill-window button) and scream demotes to peels.
- **Opener variants**: (a) classic — sap healer, cheap kill-target, CS pre-aimed at the
  cross-healer; (b) dance-open — rogue skips sap, dances the kill target with deep+PI
  stacked, poly cross; (c) garrote-open on the enemy priest — silence lane opener that
  protects the whole first window from fears/dispels.
- **Swap protocol**: RMP's signature is the *trinket-then-swap*: force healer trinket with
  lane 1, swap full lanes to him 20s later when everything is reset and trinket is not.
  The DR clock makes the timing exact for a bot.
- **Cooldown audit integration**: the existing death-audit becomes a *pre-window* audit —
  a window is only called when the team's lane budget + CD budget clears the checklist (§6).

---

## Appendix A — 3.3.5 DR quick table

Fear: Fear, Howl of Terror, Psychic Scream, Intimidating Shout, **Blind**, Scare Beast,
Seduction, Turn Evil.
Incapacitate: Polymorph, Sap, Gouge, Freezing Trap, Hungering Cold, Repentance.
Controlled stun: Kidney, Deep Freeze, HoJ, Bash, Maim, Shockwave, Concussion Blow,
Intercept (felguard/warrior ⚠), Shadowfury, Gnaw, War Stomp.
Opener stun: Cheap Shot, Pounce (separate from controlled stun — verified in-core).
Horror: Death Coil, Psychic Horror. Disorient: Scatter Shot, Dragon's Breath.
Controlled root: Frost Nova, Freeze, Entangling Roots. Random roots/stuns: own lanes.
Silence: silences DR each other ⚠. Cyclone / Banish / Disarm / MC / Turn Evil: own lanes ⚠.
Reset: 15s after last application (15–20s effective). PvP duration cap ~10s hard CC.
Full/half/quarter/immune per lane per target.

## Appendix B — Priest dispel matrix

CAN remove (Dispel Magic ×2 per cast): magic buffs/debuffs — poly, fears, ward(s), shields,
HoTs, Ice Barrier, PW:S, Earth Shield, Hand of Freedom/Protection? (HoP = MD only ⚠ HoF/
HoS dispellable, HoP is a magic *immunity* — MD), novas/roots (magic), AMS? (no — aura ⚠),
seduction, Icy Veins? ⚠ (purgeable — check core), Inner Fire, int/fort buffs.
CAN remove (Abolish/Cure Disease): DK diseases, other diseases.
MD-only: Divine Shield, Ice Block, Hand of Protection.
CANNOT: Blind, Cyclone, Scatter, all stuns, bleeds (garrote/rupture), poisons (crippling/
wound), curses, Hex? ⚠ (curse — no… Hex is not a curse in 3.3.5? verify — treat as no).
Punished: anything on a UA carrier (5s silence) — never blind-dispel lock targets.

## Appendix C — Enemy cooldown ledger (track exactly; durations from DBC)

Interrupts: Kick 10s/5s lock · Pummel 10s/4s · Counterspell 24s/8s (+4s silence) ·
Mind Freeze 10s/4s · Wind Shear 6s/2s? ⚠ · Spell Lock 24s/6s ⚠ · Strangulate 2min/5s.
Trinket/Medallion 2min · EMFH 2min · WotF 2min? ⚠ shares trinket CD ⚠.
Fear answers: Berserker Rage ~30s · Fear Ward 3min · Lichborne 2min? ⚠ (→ shackle!) ·
Tremor (shaman, totem — killable).
Defensives: Ice Block 5min (Cold Snap!) · Divine Shield 5min (Forbearance) · Barkskin 1min ·
Evasion 3min · Cloak 1.5min? ⚠ · Vanish ~2–3min · Prep ~5min (Filthy Tricks) · Bladestorm
1.5min · AMS 45s? ⚠ · Pain Sup ~2.4min · Guardian Spirit 3min · NS 3min.
Burst: Dance ~1min? ⚠ · PI ~1.6min · Icy Veins ~2.4min w/ talents ⚠ · Recklessness ·
Avenging Wrath. (⚠ = read from DBC; the AUDIT_SPELLS list already enumerates majors.)

## Appendix D — Fake-cast parameter block (suggested starting values)

Only fake when: kicker kick-ready AND in range AND facing AND LoS. Cancel at 250–500ms
(uniform); after 2 eaten kicks by same enemy → stretch mode (ride to 80%+, expect held
kick); track per-enemy observed kick latency, cancel at latency −100ms; never fake Penance
or instants; mana burn is the preferred bait spell; max 1 fake per free window (fakes cost
GCD-time = healing throughput).

## Sources

- [Icy Veins — Discipline Priest PvP Guide (WotLK Classic)](https://www.icy-veins.com/wotlk-classic/discipline-priest-pvp-guide)
- [Warcraft Tavern — PvP Discipline Priest Talents, Builds & Glyphs](https://www.warcrafttavern.com/wotlk/guides/pvp-discipline-priest-talents-builds-glyphs/)
- [Wowhead — Discipline Priest Healer PvP and Arena (WotLK Classic)](https://www.wowhead.com/wotlk/guide/classes/priest/discipline/healer-pvp-arena)
- [Warmane forum — WotLK Talents Guide for PvP Discipline Priest](https://forum.warmane.com/showthread.php?t=342045)
- [Icy Veins — Subtlety Rogue PvP Guide (WotLK Classic)](https://www.icy-veins.com/wotlk-classic/subtlety-rogue-pvp-guide)
- [Warcraft Tavern — PvP Subtlety Rogue Talents, Builds & Glyphs](https://www.warcrafttavern.com/wotlk/guides/pvp-subtlety-rogue-talents-builds-glyphs/)
- [Warmane forum — Advanced Subtlety Guide by Qu](https://forum.warmane.com/showthread.php?t=101498)
- [Icy Veins — Frost Mage PvP Guide (WotLK Classic)](https://www.icy-veins.com/wotlk-classic/frost-mage-pvp-guide)
- [Warcraft Tavern — PvP Frost Mage Talents & Builds](https://www.warcrafttavern.com/wotlk/guides/frost-mage-pvp-talents-builds/)
- [WoWWiki archive — Diminishing returns (historical 3.x categories)](https://wowwiki-archive.fandom.com/wiki/Diminishing_returns)
- [Warmane forum — Psychic Scream DR discussion (fear/blind DR category on 3.3.5)](https://forum.warmane.com/showthread.php?t=370986)
