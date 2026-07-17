# Rogue + Discipline Priest at Gladiator Level — WotLK 3.3.5 (the "RP" bible)

The reference document for class pass H. This is written as *how the best human
players actually played the comp*, not as bot pseudocode — the bot translation
happens in `arena-class-pass.md`. Where a mechanic matters to the doctrine
(DR groups, PvP duration caps), it has been verified against this core
(`src/server/game/Spells/SpellMgr.cpp`, `Unit.cpp`) — noted inline.

RP is **the** control comp of WotLK 2v2. It has the weakest sustained damage of
any viable pairing and the strongest control chain in the game. Every good RP
game is the same story told in different orders: *survive until the enemy makes
a resource mistake, then convert one perfect 15-second window into a kill.*

---

## 1. Comp identity and win conditions

**What RP is:** one character (the rogue) who can chain a target out of the
game for 15+ seconds on demand, plus one character (the priest) who never runs
out of mana if played correctly and can strip the enemy's defenses.

**What RP is not:** a damage comp. A sub rogue's sustained DPS is pitiful. If
the game plan is "attack the kill target until it dies," RP loses to almost
everything. Damage is only lethal *inside a control window* when the healer
cannot answer.

### The three win conditions, in priority order

1. **The scripted kill window** (§7). Healer is fully CC'd on a *fresh* DR
   chain, kill target is stunned with trinket down, priest contributes offense.
   This is the primary way RP wins and everything else in the doc exists to
   set it up.
2. **The mana war** (§9). Against healer teams that can't be killed through
   (holy paladin especially), RP wins by making the enemy healer hit 0% mana
   first: wound poison halving heals, mana burns in every free global, rogue
   sitting on the healer. The kill happens 15 minutes in, almost politely.
3. **Attrition of defensive cooldowns.** Each window that doesn't kill should
   *cost* the enemy something — a trinket, a bubble, a Barkskin, an Ice Block.
   Gladiator RP explicitly tracks these (see §8.4) and only commits full
   cooldowns to a window when the answer that beats it is already spent.

### The core asymmetry to internalize

The rogue is the only member with a defensive escape hatch that costs nothing
(restealth). The priest is the only member the enemy can *reliably* attack.
Therefore: **the rogue plays the offense; the priest plays a neutral game and
must never be the one making the risky play** unless a window is open. Nearly
every RP loss at every rating comes from the priest being caught in the open,
not from the rogue failing to kill.

---

## 2. Specs, glyphs, consumables

### Rogue — Subtlety (the only gladiator-viable rogue spec for RP)

The build everyone ran is some variant of 18/0/53. Non-negotiable talents and
why they matter to the doctrine:

- **Shadow Dance** (51pt) — 6s (8s glyphed) where all stealth-only abilities
  work without stealth. This *is* the kill window. 1 min CD.
- **Premeditation** — 2 free combo points, 20s CD, usable in stealth/Dance.
  Means the opener starts at 2 CP, so Cheap Shot → 4–5 CP instantly.
- **Shadowstep** — 30s CD teleport-behind + 70% sprint 3s + 20% damage on
  next Ambush/Garrote. Both the gap-closer and the "get behind for Ambush"
  button.
- **Preparation** — resets Vanish, Sprint, Evasion, Shadowstep (and with
  Glyph of Preparation also Kick, Dismantle, Blade Flurry). ~5 min with
  Filthy Tricks. This is a *second life*: after Prep the rogue has a full
  defensive kit again, and it enables the double-Vanish opener game.
- **Elusiveness** — Vanish and Blind at ~90s. Blind on a ~90s timer is what
  makes the cross-CC math in §7 work every other window.
- **Cheat Death** — passive "the rogue cannot be one-shot through the priest's
  shield." Load-bearing vs double-DPS.
- **Hemorrhage** — the builder. Sub damage is Hemo spam + Ambush/Backstab
  inside Dance; nothing else.
- **Master of Subtlety / Initiative / Improved Ambush** — the reason opener
  damage is real even though sustained damage isn't.

Standard glyphs: **Shadow Dance** (+2s), **Preparation** (adds Kick/Dismantle
to the reset), third slot **Vigor** or **Hemorrhage** by taste.

**Poisons: Wound Poison main hand, Crippling Poison off hand. Always.**
- Wound (−50% healing, refreshed by every Hemo) is arguably the comp's best
  "spell" — it's what makes the mana war winnable and windows lethal.
- Crippling on the off hand keeps ~near-permanent snare uptime from white
  swings alone.
- **Mind-numbing** (+30% cast time) replaces Crippling *on the off hand* only
  vs teams with a caster kill target and no need to chase (e.g. double
  caster) — situational, Crippling is the default.
- Deadly/Instant are PvE poisons. A rogue in arena with Instant/Deadly is
  mis-itemized (this is the current bot state — see class-pass doc, poisons
  workstream).

### Priest — Discipline, 51+ into Penance

The 3.3.5 disc PvP standard is ~54/17/0 or 57/14/0. What matters:

- **Penance** (51pt) — the only fast big heal disc has; also a usable nuke
  (see §6.4). Channeled: it can be interrupted, so it's the thing you fake
  with.
- **Pain Suppression** — −40% damage taken, castable on either member,
  usable while stunned **with its glyph** (mandatory glyph). ~2.4 min with
  Aspiration. This is the anti-burst answer and the reason RP survives
  openers from cleave teams.
- **Power Infusion** — self-cast for burn wars and catch-up healing; on the
  rogue it does nothing (physical). ~96s with Aspiration.
- **Rapture** — mana back when PW:Shield is consumed (12s internal CD).
  Combined with Soul Warding / shield talents, this is why disc doesn't oom:
  the shield is close to mana-neutral if you shield *into* damage, not
  reflexively.
- **Reflective Shield / Focused Will / Improved PW:S** — shield throughput.
- **Inner Focus** — a free, +25% crit cast; glue it to a big heal or a
  clutch Mass Dispel.

Mandatory glyphs: **Pain Suppression** (usable stunned), **Penance** (−2s CD).
Third: **PW:Shield** or **Psychic Scream** by taste.

Baseline (non-talent) tools the doctrine leans on — all trained, all matter:
Dispel Magic, Mass Dispel (level 70+ — **not in the 60 bracket**, see §12),
Mana Burn, Psychic Scream, Fear Ward, Shadow Word: Death (level 62+ — also
not at 60), Shadowfiend (66+), Inner Fire (keep it up vs melee).

