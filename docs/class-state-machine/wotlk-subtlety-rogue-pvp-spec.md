# Master Technical Specification: WotLK 3.3.5a Subtlety Rogue PvP State Machine & Engine Blueprint

This document represents the unified, production-grade technical specification and algorithmic blueprint for generating C++ AI state machine code for an **unforgiving, maximum-difficulty (Frame-Perfect Gladiator Baseline)** 3.3.5a Subtlety Rogue bot in PvP/Arena.

> [!IMPORTANT]
> **Tuning Posture & Anti-Passive Guarantees:** All reaction thresholds are tuned for frame-perfect execution, but with explicit safeguards against passive stalling, cooldown hoarding, and target-swap locking. The bot maintains relentless offensive pressure and burns enemy defensives proactively.

---

## 1. Global Core Data Structures, Stealth Math & Spell Ledger

### 1.1 Enums & Core Data Types

```cpp
namespace ArenaBots {

enum RogueState {
    STATE_STEALTH_STALL,    // Waiting in stealth, evaluating pre-shields/buffs/saps
    STATE_OPENER_EXECUTE,   // Selecting & executing optimal stealth opener
    STATE_SUSTAINED_FLOW,   // Building combo points, pooling energy, maintaining slow
    STATE_BURST_DANCE,      // Offensive burst window (Shadow Dance execution)
    STATE_DEFENSIVE_RESET,  // Dropping combat, fleeing to LoS, re-stealthing
    STATE_PEELING           // Controlling non-primary enemies to protect teammates
};

enum DiminishingReturnsCategory {
    DR_CAT_STUN,         // Cheap Shot, Kidney Shot (18s reset after debuff expiry)
    DR_CAT_INCAPACITATE, // Sap, Gouge (shares DR with Polymorph, Freezing Trap, Repentance)
    DR_CAT_DISORIENT,    // Blind (shares DR with Fear, Cyclone)
    DR_CAT_SILENCE,      // Garrote Silence (shares DR with Silence, Strangulate, Arcane Torrent)
    DR_CAT_DISARM        // Dismantle
};

enum DiminishingReturnsState {
    DR_NONE = 0,         // 100% duration (0 stacks)
    DR_HALF = 1,         // 50% duration (1 stack)
    DR_QUARTER = 2,      // 25% duration (2 stacks)
    DR_IMMUNE = 3        // Immune (3 stacks)
};

struct TargetDRTracker {
    DiminishingReturnsState stunState;
    float stunTimerRemaining;      // Starts AT DEBUFF REMOVAL, counts down 18.0s (ms precision)
    DiminishingReturnsState incapState;
    float incapTimerRemaining;
    DiminishingReturnsState disorientState;
    float disorientTimerRemaining;
    DiminishingReturnsState silenceState;
    float silenceTimerRemaining;
};

struct ActiveDoT {
    uint32 spellId;
    uint32 lastTickTime;  // milliseconds (GetGameTimeMS)
    uint32 tickInterval;  // milliseconds (usually 2000ms or 3000ms)
};

struct TrinketStateTracker {
    bool pvpTrinketOnCD;
    uint32 pvpTrinketTimer; // ms
    bool wotfOnCD;
    uint32 wotfTimer;       // ms (45s shared CD with Trinket/EMFH)
};

} // namespace ArenaBots
```

### 1.2 The Stealth Math & Counter-Sap Detection (Patch 3.3.5a)

Stealth level operates on a numerical score:
$$\text{Base Stealth Score} = \text{Character Level} \times 5 \quad (\text{Level 80 Base} = 400)$$

#### Stealth & Detection Modifiers:
- **Master of Deception (Talent):** $+5 / +10 / +15$ stealth score.
- **Cloak Enchant (Enchant Cloak - Stealth):** $+5$ stealth score.
- **Night Elf Passive (Elusiveness):** $+5$ stealth score.
- **Human Passive (Perception):** Passive $+50$ to Stealth Detection score (+10 level equivalent).
- **Track Hidden (Hunter Active):** $+30$ detection score.
- **Catseye Ultra Goggles (Engineering Helm):** $+18$ detection score.
- **Heightened Senses (Priest Talent):** $+3 / +6$ detection score.

```
                     Rogue (A) Detection Level vs Rogue (B) Stealth Level
                                             │
                          Calculate Distance (D) between A and B
                                             │
                         Can A see B? (D <= Base_Range + Modifiers)
                                       ┌─────┴─────┐
                                      Yes          No
                                       │           │
                         Is A in Front Arc of B?  Keep Sweeping
                                       ┌─────┴─────┐
                                      Yes          No
                                       │           │
                              [Instant Sap]   [Reposition Behind]
```

#### Counter-Sap & Detection Sweep Logic:
1. **The S-Curve Sweep:** When facing stealth teams (Rogue/Druid), the bot does not move in a straight line. It executes lateral $30^\circ$ sweeping arcs relative to the arena center to maximize passive detection cone coverage.
2. **$45^\circ$ Rear Flank Vector:** On detecting an enemy stealth aura signature, approach at a $45^\circ$ angle to hit the target's rear $180^\circ$ arc.
3. **50ms Pre-Emptive Sap Loop:** When an enemy stealth target is within $D \le 10\text{yd}$, spam `Sap` on frame 0 ($50\text{ms}$ tick). Ignore `Cheap Shot` during this phase to avoid being counter-sapped on opener GCD.

