# WotLK Holy Paladin — Gladiator-Level Arena Guide (3.3.5a)

Target audience: the ArenaBrain bot. This is written as a playbook for an agent with
*perfect injected state* — exact enemy cooldowns, cast events, DR timers, auras, mana —
executing at the level of the best human gladiators, minus the human limitations
(reaction time, attention splitting, uncertainty). Human techniques that exist only to
*manage uncertainty* (fishing for kicks, guessing trinkets) are re-expressed here as
exact bookkeeping rules.

Companion docs: `arena-game-sense.md` (generic doctrine), `arena-team-coordination.md`
(team brain), `wotlk-arms-warrior-gladiator-guide.md` (our flagship partner for this class).

---

## 1. Class identity and win condition

The Holy Paladin is the game's premier **attrition healer**: the largest effective mana
pool (Illumination + Divine Plea + Divine Illumination + Replenishment), the strongest
single-target throughput (Holy Light), the best "oh-shit" buttons in the game
(Divine Shield, Hand of Protection, Lay on Hands), and a unique anti-CC/anti-melee
utility belt (Hand of Freedom, Aura Mastery, Cleanse, Blessing of Sanctuary-tier
mitigation via Sacred Shield).

What the Holy Paladin does **not** have:

- **No escape tools.** No blink, no fear, no roots. Mobility defense = positioning,
  Freedom, and the pillar. The hide-nearest / shadow-follower movement layer is not
  optional garnish for this class — it *is* the class's defense.
- **No offensive dispel** (cannot purge enemy buffs).
- **No spammable CC.** One stun on a 40 s cooldown, one conditional fear (Turn Evil,
  undead/demons only). The paladin *supports* CC chains, it does not author them.
- **Exactly one spell school.** See §2. This single fact shapes the entire playstyle.

**Win condition:** outlast. The paladin's team wins long games. Every decision should be
biased toward trading *renewable* resources (mana, position, short cooldowns) to protect
*non-renewable* ones (trinket, bubble, BoP, LoH, partner's defensive cooldowns). Force
the enemy healer to spend mana faster than we do; survive the burst windows; let the
partner's sustained pressure (warrior MS, DK diseases) convert the attrition lead.

---

## 2. The one-school problem (defining constraint)

**Every Holy Paladin spell is Holy school.** Heals, Cleanse, Hands, Holy Shock,
Hammer of Wrath — all of it. A landed interrupt on any hardcast locks out the
*entire kit* for the interrupt's lockout duration (reduced by Improved Concentration
Aura for the party). There is no off-school fallback: no Cleanse, no Freedom-cast…
nothing except already-instant abilities and items.

This produces the two golden rules that dominate all Holy Paladin play:

1. **Never eat a kick.** A gladiator-level paladin essentially never gets interrupted;
   a bot with perfect information should *literally* never get interrupted (§10.1).
2. **Instants are sacred.** Holy Shock, Cleanse (instant), Hands, HoJ can never be
   locked out *preemptively* — but they can be locked out *retroactively* if you were
   mid-hardcast when the kick landed. Budget hardcasts; live on instants when
   interrupters are live and in range.

Pushback, by contrast, is a solved problem: Spiritual Focus (70%) + Concentration Aura
(35%) exceeds 100% pushback resistance on Flash of Light / Holy Light. Casting while
being trained is fine; casting into a *live interrupt* is not.

---

## 3. Build

### 3.1 Talents — 51/20/0 (standard gladiator build)