### Racials worth doctrine

- **Human rogue**: Perception (mirror-matchup stealth wars) + free trinket
  slot. **Undead priest**: Will of the Forsaken beats warlock/priest fear
  teams. If the bots can pick, these are the gladiator-meta picks; otherwise
  ignore racials — none of the doctrine below depends on them.

---

## 3. The rules layer: DR, duration caps, trinket economy

Get this wrong and every "CC chain" is fiction. **Verified against this core.**

### 3.1 DR groups that matter to RP (`SpellMgr.cpp:199` ff.)

| Group | RP's spells in it | Enemy spells sharing it |
|---|---|---|
| **Opening stun** (own group!) | Cheap Shot | Pounce (feral) |
| **Controlled stun** | Kidney Shot | Hammer of Justice, Deep Freeze, Shockwave, Bash, Concussion Blow |
| **Disorient** | Sap, Gouge | Polymorph, Freezing Trap, Repentance, Hungering Cold, Shackle, Wyvern |
| **Fear** | **Blind**, Psychic Scream | Fear, Howl, Intimidating Shout, Seduction, Turn Evil |
| **Silence** | (none for RP) | — Kick's lockout is NOT on any DR |
| **Horror** | (none) | Death Coil, Psychic Horror |
| **Cyclone** | — | Cyclone (own group, never diminished by anything RP does) |
| **Scatter / Charge / Entrapment** | — | own groups each |

The four facts that define RP's chains:

1. **Cheap Shot does NOT share DR with Kidney Shot** on this core (opening
   stun is its own group). Full CS (4s) → full 5cp KS (6s) = **10s of
   uninterrupted stun** on one fresh target. This is the spine of the kill
   window.
2. **Blind and Psychic Scream share the fear DR.** The comp's two ranged CCs
   diminish *each other*. Rule: within one window, the healer gets **either**
   Blind **or** Scream at full value — never both. Plan which (§7.3). This is
   the "blind doctrine" already in the bot brain — keep it.
3. **Sap and Gouge share disorient DR.** A Gouge on the kill target during
   the fight quarters a later re-Sap on the *same* target. Cross-target it's
   irrelevant (DR is per-victim).
4. **Kick is not CC.** The 5s spell-lockout has no DR, no cap, no
   diminishing — it is infinitely repeatable and therefore the *cheapest*
   control in the comp. DR budget is spent on stuns/fears; casts are stopped
   with Kick/Gouge first whenever possible.

### 3.2 The arithmetic (`Unit.cpp:11793`, `:11875`)

- Durations vs players: **100% → 50% → 25% → immune** on the 4th application
  within the window.
- DR resets **15 seconds after the last aura of that group expires** (core
  uses a flat 15s check). Practical rule the pros used: *if you CC'd someone
  with a group ~20+ seconds ago, treat it as fresh; inside 15s of the aura
  ending, treat it as diminished.*
- **All CC vs players caps at 10s** (`limitduration`): Sap = 10s, Blind = 10s,
  Polymorph = 10s even though tooltips say more.

### 3.3 Trinket economy — the meta-game above the CC game

Every enemy has the 2-min PvP trinket. A CC chain into a trinket is a *trade*;
a CC chain after the trinket is spent is a *kill*. The whole comp's tempo runs
on this:

- **Bait phase**: land a full CS→KS on the kill target early (opener). Most
  players trinket the Kidney. Fine — that cost you a 20s-CD ability and
  ~90s-CD Blind stays in pocket.
- **Kill phase**: within the next 2 minutes (before their trinket returns),
  run the *real* window on fresh DR.
- **What to never do**: burn Blind, Dance, and a full-DR Kidney into a target
  holding trinket + a defensive. That's the whole toolkit for zero.
- The priest's trinket is spent almost exclusively on: stuns while the rogue
  is being trained and PS is down, or a full-DR fear/poly during an enemy
  kill window. The rogue's trinket is a *break-glass* item — Cloak, Vanish,
  and Evasion answer most things first.

The brain must track, per enemy: trinket up/down (timestamp of last use),
plus the class-specific "outs" table in §8.4.

---

## 4. The opener (gates → first 20 seconds)

The opener is the most scripted part of the game and the place bots gain the
most from doctrine. Gladiator RPs choreograph it before gates open.

### 4.1 Gate phase

- Rogue: **stealth immediately, do not mount.** Priest: mount.
- Buffs finish *before* gates: Fortitude, Divine Spirit, Inner Fire, Fear
  Ward (hold it vs non-fear comps — 3 min duration; pre-cast vs
  warlock/priest/warrior teams), Shadow Protection vs priests/locks. Shield
  the priest, **not** the rogue (a shield on the rogue is fine, but never at
  the cost of the priest's own — and never shield so late you're eating the
  Weakened Soul timer as combat starts).
- Priest positioning at gate-open: ride to the *first pillar on your side*,
  dismount behind it, sit out of enemy LoS. **The priest does not lead, does
  not scout, and does not appear on the enemy's screen until the rogue has
  engaged.** (This is exactly the F2 posture machine — keep it.)
- Rogue crosses the map along the pillar line (F3 opener anchors), *ahead of*
  the priest, looking for the enemy before being found.

### 4.2 Who gets sapped, who gets opened

Default script vs healer+DPS (the common case):

1. **Sap the healer** (10s, fresh disorient DR).
2. **Open on the DPS** with the full stun chain (§7.1).
3. Priest steps out only once the Sap lands, and spends the sap window
   *offensively* (mana burn the sapped healer if in range, else dots/pressure
   on the kill target).

Why healer-sap and not healer-kill by default: the opener's damage alone
rarely kills anyone through defensive cooldowns, but 10s of a healer watching
their DPS eat a full stun chain forces *the healer's* trinket or a defensive
CD — profit either way, and the enemy DPS has spent the game's first 15
seconds at 40%.

Inversions (know when to flip):

- **Vs double DPS**: no sap wait — see §10.7. Sap one, open the other, priest
  pre-positioned defensively rather than offensively.
- **Vs teams where the healer dies faster than the DPS** (rare: priest
  healers early-game before SW:D/trinket): sap the DPS, open the healer,
  mana-burn-centric plan.