### 1.3 Essential WotLK 3.3.5a Spell Ledger

| Ability | Spell ID | Stance/Form Requirement | Energy Cost (Talented) | Notes / Mechanics |
| :--- | :--- | :--- | :--- | :--- |
| **Stealth** | 1784 | Out of Combat | 0 | Grants Master of Subtlety (+10% damage) |
| **Shadow Dance** | 51713 | Any | 0 | 1s GCD trigger, allows opener casts for 6s |
| **Cheap Shot** | 1833 | Stealth / Dance | 40 (Dirty Deeds) | 4s stun, generates 2 CP (+1 via Initiative) |
| **Garrote** | 703 | Stealth / Dance | 45 (Dirty Deeds) | 3s silence + Bleed DoT, generates 1 CP |
| **Ambush** | 8676 | Stealth / Dance | 40 (Slaughter f.t. Shadows)| High physical damage (requires Dagger MH), 1 CP |
| **Sap** | 6770 | Stealth | 25 | 20s Incapacitate (breaks on damage), OOC only |
| **Premeditation**| 14183 | Stealth | 0 | Grants 2 CP immediately (20yd range, 20s CD) |
| **Backstab** | 53 | Caster stance | 40 (Slaughter f.t. Shadows)| High damage, requires behind target & Dagger MH |
| **Hemorrhage** | 16511 | Caster stance | 35 | Frontal generator, applies physical damage debuff |
| **Kidney Shot** | 408 / 8643 | Caster stance | 25 | Stun 1s–6s based on CP (5 CP = 6s stun) |
| **Eviscerate** | 2098 | Caster stance | 35 | Physical finisher damage |
| **Expose Armor** | 8647 | Caster stance | 25 | Reduces target armor by 20% (5 CP = 30s) |
| **Kick** | 1766 | Any | 15 | 5s spell-school lock, off-GCD (Frame 0 execution) |
| **Gouge** | 1776 | Any | 45 (or 30) | 4s Incapacitate, front-facing required, breaks on damage |
| **Blind** | 2094 | Any | 30 (or 0) | 10s Disorient, 10yd range, breaks on damage |
| **Dismantle** | 51722 | Any | 25 | 10s Disarm (weapons + shield) |
| **Shadowstep** | 36554 | Any | 10 | Teleports behind target (+70% speed, +30% next opener dmg) |
| **Shiv** | 5938 | Any | 20 + OH speed | Guaranteed Off-Hand poison application |
| **Vanish** | 1856 | Any | 0 | Forces stealth in combat, breaks movement impairments |
| **Cloak of Shadows**| 31224 | Any | 0 | Cleanses magic/poison DoTs, 90% magic resist for 5s |
| **Feint** | 1966 | Any | 20 (or 10) | Reduces AoE damage taken by 50% (Glyph of Feint) |
| **Tricks of the Trade**| 57934 | Any | 15 | Off-GCD, grants +15% damage buff to target ally for 6s |
| **Preparation** | 14185 | Any | 0 | Resets CD of Cold Blood, Shadowstep, Evasion, Sprint, Vanish |

### 1.4 Weapons & Poison Requirements
- **Main-Hand Dagger Requirement:** `Backstab` and `Ambush` REQUIRE a Dagger equipped in the Main Hand. If the bot does not have a Dagger equipped in Main Hand, `Backstab` and `Ambush` will fail on the server. The bot checks `HasDaggerInMainHand()` and falls back to `Hemorrhage` if a non-dagger is equipped.
- **Poisons Setup:** Main Hand = *Wound Poison* (-50% healing reduction), Off Hand = *Crippling Poison* (-70% movement snare). Against double caster setups, Off Hand = *Mind-numbing Poison*.

### 1.5 Priest Shield & Weakened Soul Decision Tree

In WotLK 3.3.5a, a Discipline Priest's primary mitigation is *Power Word: Shield* (PW:S - Spell ID 17 / 48066). Every shield cast applies the *Weakened Soul* debuff (Spell ID 6788) for 15 seconds, preventing re-shielding. Capitalizing on this 15-second window of shieldlessness is the core of Rogue vs. Priest PvP strategy.

                                  Priest Target Evaluation
                                              │
                     ┌────────────────────────┴────────────────────────┐
                 Has PW:S?                                         No PW:S?
                     │                                                 │
          ┌──────────┴──────────┐                           ┌──────────┴──────────┐
      Has WS?                No WS?                     Has WS?                No WS?
         │                      │                          │                      │
    [Branch A]             [Branch B]                 [Branch C]             [Branch D]
  (Fresh Shield /        (Messed Up / Shield        (Perfect Burst        (Clean Target /
 Good Priest On-CD)     <12s, No Weakened Soul)         Window)           Stunlock Setup)