The canonical PvP spec is a Holy/Protection hybrid: everything that heals from Holy,
plus the Protection tier-1..4 defensive package (Divine Sacrifice + Divine Guardian +
Improved Hammer of Justice). Verified against the era guides (Icy Veins WotLK Classic,
Warmane's Shar compendium).

**Holy — 51 points:**

| Talent | Points | Why (arena) |
|---|---|---|
| Spiritual Focus | 5/5 | With Conc Aura → pushback-immune hardcasts. |
| Divine Intellect | 5/5 | Int is our scaling stat (mana + crit + Holy Guidance SP). |
| Healing Light | 3/3 | +12% HL/FoL/HS. Core throughput. |
| Unyielding Faith | 2/2 | −10% fear/disorient duration. Small but paid every fear. |
| Aura Mastery | 1/1 | 6 s interrupt/silence immunity (with Conc Aura). Marquee talent. |
| Illumination | 5/5 | 30% mana back on heal crits. The mana engine. |
| Improved Concentration Aura | 3/3 | Pushback + **party-wide −30% silence/interrupt duration**. |
| Divine Favor | 1/1 | Guaranteed crit HS/HL/FoL on demand. |
| Sanctified Light | 3/3 | +6% HL/HS crit (feeds Illumination + Infusion of Light). |
| Pure of Heart | 2/2 | −50% curse/disease duration (locks/DKs/plague cleaves). *Flex — see below.* |
| Holy Power | 5/5 | +5% Holy crit. |
| Holy Shock | 1/1 | The instant. Non-negotiable. |
| Blessed Life | 3/3 | 10% chance attacks deal half damage. Free resilience. |
| Sacred Cleansing | 3/3 | Cleanse grants the target 30% dispel resistance 10 s — protects our own buff stack from purge/spellsteal after every dispel. |
| Holy Guidance | 5/5 | SP = +20% of Int. |
| Divine Illumination | 1/1 | −50% mana cost 15 s. Attrition lever. |
| Infusion of Light | 2/2 | HS crit → next Holy Light 1 s faster; enables the fast-HL burst answer. |
| Beacon of Light | 1/1 | Heal two targets at once; self-beacon while pumping the partner. |

**Flex (2 points):** Pure of Heart is the default. Against non-curse/disease teams,
move both points to **Enlightened Judgements** (judgement range 10→40 yd) — this turns
Judgement of Justice into a 40-yard anti-kite tag, which a bot exploits far better than
a human (perfect JoJ uptime on kiters without leaving healing position). A per-matchup
respec is not practical live; for the bot default to **Enlightened Judgements** —
ranged JoJ/JoW serves every matchup, Pure of Heart only some.

**Protection — 20 points:**

| Talent | Points | Why |
|---|---|---|
| Divinity | 5/5 | +5% healing done *and received*. Best tier-1 option for a healer. |
| Stoicism | 3/3 | −15% stun duration, −30% chance our blessings are dispelled. |
| Guardian's Favor | 2/2 | BoP cooldown −2 min (5→3), Hand of Freedom duration +4 s. |
| Divine Sacrifice | 1/1 | 30% of party damage within 30 yd redirected to us, 10 s. Cancellable aura. |
| Toughness | 5/5 | +10% armor, **−30% duration of movement-slowing effects**. Both matter every game. |
| Divine Guardian | 2/2 | While Divine Sacrifice runs: party takes −20% damage. Also buffs Sacred Shield (+20% absorb, +100% duration). Turns DivSac into a true raid-wall. |
| Improved Hammer of Justice | 2/2 | HoJ 60→40 s. Our only stun; cadence matters. |

**Zero in Retribution.** (Ret's PvP goodies — Repentance, Vindication — are out of reach
for a 51-point Holy build.)

### 3.2 Glyphs

**Major (standard set):**

1. **Glyph of Holy Shock** — −1 s cooldown (6→5 s). More instants = fewer kick windows.
2. **Glyph of Salvation** — Hand of Salvation self-cast also gives **−20% damage taken**
   for its duration. This is a rotational defensive on a short cooldown and a signature
   gladiator glyph; the bot should treat self-Salv as a real mitigation button (§6.2).
3. **Glyph of Hammer of Justice** — +5 yd HoJ range (10→15). Range is action economy:
   stuns without abandoning position.

**Matchup swaps for slot 3:**
- **Glyph of Turn Evil** (instant cast, +8 s cd) vs DK teams and warlock teams — instant
  fear on ghoul/felhunter is a peel and a cross-CC.
- **Glyph of Divinity** (Lay on Hands also grants *you* its mana) vs mana-war mirrors.
- **Glyph of Beacon of Light** (+30 s duration) if beacon-juggling proves too APM-noisy —
  irrelevant for a bot; skip.

**Minor:** Glyph of Lay on Hands (−5 min cd), Glyph of Blessing of Kings (−50% mana),
Glyph of Blessing of Wisdom. All trivial; take the LoH one first.

### 3.3 Race

- **Alliance: Human** — Every Man for Himself frees the trinket slot for a second
  resilience/on-use trinket and gives an *extra* CC break per ~2 min. Clear best.
- **Horde: Blood Elf** — Arcane Torrent: an AoE **silence** (2 s) + mana. A melee-range
  silence on a healer is niche but real (interrupting a TfB heal, stopping a drink — n/a
  in arena — or capping a kill window on an enemy healer pillar-hugged with us).

Bot default: Human.

### 3.4 Stats and gear (Wrathful-era)

Priority: **Resilience (to ~1100–1300) > Intellect ≈ Spell Power > Haste > Crit > MP5**.

- Resilience is worth more on a paladin than on other healers: no escapes means we *will*
  be trained.
- Intellect triple-dips (mana pool, spell crit, Holy Guidance SP) — pally gems Int where
  priests gem pure SP.
- Haste helps the FoL machine gun and lowers the hardcast exposure window (a shorter
  Holy Light is a smaller kick target — directly relevant to §10.1 window math).
- MP5 is deliberately last: Illumination + Divine Plea + Replenishment carry mana.
- Weapon/shield; healing mace + resilience shield. Keep a spare non-forbearance
  defensive on-use trinket (Human).

On AzerothCore the bots gear from templates — mirror the Wrathful healer set with the
two-piece/four-piece PvP set bonuses and the above gem bias.

---

## 4. Toolkit reference (arena annotations)

Numbers below are 3.3.5a talented values; **the implementation must read exact ranks,
ranges, costs and cooldowns from the core's spell data, not from this table** (see
Appendix). Annotations are what matters.

### Heals

| Spell | Cast | CD | Notes |
|---|---|---|---|
| Holy Shock | Instant | 5 s (glyphed) | 20 yd. The pillar of the kit: heal *or* damage. Crit → Infusion of Light proc (next HL 1 s faster) + Illumination refund. Never available for lockout. Also our only ranged snipe on an enemy at execute range. |
| Flash of Light | 1.5 s | — | Cheap filler. On a Sacred Shield target, FoL also leaves a **12 s HoT for 100% of the heal** — this makes FoL-on-the-trained-partner dramatically better than its tooltip; keep Sacred Shield rolling to unlock it. |
| Holy Light | 2.5 s (1.5 s with Infusion) | — | The big one. Expensive; mana-war-losing if spammed. Reserved for real damage windows, ideally Infusion-hastened and/or Divine Favor-guaranteed crits. |
| Lay on Hands | Instant | 15 min (glyphed) | Full-health heal. Puts **Forbearance on the target**. On the partner: free, game-saving (unless partner is a paladin). On self: burns our own Forbearance slot — only after Divine Shield is already spent/unavailable this fight. |
| Beacon of Light | Instant (GCD) | — | 60 s buff. All our heals on *others* are copied to the beacon target. Standard state: **Beacon on self, heal the partner** — every partner heal auto-heals us. Flip beacon to the partner only when *we* are the one being trained and self-healing (then self-heals copy to them). |
| Sacred Shield | Instant (GCD) | — | One target at a time. Absorb proc every 6 s; with Divine Guardian +20% absorb, doubled duration. Default home: whoever is being trained. Unlocks the FoL HoT. Refresh proactively, not reactively. |