- **Vs druids**: you usually *cannot* sap (travel/bear form shifting, and
  they know it) — treat druid teams as "no sap available" and open directly
  (§10.4).
- **Vs a mirror/other stealth**: §10.1 — the opener becomes a stealth war and
  the whole script changes.

### 4.3 Opener discipline rules (for the bot brain)

- **Never open before the sap.** An opener that starts with the healer free
  is half a window. If the healer can't be found or sapped within ~15s, fall
  back to opening on whoever is most exposed and treat it as a bait window
  (spend nothing but the 1-min Dance, if that).
- **Sap from behind, out of the healer's facing** if at all possible; a seen
  approach = a pre-shielded, pre-positioned enemy.
- The priest **does not enter combat** (no dots, no burns) until the rogue's
  opener lands. Combat drops mount speed options, starts the enemy's
  information game, and reveals which pillar the priest owns.
- Restealth rule: if the opener is *lost* (enemy spots the rogue, sap DR'd,
  bad position), the rogue disengages and resets rather than committing.
  Stealth is a resource the enemy can't take away; a botched opener is only
  lost tempo if you refuse to reset.

---

## 5. Rogue doctrine, ability by ability

### 5.1 Energy and combo point economy

- **Pool energy before every planned action.** Gladiator sub rogues sit at
  60–90 energy far more than they spam. The window math in §7 needs ~150
  energy across 10 seconds; a rogue who Hemo-spammed to 10 energy cannot
  start a window.
  - Bot rule: outside a window, spend down to ~40 only to (a) keep Wound
    refreshed on the kill target, (b) Kick/Gouge, (c) not cap energy. When
    the brain declares a window forming, stop spending: pool to 80+.
- Combo points are for **Kidney Shot first, always**. Eviscerate is a
  luxury spent only when Kidney is on CD *and* the target will stay in range.
  Rupture: mostly no (it breaks Sap/Blind/Gouge plans and Wound matters more
  than bleed damage); the exception is vs restealthers (§10.1).
- **Premeditation on cooldown inside stealth/Dance** — it's 2 free CP, the
  only cost is remembering it.

### 5.2 Stealth, Vanish, and the restealth game

Stealth is the rogue's mana bar. Doctrine:

- Out of combat and out of a window → **restealth**. A visible idle rogue is
  a rogue being scouted, dotted, and pre-shielded against.
- **Vanish has three uses**, in priority:
  1. **Defensive purge**: break a cast targeting you / drop melee training
     you when Evasion+Cloak are down or wrong.
  2. **Offensive re-opener**: Vanish → Sap (fresh disorient DR target) or
     Vanish → Cheap Shot to extend a window. At ~90s CD with Elusiveness
     this is *usually* available every second window.
  3. **Drink enabler**: Vanish → leave combat → the *priest* drinks (see
     §9.2). Rare, game-winning vs healer teams.
- **Never Vanish with dots ticking on you** (it breaks instantly) unless it's
  use #1 and eating one tick of visibility still dodges the cast. Vs dot
  classes, Cloak first, *then* Vanish (Cloak purges the dots).

### 5.3 Shadow Dance rules

Dance is 1-min CD — short enough to use liberally, long enough to matter.

- **Dance = a declared window.** The brain should treat "rogue presses
  Dance" and "kill window open" as the same event: priest posture flips to
  offense (§6.6), focus target locks.
- Contents of a Dance (8s glyphed): Premeditation → Cheap Shot (kill target)
  → Hemo/Ambush → *(healer answer per §7.3)* → Kidney. Dance's real gift is
  **Cheap Shot without stealth**, i.e. a second opening-stun DR application
  mid-fight.
- Don't Dance into: enemy trinket + major defensive both up, priest OOM or
  CC'd, kill target next to their pillar with the healer safe behind it.
  One Dance held 30s too long costs less than one Dance wasted.
- Cheap Dance: it's fine to use Dance *defensively-ish* as "Cheap Shot the
  warrior training my priest" if there's no window in sight and the priest
  is in trouble — a 4s stun peel every minute is real. But never within ~20s
  of a forming real window.

### 5.4 Shadowstep

- Default: **gap closer and stick tool**, on cooldown when chasing (30s).
- Held deliberately in exactly two cases: (1) a planned Dance window in the
  next few seconds (Step behind → Premed → Ambush opener into the window),
  (2) the enemy has a predictable escape coming (mage about to blink, druid
  about to travel-form) — Step is the answer, don't spend it before the
  question.
- Shadowstep also breaks vertical/pillar LoS chases — Step goes *to the
  target*, pathing be damned. Vs pillar-humping healers it is the "you
  don't get to corner-peek" button.

### 5.5 The control toolkit