Branch A: Shield Active & Weakened Soul Active (Fresh Shield / Good Priest)

  - Mechanic: The Priest has a fresh 30-second shield, but cannot cast a new one
    for 15 seconds due to Weakened Soul.
  - The "Double-Shield" Trap: The bot MUST NOT stall in stealth here. If the bot
    Saps and waits for Weakened Soul to expire, it will open into the remainder
    of the original 30-second shield. Once that original shield breaks, the
    Priest (now free of WS) will instantly cast a brand new shield, creating an
    unbreakable "Double-Shield" wall.
  - Execution (STATE_OPENER_EXECUTE): The Brute-Force Protocol
      - Action: Execute Shadowstep \rightarrow Cheap Shot immediately upon the
        fresh shield application.
      - The Math: Assume the Priest has 30% stun reduction (e.g., Orc + Meta
        Gem). Cheap Shot yields ~2.8s of stun, and a 5CP Kidney Shot yields
        ~4.2s of stun. Total stunlock = 7.0 seconds.
      - The Result: During this 7-second stunlock, the bot's raw damage
        completely eats through the initial shield. When the Priest emerges from
        the stun, Weakened Soul still has 8 seconds remaining.
      - The Checkmate: Stripped of their shield and unable to cast a new one,
        the bleeding Priest is forced to hard-cast a heal (Flash Heal /
        Penance). The bot holds Kick specifically for this desperation cast.
        Kicking this cast locks the Priest out for 5 seconds, entirely
        outlasting the remainder of the Weakened Soul debuff and securing a
        lethal pressure window.
      - Note: If playing with a Mage/Shaman, the bot can alternatively Sap once,
        call for a Purge/Dispel on the shield, and instantly open.

Branch B: Shield Active & Weakened Soul NOT Active (Priest Messed Up / <12s Remaining Shield)

  - Mechanic: The Priest holds a lingering shield, but because Weakened Soul has
    expired, they are primed to instantly cast a new shield the moment they take
    damage or enter combat.
  - Sap Stall Energy Math & Shield-Expiration Rule:
      - Double-Sap logic costs 64 energy (with Dirty Tricks) but regenerates 120
        energy over its 12-second duration.
      - Stealth Stall Execution (STATE_STEALTH_STALL): Do NOT open. Cast Sap.
        Let the remaining duration of the active shield expire naturally while
        they are incapacitate-locked and cannot cast a refresh.
      - Loop Rule: If ShieldRemaining <= 12.0s, execute back-to-back Saps. Once
        ShieldRemaining == 0.0s (shield expires naturally), open immediately
        with Cheap Shot before the Priest can cast.
  - Combat Execution (STATE_SUSTAINED_FLOW & STATE_BURST_DANCE):
      - The bot MUST execute a 0-gap stunlock (Cheap Shot seamlessly into Kidney
        Shot). Because Weakened Soul is down, any gap in the stun chain allows
        the Priest to instantly cast PW:S.

Branch C: Shield NOT Active & Weakened Soul Active (The Vulnerability Window)

  - Mechanic: The Priest has no shield absorb active AND cannot cast a new
    shield due to the active Weakened Soul debuff.
  - Stealth Stall & Combat Execution:
      - Maximum Burst Window: Transition immediately to STATE_BURST_DANCE. Pop
        Shadow Dance + Cold Blood + Tricks of the Trade and execute the stunlock
        burst rotation. This is the optimal, unavoidable kill window.

Branch D: Shield NOT Active & Weakened Soul NOT Active (Clean Target)

  - Mechanic: The target is completely clean. If they take damage, they will
    instantly attempt to cast PW:S.
  - Stealth Stall Execution:
      - Open instantly with Cheap Shot or Garrote.
      - Enforce frame-perfect stun chains to prevent them from casting the
        shield.
      - Trinket Punish: If the Priest PvP Trinkets the opening stun, they will
        instantly attempt to shield. The bot must execute a Frame 0 Blind or
        Gouge (Trinket Punish) to lock them out before the server can resolve
        the PW:S cast.

---

## 2. Dynamic Pressure & Energy Math (Relentless Strikes Factor)

### 2.1 Sustained Pressure Mode vs. Burst Pooling Mode
1. **Sustained Pressure Mode (Default Neutral Flow):**
   - **Energy Buffer:** Maintain a minimum energy reserve of $45$ (enough to instantly execute `Kick` [15], `Gouge` [45], `Shiv` [20], or `Feint` [20] on demand).
   - **Active Spending:** Whenever energy exceeds $55 - 60$, immediately cast `Backstab` (if behind) or `Hemorrhage` (if in front) to build combo points, keep up poison debuffs, and maintain constant DPS pressure.
   - **Rule:** The bot does not sit at 100 energy or pause auto-attacks in melee range.

2. **Burst Pooling Mode & Relentless Strikes Math:**
   - Talent *Relentless Strikes* (Spell ID 14156) grants a 20% chance per combo point to restore 25 energy on finisher. A **5 Combo Point finisher has a 100% chance to refund 25 energy**.
   - `Kidney Shot` (5 CP) costs 25 energy, but **instantly refunds 25 energy on hit**. Net cost = 0 Energy!
   - Therefore, to execute 5 CP `Kidney Shot` (25) + `Shadow Dance` (0) + `Ambush` (40), the bot **only needs 65 energy pooled** (not 115 energy!).

