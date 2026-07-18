# WotLK Marksmanship Hunter — Gladiator-Level Arena Guide (3.3.5a)

Audience: the ArenaBrain bot. This document describes how the best human hunters played
3.3.5 arena, then extends every section with **perfect-information directives** — the plays
that become available when the pilot has instant, injected knowledge of the true game state
(enemy cooldowns, cast events, DR timers, mana values, positions and velocities) that no
human could track exactly.

The hunter is the game's premier *geometry* class. Every other ranged class degrades
gracefully when a melee reaches them; the hunter has a hard discontinuity at 5 yards where
the entire ranged kit switches off. Gladiator hunter play is therefore a continuous
range-management problem punctuated by scripted CC chains — which makes the class an almost
perfect match for ArenaBrain's positional machinery. The kite plan *is* the rotation.

---

## 1. Class identity and win conditions

A 3.3.5 arena hunter is four bots in one body, in priority order:

1. **Range bot.** Hold the band between 6 and 41 yards — outside melee, inside shot range —
   at all times. Inside 5 yards the hunter cannot fire a single ranged ability; at 36–41
   yards (Hawk Eye) the hunter outranges *every* enemy CC and most enemy damage. Every other
   job depends on this one.
2. **MS bot.** Aimed Shot's 50% healing debuff on the kill target at near-100% uptime. Like
   the warrior's Mortal Strike, matches are lost to debuff gaps more than to damage gaps —
   but the hunter applies it instantly, from range, on an 8s (glyphed) cooldown.
3. **CC-chain bot.** Scatter Shot, Freezing Trap, Silencing Shot, Concussive Shot, pet Web,
   Entrapment roots, and a ranged Disarm (Chimera on Scorpid Sting) sit in *seven mostly
   independent DR categories*. No class can stack as many non-diminishing control effects.
   The gladiator hunter scripts these into 15–25 second windows during which one enemy plays
   the game and the other watches.
4. **Drain bot.** Viper Sting is the only DPS-side mana drain left in 3.3.5 that scales.
   Against healer teams the hunter can convert a stalemate into a won mana war while giving
   up nothing (Chimera Shot refunds 60% of the drained mana to the hunter).

**Win condition, distilled:** either convert a scripted CC chain on the healer into a
20-second focus window where Aimed + Chimera + Kill Shot delete the DPS (double-DPS comps),
or win the long game — never let a melee stick, keep Aimed rolling, and Viper the enemy
healer dry (healer comps).

**Loss conditions to defend against:** a melee glued inside 5 yards (the kit turns off),
a Warlock team (dots break every trap, the felhunter out-drains Viper, and pressure never
stops), and spending Deterrence/Disengage *reactively* after the burst has already landed
instead of *predictively* before it.

---

## 2. Talent build — 0/58/13 Marksmanship

Beast Mastery (53/18/0) was the Season 5 FOTM and was nerfed into the ground; Survival is a
PvE spec with a niche trap-heavy variant. On 3.3.5a **Marksmanship is the spec** — every
gladiator hunter of Seasons 6–8 played some variation of MM with Scatter Shot. The default
recommended here is **0/58/13** (full MM plus the Survival control/utility layer). The
alternative **7/57/7** glass-cannon build (no Scatter Shot) trades the scatter→trap engine
for ~3% more damage and is strictly worse for arena; ignore it.

### Marksmanship (58)

| Talent | Points | Why |
|---|---|---|
| Lethal Shots | 5/5 | +5% ranged crit. |
| Careful Aim | 3/3 | Ranged AP equal to 100% of Intellect — scales the whole kit. |
| Mortal Shots | 5/5 | +30% ranged crit damage. |
| Go for the Throat | 2/2 | Ranged crits give the pet 50 focus — keeps Web/Bite economy alive while the pet is being kited off. |
| Aimed Shot | 1/1 | **The class.** Instant, 8s glyphed CD, 50% healing reduction for 10s. |
| Improved Stings | 3/3 | +30% Serpent Sting damage and +30% Viper Sting drain. Both stings are core. |
| Readiness | 1/1 | **Mandatory.** Resets every hunter cooldown: second trap, second Silencing Shot, second Scatter, second Deterrence, second Disengage. The entire scripted-burst section runs on this button. |
| Concussive Barrage | 2/2 | Auto Shots have a chance to daze 4s. A passive re-kite engine — melee chasing a shooting hunter keep getting dazed for free. |
| Barrage | 3/3 | +12% Multi-Shot and Aimed Shot damage. |
| Combat Experience | 2/2 | +4% Agility and Intellect. |
| Ranged Weapon Specialization | 3/3 | +5% ranged weapon damage. |
| Piercing Shots | 3/3 | Aimed/Steady/Chimera crits bleed 30% of the hit over 8s. Unremovable physical dot: breaks Vanish and restealth attempts, ticks through pillars. |
| Trueshot Aura | 1/1 | +10% AP for the team — a partner buff (worth more in cleave comps). |
| Improved Barrage | 3/3 | +12% crit for Multi-Shot and Aimed Shot. |
| Master Marksman | 5/5 | +10% ranged attack power. |
| Rapid Recuperation | 2/2 | Mana return tied to Rapid Fire / Rapid Killing — fuels the burst windows. |
| Wild Quiver | 3/3 | Autos have a chance to fire a bonus nature-damage shot — bypasses armor. |
| Silencing Shot | 1/1 | **Off the GCD.** Instant ranged 3s silence + interrupt, 20s CD. See §9. |
| Improved Steady Shot | 3/3 | Steady procs: next Aimed/Arcane/Chimera +15% damage, −20% mana. Gate Aimed behind the proc when the kill window allows. |
| Marked for Death | 5/5 | Shots and pet specials hit harder against your Hunter's Mark target. Mark the kill target, always. |
| Chimera Shot | 1/1 | 125% weapon damage + refreshes the active sting + a sting-specific rider (see §7). The kit's Swiss-army 10s button. |
| Flex | 1 | Efficiency or Improved Arcane Shot. |