- **Kick** — reserved for the *heal that matters*. Rules:
  - Never Kick on cooldown, never Kick the first cast you see. Kick answers:
    enemy healer's big heal during your window; Polymorph/Fear cast at your
    priest when Kick is the only stopper in range.
  - Respect fake-casting: a gladiator healer will juke the first Kick. The
    human counter is "kick the second cast" or kick on ~40–60% cast
    progress, not 5%. (Bots: add a small randomized delay; never react to
    cast-start instantly at 50ms — that's both inhuman and jukeable.)
  - The lockout (5s) locks the *school*. Kicking a Penance locks holy —
    the disc priest can still shield/fear. Lockouts pair with follow-up:
    Kick → they shield-weave → that's the Gouge/stun moment.
- **Gouge** — the swiss army knife. 4s incapacitate, breaks on damage,
  costs disorient DR (shared with Sap!). Uses, best first:
  1. Stop a cast when Kick is down (it's an interrupt that doesn't lock).
  2. CC the kill target while cross-Kidneying the healer (§7.3, plan B).
  3. Create a Blind/bandage/reset moment.
  - **The peel anti-pattern the bots already found (finding 8): never Gouge
    a target the team is hitting.** Gouge into damage is a wasted global
    *and* a quartered future Sap.
- **Blind** — the most important 10 seconds in the comp. Rules:
  - Blind is **for the healer, during a window, when the healer's trinket
    is down** (or to *force* that trinket during a bait window — a
    deliberate, called decision, not a default).
  - Fear DR: never Blind within ~15s of the priest's Scream on that target
    (verified shared group). The brain's blind doctrine already encodes
    this — the guide's addition is the *positive* rule: when a window is
    called, decide Scream-window or Blind-window up front (§7.3).
  - Blind breaks on damage including dots. Blind target must be clean:
    no SW:P, no bleeds. (Bot check before cast: aura scan for periodic
    damage on the intended Blind target.)
- **Dismantle** — 60s CD, 10s disarm, melee answer. Spend it on: warrior's
  Bladestorm (it removes it!)/burst, DK during trains on the priest,
  enhance shaman wolves window, ret wings. It's a defensive CD budgeted for
  the *enemy's* window, not yours.
- **Kidney Shot** — see §7. One rule outside windows: a 2–3cp Kidney as a
  *peel* on a fresh-DR enemy training the priest is legitimate (3–4s of
  peace), but the brain must then mark controlled-stun DR spent on that
  target for ~20s of window math. Current bot gate (CP≥3 for peel kidneys)
  is the right instinct.

### 5.6 Rogue defensive lines (in escalation order)

Getting trained by melee/cleave (the standard anti-RP plan is "kill the
rogue" second only to "kill the priest"):

1. Crippling uptime + pillar footwork (make them chase through cover).
2. **Evasion** (melee) / **Cloak** (casters/dots) — the correct one first.
3. Priest reacts: shields, Penance, PS if stun-locked (glyph works stunned).
4. **Vanish** to drop the train entirely (post-Cloak vs dot teams).
5. **Prep** → repeat lines 2 and 4.
6. Trinket + Cheat Death are the floor. If the game reaches "rogue trinkets
   a stun to survive," the priest misplayed positioning 20 seconds earlier
   or the peel calls came late.

The rogue *wants* to be trained — every global the enemy spends on the
mobile, evasive, self-resetting rogue is a global not spent on the priest.
Doctrine: when trained, the rogue keeps playing offense through it (Hemo/
Wound uptime), using lines 1–2, and only resets (4–5) when HP crosses ~40%
or the healer can't reach.

---

## 6. Priest doctrine

The priest's game is 80% posture (already built in F: cover default, step
out to cast, step back) and 20% *what to cast when exposed*. This section is
the 20%.

### 6.1 Shield/heal economy

- **PW:Shield into damage, not on cooldown.** Rapture refunds only when the
  shield is consumed; a shield cast "because it was off Weakened Soul" onto
  an untouched rogue is pure mana loss. Shield the person *being targeted*
  (the brain's IsThreatToHealer/targeting model feeds this).
- Weakened Soul (15s) means shields have a *rotation*: at most one shield
  per target per 15s. Budget: under cleave pressure it's shield → Penance →
  renew? no — disc's kit is shield → Penance → Flash Heal filler; Prayer of
  Mending on cooldown when anyone's being hit (it's cheap and Rapture-ish).
- **Penance is the emergency heal and the juke bait.** It's the only cast
  the enemy *must* interrupt; use that: fake-cast Penance to draw the Kick,
  then cast the real heal (§6.5).
- Never heal to full. Gladiator disc keeps the team at "safe under one
  swing cycle" (~70–80%) and banks the mana. Overhealing is how disc looses
  the mana war it's supposed to win.

### 6.2 Dispel discipline — offensive

Dispel Magic (2 effects per cast at max rank) is the priest's second weapon:

- **Purge list** (highest value first): enemy priest's PW:Shield (denies
  their Rapture *and* their absorb), Hand of Protection / Freedom / Sacrifice,
  Earth Shield, mage's Ice Barrier, druid HoTs on the kill target during a
  window (Lifebloom last — dispelling it *heals* the bloom, do it early or
  eat it), Fear Ward before a Scream-window (see §7.3!), PW:F/Inner Fire
  never (junk dispels waste globals).
- **During a kill window, offensive dispel outranks damage.** The window
  checklist (§7.2) includes "kill target stripped": BoP, Blessing of
  Freedom, Ice Barrier and friends undo a window; two dispel globals fix it.
- **Mass Dispel** exists for exactly two things at 70+: **Divine Shield**
  and **Ice Block** (it strips both). Vs paladin teams, MD is *the*
  win-condition spell — a bubble that dies in 1.5s of casting is not a
  defensive cooldown. Cast it pre-emptively as the bubble goes up, from max
  range, with Inner Focus if mana-tight.

### 6.3 Dispel discipline — defensive

- Instant-dispel list (drop everything, including a heal cast): Polymorph on
  self is impossible (you're CC'd) — so it's *pre-empted* (§6.5) or eaten;
  Poly/Fear/Seduce **on the rogue**: dispel instantly. Repentance, HoJ on
  rogue during enemy window, Freezing Trap: dispel instantly. Frost Nova on
  rogue mid-chase: dispel. UA (warlock) — do NOT reflex-dispel, it silences;
  vs UA teams dispel only when the silence trade is acceptable (their window
  closed) or after it's the last dot standing.