### 2.2 Cooldown Expiration & Anti-Hoarding Rules
- **Shadow Dance Maximum Hold Rule:** The bot does not hold `Shadow Dance` for more than $15.0\text{ seconds}$ waiting for "perfect teammate alignment". If teammates are not in hard CC and the enemy healer is in any control (or even partial DR), trigger `Shadow Dance` solo to force enemy defensives/trinkets.
- **Proactive Vanish Usage:** `Vanish` is not just a defensive option at $10\%$ HP. If `Shadow Dance` is on CD and an enemy healer is in a full CC chain (e.g., Poly/Blind), use `Vanish` offensively to land a 4s `Cheap Shot` / 3s `Garrote` and force trinkets.

### 2.3 Slice and Dice (SnD - 5171) Management & "Cut to the Chase" Automation

`Slice and Dice` increases melee attack speed by +40% (or +50% with talents). In Subtlety PvP, mismanaging Slice and Dice (e.g., spending 5 CPs on SnD during a kill window instead of Eviscerate/Kidney) is a critical logic error. The bot must strictly adhere to the following rules:

1. **The "Cut to the Chase" Subtlety Talent Mechanism:**
   - In WotLK 3.3.5a, the talent *Cut to the Chase* (3/3, Spell ID 51667) causes `Eviscerate` or `Envenom` to **automatically refresh Slice and Dice to its maximum 5-combo-point duration (21.0s)** upon hit.
   - **Consequence:** The bot ONLY needs to cast `Slice and Dice` ONCE manually with 1 or 2 Combo Points. After the initial application, every 5CP `Eviscerate` continuously refreshes SnD back to max 21s duration for FREE.

2. **Strict Rules for Manual Slice and Dice Casting:**
   - **Rule A (1–2 CP Pre-Buff / Neutral Buff Only):** Manual `Slice and Dice` is ONLY allowed when the Rogue holds 1 or 2 Combo Points (e.g., cast `Premeditation` [2 CP] $\rightarrow$ `Slice and Dice` while stealthed before opening, or 1–2 CP built in neutral flow when SnD is inactive).
   - **Rule B (FORBIDDEN at 4–5 CP):** The bot is **STRICTLY FORBIDDEN** from casting `Slice and Dice` at 4 or 5 Combo Points. All 4–5 CP finishers MUST be `Kidney Shot`, `Eviscerate`, or `Expose Armor`.
   - **Rule C (FORBIDDEN During Stun / Burst Windows):** The bot **MUST NEVER** cast `Slice and Dice` inside `STATE_BURST_DANCE` or while target is stunned in `Kidney Shot` / `Cheap Shot`. Finishers inside stuns MUST deal damage (`Eviscerate`) or extend control (`Kidney Shot`).
   - **Rule D (Active Duration Check):** NEVER cast `Slice and Dice` if SnD is already active on self with $> 3.0\text{ seconds}$ remaining duration.
   - **Rule E (Target Abandonment Dump):** If Target A becomes immune (*Ice Block*, *Divine Shield*) or flees $>15.0\text{yd}$, and the Rogue holds 1–2 CP on Target A, dumping those 1–2 CPs into `Slice and Dice` before switching to Target B is recommended to carry the +40% attack speed buff over to Target B.

---

## 3. The Elite Distract-Spin-Sap Engine

In high-level mirror matches, the first Rogue to get the Sap controls the match tempo. If an enemy Rogue or Druid is detected in stealth but is outside of direct Sap range ($10\text{yd}$), the bot uses `Distract` (Spell ID: 1725, $30\text{yd}$ range, or $35\text{yd}$ with Glyph of Distract) to freeze them and force their back toward the bot.

```
                 Enemy Stealth Target Detected (10yd < D <= 30yd)
                                        │
                    Calculate Target Velocity Vector (V_target)
                                        │
                     Cast Distract 1.5yd Behind Target Vector:
                          P_distract = P_target - 1.5 * V_target
                                        │
                     Target Client Forces 180° Turn to Face Center
                                        │
                 Target Front Detection Arc Turns Away from Rogue Bot
                                        │
                 Execute Shadowstep -> Instant Sap into Exposed Rear Arc
```

*   **Execution Rule:** This entire sequence (Distract $\rightarrow$ Shadowstep $\rightarrow$ Sap) must be completed in under $150\text{ms}$ (3 server frames) to prevent the enemy from reacting or changing their running vector.

---

## 4. Precise Vanish Engineering, Auto-Attack Batching & DoT Synchronization

### 4.1 Vanish Auto-Attack Batching Bug (`AttackStop()`)
In AzerothCore/TrinityCore, client-server auto-attack batching can instantly break Vanish if a melee swing timer resolves on the exact same frame Vanish is granted.
- **Enforcement:** The C++ code MUST execute `Bot->AttackStop()` immediately prior to calling `CastSpell(SPELL_VANISH)` in the same tick execution block:

```cpp
void RogueArenaAI::ExecuteFramePerfectVanish() {
    Bot->AttackStop(); // Halt auto-attack swing timer to prevent self-unstealth
    
    // Check for Faerie Fire / Hunter's Mark anti-stealth debuffs
    if (Bot->HasAura(SPELL_FAERIE_FIRE) || Bot->HasAura(SPELL_HUNTERS_MARK)) {
        if (CanCast(SPELL_CLOAK_OF_SHADOWS)) {
            CastSpell(Bot, SPELL_CLOAK_OF_SHADOWS, true);
        } else {
            return; // Cannot Vanish with active stealth-blocking magic debuffs if Cloak is on CD
        }
    }

    CastSpell(Bot, SPELL_VANISH, true);
}
```