### Defensives / Hands

| Spell | CD | Notes |
|---|---|---|
| Divine Shield | 5 min | 12 s full immunity; removes existing debuffs incl. Polymorph/fears/DoTs. Applies **Forbearance (2 min)**. **Removable by priest Mass Dispel and warrior Shattering Throw** — the bot must know whether those are live before valuing bubble as a guaranteed 12 s (§10.3). Mutual 30 s lockout with Avenging Wrath. Can heal freely while bubbled; bubble+Divine Plea is the canonical mana reset. |
| Hand of Protection | 3 min (talented) | Physical immunity 10 s; strips bleeds/physical debuffs; target cannot attack or use physical abilities. Applies Forbearance to target. On *self*: answer to warrior/rogue trains when bubble is down (they must swap or wait). On the *partner*: only when partner is the kill target of a physical team **and** partner's own defensives are gone — remember it turns a warrior partner's damage off, so on-partner BoP is a healer-emergency tool, not a value trade. |
| Hand of Freedom | 25 s | 10 s (+4 talented) snare/root immunity + removal. The single most-cast utility in melee matchups. Dispellable — Sacred Cleansing's 30% dispel resist after a Cleanse partially protects it. |
| Hand of Sacrifice | 2 min | Transfers 30% of partner's damage to us, capped. Use to blunt enemy cooldown windows on the partner while we still have the health pool to eat it; cancel-aura if we drop below our own safety band. |
| Hand of Salvation | 1 min | With glyph, **self-cast = −20% damage taken 10 s**. Rotational mitigation while trained; use early and often, it is nearly free. |
| Divine Sacrifice (+Guardian) | 2 min | Party −20% damage for 10 s, 30% redirected to us. The team-wide answer to enemy offensive cooldowns (wings, Unholy Frenzy, Bladestorm). Cancel-aura threshold: our health < ~40% and redirect incoming. |
| Divine Protection | — | Not available (Prot-tree depth not taken in this build — do not reference it). |
| Aura Mastery | 2 min | 6 s: with Concentration Aura, party immune to **interrupts and silences**; with a resistance aura, doubles its effect. The license to hardcast into live kickers. Also pre-pop with Shadow Resistance Aura swapped in vs an incoming fear-chain read (advanced; costs Conc uptime — see §6.3). |
| Every Man for Himself / PvP trinket | 2 min | Break priority logic in §6.4. |

### Offense / control / utility