- **Self-CC prevention beats self-CC dispel** (you can't dispel yourself
  while CC'd): Fear Ward pre-empts warrior/priest/lock fears; SW:D timed
  into an incoming Fear/Poly cast breaks it on yourself as it lands
  (the backlash damage snaps it — the classic disc trick, 62+); face away
  from warriors to make Intimidating Shout require them to run around; hug
  the pillar so Poly needs LoS the mage doesn't have.

### 6.4 Mana Burn — the comp's second win condition

- **Any global where nobody needs a heal or dispel and the enemy healer is
  in LoS is a Mana Burn global.** Especially: sap windows (opener!), enemy
  DPS blown-up-and-resetting phases, any time the rogue has the enemy team
  occupied.
- Burn wars vs paladin/priest healers are won by *initiating first* —
  burning their pool below "can afford a full heal cycle" before your own
  drops below "can afford shields+Penance". PI on self accelerates burning
  (haste) AND cheapens it.
- **Do not burn** druids (they'll just LoS and HoTs are cheap), don't burn
  while your rogue is being trained (heal debt piles), and stop burning to
  answer a window instantly. Burn is the *idle-hands* action, never the
  reason the rogue died.
- Vs enemy Mana Burn (priest mirror): the burn duel goes to whoever has
  more free globals — which is decided by *the rogues*, i.e., by whose rogue
  creates more peace for their priest. Also: Shadowfiend early, drink
  windows (§9.2), and burn *their* fiend's uptime away with Scream.

### 6.5 Fake casting and cast discipline

Gladiator healers lose ~30% of their casts to deliberate cancellation:

- **Rule: never complete a predictable cast into an enemy with an interrupt
  available and in range.** Start the cast, watch the interrupter, cancel at
  40–70%, recast. Kick spent → 10s of free casting; that's when Penance and
  the big Flash Heals happen.
- Track enemy interrupt CDs the way the rogue tracks trinkets: Kick 10s,
  Pummel 10s, Counterspell 24s, Wind Shear 6s (vs shaman teams accept
  that fake-casting barely works; play LoS instead), Mind Freeze 10s.
- **Cast-on-the-move discipline** (already a bot queue item): everything
  instant is castable while repositioning — shields, PoM, Renew if specced,
  SW:P, Scream, dispels, PS. Only Penance/Flash/Greater/Burn plant you.
  Movement rule: *plant only behind cover or with the interrupt spent.*

### 6.6 Psychic Scream

- Scream is **either** the priest's personal peel **or** the window's healer
  CC — decided by the window plan (§7.3), because of the shared fear DR
  with Blind.
- As peel: vs melee on the priest, Scream when they're *stacked and
  committed* (both in 8y), not at first contact — a 1-man scream vs a
  2-man scream is half the value. Beware Tremor (pre-kill the totem — the
  rogue's job), Berserker Rage (warriors will hold it *for* your scream:
  bait it with positioning first), WotF, Lichborne, Fear Ward (dispel it
  first — see purge list).
- As offense: Scream **the healer** inside a window (run-in from behind the
  pillar, scream, walk back out). An 8s full-DR fear on a healer is a
  Blind-equivalent that costs no rogue cooldown — this is plan A in §7.3
  more often than Blind is.

### 6.7 Pain Suppression, PI, trinket

- **PS answers the enemy's window, pre-emptively when the window is
  legible** (warrior gets Kidney'd next to your rogue + their healer
  repositioning aggressively = the window is now; PS *before* the damage,
  not at 30%). Glyphed it works while stunned — meaning the correct reflex
  under a stun-swap onto the priest is PS *self*, then trinket only if they
  keep committing.
- The 2-min trinket is for: stuns on the priest while PS is down and HP is
  real trouble, or the enemy's full-DR CC that would bridge their kill.
  Never trinket a diminished (≤50%) CC. Never trinket a Sap opener at full
  HP — eat it, drop combat gear... no: eat it, and let the rogue's opener
  race theirs.
- **Fear Ward** pre-cast into every comp that fears; re-up during long games
  (3 min CD/duration ≈ permanent uptime if maintained).

---

## 7. The kill window — anatomy of the 15 seconds that win the game

This is the centerpiece. Everything above funds it.

### 7.1 The full script (fresh DR on both enemies, healer answerable)

Timeline for the canonical version — kill target **K** (enemy DPS), healer
**H**:

```
t=-3s  Brain declares window. Rogue pools to 80+, Premed off CD, priest
       repositions to the offense pillar-tangent (in LoS of K, cover ≤2s away).
t=0    [Stealth or Dance] Cheap Shot on K (4s, opening-stun DR).       [CP: 2+1]
t=0.5  Priest: offensive dispel x1-2 on K if warded/HoT'd, else damage.
t=1-3  Rogue: Hemo/Ambush/Backstab on K. Wound refreshed.              [CP: 4-5]
t=3.5  HEALER ANSWER (see 7.3): Scream or Blind or cross-Kidney on H.
t=4    Kidney Shot on K (6s at 5cp, FULL — separate DR from Cheap Shot).
t=4-10 Everything: rogue dumps energy on K, priest contributes (7.4),
       SW:P was already ticking, Penance offensive if H is fully locked.
t=10   K should be dead or forced through trinket + a major defensive.
       If not dead: STOP. Do not chase the window downhill (7.5).
```

Damage reality check: sub rogue + disc priest kill through ~10s of true
silence-by-CC against a target at ≤80% who has no defensive to press. They
do **not** kill a full-HP target holding cooldowns. Hence:

### 7.2 The pre-window checklist (the brain's go/no-go gate)

Call the window only when **all** of:

1. **K's trinket down** (or the plan is explicitly a bait window — spend
   Dance only, keep Blind/full Kidney).
2. **K's relevant escape/immunity down or strippable** (§8.4 table): no BoP
   unless priest has a dispel global, no Ice Block unless MD ready, etc.
3. **H answerable**: fear-DR fresh on H (for Scream/Blind plans) *or* stun
   DR fresh (cross-Kidney plan) *or* H already out of position/OOM.
4. **Rogue resourced**: energy ≥70, CS/KS off CD, Premed up (Dance up for
   mid-fight windows).
5. **Priest safe**: not the current enemy train target, ≥50% mana, cover
   within 2s, PS available *or* enemy offense spent.
6. K's HP ≤ ~85% or K is a clothie. (Windows on full-HP plate need
   double-length control — usually a two-window plan instead.)

Three or fewer boxes ticked = keep playing neutral. This checklist is the
single most bot-translatable thing in the doc.

### 7.3 The healer answer — pick exactly one per window

Because Blind/Scream share fear DR and Kidney can only be in one place:

- **Plan A — Scream-window** (default when H is a non-druid in Scream
  range): priest runs at H during K's Cheap Shot, Screams at t≈3s (8s fear
  ≈ covers the entire Kidney), walks back to cover. Costs zero rogue CDs;
  Blind stays banked *and fear-DR'd afterwards, so the next window (>15s
  later) is a Blind-window or cross-Kidney window.* Dispel their Fear Ward /
  kill Tremor first or this plan is theater.
- **Plan B — Blind-window** (H out of Scream range / priest can't safely
  approach / Tremor+Ward unanswerable): rogue Blinds H at t≈3.5s (10s), 
  then Kidney K. Requires H dot-free. Costs the ~90s Blind.
- **Plan C — cross-Kidney** (fear DR burned on H but stun DR fresh, e.g.
  after a Scream-peel earlier): Kidney goes to **H** at 5cp (6s), K is held
  by Cheap Shot(4s) → Gouge(4s, if K won't be damaged during it — usually
  means priest solo-nukes H instead) — or more practically: Kidney H,
  and simply race damage on K through H's stun with both members. Weakest
  plan; prefer A/B.