### 4.2 The "Vanish Between DoT Ticks" Algorithm
The bot hooks into combat log packet streams to map active DoTs on itself and tracks their exact heartbeats:

```cpp
struct ActiveDoT {
    uint32 spellId;
    uint32 lastTickTime;  // milliseconds (GetGameTimeMS)
    uint32 tickInterval;  // milliseconds (usually 2000ms or 3000ms)
};
```

#### Evaluation Condition:
The bot is allowed to cast `Vanish` only if:
$$\text{CurrentTime} - \text{lastTickTime} \le 200\text{ ms} \quad \text{AND} \quad \text{TickInterval} - (\text{CurrentTime} - \text{lastTickTime}) \ge 1750\text{ ms}$$
*   **Why:** Guarantees a minimum window of $1.75$ seconds of clean stealth to land an opener or reach LoS geometry before the next DoT tick.
*   **Physical Bleed Warning:** `Cloak of Shadows` does NOT remove physical bleeds (*Rend*, *Deep Wounds*, *Pounce*). If bleeds are present, the bot MUST rely strictly on the "Vanish Between DoT Ticks" engine.

### 4.3 Projectile & Frame-Perfect Dodging
When an enemy casts a tracked projectile spell (*Chaos Bolt*, *Lava Burst*, *Death Coil*, *Death Grip*, *Hammer of Justice*), track projectile coordinates. When projectile distance is $\le 3$ yards from Rogue coordinates, execute `Vanish` (with `AttackStop()`) to immune the damage or CC spell batch.

---

## 5. Trinket & Shared Cooldown Punisher Engine (WotF Handling)

The bot tracks enemy PvP Trinket (`42292`), Every Man for Himself (`59752`), and Will of the Forsaken (`7744`):

```
                   Enemy Unit Casts PvP Trinket / EMFH / WotF
                                       │
                    Is Used Ability Will of the Forsaken (WotF)?
                                  ┌────┴────┐
                                 Yes        No
                                  │         │
                 Trigger 45s Shared CD   Trigger 120s Full Trinket CD
                 on PvP Trinket / EMFH      on PvP Trinket / EMFH
                                  │         │
             ┌────────────────────┴─────────┴────────────────────┐
             │  Flag Unit Target as TrinketOnCooldown in Memory │
             └────────────────────┬─────────────────────────────┘
                                  │
                    Is Target Enemy Healer / Off-CC?
                               ┌──┴──┐
                              Yes    No (Target is Kill Target)
                               │     │
             [Instant Frame 0 Focus Blind]  [Evaluate Instant Swap / Stun Swap]
             Locks Healer in 10s Blind      Re-Stun with Cheap/Kidney or Blind
             No Escape (Trinket Spent!)     Force Off-Target Swap Burst
```

### 5.1 Will of the Forsaken (WotF - 7744) Mechanics:
- **Shared Cooldown Rule:** Using WotF triggers a **45-second shared cooldown** on the player's PvP Medallion / EMFH. WotF breaks Fear, Charm, and Sleep (it does NOT break Stuns or Blinds).
- **The WotF Punish:** If an Undead Priest/Mage/Warlock/Rogue uses WotF to break a teammate's Fear (e.g. Psychic Scream), the bot immediately flags them as `pvpTrinketOnCD = true` for **45 seconds**. The bot immediately treats them as an un-trinketable target for a full `Blind` or 5CP `Kidney Shot`.

---

## 6. Invalid Target States & CC Immunities (Zero-Wasted-CD Engine)

Before casting any CC spell, the bot MUST run explicit aura and stance checks to prevent casting into "Immune":

| Target Aura / State | Spell ID | Effect on Rogue CC Abilities | Bot Required Safeguard |
| :--- | :--- | :--- | :--- |
| **Lichborne** (DK) | 49039 | Target becomes **Undead** entity | Sap & Gouge ONLY target Humanoids/Beasts/Demons/Dragonkin. **Do NOT cast Sap or Gouge** on DK during Lichborne. |
| **Berserker Rage** (Warrior) | 18499 | Immunity to Incapacitate effects | **Do NOT cast Gouge or Sap** on Warrior with Berserker Rage active. |
| **Hand of Protection** (Paladin) | 10278 | Immunity to **Physical** attacks & CC | In WotLK 3.3.5a, `Blind` (2094), `Sap` (6770), `Gouge` (1776), `Cheap Shot` (1833), and `Kidney Shot` (408) are **ALL PHYSICAL**. **Do NOT cast any physical CC/stun into BoP**. |
| **Deterrence** (Hunter) | 19263 | 100% Parry & Spell Deflect from **Front** | Frontal CC immunes. The bot MUST force position to the strict **rear $120^\circ$ arc** before casting Kidney Shot or Cheap Shot. |
| **Icebound Fortitude** (DK) | 48792 | 100% Stun Immunity | **Do NOT cast Kidney Shot or Cheap Shot** into Icebound Fortitude. |
| **Bladestorm** (Warrior) | 46924 | Immunity to Stuns, Incapacitates, Disorients, Silences, Snares | **Do NOT cast Cheap Shot, Kidney Shot, Gouge, Sap, or Blind** into Bladestorm. Use `Dismantle` (Disarm) on Frame 0 to neutralize weapon damage instead. |