### Survival (13)

| Talent | Points | Why |
|---|---|---|
| Improved Tracking | 2/5 | +2% damage vs. tracked type (humanoids covers almost every arena target). Filler to open tier 2. |
| Hawk Eye | 3/3 | **+6 yards ranged range → 41y.** The single most bot-relevant talent in the tree: it widens the band where we shoot and nothing shoots back. |
| Surefooted | 3/3 | −30% duration on movement-impairing effects against us. Directly buys kite yards. |
| Survival Tactics | 2/2 | −4% resist chance on traps/Feign Death, and **Disengage cooldown −4s**. |
| Entrapment | 2/3 | Frost/Snake/Immolation/Explosive trap victims have a chance to be rooted 4s. Turns the Frost Trap kite field into a root field. |
| Scatter Shot | 1/1 | **Mandatory.** 4s disorient, 30s CD, own DR track. The trap-setter and the melee-peeler. |

Flex within Survival: some builds take Entrapment 3/3 or shave Surefooted; nothing above
Scatter Shot is negotiable.

---

## 3. Glyphs

**Major (3 slots):**

| Glyph | Status | Effect / reason |
|---|---|---|
| Glyph of Aimed Shot | Mandatory | Aimed CD 10s → 8s. The healing-debuff metronome; also more burst per window. |
| Glyph of Serpent Sting | Mandatory | +6s Serpent duration (15 → 21s). Fewer reapplications, and Chimera's Serpent rider scales with total sting damage. |
| Glyph of Disengage | Default 3rd | Disengage CD −5s (25 → 20 base; 16s with Survival Tactics). The anti-melee glyph — take vs. any comp with a melee. |
| Glyph of Chimera Shot | Alternative 3rd | Chimera CD 10s → 9s. Take into caster/healer mirrors where nobody will ever reach us and Disengage is idle. |
| Glyph of Freezing Trap | Alternative 3rd | Trap victims are 30% slowed for 4s when it breaks — softens trap-break RNG vs. dot teams. |

**Minor:** Glyph of Feign Death (FD CD −5s), Glyph of Mend Pet, Glyph of Scare Beast /
Revive Pet (dead slots — anything).

**Bot note:** as with the warrior guide, the 3rd major is comp-dependent; if loadout
swapping between matches is available: Disengage vs. melee, Chimera vs. wizard/healer.

---

## 4. Race, gear, stats