- **Plan D — H is already handled** (OOM, dead-DR'd, eating a train from...
  n/a in 2s, but in 2v3: CC'd by the third seat): skip the answer, all-in K.

**Never** two answers in one window (Scream *and* Blind = the second at 50%
and both DR'd for the rematch). The current bots' mistake-class here is the
one to guard against.

### 7.4 The priest inside the window

Priest offense contribution, in order: (1) strip K (dispels), (2) keep the
healer answer honest (Scream per plan A / body-block H's path back to LoS),
(3) SW:P on K if not already rolling, (4) **offensive Penance** on K —
disc Penance hits genuinely hard — but only from a position with cover
≤2s and only when no heal/dispel is owed, (5) shield/PoM pre-load on the
rogue for the post-window retaliation.

One hard prohibition: **the Blind target is radioactive.** Any damage
breaks Blind — dots already ticking, Mana Burn's damage component, thorns,
Reflective Shield reflects. During a Blind-window, H receives nothing:
no burns, no SW:P, no Penance splash. (Common human error, common bot
error-to-be.)

### 7.5 Ending a failed window

If at t≈10s K is alive with a defensive rolling: **disengage the window** —
rogue restealths when able, priest back to neutral posture, both bank what
survived (unused Blind? Vanish?). Log the spend: what the enemy used is the
input for the *next* window's checklist. The classic tilt-loss is feeding
a second, cooldown-less window into a now-alert enemy. Windows are ~60–90s
apart (Dance CD / DR resets / trinket math); RP always gets another one.
Patience is a weapon; the comp's defense (§8) is strong enough to wait.

---

## 8. Defense: surviving the enemy's game plan

Everyone's plan against RP is one of: train the priest, train the rogue, or
CC the priest and burst the rogue. Answers:

### 8.1 Priest under train (melee cleave)

- Posture first (F-phase behavior): the priest fights *around* the pillar,
  never in open field. Melee chasing a disciplined pillar-priest lose ~40%
  of their swing uptime just to footwork + Crippling from rogue peels.
- Escalation: Inner Fire up → shield self into the damage (Rapture pays for
  it) → rogue peel call (Kidney 3+cp / Gouge-if-unhit / Dismantle warrior /
  Cheap Shot from restealth) → Scream when stacked (Tremor dead, Zerker
  baited) → PS self → trinket+PS if stun-chained → Vanish-Sap from the rogue
  as the last peel.
- The rogue's counter-pressure IS defense: a warrior who must Intervene/
  charge back to his own healer stops training. Doctrine: when the priest is
  trained, the rogue hits *the enemy healer* (swap!), not the trainer —
  making the enemy choose between finishing the train and saving their own.

### 8.2 Rogue under train

Covered in §5.6. Add: the priest's job during a rogue train is boring
excellence — shields on CD into damage, Penance early not late, PoM
bouncing, *no* mana burns, position so the rogue can kite the train through
the priest's cover shadow (peel paths — deferred F-item, this is its use
case).

### 8.3 Priest CC'd, rogue bursted (RMP-style / mage teams)

The nightmare scenario. Pre-answers: Fear Ward (eats the first Fear),
SW:D poly-break primed, priest camps cover so the setup CC (poly/fear)
requires LoS they don't have, PS *pre-cast* on the rogue when the enemy
window is legible (mage PoM-rings, rogue's own Dance visual, warrior
Recklessness), rogue's Cloak held for exactly this (Cloak eats the poly →
the swap dies on arrival). If it lands anyway: rogue Evasion→Cloak→Vanish
chain solo-survives most 6-second windows; priest trinkets the CC **only**
if the rogue's chain is spent.

### 8.4 The tracker table (per-enemy "outs" the brain must model)

| Enemy | Their escape/answer | CD (approx) | Our counter |
|---|---|---|---|
| any | PvP trinket | 2 min | bait with opener CS/KS, kill after |
| paladin | Divine Shield | 5 min | **Mass Dispel** (70+); at 60: wait it or mana-burn through it |
| paladin | BoP / Freedom / Sac | 3–5 min / 25s / 2 min | single dispel, instantly |
| mage | Ice Block | 5 min (Cold Snap!) | MD; assume 2 blocks per game |
| mage | Blink | 15s | hold Shadowstep for post-blink |
| priest | PS / Fear Ward / Desperate | 2.4m / 3m / — | strip Ward pre-window; out-mana |
| druid | Barkskin / travel form / Cyclone | 1m / — / 6s no-DR-shared | windows through Barkskin fail — check it; §10.4 |
| warrior | Zerker Rage / Shield Wall / Spell Reflect | 30s / 5m / 10s | bait Rage pre-Scream; watch Reflect before Blind! |
| DK | IBF / AMS / Lichborne | 2m / 45s / 2m | AMS eats Scream+burn: stun-plans vs DK; Lichborne = no fear |
| hunter | Deterrence / trap | ~1.5m / 30s | Blind is a *projectile*? no — Blind misses under Deterrence; hold it |
| warlock | felhunter Devour / Death Coil | 8s / 2m | Coil is horror-DR (unshared) — accept it; kill pet in dead time |
| shaman | Grounding / Tremor / Wind Shear | 15s / — | rogue kills totems in dead globals — this is real rogue work |

(Exact CDs vary by talent/glyph; the brain needs "spent vs available," not
decimals.)

---

## 9. The long game: mana, drinking, and patience

### 9.1 Who wins at the 10-minute mark

RP does — against everything except a better-played RP or a druid team that
never lets the burn war start. Disc + Rapture + shield discipline + Wound
poison means the enemy healer runs a structurally worse mana economy. The
doctrine implications:

- **RP is never behind while both members live at >0 resources.** Do not
  panic-force windows when down cooldowns; reset, re-pool, re-run the
  checklist.
- Every neutral phase has jobs: rogue — Wound uptime, totem/pet cleanup,
  position for next sap/opener, restealth; priest — top-ups to ~80%, Ward/
  Fort re-buffs, mana burns per §6.4.

### 9.2 Drinking

Out of combat = drinkable. The rogue can *manufacture* out-of-combat:
Vanish (+ distance) drops the rogue from combat, and if the priest was
already out (long enough since last action, no dots), the priest sits
behind the far pillar and **drinks**. Even 4 seconds of drink is ~8% mana at
80. Gladiator RPs vs paladin teams orchestrated whole drink-phases: rogue
resets fully, priest drinks to 60%, re-engage on the opener script *again*.
The counter is the enemy forcing combat — which pulls them into RP's pillar
zone, also fine. (Bot note: this is a brain-level "RESET phase," not an
action.)

### 9.3 Clock states

- **Ahead on CD trades** (their trinket down, ours up): tempo up, next
  window sooner, force it near *their* respawned cooldowns' gaps.
- **Behind on trades** (Blind burned for nothing, PS spent): openly stall —
  max pillar distance between priest and threat, rogue restealth threat
  posture (an unseen rogue holds two enemies' attention), wait out the
  ~90s–2m timers.
- **Arena fatigue/dampening doesn't exist in 3.3.5** — there is no clock
  pressure to force. The only clock is mana, and it's on RP's side.

---

## 10. Matchup playbook

Ordered by how much doctrine changes. (K = kill target.)

### 10.1 Mirror (Rogue/Priest) and other stealth openers

- Gates: **do not let the priest lead** (their sap on your priest is their
  win-condition #1). Priest hugs gate-side cover until your rogue finds
  theirs. Rogues sweep *ahead of* their own priest along the likely
  approach; the stealth war winner usually wins the game (human Perception
  is a legit tiebreak; Flare doesn't exist, so it's facing + speed).
- If your priest gets sapped: instantly call your rogue *to your priest* —
  their opener arrives in ≤3s; Cheap Shot the opening rogue off the sap.
- Anti-restealth: **Rupture and SW:P on the enemy rogue** (the one matchup
  where dots-on-everything is right). Blinding their *rogue* mid-Dance is a
  gladiator-tier trade — it deletes his entire window, and in 3.3.5 Blind
  is a physical effect his priest cannot Dispel Magic away (only a trinket
  answers it).
- K = their rogue when he's visible and cooldown-spent; their priest
  otherwise. Mirror games go long: the mana war rules (§6.4/§9) decide it,
  and *their* Mana Burn means burn-duels: initiate burns when their rogue
  is reset-stalling, Scream their fiend.

### 10.2 Mage/Priest (MP) — the classic counter-matchup

They out-CC even RP (poly on fear-different-DR... poly is *disorient* DR —
shared with **Sap/Gouge**, note it). Their plan: poly your priest, train
your rogue with the mage, mana-burn war with margin.

- **K = the mage, always.** He's the setup engine and squishier than the
  priest. Windows on him must respect Block (MD ready at 70+) and Blink
  (Shadowstep held).
- Your priest vs poly: cover discipline (poly needs LoS + 1.5s cast — the
  F-phase posture beats most polys on its own), SW:D primed, and the rogue
  Kicks polys *at 40–60% cast* when in range.
- Don't Sap the priest into later needing Gouge on the mage — disorient DR
  is crowded in this matchup; budget it.
- Their Mana Burn duel: you have wound poison on their throat; you win long.

### 10.3 Warrior/Healer (esp. Warrior/HPal, Warrior/RDruid)

Warrior trains your priest all game.

- Priest posture is 80% of the matchup (pillar, Crippling from peels,
  Dismantle answers Bladestorm outright, face-away vs Intimidating Shout).
- **K = the warrior** vs HPal (pallies can't out-heal wound+window when
  burned OOM — this is the marquee mana-war game: burn early, burn often,
  MD the bubble at 70+); **K = the druid** vs RDruid? No — druids don't die
  to RP windows (shift-out-of-snare, Barkskin, travel form): vs RDruid,
  **K = the warrior still**, and the win is a window while the druid is
  *cyclone-locked out of range or feared on fresh DR* — accept longer game.
- Spell Reflect discipline: never Blind/Scream *into* Reflect (a reflected
  Blind on your own priest has lost people gladiator matches — check the
  buff).

### 10.4 Anything/Druid

Druids: unsappable in practice, uncatchable (travel form), and Cyclone is
un-DR'd by anything RP casts, undispellable, and 6s of the priest doing
nothing.

- Give up on sapping the druid; open K directly with full script.
- The priest must respect Cyclone like poly: cover until the window, SW:D
  doesn't break clone (no damage taken? Cyclone makes you immune — SW:D
  *pre-cast* still breaks the cast's landing? **No** — cyclone isn't broken
  by damage at all. Only prevention: LoS, range, Kick at 40–60%).
- Kill windows must start with druid *locked away*: Kidney the druid cross-
  target (plan C gets promoted in druid matchups), or window when he's
  bear-form/rooted-away/drinking? druids drinking = your window bell.
- These are RP's longest games. Patience doctrine (§9.3) fully applies.

### 10.5 DK/Healer

AMS eats Scream, SW:P, burns; IBF eats stun windows; Lichborne blanks fear
plans; Death Grip drags your priest out of posture.

- Windows on a DK run **stun-heavy, fear-light** plans and must check AMS.
- Priest stands *pre-gripped*: expect to be yanked; cover ≤2s away covers
  the grip too — walk back, don't panic.
- Wound on a DK matters double (death strike healing).
- K is usually the DK's healer? No — DK himself vs paladins (burn the pally
  OOM, kill DK in AMS-down windows); vs DK/RDruid, this is one of RP's
  genuinely bad matchups: play for the 15-minute mana map and DK mistakes.

### 10.6 Hunter/Healer

- The rogue lives on the hunter (inside dead-zone-free 3.3.5, just stay on
  him); Deterrence timing gates windows — never Blind/open *into*
  Deterrence.
- Scatter Shot (own DR) → Freezing Trap on your priest is their setup and
  it bridges into a swap — pre-answer per §8.3. DR is per-victim, so their
  trap doesn't diminish anything of yours; the danger is purely the swap
  window it opens.
- Viper Sting is a poison — priests cannot cleanse poison, so the priest
  *will* eat it. That mana bleed is one more reason K = the hunter and the
  game must not go passive: pressure ends stings.
- Kill the pet during dead globals; the exception is Bestial Wrath uptime
  (untouchable — treat BW like Deterrence and stall it out).

### 10.7 Double DPS (the ladder's coin-flip)

They will kill someone in 45 seconds if allowed. All doctrine compresses:

- Gate phase: priest maximally safe (deep cover), Fear Ward, pre-shield.
- Opener: **Sap one, full-open the other immediately** (no healer to
  time around). The bait/kill split disappears — this first window should
  be a real kill attempt: their "healer answer" slot (§7.3) goes to the
  *other DPS* (Blind him — 10s of 1v2).
- Priest plays *forward* — there's no enemy healer to punish greed, and
  every global of your damage shortens the terror phase. Offensive Penance
  early is right here and almost nowhere else pre-window.
- Defensive CDs go early, not late: PS the first train, don't bank it into
  a death. Cheat Death + Evasion+Cloak+Vanish chains are why RP is actually
  *favored* vs most double-melee once the first 45s pass — after their
  cooldowns, two DPS with no healer lose the attrition war to Rapture-disc
  automatically. Survive loud, win quiet.

### 10.8 The 2v3 case (the bots' success bar)

How a gladiator RP beats three: **the enemy team's coordination must be
worse than your control chain is long.** Mechanically:

- Never fight 2v3 in the open — the pillar halves their effective numbers
  (only so many people fit in a cover-shadow window).
- The window changes shape: the "healer answer" slot targets *the healer*,
  and the third seat gets the **Sap** (per-victim DR means all three can be
  CC'd on independent full timers: Sap A 10s → open K with CS/KS 10s →
  Scream/Blind H 8–10s = the 3v2 is a 1v2 for its entire decisive phase).
- Kill order vs trios: the squishiest DPS first, *not* the healer (killing
  a healer through two defenders takes a window RP can't build 2v3).
- Mana math still favors the priest 1v1 vs their healer if the rogue keeps
  both DPS busy — which a restealth-threat rogue genuinely can.

---

## 11. Habits checklist (the "is it playing like a gladiator?" audit)

Rogue:
- [ ] Pools energy before windows; never opens under 70.
- [ ] Premed on CD in stealth; Wound uptime >90% on K.
- [ ] Kicks the *right* cast (delayed reaction, tolerates jukes) — never
      the first cast on principle.
- [ ] Never Gouges a target being damaged; never Blinds a dotted target;
      never Blinds/Screams into the same 15s.
- [ ] Restealths in every neutral phase; Vanish used with intent (3 uses).
- [ ] Kills totems/pets during dead globals.
- [ ] Trinket almost never used (Cloak/Vanish/Evasion answered it first).

Priest:
- [ ] On cover by default; plants to cast only when interrupts are spent or
      angle is safe; steps back after (already built — keep true).
- [ ] Shields into damage (Rapture), not on cooldown; sits ~70–80% team HP.
- [ ] A dispel priority queue exists and offensive dispels fire inside
      windows before damage does.
- [ ] Mana Burn in idle globals vs mana healers; zero burns while the rogue
      bleeds.
- [ ] Fakes casts vs live interrupts; tracks interrupt CDs.
- [ ] PS pre-empts legible enemy windows; glyph makes it the anti-stun
      reflex before trinket.
- [ ] Fear Ward maintained vs fear comps; Scream never wasted on one target
      when two were stackable (unless it's the window plan).

Team:
- [ ] Every window passes the §7.2 checklist or is explicitly a bait.
- [ ] One healer-answer per window, chosen, not improvised.
- [ ] Failed windows are exited, logged, and priced into the next one.
- [ ] Neutral phases have jobs; nobody stands in the open doing nothing
      (the original sin from the F-phase failure table).

---

## 12. Level-60 bracket deltas (current bot test bracket)

At 60 with 51 talent points, both 51-pointers (Shadow Dance, Penance) are
*reachable but nothing else deep is* — expect thin builds. Missing entirely:

| Tool | Available at | Doctrine impact at 60 |
|---|---|---|
| Cloak of Shadows | 66 | Rogue's anti-caster line loses its spine — Vanish/Evasion budget shifts; dot-teams much scarier |
| Shadow Word: Death | 62 | No self-CC-break: poly/fear prevention is 100% positional |
| Mass Dispel | 70 | **Divine Shield/Ice Block are unanswerable** — vs paladins, only the mana war wins (this is the known G1 kit-tax case) |
| Shadowfiend | 66 | Priest mana = Rapture + drinks only; §9.2 reset phases matter more |
| Shadowstep+Dance together | ~60 exactly | Points don't cover both trees' utility — pick Dance, accept a slower rogue |
| Crippling Poison II | — | broken item at 60 on this DB (see class-pass notes; ID-based selection shipped) |

Everything else in the doc — DR math, opener scripts, window anatomy, posture
doctrine, matchup logic — applies unchanged at 60.

---

## 13. Quick reference — cooldown sheet (standard glad builds, approx.)

| Ability | CD | Duration/effect |
|---|---|---|
| Shadow Dance | 60s | 8s glyphed stealth-abilities window |
| Shadowstep | 30s | teleport + 70% sprint 3s |
| Vanish / Blind (Elusiveness) | ~90s each | — / 10s (PvP cap), fear DR |
| Preparation (Filthy Tricks) | ~5 min | resets Vanish/Sprint/Evasion/Step (+Kick/Dismantle glyphed) |
| Cloak of Shadows | 90s | 5s magic immunity + dot purge |
| Kidney / Cheap Shot | 20s / — | 6s@5cp (controlled stun DR) / 4s (opening stun DR) |
| Gouge / Kick / Dismantle | 10s / 10s / 60s | 4s disorient / 5s lockout / 10s disarm |
| Sap | — | 10s (PvP cap), disorient DR, per-victim |
| Penance | 8s glyphed | channel: heal or nuke |
| Pain Suppression (Aspiration) | ~2.4 min | −40% dmg 8s, castable stunned (glyph) |
| Power Infusion (Aspiration) | ~96s | +20% haste, −20% mana cost, 15s |
| Psychic Scream | ~26–30s | 8s fear (fear DR — shares with Blind!) |
| Fear Ward | 3 min | 3 min buff, eats one fear |
| PW:Shield | — | Weakened Soul 15s gates re-shield per target |
| PvP trinket (everyone) | 2 min | the number every window plan divides by |

DR arithmetic (core-verified): full → 50% → 25% → immune; group resets 15s
after the last aura in it ends; all CC hard-capped at 10s vs players.