| Spell | CD | Notes |
|---|---|---|
| Hammer of Justice | 40 s | 6 s stun, 15 yd glyphed. Shares **Controlled Stun DR** with Kidney Shot, Cheap Shot, Charge/Intercept, Gnaw, Bash. Never overlap with partner stuns on a fresh-DR target unless intentionally extending a kill window (§8.1 script). |
| Turn Evil | 1.5 s cast (instant glyphed) | Fear, **undead & demon targets only**: DK ghoul & gargoyle, warlock pets, DKs under Lichborne (rare, but a Lichborne'd DK is fearable — perfect-info bot should exploit this instantly). Shares Fear DR. |
| Cleanse | Instant | Removes 1 magic + 1 poison + 1 disease. The kit's hidden co-star; full doctrine in §7. |
| Judgement of Light/Wisdom/Justice | 8 s | 10 yd (40 yd with Enlightened Judgements). **Justice**: target cannot exceed 100% movement speed (kills sprint/travel-form kiting). **Wisdom**: mana battery for mana-using partners. **Light**: heal-per-hit for melee partners. Policy in §8.3. |
| Hammer of Wrath | 6 s | Execute (<20% target HP), 30 yd, instant. Low damage but free pressure while the kill window is on and healing is not needed. |
| Avenging Wrath | ~3 min | +20% healing (and damage) 20 s. **Locks Divine Shield for 30 s (mutual)** — never pop wings when the state model says a bubble-forcing window is inside 30 s. Wings is our "sustain through their cooldowns" button, used when we can *predict* we'll out-heal the window without needing bubble. |
| Divine Favor | 2 min | Next HS/HL/FoL is a guaranteed crit. Macro-pair with Holy Shock (instant big heal + guaranteed Infusion proc + Illumination refund) or with a clutch Holy Light. |
| Divine Illumination | 3 min | 15 s of half-cost spells. A mana-war cooldown: pop during forced high-throughput windows so the burst costs half. |
| Divine Plea | 1 min | +25% total mana over 15 s, **−50% healing while active**. Only during: (a) bubble, (b) enemy CC'd/reset lulls, (c) behind pillar with partner safe. Cancel-aura instantly if a burst starts. |
| Blessings | — | One per target. Default: **Kings on both** (stamina is king vs burst). Self **Wisdom** instead in mana wars (mirror healer matchups). |
| Auras | — | **Concentration Aura is the default and near-permanent** (pushback immunity, −30% party silence/interrupt duration, Aura Mastery synergy). Shadow Resistance Aura is a *momentary swap* paired with Aura Mastery vs a read fear-cast, then swap back. |
| Seal | — | Seal of Light (self-sustain from any melee we do) or Seal of Wisdom (mana per swing). We rarely melee; set Wisdom and forget, judge per §8.3. |

---

## 5. The healing engine

### 5.1 Heal selection priority (per-think)

Assume perfect knowledge of incoming damage (enemy swing timers, cast-in-flight, DoT
ticks) — so heal *pre-emptively against predicted health*, not reactively against the
current bar. Predicted-HP at heal-land-time is the input, exactly like the death-clock
TTD machinery the team brain already runs.

1. **Emergency band (target predicted <35% at land time):** Divine Favor + Holy Shock
   (instant, guaranteed crit), then Infusion-hastened Holy Light if the kick ledger
   (§10.1) permits a 1.5 s cast; else FoL chain. If no cast is landable in time →
   escalate to the defensive ladder (§6), not to a doomed hardcast.
2. **Sacred Shield upkeep:** if the trained target's Sacred Shield has <6 s remaining
   (or is missing), refresh it *before* filler heals. It is mitigation + the FoL-HoT
   enabler; proactive refresh beats one extra FoL almost always.
3. **Stabilization band (50–85%):** Flash of Light on the Sacred Shield target
   (heal + 12 s HoT). Weave Holy Shock on cooldown *only if* crit-fishing is
   mana-positive (Illumination) or the HoT+FoL stream is falling behind.
4. **Topped band (>85%):** stop casting. Do not overheal on principle: every idle
   global goes to §8 (judgement upkeep, Hammer of Wrath, HoJ scripting) or §5.3 (mana),
   or to movement (repositioning is a *spend* of free globals — the movement layer gets
   priority when the position score is poor).
5. **Beacon bookkeeping:** Beacon on self whenever the partner is the trained target
   (their heals splash to us). Flip to partner when *we* are trained and self-casting.
   Never let beacon expire during active pressure; refresh in lulls.

### 5.2 Infusion / Favor burst answer

The paladin's answer to "enemy offensive cooldowns just started on my partner":

```
Sacred Shield (if not rolling) → Divine Favor + Holy Shock (crit guaranteed)
→ Infusion of Light proc → 1.5s Holy Light(s) [+ Divine Illumination if 2+ HLs needed]
→ FoL/HoT stream once stabilized
[Avenging Wrath layered on top IFF bubble is not projected to be needed within 30 s]
```

This line out-heals nearly any non-CC'd burst window in the game. The enemy's real
counterplay is CC on us — which is why the defensive ladder (§6) and positioning
(§9) exist. **The bot should treat "can I be CC'd right now?" as the gating question
before committing cooldowns to the heal plan, not after.**

### 5.3 The mana war

Mana is the win condition in healer-mirror games and the loss condition if ignored.

- **Illumination fishing:** at equal urgency prefer the higher-crit line (HS, and HL
  over FoL at high Sanctified Light crit) when mana is the constraint — refunds compound.
- **Divine Plea windows:** every enemy CC/reset/pillar-stall lull with partner >80% is a
  Plea window. Perfect-info bots should achieve near-100% Plea usage efficiency
  (humans forget it; the bot must not). Cancel-aura on burst start.
- **Divine Illumination:** pop when a *forced* high-throughput window is starting
  (enemy cooldowns inbound and we must spam) — halving the cost of the expensive
  window is worth more than halving filler.
- **Bubble-Plea:** when Divine Shield is cast for survival anyway, always run Plea
  inside it (healing penalty is irrelevant while immune, unless partner is also dying —
  judge by partner TTD).
- **Mana-state broadcasting:** our mana % is a strategic input for the team brain —
  below ~30% without Plea/Illumination available, the team should shift to a
  CC-and-stall posture, not a race posture.

---

## 6. The survival stack (defensive ladder)

Ordered, threshold-driven. "TTD" = the perception layer's projected time-to-death from
current connected threats, as used elsewhere in the module.

### 6.1 Standing mitigation (always-on discipline)

- Sacred Shield on whoever is trained (including self).
- Glyphed self-Salvation on cooldown *whenever we are the kill target* (−20% taken,
  ~1 min cadence; it is nearly free — human glads ride this, the bot should too).
- Freedom on cooldown against snare-dependent melee **when actually snared and needing
  to move** — not on cooldown blindly; a dispelled/wasted Freedom vs a purge-capable
  team (shaman) is a real loss. Vs no-dispel teams: liberal use.

### 6.2 Escalation ladder (self as kill target)

| Trigger | Action |
|---|---|
| Trained, mobile, healthy | Position play only (§9) + standing mitigation. |
| TTD < ~8 s or hard-stuck in melee | Hand of Sacrifice is *not* self-castable; use self-Salv, Sacred Shield self, HoJ the biggest damage-dealer (if DR-clean), demand partner peel via team brain. |
| TTD < ~5 s, stun incoming or landed | Trinket/EMFH per §6.4 matrix, or eat it if bubble is the plan. |
| TTD < ~4 s, no peel available | **Divine Shield.** Then: Plea, full-value healing from inside, reposition to pillar for bubble-end. |
| Bubble down (this fight), physical train | **BoP self.** (Forbearance-aware: only if bubble already used/unavailable — never BoP self while bubble is still a live option and needed, BoP burns the shared Forbearance slot for 2 min.) |
| Bubble + BoP spent, <20% | **Lay on Hands self** (accepts Forbearance — by now it's already applied anyway if <2 min since bubble; recompute, don't assume). |

### 6.3 Partner defense ladder

| Trigger | Action |
|---|---|
| Enemy offensive cooldowns detected starting on partner | **Divine Sacrifice** (party −20%) immediately — this is its designed moment. Cancel-aura if our own health enters danger. |
| Partner TTD < ~6 s despite healing | Hand of Sacrifice (+30% of their damage to us) layered on the heal plan of §5.2. |
| Partner stunned into a kill attempt | HoJ the damage source (DR-permitting) — a stunned attacker deals zero; this outvalues one heal cast. |
| Partner TTD < ~3 s, our heals locked/CC'd | BoP partner (physical damage only, and only if turning off their offense is acceptable) or LoH partner (magic damage too; no cost to *our* Forbearance). |
| Kick pressure preventing the needed hardcast | **Aura Mastery**, then hardcast freely for 6 s. |

### 6.4 Trinket / EMFH matrix

Perfect information changes trinket logic from guessing to arithmetic:

- **Break immediately:** any stun/fear during which projected damage kills us or the
  partner before it ends, when no cheaper break (bubble removing the CC as a side
  effect, partner peel) is available.
- **Sit it:** CC with no lethal follow-up in the projection — DR is being burned for
  free; eat it and bank the trinket. This is where injected insight beats humans:
  the bot *knows* the enemy burst cooldowns are down.
- **Pre-empt:** never stand trinket-down + bubble-down inside enemy CC range when the
  enemy still holds their kill-window CC (e.g., don't contest mid vs RMP-style setups
  without an escape valve — positioning must reflect cooldown state, a direct input to
  the movement layer's risk pricing).
- Fear-class CC on *self*: remember bubble breaks it (removes debuffs). Bubble-as-
  trinket is often the better trade in the late game when trinket must be banked for
  the scripted enemy kill window.

---

## 7. Dispel doctrine (Cleanse)

Cleanse removes 1 magic + 1 poison + 1 disease per cast, instantly, cheaply. With
perfect aura visibility, the bot runs a strict-priority dispel queue evaluated every
think, sub-globalized only by the GCD:

**Priority 1 — partner-saving magic CC (dispel within one GCD of application):**
Polymorph, Psychic Scream/Fear/Howl of Terror (fear is magic — cleansable off the
*partner*, never off self while feared), Frost Nova / roots on a partner who must move,
Hex... — a healer-partner CC broken in <300 ms deletes entire comps' win conditions
(mage sheep-based comps in particular). This reflex is the single biggest
perfect-information edge the class has.

**Priority 2 — kill-enabling debuffs on the trained target:** Hammer of Justice is not
dispellable, but: Hunter's Mark is magic? (no — not worth modeling), Viper/Serpent
Sting (poison), Crippling Poison (poison) on a partner trying to disengage, Frostbolt
slow (magic), Hamstring is **physical — not cleansable, that's what Freedom is for**.

**Priority 3 — mana/pressure DoTs:** DK diseases (disease — but see caveats), warlock
Corruption/UA (see caveats), SW:P etc. Only in idle globals.

**Caveats the bot must hard-code:**

- **Unstable Affliction: never Cleanse a stack containing UA** (silence + damage
  backlash on the dispeller). Wotlk dispel resolution can hit UA; with perfect aura
  data, refuse magic-dispels on any friendly target carrying UA unless the cleansed
  effect classes (poison/disease) are the ones needed, and accept that the magic slot
  may gamble. Simplest safe rule: UA present → cleanse only for Priority-1 CC where
  eating the backlash still wins (e.g., partner sheep with kill window on us).
- **Lifebloom-style beneficial-steal:** n/a (no offensive dispel).
- **Sacred Cleansing rider:** every Cleanse gives the target +30% dispel resistance
  for 10 s — so an *otherwise-pointless* Cleanse on the partner right before an
  expected purge window (shaman) is a legal defensive play for their Freedom/blessings.
- **Vampiric Touch:** dispelling VT triggers no backlash in 3.3.5 (that's TBC-era
  mana-burst — confirm against core); treat as normal Priority-3.
- **DR note:** dispelling CC does not consume or reset its DR timer; the DR ledger
  (§11) keeps its own clock.

---

## 8. Offense and control

### 8.1 Hammer of Justice scripting

One stun, 40 s cadence, Controlled-Stun DR shared with everything the partner likely
brings (Charge, Kidney, Gnaw…). HoJ is never a reflex — it is always cast against one
of these named purposes, coordinated through the team brain:

1. **Kill-window extension:** partner's stun is *ending* on the kill target with target
   sub-~30%: HoJ *at DR-half* is acceptable (3 s) as a finisher extension; HoJ on
   fresh DR (6 s) is better scripted as the *opening* stun with partner burst loaded.
2. **Cross-CC on the enemy healer** while partner bursts the other target — the classic
   use. Requires the healer's trinket state (known!) — HoJ into trinket-down healer at
   kill-window time is the game-winning line; HoJ into trinket-up healer just trades.
3. **Peel:** stun the enemy whose damage dominates our/partner's TTD projection.
4. **Interrupt-by-stun:** vs a big enemy hardcast (fear, sheep, heal) when the stun is
   otherwise unassigned and DR-clean.

Never HoJ a target under active stun DR to <50% value except purpose 1.

### 8.2 Turn Evil

Vs DK: fear the ghoul on cooldown during their burst (Unholy Frenzy/gargoyle windows —
fear the **gargoyle** too, it's undead); this amputates unholy damage. Vs warlock:
felhunter feared = no Spell Lock, no Devour — a free hardcast license (the kick ledger
should mark Spell Lock unavailable while its owner is feared). Glyphed (instant) in
these matchups. Shares Fear DR — coordinate with any partner fears.

### 8.3 Judgement policy

Judge every ~10 s when a free global exists (it is off-GCD? No — it costs a global;
price it as filler below heal needs but above idle):

- Mana-using partner (hunter, ret, enh, ele, priest…): **Judgement of Wisdom** on the
  most-hit enemy.
- Pure melee partner (warrior, rogue, DK): **Judgement of Light** on their target
  (heal-per-hit is real sustain for a warrior in Blade Flurry-less 2s… and free healing
  we don't cast).
- Kiter alive (frost mage, hunter disengaging, druid travel): **Judgement of Justice** —
  speed-capped at 100%, no sprint benefit. With Enlightened Judgements this is a 40 yd
  tag the bot can keep at 100% uptime, which humans never do.

### 8.4 Damage weaving

Holy Shock (offensive) and Hammer of Wrath (<20%) only when: no heal needed within the
next ~2 globals, position score is healthy, and mana > ~60% (offense is a luxury good in
the attrition ledger). Exception: enemy at execute range with kill window live — then
HS+HoW is real closing damage and jumps the queue.

---

## 9. Positioning doctrine

This class is the movement layer's most demanding customer. The standing rules:

- **Home position:** pillar-adjacent, holding LoS to the partner and *broken or
  breakable* LoS to enemy casters/kickers — exactly the shadow-follower / dark-from-
  both-eyes servo already built. The paladin has 40 yd heals but a 20 yd Holy Shock and
  15 yd HoJ: the position scorer should value the 20 yd band to the partner (full kit)
  over the 40 yd band (hardcasts only — which the kick ledger may forbid anyway).
- **Never both-in-the-open:** if partner fights in the open, we hug cover; the enemy
  should never have simultaneous free LoS to both of us.
- **Kick-range awareness:** an enemy melee with a live interrupt *in range of us* is a
  standing threat that upgrades every hardcast to forbidden (§10.1). Position to make
  their kick a *travel decision*, spending their uptime on the kill target.
- **CC-range awareness by cooldown state:** with trinket+bubble live we may contest
  space aggressively; with both down we play maximum range/LoS-denial. Position
  aggressiveness is a *function of our defensive inventory* — feed it to the movement
  scorer as a risk multiplier.
- **Bubble repositioning:** every Divine Shield includes a movement plan: Plea + walk to
  the best post-bubble position (pillar hinge), never stand still and heal in the open
  spending the immunity where we'll be trained again at second 13.
- **Drinking:** n/a in arena; ignore.

---

## 10. Perfect-information overlays

Where the bot is licensed to exceed human play.

### 10.1 The kick ledger

Track per enemy: interrupt spell, cooldown remaining, range-to-us, and (for pets)
pet-alive/feared state. Examples: Pummel/Kick 10 s, Mind Freeze 8 s, Wind Shear 6 s,
Counterspell 24 s, Spell Lock 24 s, Silencing Shot 20 s, Strangulate 2 min, Arcane
Torrent, Gnaw-as-interrupt. (Exact values from core spell data.)

**Rule: a hardcast (FoL 1.5 s, HL 2.5/1.5 s, Turn Evil unglyphed) is legal iff no
enemy interrupt can connect within the cast window**, where "connect" includes their
travel/leap options (Charge, Shadowstep, Killing Spree) — reuse the closer-window
machinery from the hide-nearest work (UnitTrack.closerReady) pointed at ourselves.
When all hardcasts are illegal: instants only, or Aura Mastery to buy a 6 s legal
window, or move to break kicker LoS/range first.

Fake-casting — the human art of baiting kicks with cancelled casts — becomes a
*deliberate option* here: with an enemy known to reflex-kick (their bot or a human), a
cancelled FoL at their reaction latency draws the 10 s cooldown for free. Implement as:
if the desired heal is illegal due to one live kick, and health margins allow ~1 s of
theater, start-and-cancel, then hardcast through the burned cooldown.

### 10.2 The DR ledger

Full DR bookkeeping for both sides (18 s window, 100/50/25/immune):

- Never spend HoJ/Turn Evil into <50% value except the §8.1 finisher case.
- Announce our own DR states to the team brain (partner Charge-stun vs our HoJ share
  Controlled Stun — sequencing them 100%→50% inside one window is *sometimes* right for
  a kill script, alternating windows is right for control).
- Track *our* fear/stun DR to price incoming CC: standing "DR-hot" is safer than
  DR-cold; the movement layer's risk term should know the difference.

### 10.3 The enemy inventory book

Per enemy: trinket cd, major defensives (Icebound, Barkskin, Pain Suppression, SLT…),
offensive cooldowns, **Mass Dispel / Shattering Throw availability** (they re-price our
bubble from "guaranteed 12 s" to "possibly 0.5 s"), healer mana. Decisions gated on
this book: HoJ target choice (§8.1), wings-vs-bubble arbitration (30 s mutual lock),
kill-window declarations to the team brain, Divine Plea windows (their burst is down =
lull is *provable*, not guessed).

### 10.4 Cast-event reflexes

Sub-GCD reactions with perfect event data:

- Partner CC lands → Cleanse queue (§7) same-tick if legal.
- Enemy big-cast started on us (fear/sheep/Strangulate-follow) → option tree: LoS-step
  (movement layer), stun the caster (if assigned), Aura Mastery (silence class), bubble
  (if it's the scripted kill attempt).
- Enemy pet summoned/re-summoned (DK ghoul) → refresh Turn Evil plan.
- Enemy Forbearance-class or immunity used → log and start its 2 min clock (kill
  scripts key off "bubble down" states of enemy paladins — mirror knowledge).

---

## 11. DR and CC quick tables (3.3.5)

**Controlled Stun** (shared): Hammer of Justice, Kidney Shot, Cheap Shot, Charge,
Intercept, Gnaw, Bash, Shockwave, Deep Freeze, War Stomp.
**Fear**: Fear, Howl of Terror, Psychic Scream, Intimidating Shout, **Turn Evil**.
**Incapacitate**: Polymorph, Sap, Gouge, Freezing Trap, Repentance, Hungering Cold.
**Disorient/blind**: Blind, Cyclone (shares with Blind in 3.3.5 — verify against core's
DR groups; the module should read `DiminishingGroup` from core, not this list).
**Silence**: Silencing Shot, Strangulate, Garrote-silence, Arcane Torrent, Spell Lock.
**Root**: Frost Nova, Entangling Roots, pet novas.

Paladin-relevant escape notes: bubble clears everything; EMFH/trinket clears one;
fears on us are magic but *we cannot self-cleanse while feared*; stuns forbid all
casting including bubble — **bubble must be cast before the stun lands** when the
script predicts a stun-kill (the perception layer's job: if predicted incoming
stun + damage > our TTD tolerance and trinket is committed elsewhere, bubble
*pre-emptively at window-open, not at low health*). This "bubble on the window, not
on the health bar" rule is a signature of gladiator paladins.

---

## 12. Optimal 2v2 compositions and synergies

Holy Paladin 2v2 tier summary for 3.3.5 (era consensus): **Arms Warrior/HPal is the
flagship S-tier comp**; Unholy DK/HPal close behind; MM Hunter/HPal and Ret/HPal
strong. HPal is broadly viable with any sustained-damage partner; it is weakest with
burst-window partners who need CC chains the paladin cannot provide (mage, rogue —
those want a priest).

### 12.1 Arms Warrior + Holy Paladin (flagship — the comp this module fields)

The canonical WotLK 2v2 comp and the strongest in the bracket. Identity: unkillable
healer + unpeelable sustained damage + Mortal Strike.

**Why it works (synergy inventory):**

- **MS + attrition:** warrior pressure is constant, not cooldown-gated. The paladin's
  win condition (outlast) matches perfectly: MS halves enemy healing while our
  attrition engine out-lasts theirs.
- **Freedom on the warrior** deletes the warrior's classic weakness (kiting/snares).
  Freedom uptime on the warrior during his connect attempts is the single
  highest-value global the paladin casts in this comp. Toughness+Freedom makes our
  warrior stickier than any enemy expects.
- **The warrior is CC-resistant on our behalf:** Berserker Rage eats fear attempts,
  Spell Reflection returns sheep/fear/HoJ, letting the paladin skip cleanses.
  Conversely **Cleanse deletes the enemy's anti-warrior magic** (Frost Nova, slows,
  sheep on warrior is rare but instantly cleansed).
- **Judgement of Light** on the kill target = passive warrior sustain; with enemy
  mana-users, Wisdom on their melee instead is usually worse — default Light.
- **Cooldown lattice:** enemy burst answered by Divine Sacrifice/Guardian + Sacred
  Shield + self/partner-Salv layers; warrior's own Shield Wall-less kit (Arms) means
  *we* are his defensive — budget Sac/BoP/LoH primarily for him.
- **Shattering Throw (their warrior) awareness:** in mirror-ish matchups the enemy
  warrior can strip our bubble — inventory book (§10.3) must gate bubble-reliance.
- **Blessings:** Kings both. Might over Kings on the warrior only vs teams with zero
  burst threat to him (rare; default Kings).

**Game plan by enemy archetype:**

- **vs enemy healer/dps (mirror-like):** warrior camps the enemy healer (MS uptime),
  paladin cross-CCs with HoJ *only at trinket-down windows*, JoJ tags kiters, mana war
  discipline (§5.3). These games go long; attrition ledger decides. Position for
  free-cast windows; never gift kicks.
- **vs double DPS (the danger case):** double DPS beats this comp by killing the
  paladin in cooldown-stacked windows. Doctrine: pre-declare the *survival script*
  (which window eats Sac, which eats bubble, which eats BoP, where trinket is spent),
  play maximum LoS-denial with cooldowns down, and let the warrior *ignore defense of
  us only when his kill is faster* — usually he peels-by-killing. The paladin opens
  Sacred Shield self + beacon self and plays the pillar servo hard from gate.
- **vs caster cleave (SP/ele, mage/lock):** Conc Aura + party −30% silence duration is
  our contribution; warrior Spell Reflect and Zerker Rage do the CC work. Paladin
  hugs pillars, cleanses partner-CC, and keeps the warrior freedom'd into casters.
  Aura Mastery is scripted against their scripted silence-kill window (they *will*
  Strangulate/CS the paladin at wings-time — the book knows when).
- **vs RLS/rogue teams:** BoP answers Kidney-kill scripts (self or warrior); bubble
  held for the double-CC window; warrior sits the rogue's partner (rogues survive
  warriors too well via Evasion — usually kill the *other* one).

**Openers:** warrior charges his assigned target; paladin pre-casts Sacred Shield on
warrior at gates (it survives the walk), beacon self, position at first pillar hinge.
No cooldowns in openers — this comp wins minutes 2–8, not second 10.

### 12.2 Unholy DK + Holy Paladin

S-tier through most of WotLK. Identity: rot pressure + anti-caster toolkit + two
health-bar-blurring defensives.

**Synergies:**

- DK brings what the paladin lacks: **ranged CC pressure** (Strangulate on the enemy
  healer = our HoJ finally gets a partner for real cross-CC scripts; Gnaw shares stun
  DR with HoJ — the DR ledger sequences them, never stacks accidentally).
- **Anti-caster umbrella:** AMS/AMZ eat the magic CC that usually ruins paladins;
  Lichborne makes the DK fear-immune (and — mirror warning — *fearable by enemy
  paladins' Turn Evil*; ours exploits the same vs enemy DKs).
- **Death Grip is a peel for us:** grip the melee off the paladin into DnD/slows.
  The team brain should treat "paladin trained + grip ready" as a standing peel play.
- **Diseases + Pure of Heart mirror-note:** enemy cleansers halve our rot — vs
  priest/paladin healers the DK re-applies; our own judgement uptime (Wisdom — DK uses
  runic, so **Light**... DK doesn't heal from JoL meaningfully? He does — melee swings
  heal; JoL default) stays Light.
- Paladin frees the DK to play *offensive* AMS (eating enemy healer's CC attempts on
  him rather than saving it defensively).

**Plan:** rot both enemies (dual disease pressure makes enemy dispels expensive),
Strangulate+HoJ cross-CC at trinket-down windows, gargoyle/ghoul windows covered by
Divine Sacrifice when reflected at us. Weakness: low burst — vs turtle comps (mirror
paladins) games go very long; mana discipline and JoW on any enemy mana user matter.

### 12.3 MM Hunter + Holy Paladin

The turtle-kite comp; strong vs melee cleaves, awkward vs some caster teams.

**Synergies:**

- Hunter kites; paladin makes kiting *unfair*: **Freedom on the hunter** vs snares,
  **JoJ on the chasing melee** (speed-capped chasers never reconnect), Cleanse on
  Crippling/frost slows. A perfect-info paladin sustains near-100% JoJ uptime on the
  chaser — this alone wins the melee matchups.
- **Wisdom judgement** finally shines (hunter mana), plus Blessing of Wisdom self and
  Kings hunter (or Wisdom hunter in viper-less long games — hunter prefers Kings vs
  train risk; default Kings, Wisdom-judge).
- Hunter provides the CC the paladin lacks: Silencing Shot + Scatter→Freezing Trap on
  the enemy healer gives our HoJ a chain to join (Scatter is Incapacitate-DR? no —
  Scatter shares with... verify: Scatter Shot is Disorient-class; Trap is
  Incapacitate — either way none share with HoJ's stun DR: clean three-part chains).
- Roar of Sacrifice (pet, if specced Cunning… typically BM/MM pet choices vary) — if
  available, it's a crit-immunity for the paladin during trains; team brain should
  request it.

**Plan:** hunter opens max-range pressure on the softer target; paladin plays
mid-position (20 yd band to hunter is impossible while he kites — accept 40 yd band
and instant-only support during his sprints, pre-position at the *next* pillar, not
the current one). Vs melee cleave this comp near-hard-counters. Vs mage/x, the mage
out-ranges and out-CCs — cleanse-reflex on sheep (hunter is the sheep target) is the
whole matchup.

### 12.4 Ret Paladin + Holy Paladin (double paladin)

Meme-adjacent but genuinely strong in 3.3.5. Identity: two health bars the enemy must
quadruple-kill (4 bubbles/BoPs between us), one huge scripted burst.

- **Double Forbearance chess:** stagger immunities — never both bubble in the same
  window; the enemy must solve four immunity layers plus two LoH.
- **Ret's burst is our kill window author:** wings+HoJ (his) with our HoJ held for the
  DR-second window; our Divine Favor Holy Shock can even *snipe-execute* with his HoW.
- Both share one school — enemy kickers get *two* juicy targets though; play far apart
  so one kicker can't service both.
- **Freedom + JoJ** keep ret connected, same as the warrior comp.
- Weakness: mana (ret is thirsty — JoW his target always) and sustained-MS matchups
  (warrior comps) where ret's burst is healed between windows. Vs those, play for
  Repentance (his) + HoJ cross-CC kill scripts on the healer at trinket-down.

### 12.5 What beats us (loss-condition awareness for all comps)

The team brain should recognize these and switch to the documented postures:

- **Shadowplay-style (SP + rogue/lock):** dot pressure ignores LoS, Mass Dispel (priest
  partner variants) deletes bubble, fear chains hit both of us. Posture: aggressive
  cleanse economy on dots is a *trap* (UA/VT costs); instead race their healerless
  variants or hard-turtle vs SP/healer. Turn Evil the felhunter on cooldown.
- **Mage comps:** sheep-on-partner is answered by cleanse-reflex (<300 ms); sheep on
  *us* is answered by pre-positioning (never in sheep LoS with trinket+bubble down).
  Deep Freeze shares stun DR — the DR ledger prices their setup windows.
- **Drain/turtle mirrors (other HPal comps):** pure mana war — every §5.3 rule is the
  matchup. First healer OOM loses; the bot's perfect Plea/Illumination efficiency is
  the designed edge.

---

## 13. Appendix — numbers to verify against core

This guide intentionally defers exact magnitudes to the running core (spell ranks,
coefficients, ranges, cooldowns, DR group assignments, PvP duration caps). At
implementation time, resolve from `Spell.dbc`/`SpellMgr` (field order per
`DBCStructure.h`, as done for the casting layer):

- All cooldowns/durations quoted above (HoJ 40 s, AM 2 min, DivSac numbers, Sacred
  Shield proc ICD and Divine Guardian riders, Avenging Wrath cd, forbearance 2 min,
  bubble↔wings 30 s mutual lock).
- DR group membership (notably Cyclone/Blind, Scatter Shot, Deep Freeze).
- Dispel type tags for hunter stings, VT backlash presence in 3.3.5.
- Enlightened Judgements range arithmetic and JoJ's exact speed-cap behaviour vs
  sprint-class effects.
- Glyph of Salvation / Guardian's Favor exact values.

Anything in the decision logic that keys on a *threshold* (TTD bands, mana bands,
DR half-life) should come from config, consistent with the module's existing
tuning-knob style.