---

## 7. The "Damage-Breaks-CC" Golden Rule (Anti-Griefing Logic)

`Blind`, `Sap`, and `Gouge` break on ANY damage.

### 7.1 `HasMyDamageOverTime(Target)` Check
- The bot MUST NOT cast `Blind`, `Gouge`, or `Sap` on a target if the bot itself has active DoTs on that target:
  - `Rupture` (Spell ID: 1943 / 16511)
  - `Garrote` (Spell ID: 703)
  - `Deadly Poison` (Spell ID: 2823 / 314602)
- **Validation Guard:** If `HasMyDamageOverTime(target) == true`, `CanSafelyBlind(target)` and `CanSafelyGouge(target)` MUST return `false`.

---

## 8. Target Swap Constraint Engine & Dynamic Overrides

In 3.3.5a, combo points are target-bound.

### 8.1 Finish-Then-Swap Rules
1. **$\ge 3$ Combo Point Constraint:** If Rogue has $\ge 3$ CP on Target A, physical generators on Target B are forbidden UNLESS a target-swap override is triggered.
2. **Standard Finisher Execution before Swap:**
   - If Target A Stun DR clean $\rightarrow$ Cast `Kidney Shot` on Target A $\rightarrow$ Swap to Target B.
   - If Target A Stun DR dirty $\rightarrow$ Cast `Rupture` or `Eviscerate` on Target A $\rightarrow$ Swap to Target B.

### 8.2 The Off-Target CP-Generator Safeguard (Shiv, Hemorrhage, Gouge)
- **Rule:** The bot MUST NEVER cast `Shiv`, `Hemorrhage`, or `Gouge` on Target B for utility/peeling if Target A holds $\ge 1$ Combo Points.
- **Why:** In WotLK 3.3.5a, `Gouge`, `Shiv`, and `Hemorrhage` **all generate 1 Combo Point on hit**. Casting any of them on a secondary target will instantly erase all accumulated combo points on the primary target.
- **CP-Safe Utility Spells:** Use non-CP generating utility spells—`Kick` (0 CP), `Dismantle` (0 CP), or `Blind` (0 CP)—when peeling or interrupting an off-target while holding combo points on the main target.

### 8.3 Dynamic Target-Swap Override Triggers (Anti-Deadlock)
The bot immediately wipes/dumps combo points and swaps to Target B without waiting if Target A meets any of these conditions:
1. **Immunity Override:** Target A casts *Ice Block*, *Divine Shield*, *Hand of Protection*, or *Deterrence*.
2. **Distance / LoS Override:** Target A runs $> 15.0\text{yd}$ away or breaks Line of Sight for $> 1.0\text{s}$.
3. **Trinket-Punish Override:** Target A used Trinket, and an un-trinketable swap opportunity opens on Target B.
- **Action on Override:** If in melee range of Target A, dump CPs into an instant `Eviscerate` (if holding 3–5 CP) or `Slice and Dice` (if holding 1–2 CP). Never cast `Slice and Dice` at 4–5 CP! If out of range of Target A, wipe combo points instantly and acquire Target B.

### 8.4 Focus-Utility Exemption System
To peel or interrupt without wiping combo points on the primary target, utility spells must be executed directly on the `Focus` frame using API call `CastSpell(focusUnit, spellID)` while keeping `selectedTarget` locked on the kill target:
- **CP-Safe Focus Actions (0 Combo Points):** `Focus Kick`, `Focus Blind`, `Focus Dismantle`, `Focus Shadowstep-Kick`.
- **Forbidden Focus Actions (Generates CP):** `Focus Gouge`, `Focus Shiv`, `Focus Hemorrhage` (these generate 1 CP on the focus target, wiping all CPs on the main target).

### 8.5 Initiative Talent & Premeditation Instant 5-CP Combo
- *Premeditation* (14183) awards +2 CP.
- *Initiative* (3/3 - Talent) gives a 66% chance to add +1 CP on `Cheap Shot`, `Garrote`, or `Ambush`.
- **Opening Sequence:** Casting `Premeditation` (2 CP) + `Cheap Shot` (2 CP base + 1 CP Initiative) grants **4 or 5 Combo Points on Frame 1 of the opener**!
- **Follow-up:** If 5 CPs land on Frame 1, the bot can immediately follow up with a 5 CP `Kidney Shot` or 5 CP `Eviscerate` / `Expose Armor` on the next tick.

---

## 9. 3v3 Arena Setup, Pet Control & Hand of Sacrifice Mitigation

In 3v3 (e.g., RMP), the bot tracks three targets: `KillTarget`, `CC_Target1` (Healer), and `CC_Target2` (Off-DPS).

### 9.1 Shadow Dance Execution Limitations
- `Shadow Dance` (51713) allows stealth abilities, but **does NOT put the Rogue in Stealth or drop combat**.
- **Sap Restriction:** `Sap` requires the target to be Out of Combat. Even during Shadow Dance, you CANNOT Sap a target that is in combat!
- **Dance Off-Target Focus Priority:** The best use of Shadow Dance for off-targets is `Focus Cheap Shot` or `Focus Garrote` (neither requires the target to be out of combat).

