# Arena Team Coordination — Design Document

Status: **Phases A–C validated in skirmish, Phases D + E implemented 2026-07-13** (D/E untested).
Next pass: **Phase F — game sense, cover & positioning** → see `arena-game-sense.md`.
Phase E code: matchup preset table (§4.1: 13 archetype rows, wildcard default) chosen at
first think once both comps classify — killPolicy steers the focus sort (SQUISHIEST_DPS
deprioritizes healers, TRAIN_ONE holds 6s/2-band swaps, SWAP_ON_CDS prefers ledgered-burned
targets), stance shifts turtle/window stability thresholds, SURVIVE_THEN_PUNISH blocks
windows until an enemy offensive CD is ledgered, ATTRITION_MANA raises the healer-OOM
gate to 35%. Human integration: assist mode (human's victim = team focus, 1.5s sticky;
`AiPlayerbot.Arena.HumanLead`), party chat command `arena
focus <name> | burst | save | fallback | clear | status` (single-bot ack), throttled
party callouts on plan/focus/window/turtle/reset/peel (`AiPlayerbot.Arena.Callouts`,
only when a human teammate is present; plain lines — PlayerbotTextMgr templating
deferred), enemy kill taunts (`AiPlayerbot.Arena.EnemyFlavor`, off by default).
Phase E known limits: opener-variety presets (PILLAR_WAIT/RUSH/SPREAD movement) and the
spread-out multiplier are not wired (spread is recorded in the plan but unused);
difficulty knob tuning pass still pending (deliberately parked); 3v3/5v5 untested.
Phase D code: observed-only enemy cooldown ledger (~35-entry aura watch list scanned
while visible, per-team, availability = last-seen + known WotLK CD); KILL_WINDOW phase —
opens from NEUTRAL when the focus has no active defensive, every enemy healer is
answerable (dead/CC'd/OOM/out of range/fresh DR for a deliverable CC), and ≥half our
boost-capable bots have their primary offensive CD ready; 12s time-box, 8s retry
cooldown, exits on kill/wall/timeout/stability collapse. Burst sync via
`ArenaBoostHoldMultiplier`: ~26 offensive-CD actions (incl. berserking/blood fury
racials) suppressed outside windows, released together inside — resource CDs
(cold snap, bloodrage, shadowfiend, arcane torrent, use trinket) deliberately exempt.
CC-chain sequencer: during a window the enemy healer may be re-CC'd while still
controlled once remaining control < 2s (precast next link); DR checks force category
rotation. Trinket baiting (difficulty 3) deferred — enemy bots cannot trinket anyway.
Phase D known limits: ledger availability overestimates by roughly the aura duration
(refreshed while active); trinket-use inference not implemented; warrior/DK have no
boost *strategy* (their CDs fire from spec strategies — still gated by the hold
multiplier); priest shadowfiend boost node references a nonexistent "boost" trigger
(pre-existing latent bug, for the class pass).
Phase C code: phase state machine (GATES/OPENER/NEUTRAL/TURTLE/RESET, pressure-driven,
in the brain); peel assignments (healer under attack → nearest capable melee, snare/stun
table, 4s TTL) via `ArenaPeelAction`; proactive DEFEND flags firing class defensives well
before the old self-health emergency triggers (incl. paladin divine protection and DK
anti magic shell, which previously had no trigger path at all); healer LoS-break
repositioning — the solver samples a ring around the healer against the vmap
(`Map::isInLineOfSight` + `PathGenerator`), so **no authored pillar tables are needed**
(§5.1 anchor data becomes an optional refinement); RESET drink via `ArenaTactics`
(works with the default `AiPlayerbot.BotCheats=food` fake-drink path); CC-break
discipline via `ArenaCcBreakMultiplier` — racial-only (EMFH/WotF), because the module
has **no PvP-trinket support at all** (`UseTrinketAction` only uses positive buff/mana
trinkets — closing that is future work).
Phase C known limits: warlock has no defensive action registered (no "sacrifice");
peel table is castability-gated, so wrong-stance/form entries simply skip.
Phase B code: brain CC assignments (DR-checked via `GetDiminishingReturnsGroupForSpell`
+ `Unit::GetDiminishing`, healer-first victims, one caster per victim, 8s TTL, dropped
on land/immunity/focus-overlap) consumed by `CcTargetValue` (brain-authoritative in
arena — no freelance CC while a brain runs); interrupt-token rotation + humanized kick
delay via `ArenaInterruptTokenMultiplier` in the new `"arena coordination"` strategy;
warlock fear unwired from raid-icon-only targeting in arena (`RtiCcTrigger` +
`Cast{Fear,Banish}OnCcAction`); arena combat set now adds `cc` for all classes.
Phase B known limits: token ignores range to the casting enemy (a heal can slip
through while the holder is out of position — Phase D's shadow fixes this); no CC
chains yet (Phase D); shaman/warrior/DK still have no cc strategy (§6.4).
Phase A code: `src/Ai/Arena/ArenaBrain.{h,cpp}` + wiring in `EnemyPlayerValue`,
`PartyMemberToHeal`, `PlayerbotAI::UpdateAI`, `Playerbots.cpp` (BG end hook),
config (`AiPlayerbot.Arena.*`), and the `.playerbots debug arena` dump command.
Implementation deviation from §2: the BG start/end hooks and GM dump run on the
*world* thread while bot ticks run on map threads, so the instance-id container
is mutex-guarded and handed out as `shared_ptr`; per-instance state contents
remain single-threaded (map thread) as designed.
Builds on the phase-1 arena overhaul (uncommitted): `EnemyPlayerValue::CalculateArenaTarget`,
`ArenaTactics::huntEnemy`, stealth/prowl openers, arena CC-target early-accept.

Goal: give arena bots **team gamesense** — a per-team "brain" that picks a game plan,
adapts as the fight develops, and tells each bot when to kill, swap, peel, CC, burst,
turtle, and reset. The result should be fun to play *with* (bots that follow up on your
plays and communicate) and fun to play *against* (bots that punish mistakes but have
human-like reaction times and imperfect information).

---

## 1. Design principles

1. **Direct, don't drive.** The brain never casts spells or moves bots directly. It
   publishes *directives* (kill target, CC assignment, stance, burst flag, interrupt
   token) that existing class engines consume through the normal
   Value/Trigger/Multiplier machinery. Class rotations keep working untouched; the
   brain only bends priorities. This is the same philosophy as the BWL raid layer.
2. **One source of truth per team, computed once.** Today's focus targeting works by
   every bot deterministically computing the same answer. That breaks down for
   stateful decisions (CC chains, interrupt rotation, burst windows). Replace
   convergence-by-construction with an explicit **blackboard** keyed by arena
   instance — the same pattern as `bgStrategies`
   (`BattleGroundTactics.cpp:118`, keyed by `bg->GetInstanceID()`).
3. **Fair information model.** The brain may only know what a coordinated human team
   could know: last-seen positions for stealthed/vanished enemies, enemy cooldowns
   only when *observed* being used, DR states only for CC the team applied or saw
   break. No omniscience — that's what makes it fun to play against.
4. **Humanized execution.** Reaction delays, occasional jukes landing, imperfect
   focus. Difficulty is a config dial that tightens these, not a different code path.
5. **Group-less by design.** Skirmish bots (incl. mod-low-level-arena solo queue) have
   **no `Group`**. All enumeration goes through `bg->GetPlayers()` +
   `GetBgTeamId()`; role checks use `PlayerbotAI::IsHeal/IsRanged/...(p, /*bySpec=*/true)`.
   Never store `Player*` in the blackboard — store `ObjectGuid`, resolve per use.
6. **Bracket-agnostic.** Everything is expressed as role slots and assignments, so the
   same brain runs 2v2, 3v3, 5v5. Comp library entries are archetype-based, not
   hardcoded class triples.

---

## 2. Architecture overview

```
                      ┌────────────────────────────────────────────┐
                      │  ArenaMatchState (per bg instance id)      │
                      │  ┌──────────────┐  ┌──────────────┐        │
                      │  │ TeamBrain A  │  │ TeamBrain H  │        │
                      │  │ perception   │  │ perception   │        │
                      │  │ plan/phase   │  │ plan/phase   │        │
                      │  │ directives   │  │ directives   │        │
                      │  └──────────────┘  └──────────────┘        │
                      │  shared: EnemyIntel ledgers (per player)   │
                      └────────────────────────────────────────────┘
                             ▲ write (think tick)      │ read (every bot tick)
                             │                         ▼
   first bot to tick past nextThinkTime      AI values: "arena directive",
   recomputes its team's brain               "arena focus", "arena cc assignment",
   (all bots share one map thread →          "arena stance", "interrupt token", ...
    no locking needed)                       consumed by triggers/multipliers/actions
```

- **Container**: `std::unordered_map<uint32, ArenaMatchState>` in a new
  `src/Ai/Arena/` directory (new home for all of this; `BattleGroundTactics.cpp` is
  already 4k+ lines). Created lazily on first arena tick or via the
  `OnBattlegroundStart` hook (as `bgStrategies` does); erased on BG end / destructor
  and swept for dead instance ids periodically.
- **Threading**: one arena = one map instance = one map thread; every participating
  bot's `UpdateAI` runs there. Plain data, no locks. (Contrast: anything touched from
  the world thread would need the `PlayerbotWorldThreadProcessor` queue — avoid.)
- **Think tick**: brain state has `nextThinkTime`. The first bot whose
  `ArenaTactics`/trigger evaluation runs past it recomputes the team plan
  (default every **250 ms**, config). Cheap event-driven updates (enemy cast started,
  aura applied) can be folded into per-bot value reads between think ticks.
- **Lifecycle events** the brain consumes: match status changes
  (`STATUS_WAIT_JOIN` → `STATUS_IN_PROGRESS` → `STATUS_WAIT_LEAVE`), player death,
  player leave/logout (roster refresh every think tick guards against dangling guids).

### Directive model

Per bot, the brain publishes one `BotDirective`:

```cpp
struct BotDirective
{
    DirectiveRole role;        // KILL, SWAP, CC, PEEL, DEFEND, HEAL, RESET, OPENER_HOLD
    ObjectGuid    target;      // who to act on (kill target, cc victim, peel threat…)
    uint32        suggestedSpellId; // optional: which CC/defensive to use
    TimePoint     expiry;      // directives decay; engine falls back to phase-1 behaviour
    bool          burstWindow; // pop offensive cooldowns now
    bool          holdCooldowns; // inverse: save boost/CC for the called window
    uint8         interruptSlot; // 0 = you own the next interrupt on the focus/healer
};
```

Exposed to each bot through new AI values (all `ManualSetValue`-backed reads of the
blackboard): `"arena directive"`, `"arena focus target"`, `"arena cc assignment"`,
`"arena stance"`. Existing values get arena-aware branches:
`EnemyPlayerValue::CalculateArenaTarget` becomes the **fallback** when no brain
directive exists (solo bots, brain disabled by config).

---

## 3. Perception layer

What the brain tracks, per think tick. All of it lives in the blackboard.

### 3.1 Roster & comp classification

- Enumerate `bg->GetPlayers()`, split by `GetBgTeamId()`.
- Tag each player: class, spec tab (`AiFactory::GetPlayerSpecTab`), role flags via
  `bySpec=true` classifiers, melee/ranged/caster, healer-by-spec.
- Reduce each team to a **comp archetype**: `DOUBLE_DPS_MELEE`, `DOUBLE_DPS_CASTER`,
  `DPS_CASTER_MELEE`, `HEALER_DPS`, `HEALER_DOUBLE_DPS`, `DOUBLE_HEALER`, … (open
  enum; 5s adds `HEALER_HEAVY`, `CLEAVE`, `SPREAD_CASTER`).

### 3.2 EnemyIntel ledger (per enemy player)

| Field | Source | Fairness rule |
|---|---|---|
| Last-seen position + timestamp | position when visible & in LoS of any teammate | stale when stealthed/out of sight; brain plans against last-seen, not live |
| Health/mana history (sliding ~10 s) | direct read while visible | healer mana % drives the attrition game |
| Current cast | `GetCurrentSpell(CURRENT_GENERIC/CHANNELED)` | only while visible |
| DR state per category | `Unit::GetDiminishing(group)` (core tracks it — `Unit.h:1856`) | read only for categories the team has applied or watched break |
| Defensive/offensive CD usage | **observed** aura applications from a watch list (Recklessness, Avenging Wrath, Icy Veins, Ice Block, Divine Shield, Pain Suppression, Evasion, Deterrence, Barkskin, trinket auras…) | on observe: record use time + known WotLK CD duration → "their wall is down for ~4 min" |
| Trinket state | inference: our CC aura removed well before expected duration, or target acts while a stun should hold → mark trinket used (2 min ledger) | never known a priori |
| Interrupt/kick observed | enemy interrupt landing on us | drives juke-baiting later |

The aura watch list is a static table (spell id → ledger slot → cooldown duration),
one row per meaningful WotLK PvP cooldown. Start with ~40 entries covering trinkets,
immunities, walls, and burst CDs; grow as gaps show in testing.

### 3.3 Pressure model

Per team, per think tick:

- **Incoming pressure** on each member: damage taken over the last ~4 s (sliding
  window fed from health deltas — cheap and observation-fair), number of enemies
  targeting them, active enemy burst auras.
- **Team stability score**: effective health of the most-endangered member, whether
  the healer is (a) alive, (b) un-CC'd, (c) in LoS of the endangered member,
  (d) mana %.
- **Kill pressure we're generating**: focus target's health trend, their healer's
  ability to answer (CC'd? OOM? out of LoS?).

These scalars drive phase transitions and peel/defend directives — no magic AI, just
thresholded state.

---

## 4. Decision layer

### 4.1 Match plan (chosen behind the gates)

At `STATUS_WAIT_JOIN` the brain classifies both comps and picks a **plan preset**
from a small data-driven matchup table (our archetype × theirs → preset), with a
sane default when unmatched:

```cpp
struct PlanPreset
{
    OpenerStyle  opener;        // STEALTH_SAP_OPEN, PILLAR_WAIT, RUSH, SPREAD_CASTERS
    KillPolicy   killPolicy;    // HEALER_FIRST, SQUISHIEST_DPS, TRAIN_ONE, SWAP_ON_CDS
    StanceBias   stance;        // AGGRESSIVE / NEUTRAL / DEFENSIVE opening stance
    WinCondition winCon;        // BURST_WINDOW, ATTRITION_MANA, SURVIVE_THEN_PUNISH
    bool         spread;        // spread vs stack (vs cleave/AoE comps)
};
```

Examples of the reasoning this encodes:

- **Us healer+DPS vs double DPS** → `SURVIVE_THEN_PUNISH`: open defensive, pillar
  early, force their cooldowns into our defensives, kill window when their burst is
  spent.
- **Us with rogue vs healer team** → `STEALTH_SAP_OPEN` + `BURST_WINDOW`: sap the
  healer (or the DPS if we open on the healer), synchronized swap-burst.
- **Healer mirror** → `ATTRITION_MANA`: interrupt/purge efficiency, drink resets,
  train the enemy healer's mana, never overextend.
- **Vs caster cleave** → spread, assign interrupts, hug pillars.

### 4.2 Phase state machine (per team)

```
 GATES ──► OPENER ──► NEUTRAL ◄──────────────┐
                        │  ▲                 │
        burst ready &   │  │ window failed / │ nobody in combat,
        target killable │  │ target immune   │ safe to regen
                        ▼  │                 │
                   KILL_WINDOW ──► (kill) ──► RESET/RECOVER
                        │
        we're the ones  ▼
        dying ──► DEFENSIVE/TURTLE ──► back to NEUTRAL when stabilized
```

- **GATES**: roster/comp/plan; stealth openers (`tryStealthOpener`, exists); pre-buff.
- **OPENER**: execute the preset — e.g. team holds at pillar edge
  (`OPENER_HOLD` directives) while the rogue positions the sap; a single "engage"
  cue flips everyone to KILL simultaneously. This replaces the current trickle-in.
- **NEUTRAL**: default trading state. Focus fire per kill policy, healers pillar-play,
  interrupt rotation running, CC used reactively (peel, catch a healer drinking).
- **KILL_WINDOW**: entered when the *window conditions* hold (see 4.4). Time-boxed
  (~10–15 s); exits on kill, on the target escaping with a major immunity, or timeout.
- **DEFENSIVE/TURTLE**: entered on pressure-model alarm (our healer CC'd + member
  under burst; or stability score below threshold). Directives: endangered member
  DEFENDs (wall / pillar retreat), melee PEEL, healer gets guarded, everyone stops
  overextending. Offensive cooldowns held.
- **RESET/RECOVER**: no live combat → healers and casters drink (out-of-combat regen
  is legal in arena), re-stealth (exists), regroup on anchor, re-enter NEUTRAL.

Both teams run brains independently — bot-vs-bot matches get real back-and-forth:
one team's kill window is the other's turtle call.

### 4.3 Standing assignments (recomputed each think tick)

- **Focus/kill target**: per kill policy + live vetoes: skip targets with active
  immunity (Ice Block, Divine Shield, Deterrence — *swap, don't whack the block*),
  deprioritize targets under Pain Suppression / heavy externals, prefer targets whose
  escape CDs are ledgered as used.
- **Swap calls**: `SWAP` directive when the veto fires or a better window appears
  (enemy DPS overextends past the pillar at 60% with no trinket). Swaps are sticky
  for a minimum duration to avoid flapping (the 20%-band idea, promoted to the brain).
- **Peel assignment**: when pressure model flags our healer/caster, assign the
  best-positioned melee (or a ranged with roots) a `PEEL` directive: target = the
  threat, suggested spell = class snare/stun table entry. Peeler returns to KILL when
  pressure clears.
- **Interrupt rotation**: brain keeps an ordered list of team members with interrupt
  off cooldown; `interruptSlot 0` = token holder. Only the token holder's interrupt
  triggers pass (multiplier suppresses the rest) — no more three kicks on one heal.
  Exception: during KILL_WINDOW, a second bot may shadow the healer.
- **CC assignments**: see 4.4/4.5 — always DR-checked, always deduplicated (one bot
  per CC victim per moment).
- **Healer directives**: `HEAL` with a *position anchor* (pillar edge in heal range of
  the most-likely-focused teammate), plus explicit `DEFEND` (self CDs, trinket rules)
  and `RESET` (drink) calls.

### 4.4 Kill windows — the money feature

Window preconditions (all read from the ledgers):

1. Kill target's known escapes down or ledgered-used (trinket, wall, blink/sprint…).
2. Their healer answerable: fresh DR on at least one CC category we own, or already
   OOM/dead/out of position.
3. Our burst available: participating bots' boost CDs off cooldown (own-cooldown
   checks exist: `HasSpellCooldown`).

Window execution (directives, sequenced by the brain across think ticks):

1. **Healer lockdown first**: CC assignment on the enemy healer — a *chain across DR
   categories* (e.g. stun → fear → silence), each cast cued as the previous wears,
   never into immunity (`GetDiminishing` check).
2. **Burst cue**: `burstWindow=true` for the killers → boost actions fire together.
   Outside windows, `holdCooldowns` suppresses `BoostTrigger` (today it fires
   whenever the target is a player — the brain adds discipline).
3. **Interrupt shadow** on the healer for casts that get through.
4. **Trinket bait** (higher difficulties): open the chain with the *cheap* stun to
   bait the trinket, then land the real chain.
5. Abort/adapt: target immunity → instant SWAP directive or CC-stack-and-wait.

### 4.5 DR-aware CC planning

- Map each team CC spell → DR category via `GetDiminishingReturnsGroupForSpell`
  (core `SpellMgr`), cached in a static table at startup.
- Before any CC assignment: `victim->GetDiminishing(group)` — assign only if the
  resulting duration is worth the global (skip at `DIMINISHING_LEVEL_IMMUNE`,
  usually skip at level 3 = 25%).
- Chain planner prefers rotating categories; publishes "next in chain" so the second
  CCer precasts as the first wears (cast-time CCs like poly/fear start early).
- The existing arena early-accept in `CcTargetValue` (`CcTargetValue.cpp:45`) becomes
  the fallback; when a brain assignment exists, `"cc target"` reads it instead.

---

## 5. Actuation layer — wiring directives into the engines

| Directive | Mechanism |
|---|---|
| KILL / SWAP focus | `"enemy player target"` (and `"dps target"`) read the brain focus; `CalculateArenaTarget` is the no-brain fallback. Swap = value change + `Reset()` of dependent cached values. |
| CC assignment | `"cc target"` arena branch returns the assigned victim for the assigned spell; a new `ArenaCcAssignedTrigger` fires the class's existing `CastCrowdControlSpellAction` at `ACTION_INTERRUPT`-class relevance when an assignment is pending. |
| Interrupt token | New `Multiplier` on interrupt actions: relevance ×0 unless `interruptSlot == 0` (or KILL_WINDOW shadow). Existing per-class interrupt triggers/actions unchanged. |
| Burst window | New `ArenaBurstWindowTrigger` → class `boost` actions at high relevance; inverse multiplier suppresses `BoostTrigger` while `holdCooldowns`. |
| PEEL | Target override to the peel threat + new lightweight `PeelAction` that prefers the class snare/stun table (Hamstring, Frost Nova, Earthbind, Concussion Blow, Bash…), then resumes. |
| DEFEND | New `ArenaDefendTrigger` fires the class's existing defensive actions (§6) *proactively* (today they're all self-health-gated); healer variant cues externals (Pain Suppression, BoP, Guardian Spirit) on the flagged teammate. |
| HEAL anchor / pillar play | New movement actions (see 5.1). |
| RESET | Retreat-to-anchor + existing `"drink"` action once out of combat; re-stealth already handled by `huntEnemy`. |
| Trinket discipline | Arena-aware gate on `RacialsStrategy`/`use trinket`: don't burn the break on the first stun if our healer is free and we're not in their kill window; *do* break instantly when we're the kill-window target or our own window needs us active. |

New strategy `"arena coordination"` (added alongside `"arena"` in
`AiFactory.cpp:483/710`) owns all new triggers/multipliers, so the whole layer can be
toggled per bot and by config.

### 5.1 Positioning & pillar play

- **Static per-map anchor data** (like `moveToCenter`'s rally tables, but richer):
  for each arena map, author pillar anchor points + preferred healer side per spawn.
  Nagrand pillars, Blade's Edge pillars/ramp shadows, Ruins tomb/graves, Dalaran
  boxes/waterworks. RV pillars are dynamic gameobjects (`BattlegroundRV.cpp:240`) —
  RV stays disabled (already weight-0) until last.
- **LoS-break solver**: given an anchor and an enemy, sample points around the anchor
  ring and pick one where `IsWithinLOSInMap(enemy) == false` but LoS to the anchor
  teammate holds. That's the healer's kite/juke spot and the RESET retreat point.
  (No such helper exists today — net-new, but small: it's a sampling loop over
  existing vmap LoS checks + `PathGenerator` reachability.)
- **Healer default position**: pillar edge, ≤ heal range of the pressure-model's
  most-likely-focus teammate, LoS-breakable from the enemy's main caster.
- **Spread rule**: when the plan says spread (vs cleave), a multiplier penalizes
  movement that stacks teammates within AoE radius.
- Movement uses the existing smoothed primitives (`MoveTo`/`Follow` with
  `SmoothBotMovement`), so coordinated repositioning looks organic, not robotic.

---

## 6. Class-coverage gaps to close (prerequisites)

From the coverage audit:

1. **`cc` strategy not in default combat set** for Rogue, Priest, Paladin, Shaman,
   Warrior, DK — enable in the arena strategy block (`AiFactory.cpp:483-487`) so
   assignments have actions to land on. (Mage/Warlock/Hunter/Druid already have it.)
2. **Healer heal-target is Group-only** (`PartyMemberToHeal` iterates
   `bot->GetGroup()`): solo-queue skirmish healers can't heal teammates. Add an arena
   branch enumerating `bg->GetPlayers()` by team — same fix shape as
   `CalculateArenaTarget`. **This is broken today regardless of the brain; do it first.**
3. **Defensive CDs are self-health-only**: keep those triggers, add the
   directive-driven proactive path (§5 DEFEND).
4. **Shaman/Warrior CC** is thin (hex/intimidating shout wiring) — verify actions
   exist and are castable in arena; add if missing.
5. **Druid open-world prowl / cat weaving** — still TODO from phase 1; arena brain
   only needs the gate/restealth paths that already work.

---

## 7. Playing *with* the bots — human integration

When a human is on the team, the brain demotes itself from commander to **support
caller**:

- **Assist mode (default)**: the human's current victim becomes the team focus
  (read the human's target each think tick; sticky to avoid flap while they tab).
  Kill windows still get *suggested* — bots sync their burst to the human's target
  when the window conditions hold rather than calling their own.
- **Chat commands** (existing chat-command infra): `focus <name>`, `cc <name>`,
  `peel`, `burst now`, `save cds`, `fall back`, `drink`. Each maps to a direct
  blackboard write.
- **Callouts to the human** (`SayToParty` — `PlayerbotAI.cpp:2807`): the brain
  narrates its state so the human can play off it: *"Swapping to the priest —
  trinket's down."*, *"Peeling the warrior off you."*, *"Sheep on DR, saving poly."*,
  *"Burst ready — call it."* Throttled, config-gated, templated via `PlayerbotTextMgr`
  so lines vary.
- **Enemy flavor** (config-gated, off by default): occasional `Say` taunts from the
  opposing team on kills/wins — fun to play against, cheap to add.

---

## 8. Humanization & difficulty

One brain, dialed by config — `AiPlayerbot.Arena.Difficulty` (0–3) sets a struct of
knobs rather than branching logic:

| Knob | Casual (0) | Skilled (2) | Cutthroat (3) |
|---|---|---|---|
| Think tick | 500 ms | 250 ms | 250 ms |
| Directive reaction delay (per bot, jittered) | 600–1200 ms | 250–600 ms | 150–400 ms |
| Interrupt: reaction / juke susceptibility | slow, kicks first fake | medium | fast, waits out jukes probabilistically |
| Trinket bait plays | never | sometimes | yes |
| DR precision | ignores DR | avoids immune | full chain planning |
| CD ledger accuracy | forgets | remembers big CDs | remembers everything observed |
| Swap discipline | trains one target | swaps on immunities | hunts windows |

Humanizing details worth keeping at *all* levels: directives take effect after the
per-bot jittered delay (no team-wide same-tick pivots), interrupts hold a randomized
150–400 ms before firing (juke-able!), and focus fire tolerates the odd stray cast.

---

## 9. Config surface

```
AiPlayerbot.Arena.CoordinationEnable = 1
AiPlayerbot.Arena.Difficulty = 2            # 0..3, see table
AiPlayerbot.Arena.ThinkIntervalMs = 250
AiPlayerbot.Arena.Callouts = 1              # party-chat narration
AiPlayerbot.Arena.EnemyFlavor = 0           # taunts from enemy bots
AiPlayerbot.Arena.HumanLead = 1             # assist-mode when human present
```

Registered the standard way (`PlayerbotAIConfig::Initialize` +
`conf/playerbots.conf.dist`), mirroring the `SmoothBotMovement` addition.

---

## 10. Observability & testing

- **Logging**: `LOG_DEBUG("playerbots.arena", ...)` on every phase transition,
  directive change, window open/close, and ledger event (trinket inferred, CD
  observed). One line each, grep-able per instance id.
- **Brain dump**: a debug chat command (existing bot chat-command infra) that makes a
  bot whisper the current blackboard: phase, plan, directives, DR/CD ledgers.
  Indispensable for "why did nobody peel me".
- **Test rig**: mod-low-level-arena skirmish at 60, the deliberately-squishy
  priest/rogue comp, plus scripted matchups per phase below. Watch as the human
  teammate *and* as the opponent; both perspectives are acceptance criteria.
- Per-phase acceptance criteria are listed with each phase.

---

## 11. Implementation roadmap

Ordered so every phase is independently shippable and testable in skirmish.

### Phase A — Blackboard skeleton + perception + explicit focus
`src/Ai/Arena/{ArenaBrain.h,cpp, ArenaIntel.h,cpp, ArenaValues.cpp}`
- `ArenaMatchState` map + lifecycle (create on start, erase on end, guid-only storage).
- Roster/comp classification; pressure-model v1 (health-delta windows).
- Brain-published focus target; `CalculateArenaTarget` demoted to fallback.
- **Fix the Group-less healer bug** (§6.2) — arena heal-target path.
- Config plumbing + logging + brain-dump command.
- ✔ Accept: skirmish healers heal; both teams visibly focus one target and swap off
  Ice Block/bubble (basic veto list); no dangling-guid crashes across leavers.

### Phase B — DR-aware CC + interrupt rotation
- DR table (spell → group) + `GetDiminishing` reads; CC assignment machinery;
  `cc` strategy enabled for the missing classes; assignment-driven `"cc target"`.
- Interrupt token multiplier + humanized kick delay.
- ✔ Accept: no double-sheep-into-immune; kicks alternate between bots; sap opener
  still works and chains into the opener plan.

### Phase C — Phases, stances, peeling, defense, positioning
- Phase state machine + stance directives; PEEL and DEFEND wiring; proactive
  defensive-CD triggers; trinket discipline.
- Pillar anchor tables for NA/BE/RL/DS + LoS-break solver; healer positioning; RESET
  (drink) behaviour.
- ✔ Accept: healer bots pillar when trained; melee peels off your healer within ~1 s
  (at difficulty 2); teams turtle when behind on cooldowns; bots drink between
  engagements.

### Phase D — Kill windows, cooldown ledger, burst sync
- Aura watch list + CD/trinket ledgers; window preconditions; CC-chain sequencer;
  synchronized boost with hold-cooldowns suppression; trinket baiting (difficulty 3).
- ✔ Accept: watching a bot-vs-bot 2v2, you can narrate it like a real match — opener,
  probe, cooldown trade, window, kill (or reset and re-probe).

### Phase E — Pizazz: comp library, humans, personality
- Matchup preset table (start with ~10 archetype pairs); opener variety.
- Human assist-mode + chat commands + party callouts; enemy flavor lines.
- Difficulty tuning pass across all knobs; 3v3/5v5 validation.
- ✔ Accept: playing 2v2 with a bot partner feels like a teammate, not an escort quest.

Dependency notes: A blocks everything; B and C are independent of each other after A;
D needs B (DR/CC) and benefits from C (defensive reads); E is polish on top.

---

## 12. Risks & open questions

- **`pvp` strategy vs arena combat set**: verify what actually drives target
  acquisition in arena combat today (`pvp` is added in the general non-combat set but
  not the arena combat block) before rewiring focus — trace one skirmish with logging.
- **Value cache staleness**: brain writes must `Reset()` dependent
  `CalculatedValue`s or use short check intervals; audit when wiring each value.
- **Directive thrash**: every assignment needs hysteresis (min hold times) — the
  20%-band lesson generalizes.
- **Perf**: 250 ms think tick doing roster scans + aura reads for ≤10 players is
  trivial next to existing per-bot value churn, but keep the aura watch list a flat
  array scan, not per-spell `HasAura` string lookups.
- **Drinking in combat-flagged limbo**: confirm `DrinkAction` works in arena between
  engagements (sit + out-of-combat check); may need an arena-specific regen action.
- **Stealth openers vs fairness**: enemy brain must *not* see stealthed bots — audit
  every intel read against the visibility rule (`CanSeeOrDetect`).
- **RV**: stays disabled until the elevator/pillar dynamics get bespoke handling.