- **Race:** Human is the gladiator standard (Every Man for Himself frees the trinket slot —
  double trinket, usually Medallion-equivalent freedom plus an on-use AP/Battlemaster's).
  Horde: **Orc** (stun resist + pet damage) or **Undead** (Will of the Forsaken hard-counters
  priest/warlock fear comps). Night Elf Shadowmeld is a sleeper glad pick — it drops the
  hunter from enemy target mid-cast (a free cast-cancel) and allows pre-gate stealth
  positioning. Dwarf Stoneform clears rogue poisons and warrior Rend (trap-break dots).
- **Stat floor before anything else:** 5% hit (164 rating — a resisted Silencing Shot or
  missed Aimed at the kill moment is a lost match), then **~700+ resilience minimum**
  (full Wrathful ~1000+); below that the hunter melts to any opener.
- **Spell penetration 75–130** on blue sockets: Silencing's silence, Serpent/Viper ticks,
  Arcane Shot and Entrapment are all resistible against Mark of the Wild / resistance auras.
  A resisted Viper tick loses the drain race; a resisted Entrapment root loses a kite leg.
- **Offense:** Agility > Armor Penetration > Crit > AP > Haste (haste is the dump stat —
  the kit is instants). Meta: Relentless Earthsiege (+21 Agi / +3% crit damage).
- **Weapon:** highest-DPS ranged weapon available (Wrathful crossbow); melee stat-sticks.
  All damage numbers key off ranged weapon damage — upgrade priority is the gun, always.

---

## 5. The range model

This section is the hunter's equivalent of the warrior's stance machine, and it maps
one-to-one onto the ArenaBrain positional planner. Define bands by distance to the nearest
*live, uncontrolled* enemy:

| Band | Distance | State |
|---|---|---|
| **Dead ring** | 0–5y | No ranged ability fires. Only Raptor Strike / Mongoose Bite / Wing Clip / melee-range traps. This is the losing state; time spent here is the primary audit metric. |
| **Danger band** | 5–8y | Shots work but one enemy step re-enters the dead ring. Never *plant* here; shoot only while moving out. |
| **Working band** | 8–30y | Full kit. Enemy melee gap-closers and enemy CC also work. The default fighting band vs. casters (stay near 30). |
| **Sanctuary band** | 30–41y | Hawk Eye exclusive zone. We shoot; polymorph (30y), fear (20y? 8y — Psychic Scream is PBAoE), Hammer of Justice (10y), death coil (30y), cyclone (20y) do not reach. Vs. many comps the hunter can *live* here. |

Rules the best humans approximated and the bot enforces exactly:

- **Never backpedal.** All range-opening is strafe-run or Disengage. (This is already
  ArenaBrain doctrine from the flee work — it applies doubly here.)
- **The 5y ring is a cliff, not a slope.** Melee uptime vs. a hunter is binary. The planner
  should price the dead ring like standing in fire.
- **Hold 30–41 vs. wizards, 15–25 vs. melee.** Against melee you *want* them walking at you
  through Frost Trap + Concussive juggling (they waste time); against casters you want to
  be beyond their CC reach so every one of their globals is a heal or a walk.
- **Perfect-information directive:** compute the sanctuary band per enemy from their actual
  kit reach and remaining cooldowns (the A15/A17 sight-pricing machinery generalizes: a
  mage whose Blink is down and who is 38y away is *blind and harmless* for ≥4 seconds — that
  is a free-cast window with a known expiry). Publish "safe seconds at current position" to
  the offense scheduler; it decides between Steady spam (cast-locked) and instants-only.

---

## 6. Injected-state channels this guide consumes

Same contract as the frost mage guide. The hunter sections below assume:

- **Enemy cooldown ledger** — gap closers (Charge/Intercept/Shadowstep/Feral Charge/Blink),
  trinkets, defensives (Divine Shield, Ice Block, Cloak of Shadows, Dispersion), interrupts.
- **Cast events** — spell, caster, target, start time, completion time, interruptibility.
- **DR ledger** — per-target per-category residuals and reset timers (§8).
- **Resource values** — exact enemy mana (drives §10, the mana war).
- **Aura tables** — exact remaining duration of Aimed's debuff, stings, enemy shields/HoTs
  (drives the Tranq purge and sting scheduling).
- **Position/velocity** — trap geometry, LoS, band computation.
- **Pet channel** — the pet is driven as a second actor with its own action queue (§7.5).

---

## 7. Toolkit — every button and its rules

### 7.1 Shots (all ranged, all require >5y)

| Button | CD | Rules |
|---|---|---|
| **Auto Shot** | — | Fires while standing *or moving?* No — 3.3.5 autos require standing still for the shot timer to complete; the kite rhythm is stutter-step: move → plant 0.5s → auto+instant → move. The bot's 50ms cadence makes every plant window exact: plant only for the weapon-timer tick, never longer. Concussive Barrage and Wild Quiver proc off autos — autos are not optional filler, they are ~40% of damage and the daze engine. |
| **Aimed Shot** | 8s (glyphed) | Instant. 50% healing debuff 10s. Priority #1 on the kill target: schedule so the debuff never has a gap that overlaps an incoming heal completion (perfect info: we see the heal cast's finish time — reapply Aimed to cover it, don't waste early reapplications when no heal is in flight). |
| **Chimera Shot** | 10s | 125% weapon damage + refreshes the active sting + rider: **Serpent** → instant bonus damage (a % of the sting's total); **Viper** → instantly returns 60% of drained mana to us; **Scorpid** → **disarms the target 10s** (once/min per target). The Scorpid-Chimera disarm is a scripted anti-melee defensive — see §12. |
| **Arcane Shot** | 6s | Instant nature damage, mana-cheap, armor-bypassing. Default GCD filler in kite legs. |
| **Steady Shot** | — | 1.5–2s cast, highest sustained damage, procs Improved Steady. Only cast inside a computed safe window (§5) — a Steady interrupted by movement is a lost global; a Steady locked out by an interrupt is a disaster (physical school, but the cast pushback and juke risk are real for humans; for the bot the only question is "am I safe for 2s"). |
| **Kill Shot** | 15s | Execute, usable <20% target HP. Enormous weapon-damage hit. Perfect info: fire the exact tick HP crosses 20% — humans snipe this within ~300ms, the bot within one 50ms think. |
| **Multi-Shot** | 10s | Instant cleave; in 2s mostly a single-target filler behind Arcane, but it hits stealth-adjacent... no — use it as burst filler in Rapid Fire windows and to break multiple stealthers with Flare assistance. |
| **Concussive Shot** | 12s | 4s 50% daze, no DR. The kite metronome: with 12s CD and 4s uptime plus Concussive Barrage procs plus Frost Trap, a chasing melee can be slowed ~70% of the time. Fire on cooldown at whichever enemy is currently the movement threat, *not* the kill target by default. |
| **Tranquilizing Shot** | 8s | **Offensive purge: removes 1 Magic + 1 Enrage effect.** Priority list on kill target: Hand of Protection > Power Word: Shield > Blessing of Freedom > Death Wish/enrages > Ice Barrier > HoTs. Perfect info: fire the same tick a purgeable priority aura appears during a kill window. This button wins games and average humans forget it exists. |
| **Silencing Shot** | 20s | **Off the GCD**, instant, 41y, 3s silence+interrupt. See §9 — this is the best interrupt in the game in bot hands. |
| **Scatter Shot** | 30s | 4s disorient (breaks on damage), 20y? — short range (~20y with Hawk Eye... base 15y): note the range constraint in the planner; scatter requires a mid-band approach. Two jobs: (a) trap-setter on the healer, (b) emergency melee peel. Never both budgeted to the same 30s window — the CC script (§8) owns this button. |
| **Viper / Serpent / Scorpid Sting** | — | One sting per target. Serpent on the kill target (feeds Chimera), Viper on the enemy mana pool we're draining, Scorpid (−hit) on a melee during turtle phases. Sting swaps cost a GCD — the scheduler owns the slot (§10). |
| **Hunter's Mark** | — | +ranged AP vs. target, feeds Marked for Death. On the kill target before the gates' first shot; re-mark on target swap. |
| **Distracting Shot** | 8s | Taunt-redirect on players? No — PvP value nil. Skip. |
| **Flare** | 20s | Ground AoE stealth reveal 10y. Anti-rogue: pre-gate on our healer's pillar corner, and on our own feet when a Vanish window is predicted (perfect info: we see Vanish come off cooldown and the rogue's position — pre-Flare the re-open spot). |
| **Volley** | — | Channeled AoE. Arena use: sweeping a known stealth zone when Flare is down. Rare. |

### 7.2 Traps

One trap armed at a time; placing a new one despawns the old. Trap arms ~1s after placement
(mid-Wrath change from 2s — **verify the exact arm time against our core in the drill
harness before scripting timings around it**), lasts 60s, triggers on enemy entry into a
small radius. Traps place at our feet — all trap play is therefore *geometry*: either we
walk the trap to the target, or we move the target onto the trap.

| Trap | CD | Rules |
|---|---|---|
| **Freezing Trap** | 30s | ~10s incapacitate, breaks on any damage, Incapacitate DR (§8). The most important cooldown in the kit after Readiness. The three deliveries: (1) **scatter-trap** — Scatter the healer while standing on/next to them, trap during the disorient, walk away; (2) **kite-trap** — drop mid-kite so the pursuing melee runs it (free 10s); (3) **FD-trap** — Feign Death to drop target locks, trap, resume. All partner damage must *hold* on the trapped target — the team-coordination layer owns "trap = damage embargo". |
| **Frost Trap** | 30s | 30s ground field, ~10y, 50% snare, procs Entrapment roots. The kite carpet: drop at the mouth of our kite lane, not at the enemy's current position — price it where their *pursuit path* goes (the A18-style intercept prediction applies directly). |
| **Snake Trap** | 30s | Snakes apply poisons — **dispel fodder**: versus dispel-heavy teams (priest/paladin) the snakes tax every Cleanse GCD; snakes also proc Entrapment. Situational swap-in when Freezing DR is dead. |
| **Immolation/Explosive** | 30s | Fire damage — their only arena job is *breaking enemy CC setups is ours to avoid, theirs to force*; skip. |

**Trap discipline (bot):** Freezing Trap is only placed when (a) the intended victim's
Incapacitate DR residual makes the hold ≥5s, and (b) no partner dot/pet auto will break it
inside 2s (the coordination layer must confirm the embargo before the trap is committed).
A trap eaten on full DR or broken at 0.5s is the single most common human hunter error.

### 7.3 Mobility & dropout

| Button | CD | Rules |
|---|---|---|
| **Disengage** | 16s effective | Backwards leap ~13y (requires combat). **Fires along our facing, backwards** — the bot picks the landing point by facing first, then leaping: this is a precision positional tool, not a panic button. Rule: never Disengage while the enemy melee still holds an unused gap closer *unless* the leap lands us in the sanctuary band anyway or crosses a Frost Trap they must re-walk. Perfect info makes this exact: leap when `enemy closers available == 0` or `landing band ≥ working band + trap between`. |
| **Feign Death** | 25s (glyphed) | Drops combat, wipes us from enemy targets. Three uses: (1) **cast-cancel** — an enemy hard-cast targeting us fizzles if FD lands before completion (fire at cast-completion −0.3s; perfect info makes this ~100%); (2) **trap-setup** — FD → untargeted → place trap calmly; (3) **opener-denial** — FD the rogue's opener setup to force a re-approach. Has a resist chance (reduced by Survival Tactics) — the bot must read the resist result and re-plan, not assume. |
| **Aspect of the Cheetah** | — | +30% speed, dazes on hit — only during confirmed no-incoming-damage windows (enemy dead-zone repositioning, chasing a fleeing target at match end). The daze proc is a catastrophic self-CC: require `P(hit in next 2s) ≈ 0` from the projectile/threat model. |
| **Master's Call** | ~1min | Pet removes roots/snares from us (or a friend) + ~4s immunity. The anti-nova/anti-hamstring button; pair with Disengage: Call (immune) → strafe → Disengage. Requires the pet alive and in range — the pet-position planner must keep this line open vs. root comps (mage). |

### 7.4 Defensives

| Button | CD | Rules |
|---|---|---|
| **Deterrence** | 90s | 5s: deflects *frontal* melee/ranged/spells; we cannot attack; we can move. Two mandates: (1) **face the threat** — the facing servo keeps the primary damage source inside the frontal arc for the full 5s (perfect info trivializes what humans do by feel); (2) **spend it predictively** — pop at the *start* of a detected enemy burst window (wings+HoJ, Shadow Dance, pom-pyro sequence), not after 40% HP is gone. DoTs already on us still tick. Readiness gives a second one — budget one per enemy offensive cooldown cycle. |
| **Trinket / EMFH** | 2min | Standard rules: never trinket the first stun of a scripted chain if the follow-up CC is off DR (trinket the *kill-setup* CC, not the opener); coordinate with the healer's dispel so two escapes aren't spent on one chain. The DR ledger makes the "is the follow-up available" question exact. |
| **Roar of Sacrifice (pet)** | 1min | 12s crit immunity on a friendly target (us or partner). Pre-cast on the predicted burst victim ~1s before the enemy window opens — this converts enemy burst math from crit-fishing to whiffs. One of the two reasons the pet exists. |
| **Bullheaded (pet)** | — | Pet self-trinket — keep the pet functional through CC so Master's Call/RoS lines stay live. |
| **Raptor Strike / Mongoose Bite / Wing Clip** | — | The dead-ring kit. Wing Clip (50% snare) on the melee *as we exit* the ring; don't trade globals in melee otherwise — every dead-ring global is a failure being amortized. |

### 7.5 The pet — a second bot

Run the pet as an independent actor with its own tiny planner, not as a damage appendage:

- **Species: Spider (Cunning).** Web = ranged 4s root on ~40s CD; Cunning tree carries Roar
  of Sacrifice, Bullheaded, Roar of Recovery (mana back to the hunter... to the pet — mana
  utility), Dash. The spider is chosen for Web + RoS, not damage.
- **Default posture:** passive-follow at our side, *not* on the kill target. The pet on an
  enemy is a resource the enemy melee cleaves down or the enemy mage novas as a free DR-less
  root anchor. Send it in only for: kill windows (Marked-for-Death-boosted specials), Web
  deliveries, and Master's Call service range.
- **Web scheduling:** Web is the eighth CC track (root DR). Reserve it for (a) rooting the
  healer *inside* Freezing-Trap radius just before scatter DR would make the chain leak, or
  (b) rooting the melee at the start of a kite leg. Never let pet AI spend it on autos.
- **Survival:** recall the pet out of cleaves/Volleys; a dead pet is Master's Call, RoS, and
  Web all deleted for the match (Revive Pet is a 10s hardcast — effectively unavailable in
  combat). Pet HP is a tracked resource with a retreat threshold.

---

## 8. CC and the DR ledger

The hunter's control kit spans more independent DR categories than any other class. The
3.3.5 categories that matter to us (verify against the core's DR table in the drill
harness; this is the design-intent map):

| DR category | Ours | Shared with (enemies/partners) |
|---|---|---|
| Incapacitate | **Freezing Trap**, Wyvern (n/a) | Polymorph, Sap, Gouge, **Repentance**, Shackle, Hungering Cold |
| Disorient | **Scatter Shot** | Dragon's Breath |
| Fear | (Scare Beast — beasts only) | Fear, Psychic Scream, Howl, Intimidating Shout |
| Controlled root | **Entrapment**, **pet Web** | Frost Nova, Entangling Roots, Freeze |
| Controlled stun | — | HoJ, Kidney, Deep Freeze, Intimidation… |
| Silence | **Silencing Shot** | Strangulate, Garrote-silence, Spell Lock |
| Disarm | **Chimera-Scorpid** | Dismantle, warrior Disarm |
| Daze (no DR) | **Concussive Shot**, Concussive Barrage | — |

Doctrine that falls out of the table:

- **Scatter → Trap never diminishes itself.** Disorient and Incapacitate are separate
  tracks — the signature hunter chain is DR-legal forever. What *does* kill traps is a
  partner: a rogue's Sap and a ret's Repentance land on the trap's track. Comp scripts
  must interleave categories across the team (see §15).
- **The full solo chain on a healer:** Silencing (3s) → [approach] → Scatter (4s) → Freezing
  Trap (10s) → Concussive daze on the walk-out = ~18s of one-player-deleted using four
  tracks, none diminished. With a partner's fear or stun layered on the fifth and sixth
  tracks this exceeds 25s — longer than most kill windows need.
- **DR ledger directives:** every CC cast is gated on `projected_hold = base × residual ≥
  usefulness_threshold` (trap ≥5s, scatter ≥2s...). CC on a target with a live PvP trinket
  is priced as "forces trinket" only when the follow-up on a *different* track is ready to
  punish — the mage guide's ledger system applies verbatim.
- **Perfect-information directive:** the 18s reset timer per category per target is exact
  state. Humans count "trap will be half DR"; the bot schedules the *next* chain to start
  the tick a category resets. The team CC scheduler should own all eight tracks as a shared
  calendar (this is the arena-team-coordination doc's job; the hunter is its best client).

---

## 9. The interrupt war (perfect-information edition)

Silencing Shot in bot hands is close to a rule change:

- **Off-GCD + instant + 41y + physical** — it costs nothing from the rotation, cannot be
  juked by range, and lands the same tick it fires.
- **Fake-casting dies.** Humans fire Silencing at 40–60% cast completion and get juked. The
  bot sees the true cast event and fires at `completion − ε` (one think-tick margin). A
  cast that is cancelled early was never going to be silenced — we lose nothing; a cast
  that isn't cancelled is silenced 100% of the time. Opponent healers therefore *cannot
  hardcast* while Silencing is off cooldown and we hold LoS — treat "Silencing ready +
  target in LoS" as a zone of denial the enemy healer must play around, exactly like the
  mage guide treats Counterspell, but on a 20s cycle and immune to juking.
- **Budgeting:** default reservation is the enemy healer's big heal. Spend it on a DPS
  cast only to seal a kill (silence the mage's Deep-sheep setup, the lock's Fear on our
  healer *if* fear DR isn't already covering us). Readiness refunds it — inside a scripted
  burst we own two silences in 10 seconds, which is a 6s hard lockout window on the healer.
- **Scare Beast** — niche but scripted: enemy Feral in form and enemy hunter pets are
  fear-able on the Fear track. Vs. druid teams keep the 1.5s cast in the plan when they're
  form-locked (perfect info: we know their shift cooldown/mana).

---

## 10. Offense — shot priority and the mana war

### 10.1 Priority on the kill target (working/sanctuary band)

1. **Hunter's Mark** present (re-mark on swap).
2. **Aimed Shot** if the healing debuff would otherwise gap across an incoming heal
   completion — else hold up to 2s for an Improved Steady proc / burst alignment.
3. **Kill Shot** the tick HP < 20%.
4. **Serpent Sting** if missing and target will live ≥9s (else skip — sting on a dying
   target is a wasted global).
5. **Chimera Shot** on cooldown (refreshes Serpent, big hit).
6. **Silencing Shot** woven off-GCD per §9 (never "for damage" unless target is silenced-
   irrelevant and it seals a kill).
7. **Arcane Shot / Multi-Shot** as moving filler.
8. **Steady Shot** only inside a computed safe-cast window.
9. **Auto Shot** — the stutter-step servo keeps the weapon timer at ~100% uptime through
   all of the above; autos are never voluntarily delayed except mid-Disengage.

### 10.2 The mana war

Against any team whose win condition runs through a mana pool (every healer comp):

- **Viper Sting** the healer whenever (a) no kill window is open, (b) their magic-dispel
  is busy or baited (a Viper that eats an instant Cleanse is a lost global — perfect info:
  we see their dispel cooldown/GCD state), and (c) their mana > ~20% (below that, damage
  pressure beats drain).
- **Chimera on Viper** refunds 60% of the drain to us — during turtle phases the hunter
  *gains* mana while the enemy healer loses it. This is the engine that makes
  hunter/healer 2v2s favored in every pure-attrition mirror.
- **Own mana:** Viper *Aspect* flips during forced-passive segments only (enemy turtled
  behind a pillar, we're re-positioning) — never inside a kill window (−50% damage). The
  scheduler flips back to Dragonhawk before any planned burst. Target: never start a
  scripted window under 30% mana.
- **Perfect-information directive:** run the drain race as explicit math — enemy healer
  `mana_t` vs. our team's forced-damage rate vs. their regen (five-second-rule state is
  visible: a healer who hasn't cast for 4s is about to tick spirit regen — Silencing/
  pressure right then re-taxes them). Declare `WIN_BY_MANA` when the projection crosses,
  and switch the whole team's posture (stop spending our healer's mana on aggression,
  hold CC for their innervate/mana-tide/potion — which we see the moment it's used).

### 10.3 Target swapping

The hunter is the game's best hard-swapper: Mark + sting + Aimed re-apply in 2 globals at
41y, with no travel time (arrows are near-instant). Default kill order vs. healer teams is
**DPS first**; swap to the healer only inside a full CC script on the DPS or when the drain
war is already won. Vs. double-DPS, kill order = whichever target our CC least protects us
from while we tunnel the other (usually kill the melee, control the caster).

---

## 11. Scripted windows — Readiness doubling

The signature hunter play is the double-everything window. Canonical script vs. a
healer+DPS enemy (roles: H = enemy healer, K = kill target):

```
t-2   pet RoS on self if enemy counter-burst predicted; confirm mana ≥30%, K in band
t0    Scatter H (walking to ≤trap-range during the prior globals) → Freezing Trap H
t+1   Mark/Serpent already on K → Rapid Fire → Aimed K → Chimera K
t+3   Silencing H the tick the trap breaks & their first cast reaches 90%
t+6   Kill Shot when K < 20%; if K healer-trinkets-and-heals instead:
t+8   READINESS → Scatter H (fresh DR? no — disorient DR'd: use pet Web or partner CC
      track instead if residual < 0.5) → second Trap on the reset tick if legal, else
      hold; second Rapid Fire + second Aimed/Chimera into K
t+12  second Silencing covers the last heal attempt; second Kill Shot
```

Rules encoded there: Readiness is pressed only after *both* charges of the window's CC
plan are mapped onto legal DR (a doubled Scatter into 25% DR is a wasted reset); Rapid
Fire rides inside, not outside, the CC coverage; the second Deterrence/Disengage that
Readiness also grants means the bot can afford to spend the first ones *during* its own
offense if the enemy counter-bursts — offense and defense budgets are pooled across the
reset, and the planner should treat Readiness as "every 3 minutes, the kit is 2× deep
for 15 seconds."

---

## 12. Defense — surviving the three archetypes

**Vs. melee (warrior/DK/ret/feral):** the fight is §5 made adversarial. Frost Trap carpet
on their approach lane → Concussive on cooldown → stutter-step at 15–25y → their closer
(ledger-visible) is answered *after* it lands, not before: eat Charge, *then* Disengage
(A20's "eat one, not two" is literally this rule). Chimera-Scorpid disarm is timed to
their burst posture (Death Wish up, wings up — we see it). Master's Call pre-arms vs.
Hamstring spam. Deterrence covers the one window per cycle where they legally stick.
Dead-ring emergency order: Wing Clip → strafe-out → Scatter (if not budgeted) → Disengage
→ FD-trap.

**Vs. casters (mage/lock/spriest/ele):** live in the sanctuary band; every yard past 30
converts their CC globals into walk time. Silencing owns their kill-setup cast (§9).
FD-cancel their hardcast nukes aimed at us. Vs. mage specifically: Master's Call answers
Nova, never Disengage while Blink is banked, and stand so Shattered Barrage lanes cross
our Frost Trap. Vs. warlock: accept that traps are dead (dots), keep max range, tunnel
the lock with Viper on him (lock mana is a real resource), and pre-position the pet for
felhunter Spell Lock — Silencing outranges everything he does.

**Vs. rogue openers:** pre-gate Flare discipline + pillar-hug until the opener is forced
badly. Cheap Shot eats trinket only if Kidney would seal otherwise wait — standard rule:
trinket the second stun. RoS pre-cast when Shadow Dance/Cold Blood is detected. Piercing
Shots bleed + Serpent Sting + pet autos make restealth near-impossible once we've tagged
him — tag early, tag often.

**The healer-peel job:** when the enemy trains our healer, the hunter is a premier peeler
*without leaving DPS range*: Concussive daze, Scatter, trap on the healer's kite path,
Web, disarm, Silencing the caster-DPS — all at 41y. The peel-vs-DPS global tradeoff is the
team layer's call; the hunter's marginal peel cost is the lowest of any DPS in the game,
which is why hunter/healer 2s turtle so well.

---

## 13. Matchup notes (kill-target selection)

| Enemy comp | Kill target | Notes |
|---|---|---|
| Warrior / HPal | Warrior | Sanctuary band blanks the warrior; Viper + Tranq (Freedom purge!) on the paladin; win by mana. Slightly unfavored on small maps — never let the warrior touch our healer for free. |
| Rogue / Priest | Rogue | Tag him early (bleeds), trap the priest, all-in the rogue through Recuperation-less 3.3.5 — he cannot reset once tagged. |
| Mage / Priest or Mage / Rogue | Mage | Master's Call + sanctuary band + Silencing on Deep-sheep setups; mage teams are the hunter's food (community consensus: heavily favored). |
| Lock / anything | Warlock | The nightmare (see §15 loss notes). Max range, Viper the lock, FD dots where possible, pray the map has lanes. Traps ≈ dead. |
| Double melee (war/DK etc.) | The one without Freedom/closers up | Pure §5 exam. Frost Trap + disarm + RoS on self; healer mana wins if we don't die in the first closer cycle. |
| Druid teams | The DPS (never chase resto) | Cyclone doesn't share DR with our kit — accept cyclones, keep Aimed rolling; Scare Beast the feral; resto druids out-kite Viper (shapeshift, Travel Form) so win through the DPS. |

---

## 14. Optimal 2v2 compositions

The two flagship comps, in depth, then the field. (Consensus tiering: both flagships are
"can reach gladiator with superior play"; hunters have no free-win 2s comp in 3.3.5 —
the bot's perfect-information edge is worth more here than for any other class we've
written up, because the class skill ceiling *is* state-tracking.)

### 14.1 MM Hunter + Discipline Priest (the control/attrition flagship)

**Why it works — the DR mesh.** Psychic Scream (Fear track) + Freezing Trap (Incapacitate)
+ Scatter (Disorient) + Silencing (Silence) + Web (Root) + Concussive (no DR) — six
tracks, zero overlap inside the team. The canonical chain on the enemy healer:

```
Scream (4s? up to 8 PvP-untalented ~5s) → Scatter as fear ends → Trap (10s)
→ Silencing the first post-trap cast → Web → re-Scream on DR reset
```

≈ 20–25 seconds of enemy-healer deletion with *no* diminished application if scheduled on
the shared CC calendar. During it: hunter tunnels the enemy DPS with Aimed rolling; priest
contributes SW:D/Smite pressure and **Mana Burn** — which stacks with Viper Sting to make
the drain race unwinnable for the enemy healer (burn + Viper is ~2 mana taxes per their 1
of regen; perfect-info drain math from §10.2 governs when the team commits to WIN_BY_MANA
vs. WIN_BY_KILL).

**Defensive mesh.** Pain Suppression + RoS + Deterrence are three independent "cancel one
enemy burst window" buttons — the coordination layer alternates them across enemy CD
cycles so no window is double-covered. PW:S on the hunter pre-melee-contact converts
Concussive-kite legs into zero-damage legs. Fear Ward eats the mirror scream. The hunter
peels for the priest at 41y (§12) which answers this comp's classic weakness (priest
trained by melee) better than most healers' own kits do.

**Openers.** Standard: priest pillar-side, hunter at 35y+ center-field; Mark+Serpent the
DPS on sight, first Scatter-trap on the healer at ~0:15 once their opener CDs are baited.
Vs. rogue openers: priest pre-shielded + hunter Flare + both hug the same pillar corner so
the sap/opener has to cross the Flare.

**Loss conditions & counters.** Warlock/healer is near-unwinnable played straight (dots
kill traps and out-attrition Disc; felhunter out-trades our silence economy) — the only
line is an early all-in on the lock with Readiness-doubled everything before drink/attrition
states begin. Warrior/HPal is a slight dog: they can just run the warrior at the priest
through everything — answer is sanctuary-band Viper/Tranq on the paladin plus the peel
stack keeping warrior uptime under ~40% (auditable). Mage teams and rogue/priest are food.

**Bot-specific synergy notes** (Priestie integration): the trap-embargo channel (no priest
dot/Smite on a trapped or about-to-be-trapped target — SW:P discipline is *the* comp skill
for the priest seat); scream held vs. spent decided by the shared calendar, never
independently (double-spending Fear+Incap on the same 8s costs the chain its tail); Mana
Burn windows are exactly the hunter's Silencing-covered 3s slots — burn is a hardcast and
the enemy DPS's interrupt is ledger-visible.

### 14.2 MM Hunter + Retribution Paladin (the burst flagship)

**Why it works — closers meet openers.** The comp has no healer, so it wins in the first
25 seconds or loses in the next 60. Ret brings the missing pieces: **Hammer of Justice**
(Stun track — the one category the hunter lacks), **Blessing of Freedom** (the hunter
becomes unkitable *and* unstickable — permanent sanctuary band vs. melee), **Hand of
Protection** (blanks a warrior/rogue/DK kill turn on either seat), Sacred Shield + Art of
War FoL off-healing, and wings burst that forces defensive CDs even when it doesn't kill.

**The one anti-synergy, scripted around:** Repentance shares the Incapacitate track with
Freezing Trap. The opener therefore alternates tracks on the enemy healer:

```
t0   HoJ healer (Stun) → hunter Scatter-Trap is ILLEGAL here — instead:
t0   hunter opens Rapid Fire + Aimed/Chimera on DPS, ret wings + burst same target
t+6  healer trinkets-or-heals: Silencing covers the heal; if trinket burned →
t+8  Repentance healer (fresh Incap) → continue burst
t+14 Scatter (Disorient, fresh) → Freezing Trap (Incap now 50% — 5s, still ≥ threshold)
t+16 Readiness → second Rapid Fire/Aimed/Silencing → Kill Shot / Hammer of Wrath overlap
```

i.e. Stun → (bait) → Incap → Disorient → half-Incap, with both executes landing inside
the final slot. The DR calendar decides HoJ-first vs. Repentance-first based on which
follow-up hold the projection needs longer.

**Freedom doctrine.** Freedom on the hunter is worth more than Freedom on the ret in
almost every matchup (the ret has Divine-Shield-and-walk and doesn't die to being slowed;
the hunter's whole kit dies to a connected melee). Default: Freedom answers the first
snare applied to the hunter each enemy closer cycle.

**Loss conditions & counters.** Any competent healer team that survives two full windows
wins on attrition — the bot must recognize `windows_remaining == 0` (enemy defensives
banked > our burst CDs) and force the last window at maximum depth (double Readiness
economy, Tranq-purge on HoP/shields pre-window, sting-swap to Viper *early* since even
this comp can drain-assist). Frost mage teams are the counter (kites the ret, blanks the
burst with Block — kill the mage's partner instead). Warlock teams: same story as ever,
but this comp at least can win the 25-second race before dots mature — it's the *better*
anti-lock flagship.

### 14.3 The field (secondary comps, briefly)

| Comp | Verdict | Synergy note |
|---|---|---|
| Hunter + Resto Druid | Solid attrition alt | Two best kiters in the game; nothing ever dies on either side vs. melee comps — wins mana wars but lacks Disc's burn, so vs. paladins it can literally never end. Cyclone is DR-independent of the whole hunter kit → deep CC chains. Weak: no dispel for our seat vs. mage/lock control. |
| Hunter + Holy Paladin | Playable | Freedom/HoP/Sacrifice mesh as in 14.2 plus real healing; but the paladin gets trained and hunter peel, while good, is the only peel. Repentance-trap conflict again. |
| Hunter + Frost Mage | Control overdose | Sheep shares Incap with trap (calendar carefully); Nova+Web+Entrapment root mesh; two sanctuary-band classes vs. melee = comedy. Fragile vs. anything that connects; mana battery absent. |
| Hunter + Feral | Anti-mage specialist | Feral sticks to casters the hunter can't punish alone; no healing debuff conflict (feral lacks MS — hunter's Aimed covers it). Double-DPS coinflip profile. |
| Hunter + Sub Rogue | Kill-window overload | (Katalina pairing.) Sap/Gouge collide with trap on the Incap track — the calendar interleaves: Sap opener (Incap) → Cheap/Kidney (stuns) → Scatter (Disorient) → trap only at DR reset. Blind is Cyclone-track = free extra layer. Wins by making 30 straight seconds of enemy-healer nonexistence; loses to armor + attrition. The perfect-info CC calendar is worth more here than in any other pairing listed. |

---

## 15. Bot implementation KPIs

Audit lines for the death-review / drill harness, hunter seat:

1. **Dead-ring seconds** — time with nearest uncontrolled enemy ≤5y. Target: <5% of match
   vs. melee comps. Every dead-ring entry gets a cause tag (closer eaten by plan? disengage
   held correctly? planner error?).
2. **Aimed uptime over enemy heal completions** — % of enemy direct-heal landings on the
   kill target that occurred with the 50% debuff active. Target: >95%.
3. **Silencing conversion** — % of Silencing casts that interrupted a cast ≥80% complete or
   silenced per plan. Target: 100% minus travel/immunity edge cases; any juke-style whiff
   is a bug by definition (§9).
4. **Trap efficiency** — mean effective hold of Freezing Traps; traps broken <2s by *our
   team's* damage = coordination failures, counted separately and driven to zero.
5. **CC calendar legality** — zero CC casts onto a track residual below its usefulness
   threshold (per §8 table).
6. **Auto Shot uptime** — weapon-timer utilization during working/sanctuary-band time.
   Target: >90% (stutter-step servo health).
7. **Readiness depth** — both pre-mapped charges (CC + burst + defensive) spent within 20s
   of each press; a Readiness that resets nothing meaningful is a wasted 3min cycle.
8. **Drain-race calls** — WIN_BY_MANA declarations vs. actual outcomes; the projection
   model is tunable and should converge.
9. **Pet liveness** — Web/RoS/Master's Call availability uptime; pet deaths per match with
   cause tags.

---

## Sources

- [Wowhead — Marksmanship Hunter PvP & Arena (WotLK Classic)](https://www.wowhead.com/wotlk/guide/classes/hunter/marksmanship/dps-pvp-arena)
- [Icy Veins — Marksmanship Hunter PvP Guide (WotLK Classic)](https://www.icy-veins.com/wotlk-classic/marksmanship-hunter-pvp-guide)
- [Icy Veins — 2v2 Arena Composition Tier List (WotLK Classic)](https://www.icy-veins.com/wotlk-classic/2v2-arena-composition-rankings)
- [Warcraft Tavern — PvP MM Hunter Talents, Builds & Glyphs](https://www.warcrafttavern.com/wotlk/guides/pvp-marksmanship-hunter-talents-builds-glyphs/)
- [Warcraft Tavern — PvP MM Hunter Best Arena Comps](https://www.warcrafttavern.com/wotlk/guides/pvp-marksmanship-hunter-best-arena-comps/)
- [Skill Capped — MM Hunter PvP Guide (Wrath)](https://www.skill-capped.com/articles/wrath/marksmanship-hunter-pvp-guide-wotlk-classic/)
- [Legacy-WoW — PvP WotLK MM Hunter Guide (3.3.5, stats/pets)](https://legacy-wow.com/pvp-wotlk-marksmanship-hunter-guide-short/)
- [Warmane forum — Marksmanship PvP guide (3.3.5)](https://forum.warmane.com/showthread.php?t=318638) and [Xypher's MM PvP guide](https://forum.warmane.com/showthread.php?t=91401)
- [3.3.5 MM Hunter PvP guide (blogspot mirror — glyphs/gems/rotation)](https://wowguidepvpandpve.blogspot.com/2014/10/hunter-marksmanship-pvp-guide-335.html)
- [WoWWiki — Deterrence](https://wowwiki-archive.fandom.com/wiki/Deterrence), [Wowpedia — Disengage](https://wowpedia.fandom.com/wiki/Disengage), [Warcraft Wiki — Master's Call](https://warcraft.wiki.gg/wiki/Master's_Call)

**Accuracy caveats for the implementer:** exact trap arming time, Master's Call cooldown,
and the precise DR-category table should be verified against *our* core (drill harness
observation beats any wiki) before timings are scripted around them; wiki-era sources
disagree on sub-second details and our 3.3.5a core is the only authority that matters.