### 9.2 Preparation (14185) & Glyph State Awareness
- **Baseline Preparation Reset:** Resets *Cold Blood*, *Shadowstep*, *Evasion*, *Sprint*, *Vanish*.
- **Glyph of Preparation (Spell ID 56821) Dependency:** Preparation DOES NOT reset *Dismantle*, *Kick*, or *Blade Flurry* UNLESS the Rogue has `Glyph of Preparation` active.
- **Code Check:** Query `Bot->HasAura(GLYPH_OF_PREPARATION)` before assuming Dismantle or Kick will be reset. (Preparation NEVER resets *Blind* or *Cloak of Shadows* in 3.3.5a).

### 9.3 Hunter/Warlock Pet-Control Protocol
- **Pet Sap Protocol:** If the primary healer is out of range or controlled, and the enemy pet is out of combat, `Sap` the pet before opening.
- **Pet Dismantle / Silence:** During `STATE_BURST_DANCE`, if the pet is within $8\text{yd}$ and ready to peel (*Roar of Sacrifice*, *Spell Lock*), execute `Dismantle` on the pet or `Focus Garrote` if in Dance.

### 9.4 Hand of Sacrifice / Divine Sacrifice Mitigation
When playing against Paladins (*Hand of Sacrifice* 6940 / *Divine Sacrifice* 64205):
- **Sacrifice Detection:** If the enemy healer or off-target Paladin has active Sacrifice, **DO NOT cast Blind, Gouge, or Sap on them**.
- **Why:** Hand of Sacrifice redirects damage taken by the Paladin's ally to the Paladin. Any damage dealt to the primary target will trigger redirected damage to the Paladin, instantly breaking `Blind`, `Gouge`, or `Sap`.
- **Action:**
  1. Have Priest/Shaman teammate dispel *Hand of Sacrifice* before casting Blind/Gouge.
  2. Use non-damage-breaking hard CC (*Kidney Shot* or *Cheap Shot* stun) on the Paladin.
  3. Swap direct damage onto the Paladin while Sacrifice is transferring damage.

---

## 10. Defensive Synergy & Team Cooldown Hierarchy

```cpp
bool ArenaRogueAI::ShouldUsePersonalDefensives() const
{
    if (HealerTeammate->HasUnitState(UNIT_STATE_STUNNED | UNIT_STATE_FLED | UNIT_STATE_SILENCED)) {
        return true; 
    }

    bool bopAvailable = TeammateHasSpellReady(SPELL_HAND_OF_PROTECTION);
    bool psAvailable  = TeammateHasSpellReady(SPELL_PAIN_SUPPRESSION);

    if (bopAvailable || psAvailable) {
        return false; // Trust teammate AI to apply external defensives first
    }

    return true; 
}
```

### 10.1 Team Defensive Rules Matrix
1. **Avoid Evasion-BOP Overlap:** If under heavy physical pressure and Paladin teammate has `Hand of Protection` ready, do not cast `Evasion`.
2. **Peeling Bladestorm via Dismantle (Disarm):**
   - **Immunity Rule:** *Bladestorm* (Spell ID 46924) immunes all stuns (`Cheap Shot`, `Kidney Shot`), incapacitates (`Gouge`, `Sap`), and disorients (`Blind`). **Do NOT attempt to stun or CC a Warrior during Bladestorm.**
   - **The Counter-Peel:** If an enemy Warrior casts *Bladestorm* near a low-HP teammate ($HP < 35\%$), the Rogue executes `Shadowstep` (or moves into range) $\rightarrow$ `Dismantle` (Spell ID 51722) on Frame 0. Disarming the Warrior removes their weapon, reducing Bladestorm damage to near zero.
3. **Feint vs. Area of Effect (AoE):** *Glyph of Feint* reduces AoE damage by 50%. If an enemy Warrior casts *Bladestorm* within 8 yards, cast `Feint` on Frame 0 and move out of radius instead of wasting `Evasion` (since Bladestorm cannot be evaded).

### 10.2 Tricks of the Trade (57934) Burst Buff Weaving
- `Tricks of the Trade` (Spell ID 57934) is off the Global Cooldown and grants a +15% damage buff to the targeted ally for 6 seconds.
- **Enforcement:** On Frame 0 of transitioning to `STATE_BURST_DANCE` or initiating a synchronized kill window, the bot MUST cast `Tricks of the Trade` on its primary DPS teammate (Mage / Priest / Hunter) to maximize team damage throughput.

---

## 11. Spatial, Movement & Facing Constraints

```
                   Target Facing Vector
                           ▲
                           │
             Frontal Arc   │   Frontal Arc
             (240° total)  │   (Blocked for Backstab)
            ───────────────┼───────────────
             Tight Rear Arc│   Tight Rear Arc
             (120° total)  │   (Spine-Lock Zone)
                           │
```

### Rule A: Spine-Lock ($120^\circ$ Tight Rear Angle Tracking)
- Lock position to a $120^\circ$ rear cone ($60^\circ$ on either side of target spine):
$$|\text{Target.GetRelativeAngle(Rogue)}| > \frac{2\pi}{3} \quad (120^\circ)$$
- Micro-stutter step vectoring maintains behind-position during target turning. If target turns, fallback to `Hemorrhage` on Frame 0.

### Rule B: Dynamic Pillar-Snapping
- If `STATE_DEFENSIVE_RESET` OR $HP < 35\%$, raycast 3D path to nearest LoS pillar, execute `AttackStop()`, pop `Sprint`, and cast `Vanish` upon entering LoS shadow.

---

## 12. Modular C++ Architecture & Discrete Validation Functions

When generating the production C++ state machine for AzerothCore, implement a dedicated `RogueArenaAI` class with the following discrete validation member functions:

```cpp
namespace ArenaBots {

enum PriestShieldBranch {
    SHIELD_BRANCH_A, // Shield active, WS active (Fresh shield / Good Priest)
    SHIELD_BRANCH_B, // Shield active, WS inactive (Messed up / <10s left)
    SHIELD_BRANCH_C, // Shield inactive, WS active (Vulnerability window)
    SHIELD_BRANCH_D  // Shield inactive, WS inactive (Clean target)
};

class RogueArenaAI {
public:
    // Core Tick Loop
    void Update(uint32 diff);

    // Discrete Validation Functions
    bool CanSafelyBlind(Unit* target) const;
    bool CanSafelyGouge(Unit* target) const;
    bool CanSafelySap(Unit* target) const;
    bool CanStunTarget(Unit* target) const;
    bool HasMyDamageOverTime(Unit* target) const;
    bool HasGlyphOfPreparation() const;
    bool HasDaggerInMainHand() const;
    PriestShieldBranch GetPriestShieldBranch(Unit* target) const;
    
    // Action Executors
    void ExecuteFramePerfectVanish();
    void EvaluateTrinketPunish();
    void ExecuteDistractSpinSap(Unit* stealthedTarget);
    void WeaveTricksOfTheTrade();

private:
    Unit* Bot;
    RogueState CurrentState;
    std::unordered_map<ObjectGuid, TargetDRTracker> DRTrackers;
    std::unordered_map<ObjectGuid, TrinketStateTracker> TrinketTrackers;
    std::vector<ActiveDoT> ActiveDoTsOnSelf;
};

// --- Discrete C++ Validation Implementations ---

PriestShieldBranch RogueArenaAI::GetPriestShieldBranch(Unit* target) const {
    if (!target) return SHIELD_BRANCH_D;

    bool hasShield = target->HasAura(17); // Power Word: Shield
    bool hasWeakenedSoul = target->HasAura(6788); // Weakened Soul

    if (hasShield) {
        return hasWeakenedSoul ? SHIELD_BRANCH_A : SHIELD_BRANCH_B;
    } else {
        return hasWeakenedSoul ? SHIELD_BRANCH_C : SHIELD_BRANCH_D;
    }
}

bool RogueArenaAI::CanSafelyBlind(Unit* target) const {
    if (!target || !target->IsAlive()) return false;
    
    // 1. DoT Check (Anti-Griefing)
    if (HasMyDamageOverTime(target)) return false;

    // 2. Physical & CC Immunity Checks (WotLK 3.3.5a Blind is Physical!)
    if (target->HasAura(10278) || // Hand of Protection
        target->HasAura(64205) || // Divine Shield
        target->HasAura(45438) || // Ice Block
        target->HasAura(46924))   // Bladestorm (Stun/Disorient Immune!)
        return false;

    // 3. Paladin Sacrifice Link Check (Redirected damage breaks Blind!)
    if (target->HasAura(6940) || target->HasAura(64205)) // Hand/Divine Sacrifice
        return false;

    // 4. DR Check
    if (GetDRState(target, DR_CAT_DISORIENT) == DR_IMMUNE) return false;

    return true;
}

bool RogueArenaAI::CanStunTarget(Unit* target) const {
    if (!target || !target->IsAlive()) return false;

    // 1. Physical / Stun Immunity Checks
    if (target->HasAura(48792) || // Icebound Fortitude
        target->HasAura(10278) || // Hand of Protection
        target->HasAura(64205) || // Divine Shield
        target->HasAura(45438) || // Ice Block
        target->HasAura(46924))   // Bladestorm (Stun Immune!)
        return false;

    // 2. Hunter Deterrence Arc Check (Must be strictly behind)
    if (target->HasAura(19263)) { // Deterrence
        if (!IsBehindTargetTight(target)) return false; // Deterrence parries from front
    }

    // 3. Stun DR Check
    if (GetDRState(target, DR_CAT_STUN) == DR_IMMUNE) return false;

    return true;
}

bool RogueArenaAI::HasMyDamageOverTime(Unit* target) const {
    if (!target) return false;

    // Check for active Rogue bleeds and stackable poisons applied by this bot
    return target->HasAura(1943, Bot->GetGUID()) ||  // Rupture
           target->HasAura(16511, Bot->GetGUID()) || // Rupture rank
           target->HasAura(703, Bot->GetGUID()) ||   // Garrote
           target->HasAura(2823, Bot->GetGUID());    // Deadly Poison
}

} // namespace ArenaBots
```