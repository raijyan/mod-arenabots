# Arena class pass — rogue/priest first (Phase G/H plan)

**Status: batches 2-6 + finding 18 BUILT and log-verified 2026-07-15
morning (far-pillar march, posture thrash, peel churn all dead).
PENDING REBUILD — Batch 7 (2026-07-15 morning): HUNTED dance rewrite
(12-point half-circle sampling vs ALL enemy ranged + strict-improvement
stickiness, finding 24), commit-fallback geometric step (25), enemy
healers exempt from IsThreatToHealer (23 threat-read half).
Workstream M IMPLEMENTED same morning (full-speed face-locked
backwards splines; core MovePointBackwards velocity param; FleeAction
+ arena reposition legs wired). GUIDE AUDIT COMPLETE — 3-column ledger
+ ordered worklist H1-H6 below (headline: trinket economy MOOT in
bot-vs-bot; H1 = sub kit + energy pooling, H2 = window formalization,
H3 = scream-window + Mana Burn). Open: cheap-shot castability
(instrumented), opener placement (→ H4), fear-window/safe-idle (→ H3),
G8 filler, chase-intercept.**
Successor to
`arena-game-sense.md` (Phase F, complete). Two workstreams: **G** = the
remaining brain-level "bits and bobs" queued from the F skirmishes, **H** =
the class pass proper, starting with the test pair Mike plays with —
Subtlety Rogue + Discipline Priest.

**Success bar (Mike's): the rogue+priest bots can win a 2v3 against the
opposing team. Then we know we've cracked it.**

**Doctrine update 2026-07-15: the flagship bots play OUTRAGEOUSLY —
fair-information is no longer the design ceiling.** The goal is the
RP pair massively outplaying opposition running worse logic; use the
best server-side reads available (exact in-flight cast damage, real
dot math, precise timers). "What a human could infer" becomes a lower
difficulty preset later, not a constraint now.

**Comp roadmap (Mike)**: RP (current) → Priest+Mage (adds casted
burst, fake-casting, poly/blink economy; priest doctrine carries) →
Rogue+Mage (hardest: no healer — pure setup/tempo, damage-as-defense)
→ **full RMP 3v3** (works because every pair inside it is 2v2-viable,
and by then every pair is proven) → then more classes.

Reference for advanced plays: `arena-stratagem-catalogue.md` (fold G1/G2
into its rogue/priest entries as they land).

---

## What the code audit found (2026-07-14)

Grounding for everything below; file refs verified.

### Rogue
- **There is no Subtlety strategy.** `AiFactory.cpp:374-378` maps
  `ROGUE_TAB_SUBTLETY` onto the *Assassination* combat strategy ("melee").
  A sub-specced bot runs a mutilate-flavored PvE rotation.
- **Missing entirely** (no action/trigger registered anywhere in
  `src/Ai/Class/Rogue/`): **Premeditation, Shadowstep, Shadow Dance,
  Preparation.** Gouge is registered but wired to nothing. Kidney Shot only
  exists as the fallback of the "kick" ActionNode — never a deliberate CC.
- Openers work by strategy stacking: `CheckStealthAction`
  (`RogueActions.cpp:62-79`) stacks `+stealthed` while the stealth aura is
  up; `StealthedRogueStrategy` (`DpsRogueStrategy.cpp:280-364`) then fires
  sap (ACTION_HIGH+3) / ambush (behind) / cheap shot (front).
  `UnstealthAction::isUseful` already returns false in arena.
- **Poisons**: live path is `GenericRogueNonCombatStrategy.cpp:42-48` —
  "main hand weapon no enchant" → `use instant poison on main hand`,
  "off hand weapon no enchant" → `use deadly poison on off hand`
  (`RogueActions.cpp:104-164`, name-suffix string lookup, highest rank
  first). Stock comes from `PlayerbotFactory::InitConsumables`
  (`PlayerbotFactory.cpp:1092-1117`): hardcoded Instant+Deadly ID lists,
  20 of each. **No Wound/Crippling/Mind-numbing IDs exist in the module,
  and no consumable code anywhere checks InArena()/BG.** Supply plumbing is
  already in place: the F-era gate-phase restock
  (`BattleGroundTactics.cpp:4276-4285`) calls `InitConsumables` every gate
  tick, and a `maintenance` chat command exists
  (`TrainerAction.cpp:176`, config `AiPlayerbot.MaintenanceCommand`).
  There is also a second, orphaned poison path (`ImbueAction.cpp` "apply
  poison") that nothing triggers — ignore or retire it.

### Priest (Discipline)
- Disc maps to the generic `"heal"` strategy (`AiFactory.cpp:298-307`,
  `HealPriestStrategy`). No discipline-specific logic exists.
- **Registered but wired to nothing: Mass Dispel, Mana Burn, Silence.**
  (Mass Dispel matters double: it is also the counter to the bubble problem
  behind G1's defensive-kit tax — at 70+ anyway; the level-60 test bracket
  predates it, which is *why* the kit tax must know whether we can strip a
  bubble.)
- Pain Suppression only fires reactively: `critical health` → self
  (EMERGENCY+1), `protect party member` → party (EMERGENCY)
  (`HealPriestStrategy.cpp:106-120`). No brain coordination, no callout.
- Penance exists only as `penance on party` (heal) — no offensive use.
- Heal target selection is entirely generic (`PartyMemberToHeal` value +
  health-bucket triggers); the class layer maps buckets → spell lists.
  No arena awareness (e.g. "focus is on my ward, pre-shield him").
- Psychic Scream is wired (ACTION_INTERRUPT+2 peel) — good base for HUNTED.

### Wiring chokepoints
- Arena strategy assignment happens in exactly one place:
  `AiFactory::AddDefaultCombatStrategies`, the `InArena()` branch
  (`AiFactory.cpp:483-492`). New per-class arena strategies register in the
  class `*AiObjectContext.cpp` and get added there, optionally spec-gated.
- The brain currently reaches class combat through only two shared values:
  `EnemyPlayerValue` (focus, line 156) and `CcTargetValue` (CC target + DR,
  lines 48/110). Any class logic that wants brain reads (safe-to-turret,
  opener plan state, defensive calls) needs new `ArenaBrainMgr` accessors —
  same pattern as `GetPeelTarget`/`ShouldDefend`.

---

## Workstream G — brain-level queue (the "bits and bobs")

Ordered; G1+G2 first since every rogue play downstream depends on them.

- **G1. Kill-target quality score — IMPLEMENTED 2026-07-14.** As built in
  `UpdateFocus`: Candidate gains `quality` (half-point buckets, lower =
  better) = `ArmorTier(class) × physFrac + kitTax`. `physFrac` = share of
  our living non-healer roster that deals physical damage (feral/enhance
  split by specTab; hunters count physical). `BaseKitTax` per class
  (paladin 2.0 — 0.75 if a mate knows Mass Dispel 32375; mage 1.0; rogue
  0.75; hunter/DK/druid 0.5; rest 0.25), melted ×0.4 per ledger-observed
  defensive burn (bubble down = valid target). Sorts after the health band,
  before SWAP_ON_CDS burn count; mid-fight swap gate also fires when the
  best candidate is ≥1.0 quality better at an equal-or-better band.
- **G2. Opener discipline — IMPLEMENTED 2026-07-14.** As built:
  `brain.openerHold` computed each think (`UpdateOpenerHold`): OPENER
  phase, no focus, <20s, a stealthed bot mate alive, nobody in combat, no
  sap aura on any enemy. While held: plan-driven focus adoption skipped
  (explicit "arena focus" + human-assist picks still win), OPENER phase
  timeout stretches 15s→20s, and consumers gate via
  `ArenaBrainMgr::InOpenerHold(bot)` — `EnemyPlayerValue` arena path
  returns no target and `huntEnemy` skips the possible-targets sweep, so
  non-stealthed bots park on their opener anchors. The stealther is exempt
  (needs targets to close on); sap targeting rides the existing CC
  machinery (healer-preferred, runs pre-combat). Release cues: sap landed
  (aura 6770/2070/11297/51724 on any enemy) / stealth broke / enemy
  engaged us / timeout. Callout "Holding - opener setting up."; dump shows
  `opener hold`.
- **G3. DPS retreat-to-healer.** DEFEND-flagged / trained DPS gets a
  retreat anchor toward the healer's claimed cover (`healerCoverIdx`) via
  the existing `dpsAnchors` machinery; peel-exemption logic applies.
  Brings the fight to the heals instead of dragging the healer into danger.
- **G6. Healer anchor calm + dps-when-safe** (from the evening watch, see
  Live findings 1): threat hysteresis, no-anchor-when-safe gate,
  `IsSafeToTurret` accessor, wire `healer dps` strategy to it.
- **G7. Peel/CC economy** (Live findings 2-3): peels gated on real
  pressure; CC assignments cost travel/uptime; focus veto for fully
  incapacitated targets (blind/sap/poly) for the CC's remaining duration.
- **G8. Unreachable-focus doctrine** (Mike, from Live findings 4): a
  per-bot "can't get to my target right now" read — no uptime on the focus
  for X seconds despite trying (chasing a pillar-kiter, rooted out, LoS
  denied). Two branches:
  1. **Being trained myself** → escape measures (defensives, sprint — ties
     into the sprint-discipline item) and retreat to the healer's cover
     for a reset — literally the G3 retreat anchor triggered by
     chase-futility instead of DEFEND flags.
  2. **Not in danger** → *filler target*: keep the team focus intact on
     the blackboard, but this bot temporarily attacks the best reachable
     enemy (damage now beats zero uptime), swapping back the moment the
     focus becomes reachable — and while filling, still drag the fight
     toward cover / away from enemy ranged (dpsAnchors bias, not open-mid
     brawling).
  Mechanically: brain computes per-member `focusUnreachableSinceMs` from
  distance/uptime; `EnemyPlayerValue`'s arena path returns the filler
  target instead of the focus for flagged bots. General to all DPS, not
  just the rogue.
- **G9. Healer stationarity doctrine** (Mike 2026-07-14, post-batch-2
  watch; both symptoms = "the priest never chooses to STOP"). Batch-2
  match evidence: priest hard-cast almost nothing — Penance/instants only
  — consistent with permanent movement vetoing every cast-time heal
  (diagnostic: count "Casting time and bot is moving" for the healer in
  Playerbots.log; cross-check ArenaBrain.log for whether anchors or
  outside movement pressure are the driver):
  1. **At 50% hp, out of enemy LoS, still pacing** instead of planting and
     casting an efficient self-heal. Batch 2's calm gate requires
     `!healNeeded`, so a hurt-but-safe healer keeps anchoring forever.
     Fix: when the healer is SAFE (out of threat LoS / no melee near), a
     needed cast beats a better position — suppress anchor repositioning
     while safe casting is possible (`IsSafeToTurret` finally becomes
     code, gating movement rather than just spell choice).
  2. **OOM at a safe pillar, marathons back toward the two remaining
     enemies** instead of drinking/regenning. `ShouldDrink` only fires in
     RESET phase, and the heal-range leash *pulls* the healer toward a
     mate fighting >30y away. Fix: OOM posture — a critically-mana healer
     never advances toward enemies; it holds its safe cover (fight comes
     to it, G3 retreat brings the DPS back), drinks the moment its own
     combat drops (independent of team phase), and only re-approaches
     with a usable mana floor.
  Group with the healer cast-on-the-move discipline when scheduling — same
  machinery, one validation pass.
- **G10. Match forensics polish** (2026-07-14, logging infra now in
  place): `worldserver.conf` gained a dedicated `ArenaBrain.log`
  (`Logger.playerbots.arena=5,ArenaBrain`, timestamped, append) — every
  brain line is instance-tagged so one grep slices a match. Code-side gap:
  no match END summary exists (`OnBattlegroundEnd` just drops state). Add
  a result line — winner, duration, per-team comp/plan, deaths, how many
  focus swaps/kill windows/saps — so log analysis starts from outcomes and
  drills in, instead of reconstructing results from decision noise.
- **G4. Ability callouts + announced CC plans** (promoted from game-sense
  §7 per Mike). Plan objects + party-chat calls for big defensive CDs
  ("Pain Suppression on X") and CC chains ("blinding X" / "X blinded — on
  trinket"), so the human teammate can play around the bots' plan and the
  bots can sequence DRs deliberately. Builds on the Callout machinery that
  already exists in the brain.
- **G5. Rogue PvP poison loadout — IMPLEMENTED 2026-07-14 (pending build).**
  Target: **Wound MH, Crippling OH** in arena/BG (Deadly's DoT breaks the
  team's saps/blinds; no Wound = no heal-reduction on their healer).
  As built:
  1. `RoguePoisonId` enum extended (Wound I-VII 10918/10920/10921/10922/
     22055/43234/43235, Crippling I-II 3775/3776 — IDs verified from
     acore_world); `InitConsumables` rogue case stocks all four families
     (20 of best rank each), `CleanupConsumables` knows the new IDs.
  2. New shared policy `src/Ai/Class/Rogue/RoguePoisons.{h,cpp}`:
     `WantPvpLoadout` (arena||BG), per-slot `NamePriority` (world: Instant
     MH / Deadly OH; PvP: Wound MH, Crippling>Wound>Instant OH — Deadly
     never acceptable in PvP), `FindBestInBags` (rank-suffix scan),
     `SlotNeedsPoison`. The three apply actions in `RogueActions.cpp` keep
     their names but pick via the policy.
  3. Reapply gotcha solved in the triggers: `MainHand/OffHandWeaponNoEnchant`
     now fire when the slot is bare OR (PvP) a strictly better family for
     the context is in the bags. Family detected from the weapon's temp
     enchant id via a table derived at runtime from the item templates
     (item spell → SPELL_EFFECT_ENCHANT_ITEM_TEMPORARY → MiscValue), so
     oils/stones/shaman imbues are never churned; world never overwrites
     an existing poison.
  4. Gate-phase ordering: `ArenaTactics` now holds `tryStealthOpener` until
     both slots pass `SlotNeedsPoison` — the apply actions are blocked
     while stealthed, so stealthing first would have locked world poisons
     in for the match.
  Validation: gate logs/buff icons — Wound Poison on MH, Crippling on OH
  before stealth; sap no longer broken by Deadly ticks mid-match.
  **Live bug found+fixed on first build (2026-07-14): infinite crippling
  spam.** Root cause: item 3776 "Crippling Poison II" is a broken pre-WotLK
  leftover — its apply spell 11202 was removed from the 3.3.5 client DBC
  and exists server-side only as an all-zeros `spell_dbc` stub (no enchant
  effect), so every cast silently does nothing and the reapply trigger
  fired forever (also blocked the gate stealth-hold). Compounding: the
  "inventory items" value substring-matches names (`strstri`), so rank 1
  lookups also returned the broken rank II. Fix: `RoguePoisons` selection
  rewritten from name strings to item-ID lists (`Player::GetItemByEntry`),
  crippling list = rank 1 (3775) only, factory never stocks 3776 (cleanup
  still purges it), and the PvP upgrade branch of `SlotNeedsPoison` is
  gated on `!IsInCombat()` (poisons can't be applied in combat anyway —
  removes a whole class of futile-reapply loops).

## Batch 2 — implemented 2026-07-14 late evening (pending build)

From the second skirmish (G5 validated; both teams ran opener holds at each
other — the enemy team had a rogue too):

- **Sap → opened on the sap target** → **G7c**: `RemainingBreakableCcMs`
  (auras with the take-damage interrupt flag: sap/blind/poly/gouge; stuns
  deliberately excluded — hitting a kidney-shot target is correct).
  `UpdateFocus` skips candidates with >1.5s remaining (keeps focus parked
  if *everyone* is CC'd); `EnemyPlayerValue`'s arena fallback prefers
  uncontrolled enemies via new `ArenaBrainMgr::IsBreakablyCcd`. Fixes both
  the wasted sap and the hover-on-own-blind finding.
- **Priest's opener mid-run + cross-map charge, root-caused from the log**:
  healers run `dps assist` AND `healer dps` strategies; the generic
  `reach spell` action walks them to *enemy* cast range (Priestie: dps
  assist OK → reach spell OK → Holy Fire attempts at Mumran during the
  hold). → **G6 as built**: (1) `ReachSpellAction::isUseful` returns false
  for arena healers — they keep the damage strategies (= "help DPS when
  safe": cast at whatever is in range) but never *walk* to offensive
  range; heal-reach is a separate action, unaffected. (2) Threat
  hysteresis: sticky `healerThreatGuid` on the brain — keep the previous
  hide-from threat unless a strictly better-scored one appears (kills the
  nearest-enemy flap → opposite-point swing → marathon). (3) Calm gate:
  COVERED + no heal needed + no enemy within 20y/on the healer → publish
  no anchor, stand still. (4) Heal-range leash in `huntEnemy`: all living
  mates within 30y → healer stops advancing on the enemy.
- **G7a**: peel protectee now requires real pressure (healer hp <90% /
  recentDamage ≥10% / melee within HUNT_RANGE actually on them), not mere
  targeting.
- **G3**: DEFEND-flagged DPS gets a retreat anchor — the far-side tangent
  of the healer's claimed cover (pillar between retreater and the fight),
  no offensive anchors while flagged; needs `healerCoverIdx` set (true
  whenever heals are needed, which DEFEND implies).
- **Sprint discipline**: in arena, no sprint out of combat unless
  `InBurstWindow` — the opener-approach burn is gone; in-combat
  kiter-catch/escape behavior unchanged.
- **G4 (first slice)**: callouts (4s-throttled, human-present only) for CC
  assignments ("Sap on X.") and new DEFEND flags ("Defensives, X — burst
  incoming!"). Full CC-chain plan objects remain for later.

## Batch 3 — implemented 2026-07-14 night (pending build)

Post-batch-2 watching (wins vs double-healer AND one triple-DPS, but the
priest kept failing): G9 promoted and implemented, plus the sprint bug and
tooling.

- **Sprint root cause found**: batch 2 gated the *trigger*, but both combat
  strategies also wire "enemy out of melee" → sprint directly. Gate moved
  onto `CastSprintAction::isUseful` (arena + out of combat = never), which
  every wiring inherits; trigger gate aligned.
- **G9 as built**:
  1. *Sticky cover*: `ChooseHealerCover` prices the incumbent pillar at
     half distance — fixes the two-pillar shuttle (priest ran between
     pillars while the rogue died in heal range).
  2. *Brain plant rule*: COVERED + heal needed + ward castable from RIGHT
     HERE (range + vmap LoS) + no enemy within 20y/on the healer → no
     anchor, stand and cast.
  3. *huntEnemy plant rule*: safe healer (nobody targeting it, no enemy
     within 20y) holds when: a hurt mate is castable (≤30y + LoS), OR its
     own hp < 85%, OR own mana < 20%. Fixes "ran back out at 50% from a
     safe pillar" — that mover was huntEnemy, not the anchors (batch-2
     calm gate was active during the sighting).
  4. *OOM drink*: `ShouldDrink` now fires out of RESET too when mana <25%
     and own combat dropped; DRINKING posture likewise.
- **G10 as built**: match-end summary in `OnBattlegroundEnd` —
  `Arena N ENDED: winner X, Ns | A: comp/plan/phase | H: ...` at INFO into
  ArenaBrain.log.
- **Spectator mode** (Mike's ask): `.playerbots debug arena spectate
  [on|off]` — flagged human is skipped by every module-side scan (both
  brains' rosters/enemies/threat/opener/phase checks, huntEnemy
  mates/sweep, EnemyPlayerValue targeting, PartyMemberToHeal). Watch from
  inside without shaping the match. Caveat: the CORE win condition still
  counts the spectator as alive — step out and die to end a decided match.
- **Recorded, not yet coded**: rogue saps then *opens on the far side of
  the map*, starting the kill fight deep in enemy territory in a terrible
  position. Opener placement item: after the sap, prefer engaging the
  kill target on OUR side / drag toward the home pillar (ties into G8's
  "move the fight away from exposed positions" and the DPS anchors).

## Batch 4 — implemented 2026-07-14 late night (pending build)

Cut live while Mike's matches kept supplying evidence (KS'd priest left
at 120 HP; paladin left at 75 HP; blind-from-stealth opener repeat).

- **Arena tick rate 125ms → 50ms** (Mike's call; Honorbuddy ran ~50ms):
  `GetReactDelay` dynamic path hardcoded ×2.5 in BG/arena combat. Now
  arena + FastReactInBG returns plain base (50ms on this server); BGs
  keep the 2.5× damping, world bots untouched. PlayerbotAI.cpp.
- **Execute override** (finding 10): new `EXECUTE_HEALTH_PCT = 35`;
  Candidate gains `execute` flag, sorts above EVERY policy preference
  (healer bias included — a dying healer is still the top pick), and the
  swap gate fires on `best.execute && !current->execute`. The 120-HP
  priest / 75-HP paladin abandonments cannot recur while the target
  stays visible.
- **Focus park on LoS blink** (finding 11): in UpdateFocus, when the
  current focus is missing from candidates but still alive (looked up in
  the enemies list — no global ObjectAccessor from the map thread) and
  unseen for < FOCUS_LOST_SIGHT_MS and not veto'd (bubble), return
  without re-picking. Dead/vetoed targets still re-pick instantly.
  Kills the Sodaras↔Velan yo-yo.
- **ShouldHoldAttack** (findings 8/12): new public
  `ArenaBrainMgr::ShouldHoldAttack(bot, target)` = in arena, target
  breakably CC'd, and target hp ≥ 20% (finishing a kill is worth any
  CC). Consumers:
  - `ArenaPeelAction` isUseful/Execute — a CC'd threat IS peeled; no
    more gouge→kidney double-spend.
  - NEW `arena hold attack` trigger+action (ACTION_INTERRUPT+6, above
    the peel): bot's current VICTIM is breakably CC'd → AttackStop,
    clear target/selection values, stop the pet too. Ends white-hitting
    our own sap/blind/gouge (the server keeps swinging unless something
    actively stops it — value clears alone don't).
- **Arena stealth opener** (finding 7): NEW `arena stealth opener`
  trigger+action in ArenaCoordinationStrategy at ACTION_HIGH+2 — above
  the class stealth strategy's ambush/cheap-shot race (ACTION_HIGH),
  below its sap (ACTION_HIGH+3) so sap still lands first. Rogue,
  stealthed, uncontrolled enemy player target within 10y: Garrote
  (3s silence) on healers/mage/warlock/priest, Cheap Shot on everyone
  else; falls through to the old stack if neither casts. Never fires on
  a CC'd target (ShouldHoldAttack).
- **Blind doctrine** (finding 12): UpdateCcAssignments skips blind for
  non-healer victims while any enemy healer lives — blind is the
  healer-swap/re-CC tool; sap covers the opener CC. (The kill-window CC
  chain at the second CC_SPELLS site only evaluates healers — no guard
  needed.)

Registration: creators in ActionContext.h / TriggerContext.h
("arena hold attack", "arena stealth opener").

Deferred out of batch 4: fear-window idle / advance discipline
(finding 9), opener placement, G8 filler targets, chase-intercept.

Validation watch: no sliver-HP abandonments; no blind openers (cheap
shot/garrote instead); no kidney-after-gouge; no white hits on fresh
CC; blind only appears on healers (or after the healer dies); snappier
bot reactions overall (50ms combat ticks).

## Batch 5 — implemented 2026-07-14 late night (same rebuild as any batch-4 respin)

Driven by the batch-4 live watch (plant-and-heal worked until proximity
un-planted it; gouge→kidney repeat; blind rule pushback; "cheap shot
button doesn't work").

- **Healer threat = TARGETING, not proximity** (Mike's call): new public
  `ArenaBrainMgr::IsThreatToHealer(enemy, healer)` — true only when the
  enemy is on the healer (victim/target), or unengaged AND free to turn
  (melee within 20y with no victim, ranged within 35y with sight and no
  victim). Enemies mid-tunnel on a teammate are furniture at any range.
  Swapped in at: the calm gate, the brain plant rule, huntEnemy's
  `threatened` read. HUNTED entry was already targeting-based.
- **Dance hysteresis**: HUNTED dance steps now carry an `incumbent` flag
  (within 2.5y of the previous anchor) preferred after blocked-count and
  peel-rotation — stops the tangent leapfrog metronome.
- **Blind doctrine rev 2** (Mike overruled rev 1): healer-only rule
  DELETED; new rule = no blind assignments during OPENER phase (sap is
  the opener CC; the revealed stealther is for opening on, not
  blinding). In-fight blind on DPS as peel/chain filler is legitimate
  and back.
- **Kidney CP discipline**: peel path skips kidney below 3 combo points
  (a 1-2 point kidney is a wasted stun, and at the tail of our own gouge
  it clips the incapacitate for nothing). Answer to Mike's question: no
  CP pooling existed anywhere — kidney fired from the peel list and the
  kick fallback at whatever CP was up.
- **Forensic instrumentation** → ArenaBrain.log (timestamped): every
  peel cast (spell, target, CP, is-threat-CC'd) and every stealth-opener
  cast (spell, target, cast result, distance, energy).

### Batch 5 addenda (same session, still pre-rebuild)

- **Finding 14 — EXPOSED paralysis + commitment scale** (live on batch 4:
  full-hp priest stood at the FAR side of the pillar and watched the
  rogue die 100→0; enemy warlock was at 10%): when every EXPOSED
  candidate failed the range/LoS filters (square Nagrand pillars beat
  the circular tangent math), `haveAnchor` stayed false → anchor CLEARED
  → the doctrine's answer to "dying ward, no clever spot" was *stand
  still*. Two fixes: (a) commitment fallback — no covered spot → anchor
  on the straight line toward the ward at ~70% heal range (logged:
  "healer X commits toward Y"); (b) commitment scale per Mike — ward
  below 40% makes EXPOSED sort by DISTANCE first (reaching the heal
  beats dodging a caster); cover-blocking only wins while the ward is
  stable.
- **Fade gated out of arena**: `CastFadeAction` was wired on "medium
  threat" at priority 55 with only a group check — pure NPC threat drop,
  does nothing vs players. Now `!bot->InArena()` (kept for BGs - AV has
  NPCs).
- **Gouge doctrine — never gouge the kill target** (Mike: "it gouges
  things it wants to kill a lot"): gouge's ONLY wiring is the peel list,
  so those were peels whose threat was also the team focus — a
  damage-breakable CC the whole team instantly pops, cast by the bot
  that should be DPSing. `ArenaPeelAction` now skips gouge when
  `threat == GetFocusUnit(bot)`; vs the focus a peel is kidney (pooled)
  or just the damage.
- **Kidney discipline globalized**: `CastKidneyShotAction::isUseful` in
  arena requires CP ≥ 3 AND `DrAllows` (stun DR fresh) — catches the
  kick-node fallback that fired kidney at interrupt priority against
  every caster whenever kick was down. PvE path unchanged. Peel-path
  gate from earlier batch kept (also CP ≥ 3).
- **DR forensics**: Mike suspects the "instant" gouge breaks are
  DR-shortened gouges (gouge shares the incapacitate DR with SAP in
  3.3.5 — after a sap opener, gouge on that target lands at 2.75s or
  1.4s; a 1.4s gouge is under the 1500ms hold-attack threshold from
  birth, so nothing vetoes the follow-up). New public
  `BreakableCcRemainingMs`; the peel log now prints exact remaining ms —
  next build's ArenaBrain.log timestamps will confirm or kill the
  theory. If confirmed, consider: peel skips gouge entirely on
  incapacitate-DR'd targets (a sub-3s gouge is rarely worth the energy).

- **Finding 15 — HUNTED healer death march** (live on the batch-5 build,
  Arena 5 @22:09; Mike's correction pinned it: she ran toward the wall
  BEHIND the hunters, not to any pillar). Actual culprit = huntEnemy's
  healer block: `threatened` skips the plant rules but has NO advance
  veto — with the leash failed (rogue far) and a mate "ahead", the block
  fell through to hunt movement and marched the shot-at priest straight
  at the shooters. FIXED (15b): `threatened -> return false` — a healer
  under attack never advances via huntEnemy; positioning belongs to the
  brain anchors, and with no anchor standing beats walking into the
  guns. Also kept (15a, defensive hygiene from the same match):
  HUNTED/DRINKING cover = nearest to the HEALER, not ward-serving —
  survival first, ward-serving resumes with COVERED. Same-log minor
  race: Katalina peel-gouged Hardar 4s before Hardar became focus
  (guard can't see future swaps) — watch, don't fix.
- **Ranged discipline (Mike, same conversation)**: "a priest is ranged —
  she could have just attacked from the spot." huntEnemy's healer block
  now also stops whenever the hunt target is within 30y + LoS: a healer
  is a turret, advancing past cast range is never right, and every
  unnecessary step is a lost cast. Movement is for LoS/range/escape/
  drink ONLY — this is the doctrine bar for all future healer movement
  work (and the wand/`healer dps` wiring in H-P should cast from
  wherever she's planted, never generate approach movement).

- **Finding 16 — CanCastSpell/prepare() gap = retry storms + silent
  cheap-shot failure** (log-confirmed from batch-5 session): CanCastSpell
  builds its test spell with TRIGGERED_IGNORE_POWER_AND_REAGENT_COST
  (energy NEVER checked) and deliberately returns castable on
  NOT_INFRONT/OUT_OF_RANGE/MOVING. The real CastSpell→prepare() enforces
  all of it, fails, engine retries next tick — at 50ms ticks the log
  shows a 13-attempts-per-second gouge storm (energy-starved, cp 1
  frozen). Same gap = sap (35 energy) leaves cheap shot (60) uncastable
  with no visible reason. FIXED: 600ms failed-cast backoff in
  ArenaPeelAction + ArenaStealthOpenerAction (members), cast RESULT now
  in both logs (+energy), and a rate-limited "stealth opener stalled
  (dist/energy/behind)" diagnostic when nothing is castable.
- **Finding 17 — rogue rarely stealth-opens vs ranged comps** (session
  stats: opener trigger fired 2× all session, ZERO successful saps):
  vs double-hunter the rogue is engaged at range before any stealth
  approach exists. Observation item — watch which path breaks (stealth
  never applied? broken by damage? huntEnemy path skips approach?)
  before coding. Ties into opener placement + H-R restealth work.
- **Finding 9 (fear-window half) SHIPPED**: `IsThreatToHealer` now
  returns false for enemies under LOST_CONTROL — fear keeps
  `GetVictim()` on the healer, so the team's own psychic scream never
  opened a window before. Now scream flips her un-threatened for the
  duration: plant rules and calm gate take over → she heals/tops off/
  repositions instead of statue-ing. The wand/`healer dps` productive
  idle and advance-discipline remainder wait for H-P (turret rule may
  already cover the advance half — re-observe).
- **Finding 18 — zero-pressure priest still abandoned the rogue**
  (post-15b build: three melee on the rogue, nobody on the priest, she
  healed then wandered BEHIND the pillar and let it die): the COVERED
  branch's default anchor is `OppositePoint(cover, nearest enemy)` even
  when the healer is completely unthreatened — any plant-rule blink
  (ward scrum breaking LoS for one think) published a hide-from anchor
  pointing away from the fight, and the movement-leg commitment carried
  her behind the pillar. FIXED: COVERED now computes `healerThreatened`
  (IsThreatToHealer) and when unthreatened-with-healing-to-do skips the
  opposite point entirely, going straight to the ward-serving spot
  machinery (EXPOSED candidates + urgency sort + commitment fallback).
  Unthreatened healer doctrine is now complete: planted casting, or
  minimum move to a casting spot, or straight-line commit — hide-from
  anchors require an actual threat.
- **Opener placement DEFERRED deliberately**: with finding 17 showing
  the opener barely triggers in current comps, a placement gate would be
  untestable and risks fighting the class stack (blocking only our
  action lets ambush open anyway). Revisit with finding-17 observations
  + the guide audit (proper choreography: sap far target, open kill
  target toward OUR side, drag via anchors).

### Cheap-shot investigation state (open)

Batch-4 log evidence: `arena stealth opener` fired 103 engine lines all
evening but only 3 OK / 7 FAILED executions — the action rarely reaches
a castable state, and after two OKs the trigger fired again next tick
(stealth apparently persisted; cheap shot deals NO damage — DBC: pure
stun aura 12 + combo point, so a resist/miss leaves stealth up).
Gouge/sap/blind DBC-verified correctly detected by RemainingBreakableCcMs
(gouge = aura 12 + TAKE_DAMAGE interrupt — the batch-4 gouge→kidney
repeat was NOT a detector hole; most likely the kidney landed in gouge's
last 1.5s where the veto deliberately lifts, with 1-2 CP). The new
instrumentation prints spell/result/energy/distance per attempt — next
skirmish gives ground truth.

### Finding 13 resolution note

The reposition-vs-heals priority inversion (reposition 29 > medium heals
20-22) is real but left in place deliberately: with threat-based gates
the brain publishes anchors only under genuine threat, when moving
SHOULD outrank a medium heal. If pacing-over-healing recurs on this
build, revisit with an action-layer gate on ArenaRepositionAction.

## Live findings — 2026-07-14 evening watch (vs double-healer melee)

Mike watched the rogue/priest pair at length. Caveat: this was the
poison-loop binary — the rogue never stealthed at the gates (stealth-hold
waited forever on the broken crippling), so G2's opener choreography never
ran properly; re-observe items marked (†) on the fixed build.

1. **Priest never stops running** (full mana/health, ward full, keeps
   marathoning even out of LoS). Mechanism found: COVERED anchors hide from
   `threat` = nearest enemy when nobody is on the healer; vs double melee
   the nearest-enemy identity flaps every think and each flap swings
   `OppositePoint` yards around the pillar arc — the 2.5y deadband can't
   absorb angular swings, so fresh anchors forever. Fix (G6): threat
   hysteresis (keep previous hide-from unless meaningfully better) + calm
   gate (no enemy within ~20y of healer, no incoming damage, current spot
   still serves the ward → publish NO anchor). Mike's ask on top: **help
   DPS when safe, retreat when targeted** — same read as the planned
   `IsSafeToTurret`; wire the registered-but-unused `healer dps` strategy
   (wand/smite) to it. One work item: calm anchors + dps-when-safe.
2. **Rogue peels when the priest is in no danger**, aborting its own kill
   pressure. Confirmed in `UpdatePeel`: protectee = any healer with
   `attackers >= 1` — merely being targeted at range, at full health,
   triggers a peel. Fix (G7a): gate peels on real pressure (healer hp /
   recentDamagePct / threat actually within melee range), not targeting.
3. **Cross-map blind on a DPS "heading for" the priest** (not even in the
   rogue's LoS), then the rogue hovers on its own blind, wanting to DPS
   it. Two bugs (G7b/G7c): CC assignment scoring has no opportunity cost
   (healers-first-else-healthiest, blind to travel time and lost melee
   uptime) and `FOCUS_VETO_AURAS` has no entry for full incapacitates —
   focus/dps selection should veto blind/sap/poly'd enemies for the CC's
   remaining duration so the team swaps and comes back.
4. **Rogue chases a pillar-kiting healer in circles while a warrior beats
   its back, energy capped.** Class-pass marquee item (H-R): chase
   intercept via the cover model (predict rotation direction, take the
   reverse tangent to head the kiter off), an "I'm being trained while
   chasing nothing" read (X seconds of taking hits with no melee uptime →
   gouge/kidney the pursuer, or swap), and dump pooled energy on whatever
   is actually in range.
5. **Sprint always burned at the gates.** Confirmed: `SprintTrigger` =
   moving + target beyond ~25-35y, no arena awareness — first long-range
   acquisition eats it. Fix (H-R, small): in arena hold sprint for
   `InBurstWindow`, a fleeing target, or an escape; never during
   OPENER/approach.
6. (†) **"Moving aside for the opener" callout but runs to the usual mid
   spot** — likely the G2 "Holding" callout followed by broken-build
   opener state; re-diagnose on the fixed build. (†) **Melee jiggling on a
   stationary target** — likely `combat formation move`/`set behind`
   micro-adjust spam; movement-pass item, re-observe first.

## Live findings — 2026-07-14 night watch (batch-3 build)

Batch-3 build won its match. Two new CC-economy items, both root-caused:

7. **Rogue never Cheap Shots.** Mechanism confirmed: in
   `StealthedRogueStrategy` the openers race at equal weight — "behind
   target" → ambush (ACTION_HIGH) vs "not behind target" → cheap shot
   (ACTION_HIGH) — and the melee positioning code always puts the bot
   behind, so ambush wins every time (default stack agrees: ambush
   NORMAL+4 > cheap shot NORMAL+2; ambush's fallback node is garrote,
   which is the restealth-garrote Mike sees). PvE damage logic; in PvP
   the control opener is nearly always right. Fix belongs to H-R #3
   (opener chain): from stealth, Cheap Shot the kill target by default,
   Garrote casters/healers for the silence, Ambush only when the target
   is already controlled.
8. **Gouge instantly broken by Kidney Shot.** Mechanism confirmed:
   `ArenaPeelAction::Execute` walks `PEEL_SPELLS` = `{gouge, kidney
   shot}` in order, and the action re-fires every tick while the peel
   assignment lives (PEEL_TTL 4s at ACTION_INTERRUPT+5). Tick 1: gouge
   lands, goes on its 10s cooldown. Tick 2: same peel target, gouge not
   castable → kidney shot the gouged target. The peel path never checks
   `ArenaBrainMgr::IsBreakablyCcd` (G7c only vetoes *focus* selection),
   and own melee also happily breaks gouge. Fix (queue with H-R #2
   deliberate CC): peel executor treats an already-breakably-CC'd threat
   as peeled — skip further peel casts AND stop meleeing it until the CC
   is about to expire; same veto for any bot auto-attacking its own
   team's fresh CC.

9. **Priest lands a double fear, then stands casting nothing** — same
   side of the pillar as the feared melee, idle until the fear ends;
   separately, still advances into all remaining enemies with no fear
   available ("the only time that's sane" — Mike). The idle half is
   likely the batch-3 plant rules doing their job (safe + nothing to
   heal → movement suppressed) with **nothing productive wired into the
   safe-idle state**: no fear-window exploitation (cross to the far side
   of the pillar / open distance while they can't act), no drink unless
   <25% mana, and `healer dps` (wand/smite) still dormant. One design:
   an on-CC-landed window read (their team CC'd → reposition to the
   post-fear-correct side, top off, or wand) + advance discipline
   (don't close on multiple free enemies without Psychic Scream up).
   Folds into H-P's IsSafeToTurret work.
10. **No execute instinct** (rogue ignored a 30% warlock in the open to
    chase a full-hp paladin around a pillar). Root cause CONFIRMED in
    ArenaBrain.log (Arena 7, 20:59-21:01): under KILL_HEALER the focus
    sort ranks any healer above any non-healer *regardless of health
    band* — no execute override exists. Fix: an execute band (enemy
    ≤~30% and reachable/in the open) outranks the policy preference;
    finishing ends fights.
11. **Focus churn on LoS blink** (same log, same fight): when the
    current focus drops out of the candidate set, "previous target
    invalid" re-picks on the NEXT 250ms think — FOCUS_LOST_SIGHT_MS's 3s
    grace only applies when the candidate set is completely empty. A
    pillar-peeking healer produces a Sodaras↔Velan yo-yo every ~3s
    (min-hold), dragging the rogue back and forth. Fix: if the focus is
    merely unseen for < FOCUS_LOST_SIGHT_MS, hold it (park) instead of
    instantly re-picking; pairs naturally with 10 (execute) and G8
    (per-bot filler targets while the focus is unavailable).

- **Finding 19 — peel monopolization ("bouncer rogue")**: Arena 5 log
  shows Katalina reassigned to peel a DIFFERENT enemy off Priestie every
  3-4s all match (Serwin/Gail/Norey rotation); peels run at
  ACTION_INTERRUPT+5 with a close-the-distance MoveTo fallback, so with
  two enemies CC'd the peel system is the only order-generator left and
  it points anywhere on the map — Mike watched the rogue mash sprint,
  cross the map, tap the enemy healer, sprint back. The team's only DPS
  spends the match bodyguarding. Fix shape (tomorrow): cast-and-return
  doctrine — a peel assignment is SATISFIED by one landed peel cast
  (then that bot's peel cools down ~6s); range-cap the close-distance
  fallback (a threat >20y away is not our peel); consider exempting the
  team's only DPS from sustained peel duty unless the healer is
  actually dying.
- **Finding 20 — post-opener triangle**: after a lost opener the rogue
  runs a purposeless triangle — likely peel + focus + CC assignment
  each pulling a different direction (same disease as 19); diagnose
  with the log during tomorrow's sweep before coding.
- **Note**: the "ran off the kill target randomly" sighting in the same
  match was Serwin VANISHING at 49% — focus park held its grace then
  swapped. Working as intended. Also seen: Katalina attempted a
  mid-fight restealth cheap shot (blocked at dist 3.6, energy 68 —
  facing suspect; investigate with opener stall data).

## Batch 6 — implemented 2026-07-15 early morning (pending build, rides with finding 18)

Triggered by two post-midnight sightings: (a) priest casts penance/holy
fire then "wibbles" while the rogue tanks 2-3 DPS unhealed; (b) priest
idle at 100% behind the pillar while the rogue goes 100→0 — plus Mike's
suspicion that one Nagrand pillar's coordinates are wrong ("always runs
toward that far wall, always that one pillar").

**Diagnosis (Arena 7 log, 22:56, the 128s loss):** Priestie's posture
flipped 6 times in 40s (HUNTED↔COVERED↔EXPOSED). Root causes, all in
code, coordinates almost certainly innocent:

- **Finding 21a — sticky-cover memory wiped by HUNTED**: the
  HUNTED/DRINKING path uses NearestCover but never set `coverIdx`, so
  `brain.healerCoverIdx` went -1 every hunted think; each return to
  COVERED re-picked cover with no incumbent discount — free to march
  her to a different pillar. FIXED: recover the nearest cover's index.
- **Finding 21b — posture thrash**: `hunted` = hunter || peelActive ||
  attackers>=2 flaps as peels expire and enemies retarget; every flip
  rebuilds the anchor from different geometry (nearest-cover vs
  ward-serving) — the metronome. FIXED: HUNTED_LINGER_MS=2500 dwell
  before HUNTED may de-escalate to COVERED (escalation stays instant).
  Peel churn feeding `peelActive` also drops with finding 19's fix.
- **Finding 22 — the "far pillar" march is SELECTION, not the table**:
  ChooseHealerCover's "serves the ward" tier beats everything, so when
  the rogue brawls near a far pillar that pillar wins outright and the
  anchor (OppositePoint) lands on its WALL side — she marches through
  open ground toward the far wall, gets attacked, HUNTED yanks her to
  the near pillar, memory wiped (21a), COVERED re-picks the far pillar:
  the loop Mike watched. Not changing the serves rule yet (finding 18's
  ward-first path bypasses it for the unthreatened-triage case);
  INSTRUMENTED instead: every published healer anchor now logs
  `anchor (x, y) posture P cover pN dist D` — one match confirms
  whether residual far-marches remain after 18+21 land. If they do:
  demote "serves" from a tier to a distance bonus.
- **Finding 19 — CODED (was booked)**: cast-and-return peels. One
  landed peel cast erases the assignment (`OnPeelCast`) and stamps a
  6s per-bot cooldown (`peelReadyMs`, checked in UpdatePeel); the
  close-distance MoveTo fallback is range-capped at 20y; and a
  sole-DPS gate — when the team has ONE damage dealer, peel duty
  requires the healer below 65% or taking 20%+ recent damage, not
  every sub-90 dip. Rogue goes back to killing things.

Note: the 100%-hp-idle-behind-pillar death is the exact case finding
18's commitment fallback exists for (ward selection is intel-based,
not LoS-based, so the brain does know) — 18 is coded but was NOT in
the running build when Mike saw it. Expect it fixed after rebuild;
re-verify with the new anchor logs.

## Batch 7 — implemented 2026-07-15 morning (pending rebuild; batch 6 + finding 18 CONFIRMED live)

Mike rebuilt before bed (2026-07-14 ~23:15 UTC — note: ArenaBrain.log
timestamps are UTC, Mike's clock is BST+1). Morning Arena 7 (07:29 UTC,
Priestie's team lost 144s) verified batch 6 AND exposed the next layer:

**Batch 6 verification (log-confirmed):**
- Far-pillar march DEAD: Priestie stuck to one pillar all match.
- Posture thrash DEAD: HUNTED held steadily (no 6-flips-in-40s).
- Peel churn DEAD: two assignments all match (was one every 3-4s).
- Anchor forensics working. Note for reading them: `cover pN` is the
  0-based table index — log p0..p3 = comment names p1..p4 (log p1 =
  the SE horde-home pillar).

**New findings from the same log + Mike's watch (priest danced off the
pillar into a planted hunter's lane and died; "all it needed was to
continue round the back"):**

- **Finding 24 — dance candidate set too poor (FIXED)**: HUNTED anchors
  ping-ponged ~10y side-to-side every second (4088,2904 ↔ 4078,2901).
  Old dance = 2 tangents + opposite, all from ONE chaser, scored only
  against ranged already shooting the HEALER — a hunter shooting the
  rogue scored zero, so lanes into its bow were "fine", and with two
  enemies on different arcs the right spot was never a candidate.
  Rewritten: sample 12 points on the chaser-far half-circle, score by
  ALL enemy ranged hidden (free bows retarget in one click), then
  incumbent stickiness (only lose to strictly better-hidden), then
  travel. peelActive's prefer-opposite rule absorbed (opposite-ish wins
  whenever it hides more). Side effect expected: anchor churn was the
  heal starvation — casts (incl. self top-up) should resume.
- **Finding 25 — commit fallback parked on the healer (FIXED)**: Mami's
  log spammed `commits toward Thognok` with dist-0.0 anchors — the
  fallback's `min(len, cap)` puts the anchor ON the healer whenever
  she's inside heal range but LoS-blocked: no movement, ward unhealed,
  4+ log lines/sec. Now a geometric step (60% of the gap per publish,
  converges until LoS opens); log line demoted to TRACE (the anchor
  publish line already tells the story).
- **Finding 23 threat-read half (FIXED)**: IsThreatToHealer now exempts
  enemy healers unless actually targeting ours — they never have a
  victim so they read as permanent "unengaged ranged" threats (the
  full-hp/full-mana flight Mike watched). The contribution half (safe
  healer wands/smites/screams offensively, self top-up above
  mediumHealth when idle) stays with H-P/finding 9.
- Still open from this log: Katalina's peel gouge blocked 6× in 5s at
  ENERGY 38→76 on Jaelhi — energy was sufficient, so the block is
  facing/range while chasing (the backoff caps it at ~1/s; real fix is
  Workstream M's face-locked pursuit or a peel facing-gate).

## Finding 23 — priest terrified of enemy healers (booked 2026-07-15 early AM, threat-read half CODED in batch 7 — see above)

Sighting: priest at FULL health and mana running for its life while the
rogue tries to close a kill — the "threat" was the enemy healer. Mike:
she could easily do support DPS or offensive fears instead.

Suspected root (verify in log sweep before coding):
`IsThreatToHealer` counts an unengaged RANGED enemy within 35y + sight
+ LoS as a threat "free to turn on her" — but an enemy HEALER is
permanently unengaged by that test (no victim; it casts heals, not
attacks), so it reads as a standing threat all match. Every posture,
calm-gate, and plant-rule read then keeps her in hide/dance mode while
the actual danger is zero.

Fix shape (two halves):
1. **Threat read**: enemy healers (PlayerbotAI::IsHeal) should not
   count as threats to our healer unless actually casting offense at
   her (mana burn, smite spam — rare and visible). Melee-spec "healers"
   don't exist; this is a safe exemption. Cheap and surgical.
2. **Safe-healer contribution** (the bigger half, belongs to class
   pass H-P + finding 9's fear-window idle): a healer with no triage,
   full mana, and no threat should ADD PRESSURE — wand/smite/holy fire
   the kill target, offensive Psychic Scream on enemies stacked near
   the rogue (peel-by-fear), eventually Mana Burn the enemy healer
   (H-P headline). The brain already has the "safe to turret" read;
   what's missing is anything wired to DO with it. Fold into the guide
   audit's H-P worklist rather than bolting on now.

## Workstream M — movement humanization (IMPLEMENTED 2026-07-15 morning, pending rebuild)

Mike: the priest backpedals ("S key") back and forth; the rogue runs
away with its back exposed. A real low-to-medium player strafes —
full speed, target kept in the front arc — and weaves abilities into
the retreat (gouge while falling back as one smooth motion).

**As built** (simpler than planned — the plumbing mostly existed):
- Recon: 3.3.5 splines can't hold an arbitrary facing mid-move; the
  ONE mid-spline facing control is `orientationInversed` (the
  backwards flag) = face exactly opposite of travel. For a retreat
  away from a threat that IS facing the threat — so the primitive is
  "backwards spline at full speed", not a new facing flag. The slow
  part of the old backpedal was speed selection: MOVEMENTFLAG_BACKWARD
  → MOVE_RUN_BACK (4.5 vs 7.0 yd/s). An explicit spline velocity
  overrides it (`args.HasVelocity` in MoveSplineInit::Launch), and
  PointMovementGenerator already threads a speed param. (Found dead
  plumbing: `_facingTargetGuid` stored but never used — someone
  started this feature upstream and stopped.)
- **Core** (uncommitted, joins the other core patches):
  `MotionMaster::MovePointBackwards` gains `float velocity = 0.0f`,
  passed as PointMovementGenerator's speed → `init.SetVelocity`.
- **Module** `DoMovePoint` backwards branch: velocity =
  `GetSpeed(isSwimming ? MOVE_SWIM : MOVE_RUN)` — every bot backwards
  move is now a full-speed face-locked retreat. Server-side
  orientation stays reversed along the spline, so dodge/parry arcs
  hold and facing-instants (gouge, hamstring) are castable
  mid-retreat. `MoveDelay` ground/swim estimates updated to full
  speed or the movement-leg commitment would block re-orders 1.5×
  too long. Vehicles untouched.
- **Wiring**: `FleeAction` (the generic melee-range escape, the only
  PvP `backwards=true` caller) inherits it for free — rogue included.
  `ArenaRepositionAction` now classifies each leg: >~100° between
  move direction and the nearest enemy (≤40y) → backwards spline;
  forward/sideways legs keep the normal run. Covers healer HUNTED
  dance steps and DPS retreat anchors.
- **Watch on next build**: visual check — full-speed backwards run
  reads as "fast moonwalk" to the client; if it looks sillier than
  the backpedal it replaced, fallback plan is normal-speed splines +
  periodic SetFacing packets (messier, only if needed). Also expect
  the peel gouge facing-blocks (energy-sufficient blocks in the log)
  to drop when retreat legs keep the threat in the front arc.

## Finding 26 — kill-target score ignores HP POOL and OOM (booked 2026-07-15 midday)

Live (Workstream M build): rogue stood still smashing a 5,600-max-HP
warrior while the only other enemy alive — a 2,200-max-HP, COMPLETELY
OOM shaman — kept running past. G1's quality score is armor×physFrac +
kit tax, and bands are PERCENT-based: absolute effective HP (2.2k pool
vs 5.6k pool!) is not in the score at all, and mana state isn't either.
An OOM healer/caster is both the squishiest and the most defenseless
thing on the map (guide §1 win-con 2, §9: OOM healer = the kill bell).

Fix shape (fold into H2's window/target work — Mike's framing:
**time-to-kill**): quality v2 becomes a TTK estimate per candidate —
(a) effective HP = maxHP × armor/class mitigation vs OUR damage
profile (a 2.2k clothie pool dwarfs percent-band differences),
(b) survival-cooldown availability from the enemy CD ledger (§8.4
outs table: unspent bubble/block/barkskin = TTK += duration; burned =
true TTK) — the ledger already tracks burned-vs-available, it just
doesn't feed the focus sort, (c) OOM up-weight — mana class below
~15% can't heal/defend/escape: rank near execute-level. Workstream M visual note: face-locked retreat CONFIRMED
working in-game (Mike: "a little janky" but keep — no strafe mechanics
exist to lose in 3.3.5; splines can't render true strafe).

## Findings 27-29 + the danger model (booked 2026-07-15 afternoon; CODE AFTER current build finishes)

Mike's watch (pre-H1 build) + code verification:

- **Finding 27 — rogue under train has no response ladder**: warrior
  smashed the rogue for a MINUTE, rogue at full energy running circles
  in mid — no gouge to disengage, no Shiv, dismantle unpressable.
  Verified: **Shiv does not exist in the module at all** (no action,
  no trigger); **CastDismantleAction exists but is registered nowhere**
  (no context creator, no trigger — bots have it trained, can't press
  it). Fix shape (guide §5.6 escalation ladder): Shiv action + "apply
  crippling via shiv" when a melee threat is on us and OH crippling
  isn't on the threat (synergy: gouge/shiv are facing-instants —
  castable mid face-locked retreat now); dismantle registered + wired
  vs melee trains (self AND peel — guide budgets it for the enemy's
  window); gouge-to-disengage when trained and unhurt-by-gouge rules
  allow. → fold into H6 defensive lines, or pull forward if trains
  keep killing the rogue.
- **Finding 28 — blind opener is PLAN-LESS, guard hole CONFIRMED**
  (ArenaBrain.cpp UpdateCcAssignments): the rev-2 guard checks
  `phase == OPENER` but the log shows OPENER lasts ~1s (GATES→OPENER→
  NEUTRAL in two ticks) and stealth setup happens in GATES. Doctrine
  per Mike (matches guide §5.5 + §10.7): an opener blind is NOT
  objectively wrong — it's legitimate when it's part of a called kill
  plan (e.g. vs double-DPS: sap one, open the other, blind the third).
  The defect is that blind currently has no plan input at all: "off
  cooldown + valid victim = cast". Fix in two stages:
  (a) INTERIM (now): skip blind while the assigned caster
  IsStealthCapable + extend phase guard to GATES — a blunt hold,
  correct only because no plan machinery exists yet to justify an
  opener blind (and rogue burst isn't live to convert one);
  (b) REAL FIX (H2's §7.3 planner): blind assignments come FROM the
  window/opener plan — the healer-answer picker may call a
  Blind-window (including at the opener when the plan demands it),
  and outside a called plan blind stays banked. Remove the interim
  guard when (b) lands.
- **Finding 29 — Pain Suppression wasted at zero danger**: priest cast
  PS on SELF at 80% hp, unslowed, ONE enemy alive. DEFEND flags fire
  on attacker-count/recent-damage with no danger scaling (guide §6.7:
  PS answers legible enemy WINDOWS, pre-emptively — not any scratch).
- **The danger model (Mike)**: the TTK engine (finding 26) runs both
  directions — offensive TTK picks kill targets; defensive
  **time-to-die** computes the danger level, and defensive choices are
  ranked by how much they LENGTHEN our TTD per cooldown spent
  (crippling shiv < gouge < dismantle < evasion < PS < vanish —
  escalation = spend proportional to TTD, stop spending when TTD is
  long). One model, two signs. This becomes H2's core alongside the
  window checklist: windows open when THEIR TTD < our TTD margin;
  defensives spend when OUR TTD shortens past thresholds.
- **Incoming-damage PREDICTION feeds TTD** (Mike, from modern piloted
  bots à la Project Sylvanas — closed source, but the concept is
  reconstructable within our fair-information rule; no peeking at
  queued damage a human can't see): `PredictIncomingDamage(member,
  horizon)` = committed attackers × per-class sustained-DPS baseline
  (commitment = victim/target reads we already do) + enemy
  casts-in-progress resolving inside the horizon (cast bar + school
  baseline — the biggest lead-time win: start the heal BEFORE the
  nuke lands) + visible dot ticks, variance-widened when the ledger
  shows unspent enemy burst. TTD = HP ÷ predicted intake. Four
  consumers: healer TRIAGE ordering (heal lowest TTD, not lowest
  HP% — a 90% teammate eating a full train outranks a 60% one being
  ignored), shield-INTO-damage (§6.1 Rapture economy — prediction is
  the "into"), PS/DEFEND gating (kills finding 29 properly),
  KILL_WINDOW/turtle stability inputs (trailing recentDamagePct
  becomes calibration/fallback, not the model). Difficulty knob:
  prediction fidelity per tier.

## Batch 8 — implemented 2026-07-15 midday (pending rebuild)

From the first H1-build matches (double-healer WON comfortably):

- **Opener success cooldown**: ArenaStealthOpenerAction fired every GCD
  during Shadow Dance (stealth-capable persists 6-8s) — log: 3 garrotes
  in 4s on Memah, 150 energy of overwriting bleeds. One landed opener
  now arms a 5s `_nextOpenMs`; the rotation takes over.
- **Post-step wake-up**: CastShadowstepAction::Execute clears the
  stale movement-leg wait (`lastdelayTime = 0`) — the teleport finishes
  the journey instantly but the old travel estimate blocked chase/
  reposition for seconds (live: Mike's first step sighting + log
  08:59:19-25, blocked at dist 5.9→9.6 energy 100 for 6s).
- **Step energy gate**: stealth-capable steps require energy ≥60 — a
  step that lands without cheap-shot funding is a bot statue.
- **Finding 28 interim guard (rev 3)**: blind skipped in GATES+OPENER
  phases AND whenever the assigned caster IsStealthCapable; removed
  when H2's §7.3 planner can call blind-windows deliberately.
- **Finding 27 first half**: `dismantle` REGISTERED (action existed,
  no creator/trigger — unpressable) + DismantleTrigger (arena, melee
  player attacker on us in range, not druid, not already disarmed) at
  HIGH+3 in both combat strategies; custom Execute disarms the TRAINER
  (from getAttackers), not the current target. `shiv` action + trigger
  added (crippling onto an unsnared trainer, energy≥40) — **Shiv is a
  level-70 spell, inert at 60**, goes live at the TBC phase-up; at 60
  the escape snare is OH-crippling white-procs + dismantle.

### Batch 8 additions (same rebuild) — from the CLEAN 2v3 (!):

- **Untouchable veto in ShouldHoldAttack**: Deterrence/Divine Shield/
  Ice Block/Cyclone (the existing FOCUS_VETO_AURAS list) now also stop
  the ATTACK paths — peels, hold-attack (stops autos + clears target),
  stealth opener all consult ShouldHoldAttack already. The focus
  machinery always swapped; individual bots kept dumping cooldowns and
  energy into Deterrence. Checked before the sub-20% finish exemption
  (a bubbled 15% paladin is still immune).
- **Sap requires out-of-combat** (brain assignments + freelance
  CcTargetValue fallback): a hunter whose pet was already on the
  priest baited a step-in for a sap that could never land. In-combat
  victims are no longer sap candidates, so the rogue's target stays
  the kill target and a step becomes step-OPEN, not step-fumble.

### Finding 31 — the pillar-death anatomy (FIXED, same rebuild)

Live: priest at a pillar corner, two hunters unloading, two safe sides
one second away — instead ran off the pillar in full LoS and circled
until dead. Anchor log (Arena 5, 09:35): **the brain ordered a full
270° lap around the south pillar in 25s** (8 anchors sweeping E→S→W→N,
three inside one second at 09:35:50). Two root causes, both fixed:

1. **Square pillars vs circle samples**: every cover-point generator
   (dance samples, TangentPoints, OppositePoint) pushed to
   `radius + margin` — the INSCRIBED radius. Nagrand flats are 4.5y,
   corners 6.2y: all diagonal-direction points sat INSIDE the stone —
   garbage raycasts, failed path validation, cleared anchors, and
   every downstream consumer (COVERED hides, EXPOSED ward tangents,
   DRINKING spots, DPS anchors, opener anchors) silently degraded.
   Fixed at the source: `StandOffRadius` = max(radius, losRadius) +
   margin in ArenaCoverData (+ the dance's own sampling).
2. **The full-lap chase**: the blocked-optimum ROTATES as shooters
   strafe, and "incumbent loses to strictly better-hidden" let every
   think displace the anchor — the healer lived in permanent transit
   through open lanes (anchors are safe; PATHS between them are not).
   New dance rules: **STAY** — current spot hiding from ≥1 and within
   one of the best is good enough; **STEP SHORT** — otherwise the
   NEAREST adequate spot wins, never the best-hidden one (Mike: "one
   yard around the corner" was the whole answer).

Mike asked "do we need to simulate raycasts?" — we already raycast
every candidate against the real vmap; the failures were candidates
inside walls and a selection rule that optimized position while
ignoring transit exposure. If residual open-field deaths persist:
score path exposure (sample 2-3 points along the transit for enemy
LoS) — booked as the next escalation, not needed if STAY/STEP-SHORT
holds.

### Finding 32 — stealth can't catch a walker (FIXED, same rebuild)

Live: restealthed rogue trailed the enemy priest "for ages" trying to
re-open. Not tick rate and no range cheat needed: stealth moves at
~85% speed (Camouflage), the target walks at 100% — following NEVER
converges. Real rogues close with Shadowstep or Sprint; we blocked
both: the step trigger had a 10y floor (the 5-9y trail zone never
fired it) and batch 3's sprint gate (arena + out of combat = never,
the gate-mashing fix) also killed the legitimate catch-up sprint.
Fixed: stealth-capable steps fire from >6y; sprint allowed while
stealth-capable with an enemy player target at 5-30y (sprint doesn't
break stealth in 3.3.5 — and this is literally the requested opener
flow from the F-era: "sap → sprint in → cheap shot").

### New sightings, same session (booked, not coded):

- **Priest passivity reconfirmed** (H3): full hp/mana, could secure
  the kill — worst at the end with ONE enemy alive. New sub-rule from
  Mike's sighting: **last-enemy-alive = unconditional all-in** — no
  swap risk exists, every healer global is offense (smite/holy
  fire/scream/burn). Cheap to implement inside H3.
- **Dispel latency is POSITIONAL** (→ M11+): rogue sat feared while
  the priest was out of LoS — instant defensive dispels (fear/poly/
  trap on the rogue) need the priest PRE-positioned with rogue-LoS,
  not just a high-priority dispel action. Feed "dispellable-CC on
  ward" into the anchor ward-LoS machinery (it already chases heal
  LoS; dispel LoS is the same read with higher urgency).
- **Finding 30 — route commitment ignores a changed world**: rogue at
  the open side of a pillar, target runs round the back and out the
  other side — rogue commits to the full back route; by arrival the
  target is at the opposite pillar. Movement-leg commitment
  (IsWaitingForLastMove, up to 5s) blocks re-orders even when the
  destination is obsolete. Fix shape: **invalidation by displacement**
  — in MoveTo, if the NEW destination is >~8y from the last ordered
  destination, the world changed: bypass the wait (small adjustments
  stay committed → anchor stability preserved; big changes re-plan
  instantly). Chase-intercept (predict where the target is GOING,
  reverse tangent) layers on top. Not coded yet — movement-core
  change, wants its own careful pass after this build verifies.

## Batch 9 — implemented 2026-07-15 midday (pending rebuild; mega-batch 8 build is LIVE and won its first outing — priest healed the rogue through pressure)

### Finding 33 — the HUNTED treadmill (the "wibble", FIXED)

Log-verified (Arena 7, 10:07:42–10:08:32 UTC): Priestie sat in HUNTED for
50+ straight seconds and her anchor swept full laps around p2 in ~2.3y hops
(N→W→S counterclockwise, then clockwise straight back). Mike's sighting:
"cast a heal then run forwards/backwards ×15" — and the enemy healer did the
same (same code, both brains). Two holes, both dance-vs-MELEE:

1. **STAY required `blocked > 0`** — with no enemy ranged shooting her,
   every sample scores 0, `adequate()` never held, the incumbent was never
   kept, and the fallback sort dropped to nearest-sample **every think**
   while the melee chaser orbited (the fan rotates with the chaser). Fix:
   `bestBlocked == 0` ⇒ every spot is adequate (LoS is moot vs melee) —
   STAY holds until the chaser closes inside 90°.
2. **Forced steps were fan-edge steps** — nearest sample sits at 90° from
   the chaser, which is invalidated the moment he takes another step:
   treadmill. Fix: DanceStep gains `buffered` (≥135° from the chaser);
   forced steps prefer the buffered arc, so each hop buys ~1.5s of chaser
   travel = one cast window. Discrete kite-hops, not a conveyor belt.
3. **`peelActive` forced HUNTED for the peel-assignment lifetime** — with
   Katalina dutifully peeling all match the priest danced while nobody was
   on her. Dropped: hunted = real hunter targeting her, or 2+ attackers.

Expected visible change: healer plants on a corner and CASTS; when a melee
closes, one ~5y hop around the pillar, plant again.

### Finding 34 — the doorway park (FIXED)

Recurring: priest walks to the doorway at match start and stops there in
full LoS. Root cause chain in `huntEnemy`: the possible-targets scan sees
enemies from the gate (ignores LoS) → healer advances toward the ENEMY →
the 30y-turret rule (`dist ≤ 30 && LoS`) plants her at first sight — which
is the doorway, in the open. The opener anchor (friendly side of home
pillar) was only consulted when NO enemy was visible — almost never.

Fix: new `ArenaBrainMgr::InOpenerPhase(bot)` (GATES/OPENER); in the
`huntEnemy` healer block, pre-contact with nobody hurt, the healer moves
to/holds the opener anchor **before** the turret rule fires. Phase leaves
OPENER on first contact → normal logic resumes seamlessly.

### Preparation wired (H1.5 item pulled forward — Mike: "double evasion would have helped")

`PreparationTrigger`: arena + evasion NOT currently up + evasion on
cooldown + melee train still on us (≥2 melee in melee range, or ≥1 and
<50% hp) + castable. Action `CastPreparationAction` (plain self-buff),
ACTION_HIGH+9 in both combat strategies. The existing low-health node
re-casts Evasion the tick after the reset lands — no chaining needed.
(Prep also resets Sprint/Vanish/Shadowstep as a free bonus; no special
doctrine for those yet.)

### Answer given to Mike re: GCD movement

The wibble was NOT healthy GCD weaving — reposition fires whenever the
anchor is >3y away and the anchor itself was treadmilling, so movement was
displacing casts. The 3y arrival deadzone + STAY fix makes GCD weaving
emerge naturally (anchor stable ⇒ she stands and casts).

## Batch 9 additions — same rebuild (finding 34 doorway fix CONFIRMED live from screenshot before these landed)

### Finding 35 — rogue "I'm standing in a stupid position" (melee-ring LoS shift)

Screenshot: rogue fought a warrior planted in the hunter's open sightline,
tanking both, when two yards around the crate broke the hunter for the
whole fight. Priest was positioned well; hunter was positioned well; the
rogue had no concept of third-party sightlines.

Fix in `UpdateDpsAnchors` melee branch: when a melee DPS is in melee range
of its victim and enemy ranged (excluding the victim) have vmap LoS on it,
sample 8 spots on the 3y melee ring around the victim (skipping any inside
a cover's solid radius), score by shooters hidden, tiebreak by **LoS to our
own healer** (Mike's tug-of-war constraint: hide from the hunter WITHOUT
breaking the heal line), then travel. Publish only on strict improvement
(shooters were pre-filtered to those who SEE the mate). Actuates through
the existing "arena reposition" hug path; the 3y arrival deadzone stops
micro-jitter. Logged as `melee-ring shift (x, y) hides from N shooter(s)`.

### The positioning tug-of-war (booked doctrine — Mike, 2026-07-15)

Finding 35 is round one of a **dance**: the warrior's counter-play is to
drag the rogue back into hunter LoS; the rogue keeps counter-rotating
(hide from hunter + keep healer LoS); and if the warrior refuses to
follow into the covered arc, the correct escalation is a **team LoS
reset** — rogue breaks combat and restealths, priest drops LoS and
drinks, forcing the enemy to either chase into our geometry or eat a
fresh full opener. Needs: combat-drop awareness (rogue can't stealth in
combat — the reset starts by LoS-parking until combat drops), a brain
RESET-offer signal when the focus refuses to leave shooter cover, and
the H1 opener kit re-run on re-engage. Slot after H2 (the TTK engine
tells us when a reset beats grinding the current engagement).

### Finding 36 — renew has no uptime doctrine

Mike: renew falls off with free globals available, no refresh planning,
and an 80% rogue gets nothing in passing. Root cause: the generic heal
bands only offer renew in the *almost-full* node (LIGHT+1, under shield
and PoM); at 80% the medium band outranks it with shield/penance/flash —
and when those can't go (weakened soul, moving, PoM on cooldown) nothing
fires at all.

Fix: `ArenaRenewUptimeTrigger` (arena + in combat + any teammate incl.
self <97% hp within 40y/LoS missing OUR renew) → `CastArenaRenewAction`
(picks the neediest such teammate straight off the BG roster) at
**ACTION_LIGHT_HEAL + 4** — between the almost-full band (+1..+3) and the
medium band (+5..+9). Real heals still win on a properly hurt target;
every otherwise-idle global rolls renew. Renew is instant, so it's also
the only heal that works while repositioning — the cast-on-move heal Mike
has been asking for falls out of this for free.

### Finding 37 — PI spaffed at match start (booked 2026-07-15, code NEXT batch — build was compiling)

Live: priest walked behind the pillar at the very start and cast Power
Infusion with ZERO healing done yet. Cause: PI is a generic
`BOOST_TRIGGER` node (relevance 41) in `GenericPriestStrategy` — active
whenever in combat + buff missing + off cooldown. No workload concept.

Fix shape: replace the macro trigger with a hand-written
`PowerInfusionTrigger::IsActive` — outside arena keep `BoostTrigger`
behavior; in arena require an actual heal tunnel: a teammate (incl. self)
below ~65% AND taking recent damage (roster recentDamagePct), priest has
mana to spend into the haste. PI = throughput cooldown, spent where the
throughput is needed — same doctrine as the finding-29 PS gate. H2's
PredictIncomingDps/TTD replaces the interim thresholds with "TTD short
enough that 20% haste changes the outcome".

## Batch 10 — started 2026-07-15 afternoon (batch 9 built after a scope fix; findings from its first matches)

Batch-9 build note: first compile FAILED — `bestBlocked` declared inside
the `if (!shooters.empty())` block but referenced by the log line outside
it (introduced adding the healer-LoS tiebreak). Hoisted; verified green
via a full `docker compose build ac-worldserver` run (0 errors).

### Finding 38 — doorway statue rev 2: healer attack-state park (FIXED)

Batch-9's opener-anchor hold works, but SOME games she still stopped just
outside the door frozen in an attack animation ("like it's trying to wand
across the map"). Chain: arena EnemyPlayerValue serves full-range targets
→ non-combat "enemy player near" trigger (relevance 55) fires
`AttackEnemyPlayerAction` on a 60y+ target — `AttackAction::Execute` has a
LoS check but **no range check**, and from the doorway she has LoS to
everything. It then stops the current move leg, flips her to the COMBAT
engine and arms auto-attack — and the heal strategy's combat engine has no
approach movement at all (its default action is literally "shoot"), so
she statues in wand stance mid-route.

Fix: `AttackEnemyPlayerAction::isUseful` gains an arena healer gate —
healers only take an attack target inside 30y WITH LoS (their offense is
a 30y turret; approach belongs to arena tactics + brain anchors). DPS
unaffected (their combat engines have reach movement).

### Finding 39 — retreat ignores the healer vector (booked, slot with H2)

Live (triple melee): rogue sprinted cross-map to open, ate two melee, and
fled in the OPPOSITE direction from the priest — every yard increased the
time until a heal could land. Mike's framing: weight escape movement by
**time-to-arrival inside the healer's heal-range/LoS** — danger should
bend the retreat vector toward the healer (G3's DEFEND retreat-to-cover is
the destination version; this is the same doctrine applied to the flee
DIRECTION chosen by FleeAction/reposition legs, continuously). Fix shape:
flee/retreat candidate scoring gets a healer-approach term (does this
step reduce time-to-heal-LoS?), hard-weighted when TTD is short — H2's
TimeToDie supplies the urgency scalar, so slot this with the H2 consumer
pass. Also feeds the brain: a rogue in trouble should get DEFEND-flagged
earlier (today the flag came too late or not at all — check UpdateDefend
thresholds when implementing).

### Finding 30 implementation — displacement invalidation in MoveTo (CODED, rides batch 10)

The booked fix, applied in `MovementAction::MoveTo`: when
`IsWaitingForLastMove` would block, a **same-priority** order whose
destination sits >8y from the committed one (`lastMoveToX/Y/Z`, same map)
bypasses the wait — a re-plan of a changed world, not jitter. Small
adjustments stay committed (anchor stability preserved), lower priorities
stay blocked, Follow orders are unaffected (they zero the delay).
Watch-fors: any new ping-pong between two same-priority movement sources
issuing far-apart destinations would surface as alternating >8y legs —
the upstream churn fixes (findings 18/21/33) are what make this safe.
Note the in-combat melee chase runs on the core chase generator (its own
re-pathing), so this mainly frees the out-of-combat sweeps (restealth
re-open chases) and anchor/peel legs. Chase-intercept prediction (lead
the target, reverse tangent) remains the follow-up layer.

### Finding 37 implementation (was booked above) — PI workload gate (FIXED)

`PowerInfusionTrigger` hand-written: `BoostTrigger::IsActive` returns true
for ANY player target (in arena: always — hence the match-start spaff).
Arena branch now additionally requires a real heal tunnel: a teammate
(incl. self) under 65% hp, still being attacked, within 40y. World
behavior unchanged.

## H2 — IMPLEMENTED 2026-07-15 evening (rides the next rebuild with batch 10)

As built, matching the consolidated plan (engine + all five consumers):

**Engine** (anonymous namespace in ArenaBrain.cpp, after BaseKitTax):
- `ClassBaselineDps(class, spec, healer)` — rough level-60 sustained
  numbers (healer 40; warrior 170 … priest 120); ordering matters more
  than precision because the trailing floor calibrates.
- `EffectiveHealth` = health + SCHOOL_ABSORB amounts.
- `PredictIncomingDps(victim, enemies, brain, nowMs)` = committed
  attackers (GetVictim/GetTarget == victim; in-reach ×1.0, closing ×0.5)
  × baseline × 1.25 burst-variance when the ledger shows no offensive
  spend for that attacker; + casts-in-flight AT the victim (privileged:
  `GetCurrentSpell(CURRENT_GENERIC_SPELL)`, direct-damage effect
  CalcValue ÷ 2s horizon); + real dot dps from PERIODIC_DAMAGE
  amount/amplitude.
- `TrailingDps` from the healthHistory pressure window (4s) — the
  calibration floor under the prediction.
- `TimeToDieInternal` = EffectiveHealth ÷ max(predicted, trailing); 999
  when unpressured.
- `TimeToKillInternal` = EffectiveHealth × (1 + 0.15×ArmorTier×physFrac)
  ÷ our summed baseline dps + kit-tax seconds (BaseKitTax×2, melting
  ×0.4 per ledgered burn) ; ×0.6 when the target is a <15% mana user
  (finding 26's OOM shaman).
- Public: `TimeToDie(player)`, `TimeToKill(bot, enemy)`,
  `AllowBigDefensive(caster, ward)` (arena: TTD(ward) < 8s),
  `GetWindowPlan(bot, &victim)`.

**Consumer 1 — focus quality v2 (finding 26)**: Candidate.quality is now
TTK in half-second buckets; the 20% health bands are GONE (health lives
inside TTK). Sort: execute → healer-policy → quality → burned
(SWAP_ON_CDS) → distance. Swap gate: 1.5s TTK gain (3s under TRAIN_ONE)
after the usual min-hold.

**Consumer 2 — window checklist v2** in CanOpenKillWindow (§7.2 minus
trinkets): existing stability/retry/healer-answerable/boost checks PLUS
focus TTK ≤ 12s, our healer TTD ≥ 8s, every bot rogue at ≥60 energy.

**Consumer 3 — windowPlan healer-answer planner** (`ChooseWindowPlan`,
called on KILL_WINDOW entry; cleared on any phase change out of it):
victim = their healer (≠ focus); NONE if down/controlled/<20% mana;
else first fresh-DR deliverable of SCREAM (priest) → BLIND (rogue) →
CROSS_KIDNEY. Logged + called out ("Healer answer: X on Y."). **Blind
is now plan-gated**: the finding-28 interim guard is retired — blind
fires only during KILL_WINDOW, only under a BLIND plan, only on the
planned victim. SCREAM/CROSS_KIDNEY consumers arrive with H3 (scream
trigger + kidney targeting read GetWindowPlan).

**Consumer 4 — TTD defensives (finding 29)**: UpdateDefend flags on
TTD < 6s (9s turtling) with the old pressured+health rule kept only as
a model-miss floor; DEFEND log now includes ttd. PS specifically:
CastPainSuppressionAction / CastPainSuppressionProtectAction isUseful
now require `AllowBigDefensive` (arena: ward TTD < 8s).

**Consumer 5 — heal triage by TTD**: FindArenaTeammateToHeal probes by
`min(healthPct, TTD×8)` instead of raw health, and TTD < 8s qualifies a
teammate even above the mediumHealth gate — the 90% rogue under a train
now outranks an idle 60% teammate.

Watch list (next build): focus swaps toward low-TTK targets (OOM/naked
casters) instead of plate; "window plan X on Y" lines at every GO call;
blind silent outside windows; DEFEND lines with sane ttd values (not
firing at full calm, firing early under trains); PS only when someone is
actually about to die; heals landing on the trained teammate at high HP.
Findings 39 (retreat-toward-healer, uses TTD urgency) and the tug-of-war
LoS-reset are the next consumers on this engine.

### Finding 40 — pillar dead zones: the attack LoS gate has no fallback (FIXED, rides same rebuild)

Live: rogue + priest + one enemy shaman left; the shaman parked tight
against a pillar and BOTH teams' AI "switched off" — nobody engaged for
a very long time. Chain: positions hugging the stone are inside (or
occluded by) the pillar's **vmap collision model**, which is fatter than
the visual walls our cover table was fitted to. `AttackAction::Execute`
hard-returns false on `!IsWithinLOSInMap(target)` BEFORE setting the
current target — so the combat engine never gets a target, nothing
approaches (the reach actions need a target to reach), and every re-try
fails the same raycast. Both brains hit it symmetrically → the standoff.

Fix: the LoS gate now (a) passes entirely within melee range — swings
need no sight line, engage; (b) otherwise MOVES toward the target
instead of returning false — walking into real LoS instead of statue-ing.
Priest-side spell casts against vmap-occluded targets still fail
server-side; the melee engage breaks the standoff and movement drags the
fight off the stone.

### Finding 41 — smoothing widens arena paths (FIXED, rides same rebuild)

Mike: "did we turn off the path smoothing stuff? feels like they're
being pushed wide." Answer: only PARTLY — arena anchor moves passed
`hug` (which skips WidenCorners + wall push-off), but chase/hunt/peel
legs ran the full humanizing pipeline: corner widening (0.5-1.1y
per-bot) + wall-margin centering, built for streets and dungeons. Around
pillars that visibly shoves pursuit lines wide of the stone. Fix: in
DoMovePoint, `tight = hug || bot->InArena()` — every arena path hugs;
fillets (pure curve smoothing, no widening) still apply so it doesn't
look robotic. The cover-table radii were never the problem (marks were
fitted to the visual walls; the vmap skirt is the fat part — see
finding 40).

### Finding 39 — IMPLEMENTED (first consumer on the H2 engine, rides same rebuild)

Retreat bends toward the healer, two layers:
1. **Emergency**: in `MovementAction::Flee`, an arena non-healer with
   TTD < 8s and the healer >12y away runs STRAIGHT to the healer
   (`MoveNear` 6y) — heals and the peel live there. Uses
   `ArenaBrainMgr::TimeToDie` as the urgency read.
2. **Scoring**: `FleeManager` (the fallback point-picker) resolves the
   team healer in arena and every candidate point pays **3× per yard
   beyond 25y** of the healer — "far from enemies AND far from the
   priest is not safety, it is dying slower." World behavior untouched
   (no arena → no healer term).

Watch: a trained rogue's escape line should now curl toward the priest
(who is herself anchored at cover), turning the old scatter into the
classic "bring the fight to the healer's pillar" shape.

## H3 — IMPLEMENTED 2026-07-15 evening (priest offense; rides the same pending rebuild)

The priest stops being a spectator (findings 9/23-offense-half + Mike's
recurring "she could be helping secure the kill"):

1. **Scream answer** (`arena scream answer` trigger+action,
   MEDIUM_HEAL+9): when the brain's windowPlan is SCREAM, the priest
   walks onto the planned victim (MOVEMENT_COMBAT priority — the plan
   briefly outranks posture anchors) and delivers the 8y PBAoE fear.
   DR re-checked at cast time so a diminished scream never spends the
   window's one answer.
2. **Last-enemy all-in** (`arena last enemy` trigger, LIGHT_HEAL+6.5-8):
   exactly one enemy alive + nobody on our side under 60% → holy fire /
   smite / SW:P with every global. No swap risk exists — offense IS the
   play.
3. **Mana burn filler** (`arena mana burn`, LIGHT_HEAL+3): nobody dented
   on our side + own mana >40% + enemy mana-healer in 30y/LoS → burn.
   Sits under renew maintenance, above shoot — the true idle global.

NOT coded: CROSS_KIDNEY executor (rogue cross-targeting the healer for a
pooled kidney) — booked as H3.5; in RP the scream plan is nearly always
chosen, so the branch is rarely reached. SCREAM consumers now exist end
to end: planner (H2) → trigger/action (H3).

Watch: "Healer answer: SCREAM on X" followed within seconds by the
priest physically walking onto their healer and fearing; smite/HF spam
the moment the enemy team is down to one; mana burn appearing in calm
stretches instead of wand plinks.

## Batch 11 — implemented 2026-07-15 late evening (Mike testing the full H-stack build)

### Finding 44 — penance retry storm at the gate (FIXED)

Priest stuck at the gate spam-starting penance at a rogue miles out of
range — cast begins, fails, begins again. Chain: FindArenaTeammateToHeal
serves targets out to healDistance×2 (80y, deliberately — the reach
trigger needs to see them), and `CanCastSpell` checks NEITHER range nor
LoS (finding 16), so the heal action fired forever. Fix:
`HealPartyMemberAction::isUseful` (covers penance/flash/shield/renew-on-
party — every party heal) now requires the target within healDistance
(38.5y) AND in LoS; the "out of spell range" reach trigger keeps doing
the moving. World heals get the same anti-storm protection for free.

### Finding 42 — pooling versus walls (FIXED)

Mike: rogue spams energy into Dispersion instead of pooling when there
is nothing worth swapping to. Dispersion (47585), Pain Suppression
(33206) and Shield Wall (871) added to FOCUS_VETO_AURAS — HasFocusVeto
feeds both UpdateFocus (won't swap TO them) and ShouldHoldAttack (stops
swinging, target cleared, energy pools). With every enemy walled the
focus parks and the team holds — exactly "pool until it drops".

### Finding 43 — fear discipline (FIXED)

Priest burned scream into the rogue's active kill target — breaks
instantly to his own swings and DRs the fear family (poisoning future
SCREAM window plans on that DR group's timer). Arena scream is now
strictly a PEEL (an in-range enemy actually targeting the priest) or
the called window answer (its own H3 action) — never a damage filler.
Bonus: ChooseWindowPlan now also checks scream is actually CASTABLE
(cooldown) before planning SCREAM, falling to BLIND otherwise.

### Finding 45 — rogue opener situational awareness (BOOKED → H4 opener v2)

Mike: enemies visibly rushing the priest at gates while the rogue steps
FURTHER away into mid, missing the opener entirely — three DPS closing
on the priest, rogue stealthed 2/3 across the map. When the enemy comes
to US, the opener inverts: intercept their path, sap the first, open on
the second — never extend away from the fight that is already coming.
Fix shape (H4): opener placement reads enemy ADVANCE VECTORS (positions
sampled over the opener phase → headed-toward-us test); if the enemy
team's centroid is closing on our healer, the stealther's hold anchor
flips from "their side of mid" to a point ON their approach path near
our pillar; step budget reserved for the sap target. Slot into H4
(opener script v2) with the cheap-shot investigation.

### Tug-of-war LoS reset — IMPLEMENTED 2026-07-15 late evening (rides with batch 11)

The booked doctrine, first cut. Trigger (in UpdatePhase NEUTRAL): 28s+ of
stalemated combat, stability ≥65, no window opened in as long, no enemy
below 55% (a dented enemy IS the window forming), own 45s retry spacing →
`disengageUntilMs = now + 12s`, callout "Reset - break line of sight and
regroup!". Consumers:
- **ShouldHoldAttack** returns true team-wide (swings keep combat alive);
  sub-20% executes still exempt.
- **Healer**: posture forced DRINKING → hard-hide anchor behind nearest
  cover (HUNTED still overrides if she's personally chased).
- **DPS**: hide anchors behind each bot's nearest cover from its nearest
  enemy; no offensive anchors published.
- **Lifecycle**: cancels instantly if anyone takes ≥15% recent damage
  (they chased — the fight now happens at OUR pillar, which is the
  point); converts straight to RESET the moment combat drops (restealth
  via huntEnemy, drink via ShouldDrink); expires after 12s regardless.

Not yet: the re-opener from RESET runs the NEUTRAL path, not the full
OPENER sap-setup machinery — H4's opener v2 should let a post-reset
re-engage reuse the opener hold/sap discipline.

## Batch 12 — implemented 2026-07-15 night (Mike's corrections on the fresh build)

### Finding 42 rev 2 — white hits through walls are FREE (Mike correction)

"It's fine to white-hit during dispersion, just not burning energy or
ability cooldowns." Split the veto: FOCUS_VETO_AURAS back to true
immunities (bubble/block/deterrence/cyclone/SoR — full stop);
Dispersion/PS/Shield Wall now SOFT_WALL_AURAS → new
`ShouldHoldSpecials`: autos keep rolling (pressure + combat + free
reduced damage), specials and the stealth opener hold (<20% execute
exempt). Gate lives in `CastMeleeSpellAction::isUseful` (all
rogue/warrior specials) + both stealth-opener wirings.

### Finding 46 — dance path exposure (the mage-side rotation, FIXED)

Priest at pillar: melee on her, mage 90° off a few yards — she rotated
to the opposite side ALONG the mage's arc when the other way was clean.
Endpoints were raycast, the PATH was not. Every dance candidate now also
raycasts its short-way ARC MIDPOINT against all enemy ranged; between
equally safe destinations the uncovered arc wins (sort: adequate →
blocked → buffered → transitExposed → travel). This is the
transit-exposure escalation from finding 31, now real.

### Finding 47 — fight-or-flight arbiter (first cut) + retreat forensics (open)

Rogue opened mid, got counter-opened by warrior+rogue, crawled half the
map to the priest at zero dps when killing the weak enemy rogue with
incoming heals was clearly right. Fix: `FleeAction::isUseful` now does
the arithmetic - in arena, if TTK(focus) < 0.8 × our own TTD and the
focus is within 25y, fleeing is REFUSED: stand and kill (the priest's
heals are inside TTD via the pressure model).

STILL OPEN from the same sighting (forensics wanted next build):
(a) "retreated very slowly" — check whether the backwards legs ran at
full speed (MovePointBackwards velocity) or something re-issued walk
legs; (b) zero offense during the retreat — gouge/shiv/dismantle should
fire mid-retreat (face-locked spline keeps facing); check whether
movement actions starved ability actions or energy was simply dry
post-opener. Grep the match window for peel/dismantle attempts.

## Batch 13 — implemented 2026-07-15 evening (retreat forensics CLOSED)

Trigger match: Arena 8 @ 12:33 UTC, Katalina+Priestie (H) vs 3-melee
CLEAVE. Rogue charged mid, ate the enemy opener (`DEFEND Katalina hp
68%, 3 attackers, ttd 5.4s`), then retreated AWAY from the priest toward
a far pillar in slow stutter-steps and died; priest chased (EXPOSED
anchor 12:34:01), got switched onto (HUNTED 12:34:05), took the nearest
pillar and never healed again.

### Finding 48 — FleeAction never ran the finding-39 healer bend (ROOT CAUSE)

Both open forensics answered by one wiring miss: `FleeAction::Execute`
called `MoveAway(target, fleeDistance=5.0, backwards)` — 5-yard
healer-blind hops directly away from the attacker's angle, throttled
between hops. The finding-39 healer bend lives in `MovementAction::Flee()`,
which FleeAction NEVER calls (only FleeWithPetAction does). So: wrong
direction (pure away-vector), "very slow" (5y hops, not spline speed —
the backwards splines were fine), "stopped before the pillar" (hop chain
starvation). Fix: arena non-healer FleeAction legs now run the LINE TO
THE HEALER — 30y legs toward her (stop 5y short), face-locked backwards
when the threat sits behind the retreat direction, re-aimed as the
finding-30 displacement bypass lets fresh legs through. Falls back to
MoveAway hops when already within 10y of the healer or no healer lives.
Finding-47 fight-or-flight veto unchanged upstream of all this.

### Finding 49 — HUNTED dance is ward-blind (the "chose not to heal" half)

The survival dance scores spots purely on hiding; when the cleave
switched onto the priest she rotated behind the nearest stone while the
rogue bled out with the heal line cut. Now: when the ward is actively
dying (hp <35% or TTD <6s, and within ~45y), dance spots that keep LoS
to him win among EQUALLY SAFE candidates (sort: adequate → blocked →
buffered → **wardLos** → transitExposed → travel), and STAY requires
ward-LoS too while he's dying (no-spot-has-it degrades gracefully to
nearest-adequate — no churn). Safety is never sacrificed: it's a
tiebreak below adequacy, not above it.

### Cheap-shot mystery — new data point (H4 queue)

Enemy rogue Raphelle, same match: `stealth opener cheap shot -> blocked
(dist 5.3, energy 100)` then `blocked (dist 3.4, energy 64)`. The second
is IN melee range with energy above cost and still blocked by
CanCastSpell — strongest evidence yet that the blocker is a spell-level
condition (facing? stealth-state race? spell school lock?), not
range/energy. Investigate in H4.

### Zero-offense-in-retreat — reclassified, not a movement bug

With finding 48 the retreat is short (runs AT the incoming priest), but
the rogue still has no anti-chaser tools: shiv is MISSING and dismantle
unregistered (finding 27, H-R worklist). Offense-during-retreat rides
the H-R kit pass, not the movement layer.

## Death forensics — Arena 3 @ 12:57 UTC (Katalina vs 2 rogues + ret; findings 50-53)

Full AI-tick trace was live for Katalina. What she did, in order:
premeditation → shadowstep → SAP LANDED on the ret (opener machinery
works) → backstab open → sprint → dps trinket → slice and dice →
DISMANTLE CAST (finding 27's "unregistered" is STALE — trigger and
action both live; it fired once and went on CD) → `arena defend` cast
EVASION at 12:58:01 exactly as the DEFEND flag fired (ttd 6.0s, 2
attackers) → cheap shot landed 12:58:02 → EMFH BROKE STUN #1 → re-stunned
~2s later → chain-stunned to death (~80 consecutive "Unit state lost
control" cast failures, one SS+SnD gasp in a DR gap, dead ~12:58:11).

Died holding: BLIND (never pushed once all game), VANISH (no trigger
exists), GOUGE (no self-defense trigger), PREPARATION (correctly idle —
evasion aura still running). Cloak of Shadows is spellid-0 at 60 (level
66 spell) — its trigger is pure noise in the tick log.

### Finding 50 — the stun-break window has no plan

After EMFH broke the cheap shot, the engine pushed: set facing, avoid
aoe, white swings. Nothing else existed to push. The highest-value
1.5s in the fight (CC-back Yanya / vanish / gouge) was spent turning on
the spot until the next stun landed. Needs a "stun answered" layer:
after a self stun-break with 2+ melee committed, blind the winding-up
stunner (DR-checked) or vanish, at emergency relevance.

### Finding 51 — no DEFENSIVE blind path exists

Blind is KILL_WINDOW-plan-gated (finding 28 guard) — correct for
offense, but it means a rogue eating a 2-stun train can NEVER blind
defensively. The window to use it was 12:57:55-12:58:02 while Yanya
visibly stalked her (our own forensic lines watched him try CS 3
times). DEFEND-on-self + 2 melee committed + no stun yet → blind the
non-focus attacker.

### Finding 52 — evasion burned into a stun setup

Evasion went out 1s before the cheap shot; dodge does not work while
stunned in 3.3.5, so ~9 of its 15 seconds ticked away inside stuns. vs
double-rogue the defend kit should consider holding evasion until
after the first stun chain breaks (or spending it vs the ret's swings
only). Nuance — bundle with finding 50's layer.

### Finding 53 — cheap-shot mystery SOLVED (range check, ~3y not 5y)

Enemy forensics from both of today's matches: CS blocked at 9.7, 8.2,
5.7, 5.4, 5.3, 3.9, 3.7, 3.4y (energy fine each time), CAST at 0.7y.
Pattern: castable only at near-contact (~sum of combat reaches ≈ 3y),
blocked beyond. Cheap Shot's DBC range is 0 (melee) — the CanCastSpell
range path must be resolving it to combat-reach distance instead of
melee attack range (5y). Openers "stall" because the approach logic
stops at melee range (5y) where the cast check still says out-of-range.
Fix: melee-range spells (CS/garrote/ambush/sap?) should gate on
IsWithinMeleeRange. Also seen: Masia stalled endlessly on a turning
Priestie with `behind false` — the stall gate insists on behind vs a
rotating target (opener v2 input).

### Finding 54 — the AUTO-ATTACK breaks our own saps (why Mike "never sees saps")

Mike's hypothesis, confirmed line-by-line. Arena 3: sap landed on the
ret (the ONLY visible enemy — both enemy rogues stealthed). Next tick,
same target: every special correctly refused (garrote/ambush/cheap shot
USELESS, backstab blocked — G7c focus veto and ShouldHoldSpecials all
held) — then the fallthrough reached the DEFAULT `melee` action
(relevance 5), which has no breakable-CC guard: `A:melee - OK`, autos
started, first white swing broke the sap inside a second (ret cast
Divine Protection at 12:57:55, one second after sap). Sap broken → ret
un-CC'd → brain legitimately focuses the only visible enemy → whole
team commits to the ret while two enemy rogues open on us from stealth.
This fires every match where the sap target is the only open enemy.

Three-layer fix:
1. **The bug**: gate the auto-attack path (melee action / attack
   starters) on `ShouldHoldAttack` — it already encodes breakable-CC +
   the <20% execute exemption + disengage + focus veto. Soft walls stay
   unaffected (autos-roll lives in ShouldHoldSpecials, separate list).
2. **Opener hold**: `sapLanded` releases the hold even when NO visible
   kill target exists — release should require a focusable (visible,
   non-CC'd) enemy; otherwise the stealther stays held (hunt or wait
   out the sap).
3. **Doctrine (H4)**: when the sap assignee has no OTHER open target
   (rest of the enemy team stealthed), skip the sap and OPEN on that
   target with cheap shot instead — sap is only worth casting when
   there's someone else to hit during it.

## Batch 14 — implemented 2026-07-15 evening (defensive-CC layer + sap/opener fixes)

### Finding 53 REDIAGNOSED before coding (the "range check" theory was wrong)

The blocked casts were plain `SPELL_FAILED_OUT_OF_RANGE`, disguised
twice over: (a) `CanCastSpell` deliberately WHITELISTS OUT_OF_RANGE
(callers are expected to close distance), so the opener action believed
"castable now" from 6-13 real yards and ate the `spell->prepare()`
failure; (b) the forensic `dist` used `GetDistance()`, which subtracts
BOTH combat reaches — "blocked at 3.4" was ~6.4 actual yards, genuinely
out of 5y melee range, and "cast at 0.7" was ~3.7 actual. No core range
bug at all. Fix: `ArenaStealthOpenerAction` only attempts from
`IsWithinMeleeRange` (approach legs keep running otherwise, no more 600ms
self-penalty from range), and any residual block now logs the REAL
`CheckCast` verdict (`code {}` in the opener line).

### As-built, per finding

- **54.1 auto-attack guard**: `AttackAction::Attack` (the choke point all
  attack starters funnel through) + `MeleeAction::isUseful` now veto in
  arena via `ShouldHoldAttack` (breakable CC, focus veto, disengage,
  <20% exempt). MeleeAction additionally never STARTS autos while
  stealthed in arena — protects vanish and opener setups from an
  instant auto-swing restart.
- **54.2 opener hold**: release now requires a FOCUSABLE enemy (visible
  to a mate, not in our breakable CC). A landed sap with the rest of
  their team stealthed keeps the hold — no more handing the default
  engine a screen with only the sap victim on it.
- **51 defensive blind**: `ArenaDefensiveBlindTrigger/Action`
  ("arena defensive blind", EMERGENCY-2 = 88, both rogue strategies).
  Fires while free (pre-stun or post-break): ≥2 melee committed to ME
  within 12y → blind the nearest NON-focus attacker (skip <30% hp,
  already-CC'd, DR-blocked). Victim logic shared trigger/action via
  `FindVictim`. Logs `DEFENSIVE blind on X -> cast/blocked`.
- **50 defensive vanish**: "arena defensive vanish" → existing vanish
  action at EMERGENCY-3 = 87. Last resort: TTD < 4.5s, ≥2 attackers,
  not stunned/stealthed, and blind CANNOT answer. Vanish hands the
  fight to the stealth kit (re-open with cheap shot, or disengage).
- **52 evasion hold**: `ArenaDefendAction` skips evasion while a
  stealthed enemy rogue lurks within 12y (privileged read — the
  incoming opener is a stun and dodge doesn't work stunned). Evasion
  fires after the opener is spent instead.

Escalation ladder as of this batch (relevances): EMFH stun-break 91 →
defensive blind 88 → defensive vanish 87 → arena defend (evasion etc.)
85. Booked for H4: sap-vs-cheap doctrine (54.3), intercept-when-rushed
(45), post-reset re-opener, behind-stall on turning targets.

## Batch 15 — implemented 2026-07-15 afternoon (the wandering punchbag; findings 55-56)

Trigger sighting (Mike): rogue "wandering about getting hit in the back
by two melee at full energy doing no counter damage or self peeling."
Batch 14 layer verified working in the same match first: `DEFENSIVE
blind on Molande -> cast` (and the stalker's approach drifted off =
blind wander), opener attempts now contact-only with `code 0`, prep +
vanish + dismantle + EMFH all fired. The stroll was two NEW bugs:

### Finding 55 — ghost focus: vanished enemies stay focusable

Molande vanished at 13:39:12; the brain kept him as focus until
13:39:42 because `CanSeeOrDetect` stays true at point-blank
stealth-detection range — detectable, but NOT attackable. The team
chased a ghost for 30s while the visible melee hit for free. Fix:
`UpdateFocus` candidates now skip anyone with SPELL_AURA_MOD_STEALTH /
SPELL_AURA_MOD_INVISIBILITY — a vanish is an instant focus swap to
whoever is still on screen.

### Finding 56 — the set-facing tick furnace

Tick trace: `set facing` (relevance 37) executed 69 and then 143
CONSECUTIVE times. While a movement leg is running, the spline owns
orientation — every SetFacingTo is overridden a frame later, the
"not facing target" trigger re-fires, and each execution ALSO calls
SetNextCheckDelay(reactDelay), stalling the whole AI. Everything below
37 (garrote 27, ambush 26, dismantle 23, sinister strike 13) starved
for ~20s straight. That IS "walking through two melee at full energy."
Fix: `SetFacingTargetAction::isUseful` returns false in arena while
`bot->isMoving()` — casts do their own facing in CastSpell, planted
autos still get faced, and the specials get their ticks back.

Related, no code: the `7×set facing / 1×set behind` alternating blocks
were behind-positioning wars vs an enemy turning to face her —
SetBehindTargetAction already early-outs when `target->GetVictim() ==
bot`, and with finding 56 the facing half of the war is gone; reassess
after live matches whether behind-seeking needs an arena gate too.

## Batch 16 — H4 opener v2, implemented 2026-07-15 afternoon

### Finding 45 — intercept-when-rushed

During GATES/OPENER, if ANY enemy (stealthed included — privileged
read) is inside INTERCEPT_RANGE (40y) of our healer, the whole team is
being rushed: the CC-candidate sort flips from healer-first/healthiest
to NEAREST-TO-OUR-HEALER first. The stealther's sap approach then runs
along their advance path near our own lines instead of extending
cross-map while three dps close on the priest.

### Finding 54.3 — sap-vs-cheap doctrine

Sap assignment is now skipped when the victim would be the ONLY open
enemy (everyone else stealthed/invisible): sap with nobody else to hit
buys nothing, and finding 54 showed what the default engine does with
that situation. Unassigned, the stealth opener takes the target
directly — cheap shot is the control AND a damage window.

### Post-reset re-opener

RESET no longer decays into NEUTRAL brawling: once a stealther is
re-cloaked and nobody is in contact for RESET_REOPEN_MIN_MS (5s of
drink/regroup), the phase machine re-enters OPENER — hold engages, sap
assignments rerun, second opener happens. OPENER entry now clears the
focus (required by the G2 hold; harmless at match start). If combat
erupts first, RESET -> NEUTRAL as before.

### Stall forensics v2

Opener stall lines gain `code {}` — the real CheckCast verdict, probed
only when in melee range (out-of-range stalls are self-explanatory).
Target: the unexplained live stall at 0.1y with 42 energy.

Remaining H4 ideas parked for post-validation: opener placement
choreography (guide §4.2-4.3 full script), Masia-style behind-stall vs
turning targets (may already be moot — the range gate keeps approach
legs running), chase-intercept via Shadowstep (§5.4).

## Batch 17 — Mike's three sightings from the WON 2v3 (findings 57-60)

Match: Arena 3 @ 14:07 UTC, first outing of batches 13-16 — WON 2v3.
Confirmed working in the same log: defensive blind cast + blind-wander,
contact-only openers with codes, vanish→garrote re-open on the mage at
the end. The stall mystery is CLOSED: **code 67 = SPELL_FAILED_NOT_READY
(GCD)** — at contact the opener just waits out the stealther's own
GCD weave and lands 1-3s later. Benign.

### Finding 57 — the peel gouge storm (15s of blocked gouges)

`peel gouge on Ciney -> blocked` ×15: gouge requires standing in the
target's FRONTAL arc, CanCastSpell whitelists NOT_INFRONT (the
finding-53 trap), and Ciney was facing the priest with Katalina behind
him. Fix: peel skips gouge unless `threat->HasInArc(π, bot)` — behind
him the peel is kidney (cp≥3) or nothing. Peel blocked lines now carry
the CheckCast code.

### Finding 58 — the corner sheep incident (three-part answer)

Kick was NOT a bug: the trace shows repeated kick attempts on Velaan,
all IMPOSSIBLE = on cooldown. The real gaps:
1. **Priest checkout mechanism found**: `dispel magic on party` pushed
   at relevance 40 all through the polymorph while `dps assist` (50 —
   target BOOKKEEPING) consumed every tick retargeting through the
   endgame chaos. Fix: ArenaCleanseTrigger (arena-gated subclass of the
   dispel trigger) mounted at 55 in HealPriestStrategy — a sheeped
   teammate outranks bookkeeping.
2. **Cast juke** (new, brain-level): a hard CC cast (poly/fear/charm/
   sleep/banish/horror mechanics only — nukes are the fight) flying at
   a DPS whose interrupt is down → UpdateDpsAnchors issues a side-step
   anchor to the nearest hug-circle point that breaks LoS to the
   caster, max 6y travel, 2s TTL, ahead of all other DPS anchors.
   Logs `cast juke (x, y) dodging <spell> from <caster>`.
3. Kick stays as-is — it was doing its job.

### Finding 59 — priest terrified of healers (doctrine fix)

When every living enemy is a healer there is NO kill pressure: hunted
is suppressed (no more terror-dance from wand pokes), and a drink
posture engages with hysteresis (enter <55% mana, leave ≥80%) — the
hide breaks combat, then the drink lands ("move to the other side of
the pillar to drink" — Mike). ArenaLastEnemyTrigger extended: full
aggro when ALL living enemies are healers, however many — an all-healer
remainder can't kill anyone and the match only ends one way.

### Finding 60 — shadowstep spaff / cross-map sap while the priest was charged

The batch-16 intercept re-sort was phase-gated to GATES/OPENER, but the
phase machine flips to NEUTRAL the second THEY make contact — live: sap
assigned cross-map at 14:08:09, one second into NEUTRAL, priest under
charge. The rushed re-sort now also applies while our stealther is
still cloaked and setting up ("stealtherSettingUp") — that's still
opener time whatever the phase label says.

## Batch 18 — the bad loss vs warrior+rogue+healer (findings 61-62)

Match: Arena 3 @ 14:29 UTC (first on the 13-17 stack). Mike: "not sure
the priest ever healed the rogue? rogue kept feeding the warrior rage
rather than swapping to the rogue that opened on it." The BRAIN played
it right — `focus -> Masia (better target)` 4s after the enemy rogue
revealed, `DEFENSIVE blind on Merdine (the warrior)` = exactly the
called play. Both halves died in the execution layer:

### Finding 62 — focus swaps never reach the class engine

Trace: 237 cast attempts at Merdine vs 27 at Masia. "enemy player
target" DOES return the brain focus (CalculateArenaTarget) — but the
class engine swings at its sticky CURRENT target, and nothing re-runs
target acquisition while that target is alive and visible. The focus
machinery has been coasting on initial acquisition all along; swaps
only ever worked when the old target died or vanished. Fix: new
"arena focus sync" trigger/action (ArenaCoordinationStrategy, relevance
51 — above dps assist's 50): live mismatch between current target and
brain focus on a DPS bot → `Attack(focus)`. Skips stealthed bots (the
opener owns targeting) and ShouldHoldAttack-vetoed focuses. Logs
`focus sync -> X`.

### Finding 61 — the priest CANNOT cast-time heal while dancing

Trace: 14 arena-reposition legs, 42 flash-heal pushes — every single
evaluation IMPOSSIBLE (CanCastSpell fails cast-time spells while
moving), 7 wand shots, 5 renews, ZERO flash heals/penance the whole
match. The hunted dance is perpetual motion. Fix: plant windows —
`ArenaRepositionAction::isUseful` returns false for an arena healer
when a teammate is actively dying (TTD <6s or hp <50%) AND the heal
can land from right here (≤36y + LoS) AND her own TTD >4s. One eaten
swing is worth the flash heal. New legs stop; the current hop finishes
first (no mid-spline stop yet — revisit if cast windows still starve).

### Finding 63 — HUNTED fired on intent-at-any-range (Mike follow-up, same batch)

Mike: "the fight was 20y off the pillar, two dps on the rogue, enemy
healer on the opposite pillar — literally zero danger for the priest.
Does the brain set hunted for everyone?" Answer: hunted is per-healer
only, but the pile-on half of the test used the roster's attackers
intel, which counts victim'd enemies at ANY distance — two bots
charging out of the gates 60y away flipped her HUNTED one second into
the match (log: `posture COVERED -> HUNTED` at 14:30:41, opener+1s).
That kicked off the perpetual dance that finding 61 caught the other
end of. Fix: the pile-on now counts only enemies committed to the
healer (victim or target) AND within HUNTED_PILE_RANGE (15y). The
single-hunter path was already tight (HUNT_RANGE 10y). DEFEND keeps
the any-range attackers count on purpose — pre-shielding an incoming
charge is a feature.

## Batch 19 — the 2.7k-healing loss (findings 64-66, 2026-07-15 evening)

Match forensics (15:16 UTC, RP vs warrior Seryn + hunter Vonan + caster
Zeihke, loss in 128s). Mike: sap "instantly broke but i didn't see exactly
why"; priest "kept running around the pillar in circles despite having no
slow on the warrior... did 2.7k healing entire fight" when flash heal is
1.32s.

### Finding 64 — the sap was doomed twice over

The trace clears our own bots: Katalina's backstab went to Zeihke (her
discipline held), Priestie's holy fire went to Zeihke (the enemy brain's
"Seryn peels Priestie off Zeihke" proves her target). Nobody on our side
touched Seryn. The sap "broke" because **Seryn is a warrior**: the
module's own warrior strategy answers the "fear sleep sap" trigger with
Berserker Rage at EMERGENCY+1 — sap landed at line 28596, next tick she
raged out, and the two re-sap attempts logged `target is immuned`
(Berserker Rage grants sap immunity). Compounding it: the sap was
assigned at gates and Katalina then chased a kiting warrior for ~25
seconds (30 alternating reach-melee/reach-spell executions, ~25 sap
attempts failing out-of-range) — burning Shadowstep as a gap-closer for
it — while the enemy train arrived on the priest.

Fixes (UpdateCcAssignments): (a) rev 2 per Mike ("you can sap a warrior,
but you need to check for berserker rage first") — sap skips a warrior
only while Berserker Rage is up or ready (privileged cooldown read); rage
on cooldown = a 30s window where the sap sticks; (b) once any mate is in
combat, fresh saps only within 15y of the stealther, and already-issued
un-landed sap assignments beyond 15y are dropped — the finding-45
point-blank intercept sap survives, cross-map chases don't.

Same logic applies to fear eventually (rage eats a scream too) — but rage
lasts 10s, so the OPENER is the wrong time to bait it out of him; the
scream/fear planner checking enemy rage readiness is booked with the H-P
toolkit pass below.

### Finding 65 — HUNTED dance vs a lone melee = the circling priest

The dance's 12-sample fan is anchored to the chaser's angle; a chasing
melee rotates the fan continuously so the "buffered ≥135°" spot never
stops moving — with a warrior glued to her (no slow needed) that's a
perpetual pillar lap, and it re-entered the crippled hunter's LoS purely
as a side effect. Executed that match: 20 arena repositions, 2 renews,
2 penances, zero flash heals ("Casting time and bot is moving" on every
attempt). Mike's doctrine: a healer with a 1.3s flash heal OUT-HEALS a
lone melee forever — plant, keep the pillar on the ranged, tank him,
scream when it's ready.

Fix (UpdateHealerAnchor, HUNTED branch): heal-tank hold — when the
pressure is a single committed melee (closeCommitted <= 1), NO ranged
enemy has LoS to her from where she stands, and her own TTD > 8s, the
anchor is cleared and she plants (logs `heal-tank hold`). The dance still
runs for pile-ons, open ranged lanes, or when the melee is genuinely
killing her (TTD <= 8).

**Rev 2 (same day — first live round WON but hold flickered)**: 4 hold
firings (including the enemy healer — symmetric code), yet still 35
repositions / 874 casting-while-moving / zero flash heals. Cause: "any
ranged with LoS" blocked the hold on the enemy HEALER's eyes (harmless,
finding-23 doctrine) and on a shaman committed to the rogue 20y away.
Now: only non-healer ranged who are ON her or victimless (free to click
her) block entry; committed-elsewhere casters don't. Hold is sticky
(brain.healerHealTank): once planted she stays until closeCommitted >= 2,
a ranged is actually on her, the ward is dying out of her sight, or
TTD < 6 — release logged (`heal-tank released`) with the reason values.

### Finding 66 — generic healer offense filler is an arena liability

Priestie's holy fire/mind blast during our opener came from the stock
`healer should attack` trigger (team topped + high mana -> poke). In
arena that telegraphs her position, feeds warrior rage, risks breaking
team CC, and invited the concussion-blow peel onto her at 15:16:26.
Gated off in arena (HealerShouldAttackTrigger); arena healer offense
stays plan-driven — last-enemy all-in, scream windows, `arena mana burn`
(own trigger, unaffected).

### Booked: DoT/CC deconfliction (Mike, in-queue thought 2026-07-15)

"We need some kind of 'can I DoT' mechanic that checks with bots if they
want to blind or other instant-break CC on a target." Current discipline
(ShouldHoldAttack + breakable-CC guards) only stops DIRECT damage into an
EXISTING CC — two holes remain, one on each side:

1. **Damage side — `DotAllowed(bot, target)`** (brain accessor): false
   when the target is under breakable CC *or is a planned CC victim* —
   live ccAssignments (sap/blind/trap on him), the windowPlan BLIND
   victim, and later the CC-chain plan's next link. A DoT ticks for
   15-20s; applying it to tomorrow's blind target wastes the blind.
   Consumers: SW:P / Devouring Plague / garrote / rupture applications,
   and the AoE nukes (fan of knives, Holy Nova's damage half — same
   guard as the toolkit-pass note).
2. **CC side — dotted targets are bad CC victims**: before assigning or
   casting blind/sap/trap-class CC, check the victim's aura list for
   live damage periodics (privileged read); prefer un-dotted victims or
   let the planner wait out the last tick. Blind on a target with 12s of
   SW:P left is a dead button.

Slots naturally into the callouts/CC-chain-plan workstream (NEXT-pass
queue) since the chain planner owns "who gets CC'd next" — the accessor
is what lets damage-dealers query that intent.

### Findings 67-68 — step spend + doorway re-park (2026-07-15, same evening)

Live on the rev-2 build (both wins-with-caveats): heal-tank hold rev 2
VALIDATED both directions — our priest's hold released correctly on a
real 2-melee pile (`committed 2`), and the ENEMY paladin planted via the
same code and tried to out-heal Katalina at the end (Mike watched it
happen; rogue still won the 1vX after Priestie died).

**67 — Shadowstep spend discipline** (Mike: "still stepping half way
across the map into two melee, not landing anything instantly and having
to chase after them in stealth"): ShadowstepTrigger fired for any current
target at 6-25y with 60 energy — during stealth setup that's a 25y spend
onto a walking target with no opener ready. Arena + stealthed now: no
step at all while the team opener hold is on (the sap plan is a quiet
walk-up), and after release only onto the called focus (the step IS the
engage). Unstealthed mid-fight chase rules unchanged.

**68 — doorway re-park** (Mike: "priest is still getting stuck on the
door"): GetOpenerAnchor parks the healer at the HOME pillar during any
OPENER phase — and the batch-16 RESET -> OPENER re-opener (fired twice
in the Arena 5 match) re-ran the park, sending her jogging back across
the map to her starting doorway mid-match. New brain flag `reOpener` set
on RESET -> OPENER entry (cleared on the gates opener): a re-opener
suppresses GetOpenerAnchor for the whole team — the stealther hunts,
everyone else holds current cover via normal posture logic.

**64c — sap vs the BIG RED BUTTON** (Mike, same evening): BM hunter bots
slam Bestial Wrath the moment combat starts (default action at 19.0 + a
keep-it-up buff trigger) — with The Beast Within that's full sap
immunity from second one. CanCastSpell catches an already-immune victim
at assignment time, but a sap assigned BEFORE the button (or out of
checking range) executed straight into the immunity, and the re-sap
trigger then spammed the immune target (the Seryn rage loop, same shape).
Now both the assignment and the prune check
`victim->IsImmunedToSpell(sap)` live — which covers Beast Within,
active Berserker Rage, Divine Shield and Ice Block in one core call.
Unlike warriors, hunters CANNOT press it while already sapped, so a sap
that lands before their combat starts still sticks.

**69 — the step macro** (Mike, pre-rebuild: "/cast Shadowstep /cast
Cheap Shot in one press cheaps a dummy — same for sap — there must be
an added delay somewhere"): the step was its own ACTION — cast, then the
bot waits out its next-check delay before the opener is even evaluated,
and the target walks during the wait. Fix: ArenaStealthOpenerAction now
IS the macro — out of melee range + step ready + energy covering step
AND opener + not inside the 600ms retry window -> casts shadowstep
(off-GCD, teleport is synchronous) and falls straight through to the
opener cast in the SAME execution; logs `opener shadowstep at X`. The
generic shadowstep node is fully suppressed while stealthed in arena
(67 tightened) — stealthed stepping belongs exclusively to the opener
macro. Sap stays a quiet walk-up (64b abandons far chases at contact);
if intercept saps look slow live, the same macro treatment can extend
to the sap action.

**69 rev 2 — real costs** (Mike checked on the live client: step is
FREE, cheap shot 40, sap 32): the first-rev energy gates (65/75) and
the trigger's old 60 floor were hardcoded base/TBC values — step's 10
energy died with TBC and her Dirty Deeds build pays 40 for cheap. All
energy gates now sum `SpellInfo::CalcPowerCost(bot, ...)` — the
talent-modified live numbers — so the macro fires the moment it can
convert. Standing rule from this: never hardcode spell costs; read them
off the SpellInfo with the caster's mods applied.

Watch next round: `heal-tank hold` lines + actual flash heal casts under
melee pressure; no warrior saps; sap chases abandoned at first contact;
`opener shadowstep at` immediately followed by a `stealth opener ... ->
cast` line (the macro working); healer stays put on re-openers; no saps
into Beast Within windows.
Parked: Shadowstep spend discipline during approach (moot for this exact
chain once 64 lands, but H4 opener-placement still owns it); lone `flee`
execution while planted (once per match — watch if it reintroduces
wandering).

## Guide audit — rogue-priest-gladiator-guide.md vs implementation (2026-07-15)

Three-column ledger. Guide § references in parens. **Bracket note that
reshapes everything: bot-vs-bot at 60 means NO PvP trinkets on either
side (module has no trinket support) — the guide's entire trinket
economy (§3.3, checklist items, bait-window math) is MOOT for now.**
Also moot at 60: Mass Dispel, SW:D, Cloak of Shadows, Shadowfiend (§12).

### Column 1 — IMPLEMENTED (verify against guide, keep true)

- Sap opener + G2 team hold during setup (§4.2-4.3) ✓
- Cheap Shot/Garrote opener choice by target class (§4.2; castability
  still under investigation — finding 7/16 stall data)
- Blind doctrine: OPENER-only guard + DR-checked assignments (§5.5) ✓
- Breakable-CC discipline: ShouldHoldAttack, hold-attack action, focus
  veto, gouge-not-on-focus, kidney CP≥3 (§5.5, finding 8) ✓
- DR awareness: DrAllows via core GetDiminishing (§3.1-3.2) ✓ (guide
  confirms: CS and KS are SEPARATE DR groups — the 10s stun spine is
  legal; Blind+Scream share fear DR — one per window)
- Interrupt token rotation + humanized 100-900ms delay (§5.5 partial —
  missing juke tolerance/40-60% timing/school-lock awareness)
- Healer posture machine + pillar doctrine (§4.1, §6, §8.1) ✓ —
  batches 3-7: plant rules, turret, ward-first, threat=targeting,
  full-circle dance, face-locked retreat
- Priest never leads / no combat before opener (§4.1, §4.3) ✓
- Kill-window phase + boost sync + healers-answerable gate (§7 partial)
- Execute override ≤35% (§7.1 outcome), focus quality score G1 (§1)
- Wound MH / Crippling OH (§2 — mind-numbing situational swap missing)
- Psychic Scream peel exists (§6.6 — missing: stacked-2-man rule,
  Tremor/Zerker/Ward awareness, offensive scream-window use)
- Drinking on RESET + OOM (§9.2 — deliberate vanish-drink phases missing)
- Restealth between engagements (§5.2 partial)

### Column 2 — QUEUED (already booked, guide confirms priority)

- Fear-window productive idle (finding 9 ← §6.4 "any free global is a
  Mana Burn global" names WHAT to do in it)
- Safe-idle contribution: wand/smite, offensive scream, self top-up
  (finding 23 half 2 ← §6.4, §9.1 "neutral phases have jobs")
- Opener placement choreography (← §4.2-4.3 gives the full script:
  sap healer → open DPS → priest spends sap window offensively)
- G8 unreachable-focus filler (← §9.1 neutral-phase jobs)
- Chase-intercept (← §5.4 Shadowstep is the real answer)
- Healer cast-on-move (← §6.5 instants-while-moving rule)

### Column 3 — MISSING (new work, guide-sourced)

Rogue (mostly = "Subtlety kit doesn't exist", audit headline):
- M1. Shadow Dance / Premeditation / Shadowstep / Preparation /
  Hemorrhage — the entire sub kit (§2, §5.3-5.4). Dance = declared
  window (brain event coupling).
- M2. Energy pooling doctrine: pool 80+ before windows, spend floor
  ~40 outside, never open <70 (§5.1, §7.2.4).
- M3. Vanish triple-use doctrine (§5.2): defensive purge / offensive
  re-opener (vanish→sap fresh DR) / drink enabler.
- M4. Kick discipline v2 (§5.5): never first-cast, 40-60% timing,
  school-lock pairing (kick→shield-weave→gouge moment).
- M5. Blind cleanliness gate: aura-scan for periodic damage on the
  intended target (§5.5, §7.4 "Blind target is radioactive").
- M6. Dismantle wiring (§5.5): budgeted vs enemy melee windows.
- M7. Totem/pet cleanup in dead globals (§8.4, §10.6).
- M8. Eviscerate discipline: CP are for Kidney first (§5.1).

Priest:
- M9. Mana Burn wiring (§6.4) — the comp's SECOND WIN CONDITION and
  the single biggest missing priest item; idle-globals rule + don't
  burn druids/while rogue bleeds; PI-on-self accelerant.
- M10. Offensive Dispel Magic purge list (§6.2): enemy shields, HoTs
  on K during windows, Fear Ward pre-Scream-window; dispels outrank
  damage inside windows.
- M11. Defensive dispel priority (§6.3): instant on poly/fear/trap/
  nova on the ROGUE; UA caution.
- M12. Shield-into-damage economy (§6.1): Rapture-aware shielding of
  the targeted member, not on-cooldown; ~70-80% banking, no overheal.
- M13. Fake casting (§6.5): cancel at 40-70% vs live interrupts —
  works vs bot kickers too (they react to cast events); track enemy
  interrupt CDs in the ledger.
- M14. Scream-window offense (§6.6, §7.3 plan A): run-in from cover,
  scream the healer, walk back — costs zero rogue CDs, DEFAULT plan.
- M15. PS pre-emption on legible enemy windows + PI usage (§6.7);
  Fear Ward maintenance vs fear comps.

Team/brain:
- M16. §7.2 pre-window checklist formalization (minus trinkets):
  K's escapes down/strippable, H answerable on per-group DR
  freshness, rogue resourced (energy/CDs), priest safe, K ≤85% hp.
  "The single most bot-translatable thing in the doc."
- M17. §7.3 one-healer-answer-per-window planner: choose Scream /
  Blind / cross-Kidney / skip up front; never two (fear DR).
- M18. §7.5 window exit: hard stop at t≈10s, bank survivors, log
  enemy spends into the next window's checklist.
- M19. Opener inversions (§4.2, §10): double-DPS = no sap wait +
  Blind-the-other-DPS window; druids = never sap; mirror = stealth
  war + dots-on-their-rogue exception (§10.1).
- M20. 2v3 shape (§10.8): sap the third seat (per-victim DR = three
  independent full-timer CCs), kill squishiest DPS, pillar always.
- M21. Vanish-manufactured drink phases (§9.2).

### H2 implementation plan (consolidated 2026-07-15 — findings 26/29/31 + prediction + planner)

One engine, five consumers. Privileged reads sanctioned (doctrine
update: outrageous first, dumben later).

**Core: the intake/TTK engine (new section in ArenaBrain.cpp)**
- `PredictIncomingDps(player, team)` = Σ committed attackers
  (GetVictim/GetTarget == player) × class/spec baseline DPS
  + casts-in-progress targeting player resolving in horizon
  (Unit::GetCurrentSpell(CURRENT_GENERIC_SPELL) → real spell damage —
  privileged) + active dot ticks; × burst-variance factor when the
  ledger shows unspent offensive CDs on the attackers.
- `TimeToDie(player)` = effectiveHP ÷ max(predicted, trailing-4s) —
  trailing recentDamagePct becomes calibration floor, not the model.
- `TimeToKill(enemy)` = effectiveHP(maxHP × armor-tier vs OUR damage
  profile) ÷ our committed dps + defensive-kit tax from the ledger
  (§8.4 outs: unspent bubble/block/barkskin adds its duration) + OOM
  up-weight (mana <15% → near-execute rank).

**Consumers:**
1. UpdateFocus quality v2 = TTK (replaces the G1 bucket; keeps
   execute override as the floor).
2. KILL_WINDOW go/no-go = §7.2 checklist minus trinkets: focus TTK
   short + escapes strippable/spent (ledger) + healer answerable on
   per-group DR freshness (core GetDiminishing) + rogue resourced
   (energy ≥70, Dance/CS/KS ready) + priest TTD long + K ≤85% or
   clothie.
3. **Healer-answer planner** (brain field `windowPlan`): chosen ONCE
   at window open — SCREAM (default, §7.3 plan A) / BLIND / CROSS_KIDNEY
   / NONE(handled). Consumed by: UpdateCcAssignments (blind fires
   ONLY from a plan — replaces the finding-28 interim guard),
   H3's scream trigger, kidney targeting. Window exit at t≈10s or
   focus dead: plan cleared, spends logged to ledger (§7.5).
4. UpdateDefend/PS gating = TTD thresholds (defendFlag when
   TTD(member) < ~6s; PS pre-empt when TTD collapse is ledger-legible)
   — kills finding 29 properly.
5. PartyMemberToHeal arena triage = order by TTD, not HP% (the 90%
   teammate eating a train outranks the ignored 60% one).

Escalations parked: transit-exposure scoring (if finding-31 rules
don't fully hold), gouge-to-disengage (needs the retreat decision
state), difficulty tiers = prediction fidelity + reaction latency.

### Class pass H — ordered worklist (guide-weighted)

Order optimizes for the 2v3 bar: kill conversion first (windows
currently fizzle on damage), then priest offense (second win
condition), then economy/polish.

1. **H1 = M1+M2**: the sub kit + energy pooling. Dance-as-window is
   the kill conversion multiplier everything else waits on. (First:
   verify bot rogue talents actually take Dance at 60 — AiFactory
   currently maps sub onto the assassination strategy.)
2. **H2 = M16+M17+M18**: window formalization in the brain (checklist
   gate, one healer answer, hard exit). Extends existing KILL_WINDOW.
3. **H3 = M14+M9**: priest offense — scream-window (plan A default)
   and Mana Burn. Folds in queued findings 9/23-half-2 (idle globals).
4. **H4 = opener script v2**: M19 inversions + queued opener
   placement + M3 vanish re-opener; absorbs the cheap-shot
   investigation.
5. **H5 = M10+M11+M12**: dispel queues + shield economy.
6. **H6 = polish**: M4 kick v2, M5 blind gate, M6-M8, M13 fake cast,
   M15 PS pre-empt, M20 2v3 shape, M21 drink phases.

## H1 — implemented 2026-07-15 afternoon (pending rebuild)

Feasibility confirmed first: the level-60 premade sub build
(`PremadeSpecLink.4.2.60`) is 51 points deep sub — Dance, Premed,
Shadowstep, Prep are all ON the bots already; nothing pressed them.
Sub bots run the "melee" strategy (AiFactory maps the sub tab there).

As built (v1 — arena kill-conversion core, PvE Dance deferred):
- **`PlayerbotAI::IsStealthCapable(player)`** = stealth aura OR Shadow
  Dance (51713). Swapped into: InStealthTrigger/NoStealthTrigger
  (custom IsActive), CheckStealthAction (Execute + isUseful),
  ArenaStealthOpenerTrigger/Action. Deliberately NOT in: AttackAction
  white-hit gate, poison blocks, BoostTrigger stealth-hold (autos and
  boosts should keep running during Dance; cold blood inside Dance is
  correct). Net effect: **Dance re-activates the entire opener kit
  mid-fight** — stealthed strategy stacks on, the arena opener action
  delivers a second Cheap Shot on its own fresh DR group (§7.1's
  mid-fight opening stun).
- **New actions + triggers** (registered in RogueAiObjectContext):
  - `shadow dance` (CastBuffSpellAction): trigger = arena +
    `InBurstWindow` + player target ≤10y + **energy ≥60 (pooling
    gate)** + not real-stealthed. Wired into both "melee" and "dps"
    combat strategies at HIGH+5 (inert for non-sub: spell unknown).
  - `premeditation`: stealth-capable + CP≤3 + target <28y; stealthed
    strategy at HIGH+2.5 (below sap, above the opener actions).
  - `shadowstep`: target 10-25y gap-closer; stealthed strategy
    HIGH+1.5 + both combat strategies (doubles as chase tool — the
    queued chase-intercept item gets its real answer for free).
- **Window coupling**: "shadow dance" added to BOOST_SPELLS (brain
  window-readiness now WAITS for Dance — Dance IS the window, §5.3)
  and to BOOST_ACTION_NAMES (boost-hold multiplier double-locks it
  outside windows).
- Deferred to H1.5/H6: full spend-governor (suppress builders while
  pooling), Preparation logic (reset after defensive dump), Vanish
  triple-use doctrine, PvE Dance usage, Hemorrhage-vs-SS builder
  choice (sub bots currently build with the generic rotation).

Validation watch (next build): Dance fires only inside declared
windows with energy pooled; cheap shot lands from Dance mid-fight
(the opener-stall diagnostics will log if not); premed pre-loads CP
before saps/openers; shadowstep closes chases; window cadence slows
to Dance's 60s rhythm (that's correct, guide §7.5).

## Workstream H — the class pass (rogue + priest to 2v3)

### H-R: Subtlety Rogue

1. **Make Subtlety real.** New actions/triggers: Premeditation (pre-opener
   while stealthed), Shadowstep (gap-close in stealth for sap/opener AND
   in-combat mobility), Shadow Dance (burst window — gate on
   `InBurstWindow`), Preparation (reset after defensive dump — vanish/
   sprint/evasion spent + still in danger). Either a `"sub"` combat
   strategy or arena-gated additions to the stealthed/melee strategies;
   decide when wiring (spec check `GetPlayerSpecTab == ROGUE_TAB_SUBTLETY`).
2. **Deliberate CC use**: wire Gouge (peel/heal-window while target-facing),
   Kidney Shot as a scheduled stun (kill window / healer lockdown, DR-aware
   via `DrAllows`), Blind per G4 plan objects (swap-blind the healer,
   trinket-reaction rules from the catalogue).
3. **Opener quality**: with G2 holding the team, the rogue's stealthed
   strategy gets the full chain: Premeditation → Shadowstep → Sap the
   plan's sap target → re-approach → Cheap Shot/Garrote the kill target
   (Garrote on casters for the silence-ish pressure, Cheap Shot otherwise).
4. **Poisons** = G5.
5. Defensive polish: Cloak of Shadows timing vs caster burst (currently
   critical-health only), vanish-as-restealth to re-open when G2's plan
   asks for it.

### H-P: Discipline Priest

1. **Wire the unwired**: Mass Dispel (strip bubbles/blocks when available —
   also the G1 kit-tax interplay), offensive Dispel Magic priorities in
   arena (enemy HoTs/shields), Silence if specced, Mana Burn only under an
   ATTRITION_MANA win-con.
2. **Proactive Pain Suppression** via brain: `ShouldDefend`/defendFlags
   already predict incoming burst — wire `pain suppression on party` to the
   brain's defend read instead of waiting for critical health, and announce
   it (G4).
3. **Pre-shielding the focus ward**: when the brain says the enemy kill
   window is opening on member X (defendFlags), PW:S + renew X *before*
   the damage, not after. Needs one small accessor or reuse `ShouldDefend`
   for the protectee.
4. **Cast-on-the-move discipline** (from the F skirmishes): while
   repositioning, restrict to instants (PW:S, Renew, Prayer of Mending);
   when safe, plant and turret Penance/Greater Heal. Brain assist: new
   accessor `IsSafeToTurret(bot)` = posture COVERED && !HUNTED && no
   defendFlag on self. Class layer keys cast-time heal priorities off it.
5. Disc-specific flavor over the generic "heal" strategy where it matters
   (shield-weaving discipline, keeping Weakened Soul efficiency) — assess
   after 1-4; the generic bucket system may be good enough once positioning
   and proactive shields are in.

### H-P toolkit pass (Mike, 2026-07-15 — "a disc should be able to solo a prot warrior")

Booked after the 2.7k-healing loss; batch 19's heal-tank hold is the
posture half ("I can outheal this and moving would cause me more
problems — I'll just be efficient while the rogue does some work"); this
list is the kit half. Never seen used / unwired:

- **Holy Nova** — instant AoE heal+damage, castable on the move: THE
  heal-tank filler (tops both her and a nearby rogue) and bonus damage on
  an adjacent kill target. Guard: its damage half breaks nearby team CC —
  must respect the breakable-CC discipline (skip when sap/blind/trap
  within radius).
- **Devouring Plague** — free-ish pressure + self-heal per tick; ideal on
  the melee she's heal-tanking (feeds no rage, unlike hard casts inviting
  peels — instant, fire and forget).
- **Prayer of Healing** — both members dented and planted → one cast
  heals the pair.
- **Mind Blast weave** — only inside sanctioned offense (last-enemy,
  scream window); exists but starved historically.
- **Fear Ward** — PREDICTIVE: pre-cast when enemy fear kit is live
  (warrior team = rage/fear classes, enemy priest/lock); pairs with the
  enemy-cooldown ledger.
- **Inner Focus** — bind to the next big heal (Greater Heal/Prayer of
  Healing) when mana matters, not random.
- **Mana Burn** — already wired (arena mana burn trigger); Mike confirms
  fine at 60 (no resilience = anyone can die; unimproved cast is enough).
- **Reflective Shield** — DONE 2026-07-15: disc pvp 60 premade spec had
  Imp Mana Burn 2 / Reflective Shield 0; conf string flipped
  (playerbots.conf PremadeSpecLink.5.3.60). Needs a respec/factory refresh
  on existing bots to take effect.
- **Scream/fear vs Berserker Rage readiness** — planner should read
  enemy warrior's rage cooldown before spending fear-DR on him (10s
  buff: opener is the wrong time to bait it).
- **Interrupt-aware casting** (Mike 2026-07-15: "is the priest baiting
  or working out when is best to get kicked?" — answer today: neither,
  no such logic exists; interrupt smarts are offense-only). Privileged
  ledger of enemy interrupt cooldowns (wind shear 6s, kick/pummel 10s,
  counterspell 24s...): interrupts READY + owner in range/LoS -> prefer
  instants (shield/renew/PoM) and the shortest cast that does the job;
  interrupts DOWN -> free window, Greater Heal/Prayer of Healing land
  safely. Stretch goal: true fake-cast (start Greater Heal, stopcast at
  ~0.5s when a ready-kick enemy is watching) to burn their interrupt on
  nothing. Especially valuable vs shaman (6s Wind Shear cycle) and the
  6s holy lockout a landed kick costs her.
  **School-splitting** (mined from Romain-P/Ewt-Scripts disc routine):
  order offense holy-first (Holy Fire -> Smite), keep Mind Blast as the
  post-lockout fallback — a holy kick never blanks her; same idea for
  heals once locked (shadow lockout ≠ heal lockout, keep casting).

### H-P slice 1 — SHIPPED 2026-07-15 late evening (the moving kit)

From the convincing win on the full evening stack (log 16:43-16:45):
sap discipline validated (11s setup -> cheap `code 0`), heal-tank hold
honest (every release reasoned), restealth re-opener chain live — but
STILL zero flash heals (144 casting-while-moving), this time
legitimately: the fight demanded mobility and her instant kit was
shield+renew. Slice 1 fills exactly that hole:

- `arena holy nova` trigger — fires ONLY while moving (planted, the
  cast-time ladder wins), needs mana ≥ 30% and a team member (her
  included) within 10y under 85% hp; hard-vetoed if any breakably-CC'd
  enemy is within 12y of her (the damage half must never break a sap —
  DoT/CC deconfliction, damage side, via
  HasBreakableByDamageCrowdControlAura). Node at LIGHT_HEAL+3.5, just
  under renew maintenance: the reposition rotation becomes shield ->
  renew -> nova instead of shield -> renew -> nothing.
- `arena devouring plague` trigger — instant, fire-and-forget pressure
  on the called target that heals her per tick and baits no peels (the
  sanctioned replacement for the finding-66 poking). Guards: mana ≥
  40%, target above 20% hp, no breakable CC on it, not attack-held, not
  already plagued. Node at LIGHT_HEAL+1.

Still queued in the toolkit: Prayer of Healing (planted, both dented),
predictive Fear Ward, Inner Focus binding, interrupt-aware casting with
the EWT school-split, and the Reflective Shield respec (conf shipped,
needs the respec).

### Finding 70 + nova fix — the questionable loss (2026-07-15 night)

Mike: "rogue took the hunter to 50% who was out of LoS of his healer,
then stopped attacking and ran across the map to tickle the healer while
the priest was left to die." Log: `plan kill the healer` pinned
`focus -> Beehula (initial pick)`; the enemy brain itself logged `DEFEND
Dromm (hp 50%, ttd 4.7s)` — a 4.7-second kill, unhealable — and our
focus never re-picked. Batch 18's focus sync then faithfully executed
the bad call (pre-18, sticky targets would have accidentally stayed on
the hunter). Meanwhile Beehula ran OUR heal-tank hold and out-healed the
tickle. Execution is now faithful, so call quality is the binding
constraint: finding 26 graduates.

**Fix — the snipe tier (UpdateFocus)**: a non-healer candidate with TTK
<= 8s (SNIPE_TTK_BUCKETS) whom no living enemy healer can answer (each
healer CC'd/controlled, OOM < 8%, beyond 40y, or out of LoS of him)
outranks EVERYTHING in the sort - snipe > execute > policy healer
preference > TTK quality. Swap condition gains the same term, so an
in-progress kill converts to a snipe the moment the healer's answer
drops (LoS cut, CC lands, mana dies).

**Holy nova was IMPOSSIBLE all match** (Mike: "not sure I noticed any
holy nova"): the stock action inherits "current target" — an enemy — and
a positive self-AoE checked against a hostile never casts. New
`arena holy nova` ACTION (self-targeted CastArenaHolyNovaAction) wired
to the slice-1 trigger. Also spotted in the same trace: PW:S on self
logged `target is immuned` = Weakened Soul (correct behavior, noted so
nobody chases it later).

### Findings 71-72 — the paladin tickle, round two (2026-07-15 night)

Same night, first match ON the snipe build, lost anyway. Mike: "rogue
went across map to attack a paladin healer (plate with bubble etc) and
left the priest to fight two dps, one of which was INSANELY squishy" —
plus "failed to sap or pull out a lvl 55 rogue at start."

**71 — healer preference must be TTK-sane**: focus went `Konmen
(initial pick)` (the paladin), who promptly ran OUR heal-tank hold at
ttd 26.6s. The snipe tier didn't fire (the squishy was stealthed at
pick time / the paladin could still answer), and the policy's healer
tier outranks quality UNCONDITIONALLY — a minutes-long kill preferred
over a seconds-long one (Mike: "ttk on a lvl 55 rogue would be a couple
of seconds vs an hpal being in the minutes"). Fix: `healerWorthIt` —
the healer tier only applies while the best healer's TTK is within
+10s (HEALER_KILL_TAX_BUCKETS) of the best non-healer's; beyond that
the sort flips to fast-kill mode until the gap closes (bubble burned,
OOM, armor shredded). Swap condition carries the same term. The one
good swap that match (`focus -> Zelis (better target)` at 52%) died
when Zelis vanished -> `previous target invalid` -> policy snapped back
to the paladin; with 71 the re-pick lands on the squishiest killable
instead.

**72 — stealth-hunt sap ("pull out the rogue")**: a stealthed enemy
never passed the CC candidate visibility filter, so the mirror rogue
set up in total peace. Privileged read per doctrine: during GATES/
OPENER with our own stealther cloaked, stealthed enemies are sap
candidates; the assignment is made on faith (CanCastSpell bypassed for
stealthed sap victims — it cannot pass until detection range), the
existing reach-melee machinery walks our rogue to his REAL position,
stealth detection flips at close range, and the sap lands or flushes
him. Consumption path verified privileged end-to-end (GetCcTarget ->
ObjectAccessor, no visibility filter).

### Finding 73 — the missing preset row (2026-07-15 night)

Shadow-priest loss forensics: Katalina actually took the sp to 33%/ttd
3.7s (the "stopped at 75%" stretch was two warriors training her —
blocked gouge, defensive blind — before the sp LoS'd out and focus
cleared). The real loss: the enemy 3-stack trained Priestie from the
gates (dead +35s) while OUR plan read `kill the healer` **against a
comp with no healer** — enemy `DPS_CASTER_MELEE` had NO row in
MATCHUP_PRESETS and fell through to the default HEALER_FIRST/
BURST_WINDOW, so the survive-their-burst doctrine never engaged. Fix:
explicit rows for every all-DPS enemy comp (DPS_CASTER_MELEE for both
our comps + UNKNOWN wildcards for DOUBLE_DPS_MELEE / DOUBLE_DPS_CASTER
/ CLEAVE), all SQUISHIEST_DPS + SURVIVE_THEN_PUNISH.

### Finding 74 — the ward rescue (Mike: "anything after our own healer has died really doesn't matter")

The correction that reframes the sp loss: the 33%-hp chase happened
AFTER Priestie died, i.e. in garbage time. During the 26 seconds that
decided the match — three DPS on the priest, DEFEND flags firing — the
rogue's total ward contribution was one blocked gouge: blind was
opener/window-gated (never a peel option), kidney was CP-gated while
her combo points sat on the FOCUS, and nothing ever moved her back
across the map. Two-part fix:

1. **Ward-blind**: `ArenaDefensiveBlindTrigger::FindVictim` gains a
   ward mode (after the existing self mode) — our healer at TTD < 5s
   with >= 2 committed attackers within 15y of her -> blind the
   healthiest non-focus, non-CC'd, DR-allowed attacker on her. Shared
   FindVictim means trigger and action both inherit it. There is no
   later game to hoard blind for.
2. **Ward-guard anchor** (UpdateDpsAnchors, after the cast juke, before
   focus positioning): healer TTD < 6s with >= 2 on her and a dps mate
   more than 15y away -> that mate's anchor IS the healer's position
   (2.5s TTL, logs `ward guard -> X`). Peels and the ward-blind fire on
   arrival instead of being range-checked from across the map.

### Finding 75 — zero windows vs 3 DPS (Mike: "did she use dance?")

No — team A opened ZERO kill windows that whole match, and Shadow Dance
plus every boost is window-gated (H1). The checklist requires OUR
healer's TTD >= 8s, and the 3-DPS rush kept Priestie at 4-6s from nine
seconds in — the gate never opened, so the rogue had no sanctioned
burst, only filler ("took the sp to 75%... then nothing much damage
wise"). The gate is correct for healer mirrors (bursting while your
healer dies trades a dps for a healer and loses the 1v2), but a
HEALER-LESS enemy has no heal-wall to time a window around: every
second our house isn't literally on fire IS the punish phase. Fix:
with no enemy healers the our-healer-TTD veto only applies below 4s
(WINDOW_HEALER_TTD_MIN_NOHEAL_SEC). Sequence vs DPS trains is now:
preset says survive-then-punish (73) -> ward rescue peels the train
(74) -> windows open the moment the priest stabilizes (75) -> dance.

### Findings 76-77 — the static prot cleave (2026-07-15 night)

(Match ran on the pre-73-75 build.) Mike: priest "wibbled into cleave
range of the two warriors for no reason and started taking constant
cleave damage... when it was fine where it was", rogue died to
healable damage. Log: 147 repositions, continuous pillar laps — but
also the first flash heals EVER recorded (8 + 7 penance) and holy nova
confirmed casting (the A-line logs under "holy nova"; earlier zero-count
was a grep artifact).

**77 — target is intent, not contact**: two STATIC prot warriors
cleaving the rogue with the priest merely TARGETED (their brain's
kill-the-healer call) flipped her HUNTED from 12y away — closeCommitted
and the hunter test counted GetTarget() at pile range. Now target-only
commitment counts at TARGET_INTENT_RANGE (8y, swing distance); actually
attacking her (GetVictim) keeps the full ranges. Static cleavers no
longer start the treadmill.

**76 — cleave-safe dance spots**: dance samples were scored purely on
ranged LoS, so the orbit path led straight THROUGH enemy melee bubbles.
Each spot now carries `cleaveSafe` (no enemy melee within 10y of it,
the active chaser exempt): required for the incumbent STAY, and sorted
immediately after adequacy — out of cleave reach beats every finer
positioning concern.

Also from this match: the opener failure was a MIRROR RACE — the enemy
rogue stealth-hunted Katalina right back (finding 72 runs on both
teams), landed their 3-boost window at +10s, and their brain even ran
windowPlan BLIND on Priestie. The stack is now symmetric warfare;
losses will increasingly be doctrine gaps, not execution gaps.

### Arena trace always-on + death cooldown audit (2026-07-15 night)

Katalina's tick trace silently died with a restart (group/master gate),
making "what cooldowns did she have left when she died" unanswerable.
Two forensic features:

1. **Arena bots always trace** — the tick trace and every spell-fail
   detail line bypass `LogInGroupOnly` for any bot inside an arena (19
   gate sites). Enemy bots trace too; volume is bounded and the log
   rotates per restart.
2. **Death cooldown audit** (Mike's reframe: "audit what cooldowns are
   AVAILABLE when a member of our team dies") — RefreshRoster turns an
   alive->dead transition into an event and dumps `COOLDOWN AUDIT
   [X died]` for EVERY playerbot on the team (the deceased included):
   per-class majors (rogue prep/vanish/evasion/blind/sprint/dismantle/
   dance/step/cold blood/kidney/gouge/kick; priest scream/PS/PI/inner
   focus/fear ward/desperate prayer/shadowfiend; EMFH for all) marked
   READY or seconds-remaining. `prep READY` on a death line is the
   crime report the prep-burn handler will answer.

Arena 7 partial answer via the enemy's own observation ledger: blind
spent at +11s, evasion +18s, vanish ~+74s — and Preparation was NEVER
pressed with its whole payload down, while Shadow Dance stayed
window-locked (zero windows on the pre-75 build).

### Booked: rogue ability-burn before Preparation (Mike, same night)

Before pressing Prep, spend everything Prep resets — Vanish, Sprint,
Evasion, Shadowstep, Cold Blood (+ glyphed extras where present) — so
the reset buys a full second kit, not a refund on nothing. Slots into
the H-R kit pass alongside shiv/poisons.

### Reference material (survey 2026-07-15, Mike's "find open routines" ask)

- **Romain-P/Ewt-Scripts** (github) — 3.3.5a arena Lua, includes a REAL
  disc priest arena routine. 60-viable steals: PW:S never into Weakened
  Soul; Renew only AFTER the shield; PoM at <80%; dispel-magic guard vs
  Unstable Affliction (dispel-punish); holy-first school splitting
  (above). Level-locked (ignore at 60, revisit for TBC phase-up): SW:D
  self-break at 90% of an incoming poly cast, Mass Dispel vs
  bubble/block, Binding Heal. Their stealth-spot/auto-focus/real-target
  tools are client-side shadows of reads we already do better.
- **trickerer/Trinity-Bots (NPCBots)** — C++, AC-compatible, all-class
  kits; PvE-slanted but the best open reference for per-class ability
  gating when class passes go beyond rogue/priest.
- **Upstream liyunfan1223/mod-playerbots** — periodic class-strategy
  diffs = cheapest rotation-fix inheritance.
- Dead ends: PQR 3.3.5 dumps (PvE), HonorBuddy CCs (WoD-era, closed),
  wRobot fight classes (weak XML logic).

### Brain accessors to add for H (pattern: GetPeelTarget/ShouldDefend)

- `IsSafeToTurret(Player*)` — healer turret read (H-P4).
- Opener plan state read for G2/H-R3 (who saps whom, hold-or-engage).
- Defensive-call read/announce for G4/H-P2 (who's eating the burst).

### Validation protocol (the 2v3)

- Skirmish on Nagrand (rotation already pinned): Mike queues with the
  rogue+priest bots, then plays passive/stays at the gate (or dies early
  deliberately) so the bots effectively fight 2v3; alternatively spectate
  via maptool-style freeze on his own input. Success = the pair wins
  through cover play, saps, swaps, and proactive shields — repeatedly, not
  once. Losses reviewed via `.playerbots debug arena` dump + callouts (G4
  makes the plan legible from chat).

## Suggested execution order

1. **G5 poisons** — small, self-contained, immediately visible in the next
   skirmish (no more sap-breaking Deadly ticks).
2. **G1 kill-target quality** — small, pure brain change.
3. **G2 opener discipline** — unlocks sap play; validate G1+G2+G5 in one
   skirmish (watch: correct first target, sap lands, wound debuff on their
   healer's patient).
4. **G3 retreat + G4 callouts** — one build, validate together.
5. **H-R then H-P** (or interleaved per skirmish findings), 2v3 attempts
   begin once H-R3 + H-P2/3 are in.

## Batch 20 (2026-07-15 evening) — the "rooted rogue / scared priest / checked-out Katalina" match (a WIN, 218s)

Source: Arena 3 18:16-18:20 UTC, first match on the trace+audit build.
Mike's sightings all confirmed in the trace; six findings, one batch.

- **Finding 78 — cooldown audit polish.** First live audit lines were
  EMPTY: AUDIT_SPELLS only had rogue/priest rows, so hunter/druid/pally
  teams printed bare colons; dead-already Hak was re-audited (and
  mislabeled "the deceased") when Vislina died. Fix: per-class majors
  for ALL classes, mates dead before this death are skipped, deceased
  tag only for the fresh corpse, empty report prints "(no audited
  majors known)". LogCooldownAudit now takes the justDied Player*.
- **Finding 79 — ArenaTactics LoS-chase is DPS-only now.** The
  "Repositioning to exit the LoS target!" block in ArenaTactics::Execute
  interrupts casts and marches the bot AT its victim whenever LoS
  breaks. For the healer that meant: cancel heals, orbit the pillar
  after the paladin, all match ("scared shitless" endgame; older
  "back into hunter LoS" sightings too — this block was the culprit).
  Skipped for arena healers and for anyone under ShouldHoldAttack.
- **Finding 80 — the disengage was a statue party.** Trace: during the
  12s stalemate disengage, `dps assist` (rel 50) pushed and FAILED 54
  times (Attack vetoed at Execute time) and set facing/behind (37) ate
  the rest — the hide-spot move at 29 ran twice. Katalina stood beside
  the druid holding attacks; combat never dropped; disengage expired.
  Fixes: dps assist + attack enemy player go USELESS up front on held
  targets; set facing/set behind skip held targets; the hide anchor
  forces separation (already at the hide spot with an enemy <15y →
  march to the cover farthest from them); and a stuck-cancel — enemy
  still inside 8y of any mate 5s into the disengage = "cancelled -
  they stuck to us", go back to fighting (the druid poked under the
  15% chase-cancel bar forever).
- **Finding 81 — DRINKING never actually drank.** Endgame vs the lone
  hpal: mana <15% disarmed the last-enemy all-in (by design), but the
  WAND (default shoot, no hold wiring) re-flagged combat every swing,
  renew/nova top-ups re-pinged it, drink was IMPOSSIBLE in combat every
  tick, and the DRINKING anchor recomputed every Think as enemies
  circled — the scared-orbit. Protocol now: ShouldHoldAttack true for a
  DRINKING arena healer + a NEW CastShootAction::isUseful hold gate
  (the wand had no hold wiring anywhere - it was the leak), new
  ShouldHoldHeal holds top-up heals (target <60% hp still heals, via
  HealPartyMemberAction + arena renew + arena holy nova), the drink
  spot is STICKY while it still breaks LoS to the threat, and
  ShouldDrink runs to 80% (was 25%) matching the posture hysteresis —
  she hides, drops combat, sits, drinks to 80, rejoins via last-enemy.
- **Finding 82 — dispel priority.** Katalina rooted at range; trigger
  fired at 55 but the stock party value dispelled self Faerie-Fire
  noise and even evaluated the spectating master (Nethanial ×12 in
  CanCastSpell fails). New FindArenaDispelTarget: arena roster only,
  magic auras carrying CC mechanics (root/fear/poly/silence/...) rank
  first, DPS before self; shared by ArenaCleanseTrigger and the new
  "arena dispel" action the 55-node now fires (was "dispel magic on
  party").
- **Finding 83 — doorway pin.** huntEnemy's healer branch ran
  `threatened -> return false` BEFORE the finding-34 opener-anchor
  walk: enemies rushing her at gate-open froze her IN the doorway —
  the exact recurring "stuck on the door" sighting. The opener-anchor
  walk now runs first (walking to cover IS the escape), and a
  merely-scratched mate no longer cancels it (!hurtMate →
  !hurtMateCastable).

Watch next round: COOLDOWN AUDIT lines with real content on both
teams; no priest pillar-orbit vs a lone healer (sticky drink spot +
sit + rejoin at 80%); disengage either separates or cancels with
"they stuck to us"; roots on the rogue dispelled promptly; healer
walks off the door at gates even when rushed.

### Findings 84-86 (same evening) — the abandoned sap vs the warrior rush

Mike: "could have sapped the palli and cheaped a warrior but just let
them run across the map." Arena 5 (WIN, 186s, vs 2×warrior+ret): the
plan WAS sap-the-palli — "Katalina assigned sap on Sorarm" at +2s. It
died to a timing race: the cleave charged, anyCombat flipped at +3s,
OPENER collapsed and the hold released, and on the very next tick
`dps assist` (50) OK'd over the still-pushing sap (40) — she engaged
the focus warrior instead. Every later sap attempt failed code 94
(target affecting combat) because Sorarm had connected by then; the
dead assignment then pushed sap-at-40 for the rest of the match.
(Audit lines verified working this match: full warrior/paladin
majors on all three death reports.)

- **84 — OPENER survives the rush**: the OPENER→NEUTRAL transition no
  longer fires on anyCombat alone while the opener hold is up AND a
  sap assignment is still legal (caster stealthed + out of combat,
  victim alive + out of combat). The sap play outlives first contact;
  the hold timer still caps it.
- **85 — dead sap prune**: assignments whose victim is combat-flagged
  are pruned (sap is impossible there, permanently in practice).
- **86 — the sap IS the engage**: new ArenaBrainMgr::HasPendingSap
  (stealthed, unengaged, live sap on an open victim) gates dps assist
  and attack enemy player USELESS so the engage can't hijack the tick
  from the sap chain.

Watch: vs rush comps, rogue stays cloaked through first contact, saps
the assigned victim mid-rush, THEN opens on a warrior.

### Batch 21 / findings 87-89 (2026-07-15 late) — the sad stealth walk (LOSS, 111s, vs 2×warrior+enh cleave)

Mike: "another failed opener and a sad stealth walk from the middle of
the map back to the priest pillar... the priest keeps hanging about
just in LOS at the edge of the pillar." First loss with the audit live
and it wrote the indictment itself: Priestie died at +24s with PI /
Inner Focus / Fear Ward READY, and Katalina's line at that moment read
prep/vanish/evasion/blind/dance ALL READY. Trace: sap assigned on the
shaman at +1s, she chased him toward mid ("target is out of sight
distance" x5, then 36 straight sap-FAILED/no-actions-executed ticks
with no movement wired), hold expired at +9s, the cleave rushed past
her, and she stealth-walked back at 70% speed — out of combat, which
also locked out ward-blind (`!IsInCombat` gate in FindVictim) — 
arriving just after the priest died.

- **87 — sap intercept discipline**: a pending sap owns the stealther's
  routing in huntEnemy, and it means INTERCEPT, not chase: victim still
  >45y from our healer → hold a point 18y from the healer toward him
  and let him walk into the sap; victim close → route to HIM (not
  "nearest enemy").
- **88 — healer hide depth**: healer hide anchors (COVERED, DRINKING
  recompute, opener park) now sit COVER_MARGIN+4y deep behind cover
  instead of hugging the LoS edge. Edge parking hands warriors a
  ranged Charge the moment they round the corner; 2y deeper and LoS
  only opens inside Charge's 8y minimum — they walk the whole way.
- **89 — ward rescue urgency**: healer TTD<6 + ≥2 on her + we're >15y
  away → drop stealth, cast sprint, run straight at her (huntEnemy,
  out-of-combat path — exactly the sad-walk hole). Ward-blind's
  FindVictim also loses its IsInCombat gate so the ward mode arms the
  moment she's back in range.

Watch: rogue waits at the intercept and saps the arriving victim; no
more cross-map sap chases; healer parked deep enough that warriors
walk around; on a healer train the rogue UNSTEALTHS and sprints back,
and blind actually leaves READY on the audit line.

### Finding 90 (same night) — "did she step to engage?" No. Never.

Trace sweep of the loss: ZERO shadowstep executions the whole match
(the audit's "shadowstep 5s" at Priestie's death is a stale/odd CD
read — no cast exists in the trace). Structural: the generic step
trigger is stealth-suppressed in arena (67/69, opener macro owns it)
and the opener macro only steps inside 25y of its opener target — so
on the entire stealth-walk back, step was unreachable by ANY path.

- New `ArenaBrainMgr::GetWardRescueTarget` (dying ward's nearest
  attacker when ≥2 pile on and TTD<6) shared by the rescue paths.
- The finding-89 rescue now: drop stealth → **shadowstep onto the
  train** if ≤25y → else sprint+run. Teleport beats sprint by the
  width of the map.
- Generic ShadowstepTrigger: while a rescue target exists, only a step
  onto THAT target is allowed — never at a stale mid-map focus.

### Batch 22 / findings 90rev2 + 91 + 92 (2026-07-15 night) — "if you're in range to step you can step a CS" + the greedy opener + the wall death

Mike, on the rescue step: "why on earth would you [unstealth first]?
If you're in range to step you can step a CS." And on openers at
large: "we have a 50ms logic cycle and we can't work out if it's
possible to sap anything in range... just logged on to the rogue and
seen it has the 10y sap range, it's mad how often it's not landing
that." Plus another healer death "on that same bit of wall she loves
running to, always when there's a hunter on her" — trace: 20+ HUNTED
anchor re-picks in 20s vs 3 attackers, died 24y from her latest
anchor, i.e. she lived and died mid-transit.

- **90 rev 2 — rescue macro**: stealth is ammo, not drag. The rescue
  step no longer unstealths first: shadowstep onto the train and cheap
  shot in the SAME execution (the finding-69 macro pattern applied to
  defense). Unstealth only on the no-step run branch.
- **91 — the greedy opener (reflex layer)**: new trigger+action pair
  ("arena greedy opener", rel 44, mounted in StealthedRogueStrategy +
  RogueCcStrategy). While stealthed: ANY out-of-combat enemy inside
  10y that is DR-clean, not immune, not rage-proof, not the focus →
  sap it NOW, assignment or not (assigned victim > healers > nearest);
  else ANY enemy in melee reach without a hold → cheap shot (focus
  preferred). Sap wins ties (doesn't flag her; the cheap comes next
  tick). No plan required - if it walks past, it gets hit. Logged as
  "greedy opener <spell> at <name>".
- **92 — dance incumbency by POSITION**: the 12-point fan is anchored
  to the chaser's angle, so strafing attackers rotate the whole grid,
  the previous anchor lands between samples (>2.5y from all), and
  incumbency silently dies → re-pick storm → healer permanently in
  the open between "best spots". The committed spot is now scored
  directly (raycast the POINT) and keeps priority while it still
  works, wherever the fan rotates.

Watch: "greedy opener sap/cheap shot at X" lines in ArenaBrain.log;
rescue = step+CS landing together; HUNTED anchors holding steady under
multi-attacker pressure instead of the wall treadmill.

### Batch 23 / findings 93-95 (2026-07-15 late night) — opening position miles off the pillar + the melee jitter (first build39 match, Arena 4 loss as horde)

Greedy opener live on both build39 matches (correction - Mike caught
me conflating them: Vineve's cheap shot was the PREVIOUS match, Arena
3's 219s win): in Arena 4 itself, one greedy cheap shot CAST on
Mahooth at first contact + 2 blocked on Gail late. But Priestie (horde side this
time) opened in the open and died at +48s to a warrior — third match
running with PI/Inner Focus/Fear Ward READY on her death line.

- **93 — the cover chase**: pre-contact the "ward" is the SCOUTING
  STEALTHER, and ChooseHealerCover's serves-the-ward tier chased his
  walk: cover hopped p1→p0→p3 in six seconds, anchor parked 70y away
  in enemy territory, and the reposition MoveTo then FAILED 224 times
  (cross-map leg with the pillar-hug flag) - she stood statued in the
  open until charged. Fixes: (a) GATES/OPENER + not-in-combat = home
  pillar, full stop; (b) ChooseHealerCover never picks cover >50y from
  the healer while any closer cover exists; (c) reposition legs >25y
  drop the hug flag and run as plain paths.
- **94 — behind-hop dance**: bots insta-snap facing, so behind-chases
  spin forever (every hop turns the target, "behind" rotates, trigger
  re-fires - 153 set-behind executions in one match). Arena: one
  behind-hop per 2s window; if it didn't stick, hit from the front.
- **95 — facing churn**: 210 set-facing executions, each a tick +
  reactDelay stall. Arena: a target within 100 degrees of the nose
  (melee arc is 120, cast arc 180) needs no correction.

Watch: healer walks gate→home pillar and STAYS; no cross-map anchor
teleports; melee visibly calmer (few facing/behind lines); reposition
FAILED count near zero.

### Finding 96 (2026-07-15 night) — the doorway statue, actual root cause at last

First build40 match: priest stuck at the door again, jumped by three,
dead 24s after gates. Trace: `arena tactics - FAILED` ×275. The
finding-83 reorder was correct but the opener-anchor walk it protects
NEVER RAN to completion - both huntEnemy GetOpenerAnchor MoveTo sites
still carried the pillar-hug flag on the 25-35y open-ground leg from
the door, and hug pathing fails away from cover (the same failure as
the 224 reposition FAILs in finding 93 - third limb of the same
disease). Every doorway-stall sighting to date traces to this: the
walk was ordered every tick and failed every tick. Both sites now hug
only legs <25y; module-wide audit shows no other unconditional hug
calls remain.

Audit note: PI/Inner Focus/Fear Ward READY on the priest's death line
for the FOURTH consecutive match. Rogue kit usage improving (blind,
gouge, step all spent this match).

### MATCH REPLAY RECORDER (2026-07-15 night — promoted from FUTURE by Mike: "we need to do something about this pathing... are you recording the positioning and movements now?")

Until now: no. Every pathing diagnosis was inference from anchor
coordinates in ArenaBrain.log. Now: ArenaBrainMgr::Think samples the
whole arena at 4Hz into `LogsDir/ArenaReplay-<instance>-<epoch>.jsonl`
(one file per match, opened lazily at first Think, closed by RAII at
brain erase). Header line: map/instance/epoch. Sample line per 250ms:
`{"t":ms,"status":n,"p":[{n,tm,x,y,z,o,hp,mp,alive,move,stealth,cast,tgt},...]}`
— spectators excluded, casts include channels. ~250KB per 3-minute
match. Next: top-down path plots straight from the JSONL (SVG per
match) so pathing bugs are SEEN, not inferred; the interactive viewer
stays booked.

### Findings 97-98 (2026-07-15 late night, on the build41 round) — "it thinks the pillar is 2x as wide as it is" + shadowing the scout

Mike nailed the diagnosis in one sentence. Finding 88's
HEALER_HIDE_DEPTH pushed hide anchors RADIALLY: losRadius 6.25 +
margin 1.5 + depth 4.0 = 11.75y from pillar center = 7y off a 4.5y
wall, in the open, mirror-identical on both sides of the map (the
"same miles-off position"). Geometrically backwards: the LoS shadow
is deepest pressed AGAINST the wall - hugging tight IS the charge
denial; radial push-back widens the attacker's sight cone.

- **97**: HEALER_HIDE_DEPTH deleted; all healer hide anchors (COVERED,
  DRINKING, opener park) back to plain COVER_MARGIN - tight hug.
- **98**: the cross-map exposure walk: the G6 heal-range leash
  shadowed a full-hp STEALTHED scout through open mid pre-contact.
  Out of combat, a healer whose only out-of-range mates are healthy
  stealthers holds cover; the leash re-engages on damage/combat.
- Rogue peel full-lap-of-the-pillar sighting BOOKED, not coded blind:
  first replay file (recorder ships in build42+) gets plotted and the
  peel route fixed from actual paths.

## CHALLENGE SCIENCE (booked 2026-07-15 end of night — Mike, tomorrow's agenda)

Scenario drills with a single measurable objective both bots optimize
exclusively, e.g. "enemy is triple DPS: survive 5 minutes". At the
time limit with both alive: success callout, leave the match.

Design sketch: brain-level challenge directive (`.playerbots debug
arena challenge survive 300`) that overrides ChoosePlan - no kill
windows, no focus, SURVIVE posture only (rogue = pure peeler/evasion
tank, priest = efficiency triage + mana discipline); success handler
ends the run cleanly. Scoring from the replay recorder (survival time,
positioning) + death audits (cooldown spend) = repeatable before/after
benchmark per batch.

### Drill roster + repeat-until-pass loop (Mike, same night)

"Override the queue and pick the three bots causing us the most
trouble... keep repeating until they can survive a good variety of
comps." Full protocol for tomorrow:

1. `.playerbots debug arena drill <bot1> <bot2> <bot3> [survive <sec>]`
   - logs the three named bots on (PlayerbotMgr::AddPlayerBot exists),
   groups them, queues them 3v3 skirmish; while a drill is armed,
   other random bots are gated out of the 3v3 bracket so the match is
   guaranteed to be OUR pair vs THE chosen three.
2. Challenge directive (survive N) applied to our pair for the match;
   success = both alive at N → callout + clean leave.
3. REPEAT-UNTIL-PASS: same roster re-queued until the drill passes
   (bots re-queue automatically post-match; the drill flag persists
   until `.playerbots debug arena drill off` or a pass), then rotate
   the roster to the next problem comp. Pass/fail + survival time +
   audit + replay per attempt = the science.

Comp ladder to survive (initial): 2xWarrior+Enh cleave (the repeat
offender), Warrior+Hunter+X (hunter pressure), triple caster, RMP-ish
(rogue opener pressure), double-healer+DPS (attrition).

### Findings 99-100 (2026-07-15 late night — FIRST REPLAY-DRIVEN FORENSICS, ArenaReplay-3-1784150076)

The recorder earned its keep on match one. Mike: "priest refused to
leave the corner of the door... when did it fear?" The film: gates
t62, she loitered at the door corner 12s, then walked EAST along the
north wall into the arriving rush (never within 26y of home pillar),
2 melee on her at t78, 3 at t82, kite-train west, dead t95.

- Scream answer: she DID fear at ~t79 - right as the pile formed
  (audit: 10s remaining at death). It bought ~3s vs three fresh
  trinkets in the open; the position, not the button, was the loss.
- **99 — opening home lock outlives the opener**: the finding-93 lock
  ended with OPENER (13s after gates, when Katalina stepped in);
  serves-the-ward instantly re-picked the pillar NEXT TO KATALINA in
  the enemy half and the priest was jumped mid-transit on the open
  lane. New: brain.gatesOpenedMs; the healer's cover stays HOME until
  she has personally been in combat or 20s (OPENING_HOME_LOCK_MS)
  elapse. The fight comes to her; she does not go to it.
- **100 — scream trigger CD gate**: pushed at 42 every tick while on
  cooldown (IMPOSSIBLE wall during the busiest stretch). Trigger now
  checks HasSpellCooldown.

Log hygiene shipped same night: ArenaBrain.log + Playerbots.log both
truncate per restart now, Playerbots.log gained TIMESTAMPS (appender
flag), tonight's history in logs/archive-2026-07-15/ (note: files
moved while the server ran, so the last pre-restart match appended
into the archive copies).

## Batch 24 — the guard doctrine + the real 10s stun chain (2026-07-15 night, build45)

Mike's design brief: with the priest finally locked to her pillar (99),
the rogue no longer needs to wander — it should take a GUARD position
("not middle of nowhere") between our pillar and the enemy approach and
let the sap and cheap happen naturally as they arrive. Later, mounted
enemy teams raise the difficulty. And: "it needs to learn how to premed
for a proper CS+KS 10s of stun as I've not really seen it chain that
correctly at all."

DR fact verified in the core (SpellMgr.cpp): Cheap Shot is
DIMINISHING_OPENING_STUN, Kidney Shot resolves to
DIMINISHING_CONTROLLED_STUN — SEPARATE groups on 3.3.5. The full
4s + 6s = 10s chain is real; no diminishing between them.

- **101 — stealther guard post**: GetOpenerAnchor's DPS branch gains a
  stealth case: post = home pillar surface + 12y (GUARD_FORWARD) along
  the approach line to the enemy start, offset 5y (GUARD_FLANK)
  perpendicular so walkers cross the rogue's flank at sap range, not
  its frontal detection cone. huntEnemy: a stealthed, uncombated bot
  in GATES/OPENER with no enemy inside 20y HOLDS that post ("on
  station - let them come to us") instead of sweeping to the nearest
  scan hit or scouting to center. Pending-sap routing (87 intercept)
  still owns assigned saps; guard is the unassigned default. Auto-off
  for all-DPS own comps and re-openers (GetOpenerAnchor already
  returns false there).
- **102 — premed→CS→pool→KS chain**: root cause of "never seen it
  chain": there was NO kidney shot node in the normal rotation —
  kidney existed only in peel lists and window boost tables, so
  eviscerate ate the combo points every time. New pieces:
  - Premeditation prepended inside BOTH opener macros (stealth opener
    when in melee range; greedy opener before a cheap shot) — off-GCD,
    keeps stealth, 4 CP the moment the stun connects.
  - "arena kidney chain" trigger/action (ArenaCoordinationStrategy,
    node @58 in DpsRogueStrategy): fires in the last 1.5s of OUR cheap
    shot on the combo target with 4+ CP, kidney known/ready/DR-clean.
  - ArenaKidneyChainMultiplier: while the chain is set up, finishers
    (eviscerate/rupture/SnD/envenom/expose) are zeroed — the banked
    CPs ARE the kidney; builders zeroed only at 5 CP (a 4-CP builder
    upgrade to a 6s kidney stays legal).

Watch: rogue takes the forward post at gates and holds; sap/cheap
volume up; "kidney chain on X -> cast (cp 5, cs tail ...ms)" lines;
10s of stun on the opener victim.

## Batch 25 — findings 103-105 from the FIRST 2v3 WIN vs triple DPS (2026-07-15 night, build46)

Arena 3, 21:30-21:32 UTC, 124s, WON vs warlock + double rogue
(Corianna dead :21, Amarisca :35). Mike: "better and close!" - his
three sightings all confirmed in the log:

- **103 — sap tag (deny the restealth)**: Katalina's sap landed on
  Uraeth at 21:31:51 (premed :50 → sap :51); ten seconds later his
  next log line is a stealth-opener stall ON PRIESTIE at 21:32:03 -
  free restealth, and he spent the whole match re-opening on her.
  Fix: ArenaBrainMgr::GetSapTagTarget (enemy ROGUE, out of combat,
  sap-mechanic aura with ≤2s left, ≤30y+LoS) + priest "arena sap tag"
  trigger/action @53 (SW:P; below arena dispel 55). The dot costs ~1s
  of already-spent control and keeps him visible. Mike's alternative
  (rogue sprint+blind chain) deliberately not coded - blind's fear-DR
  slot is too precious for a default; belongs to the CC-chain work.
- **104 — prep burn**: Katalina's full-match kit vs THREE dps: sprint,
  trinket, one defensive blind, EMFH, restealth, one step. Vanish /
  evasion / dance / PREP: never pressed. Old PreparationTrigger
  demanded evasion-spent + melee train (never true since evasion
  itself never fired). New: value branch = ≥2 of
  {vanish,evasion,sprint,cold blood} on CD mid-combat → press; 
  emergency branch = vanish-or-evasion down + (hp<60% or 2 melee in
  face) → press (the 87-ladder re-presses the refreshed button next
  tick). Original double-evasion read kept as fallback.
- **105 — fear-window triage**: scream at 21:32:29 (hp 29%, both
  rogues on her → both feared) and the window was spent alternating
  arena-reposition and jogging holy novas. ArenaRepositionAction
  ::isUseful: hurt (<75%) arena healer with EVERY enemy within
  32y+LoS locked down (IsBreakablyCcd || LOST_CONTROL) → plant;
  nova's MOVING-only trigger goes quiet and flash heal finally gets a
  stationary window. Free window also = nobody near at all. The
  1.5s-remaining floor in IsBreakablyCcd re-enables movement at the
  fear's tail automatically.

Booked for the CC-chain workstream (Mike): blind → dance-sap /
vanish-sap chains ("with double vanish + shadow dance the control it
has is unreal") - the offensive stealth-cooldown loops on top of the
102 kidney chain.

## Batch 26 — findings 106-107: the door bug's REAL root cause (2026-07-15 night, build47)

Second win of the night (170s vs priest + double warrior, enemy priest
first blood) but Mike: "got stuck on the door again allowing the
warriors to charge and the rogue not get as good of an initial peel
opener because they were already so far away after the sap."

Replay + action log, batches 24-25 live:

- **106 — the wand tag**: Priestie walked 11y from the door then FROZE
  at (4026,2962) — 26y off the pillar, in the open — from t64 to t74.
  At 22:00:41 (2s after gates): "dps assist - OK" then "shoot - OK".
  Her own targeting/wand flipped the engine to the combat nodeset (no
  more arena-tactics walk lines after :41), combat-flagged her — which
  killed the 99 home lock (!IsInCombat) — and a combat-flagged priest
  in the open doorway is a legal charge target. Both warriors connected
  t72-74. Fix, two halves:
  - brain.openingAttacked latch (set when the healer GAINS ATTACKERS,
    not when IsInCombat flips — her own wand/heals can't trip it); the
    99 home-lock condition now uses the latch, so combat-by-healing no
    longer unlocks the cover either.
  - ShouldHoldAttack: unattacked healer during the opening window
    (GATES/OPENER or within OPENING_HOME_LOCK_MS of gates) holds ALL
    attacks — gates dps assist targeting, the wand (CastShootAction
    checks ShouldHoldAttack), AttackAction and MeleeAction. Heals
    untouched. Releases the moment anyone actually attacks her.
- **107 — step onto a runner**: the guard doctrine WORKED (Katalina
  held the intercept line and sapped Vineve at t71 as the trio passed,
  13y out — no cross-map wander). But she then spent shadowstep as a
  gap-closer onto Bilden mid-charge: the teleport landed, the same-tick
  cheap was already out of reach (dist 5.5 post-step), and she jogged
  6s at walk speed behind him ("behind true, dist 9.7") with sprint
  never pressed. Fix: in the opener macro, target out of melee + moving
  + facing away (= running) + sprint castable → sprint (stealth-safe),
  opener fires on the catch. Logged "opener sprint chase".

Watch: healer silent (no shoot lines) until attacked in the opening;
walk completes to the pillar every match; "opener sprint chase" when a
step target keeps running.

## Batch 27 — findings 108-110 from the 292s attrition loss (2026-07-15 night, build48)

Loss vs HEALER_DOUBLE_DPS (warrior + mage + priest), 292s. Mike: "how
long did the priest sit on fear at the end? felt like the warrior was
just tunneling our rogue on the spot for a very very long time. what
cooldowns were up by our rogue's death?"

Answers from the log:
- Scream sat READY for ~90 SECONDS (casts 22:23:57 → 22:25:57; CD is
  ~30s) — spanning the entire 22s tunnel-down of Katalina, first cast
  13s AFTER she died (self-defense trigger finally fired when the
  warrior came to HER). Finding 43 made arena scream peel-or-plan
  only, and no path existed for "mate is dying, walk over and fear
  the train".
- Katalina's death audit: shadowstep/kidney/gouge READY; prep 194s =
  PRESSED (finding 104 prep-burn VALIDATED live), vanish/evasion/
  blind/sprint/dance/dismantle all spent. Not a hoarding death: she
  face-traded sinister strikes for 22s at TTD 3-6s (priest OOM-
  drinking at the start of it) with her peel kit in pocket, and
  eviscerate ate the combo points kidney needed.
- BONUS from the same log: the kidney chain ALMOST fired — vanish →
  greedy cheap 22:23:48, pooling multiplier engaged :49 (SS/SnD/
  mutilate suppressed) — then arena reposition x4 walked her OUT of
  melee during her own stun; the chain never launched, she restealthed.

- **108 — scream mate-rescue**: UpdateHealerAnchor: unhunted healer +
  scream ready + mate TTD<8s + his player-attacker within 25y (not
  CC'd, fear-DR clean) → anchor goes ONTO the attacker ("scream
  rescue" log line), reposition walks her in; PsychicScreamTrigger
  arena branch gains the matching rescue clause (fires when the dying
  mate's attacker is inside the 8y radius). 43's discipline preserved:
  self-defense, plan, or rescue — never filler.
- **109 — rogue self-peel**: "arena self peel" @57 (below the chain):
  unstealthed rogue, TTD<8s, no evasion up, NOT winning the race
  (TTK(focus) vs TTD check), committed melee attacker in reach who
  isn't nearly dead → kidney with 3+ CP banked on him, else gouge
  from the front. Logs "self peel gouge on X (ttd 5.2s)".
- **110 — the chain owns movement**: ArenaRepositionAction::isUseful
  returns false for a rogue whose kidney chain is set up (our cheap
  ticking + 4CP + kidney ready) — the stun IS the position.

Watch: "scream rescue ->" walks + fears the tunneler; "self peel";
kidney chain finally converting (110 removes the walker).

### Finding 111 — the mana loss condition, same match (rides build49)

Mike: "what heals was our healer using for the spam bit? ... the lose
condition did end up being mana." Full-match heal mix: PWS x15,
renew x11, penance x6, holy nova x2, greater heal x1, flash heal x0,
wand x32, dispel x18. Meanwhile 399 flash/greater pushes went
IMPOSSIBLE in the 55s tunnel-down alone - cast-time heals can't fire
while moving, and part of the dance hid her own ward behind the
pillar. Triage fell through to the instant kit: at 60, PWS ~1.9
healing/mana vs greater heal ~2.9 - the all-instants match burned
roughly a third more mana per point of healing. The OOM drink (while
Katalina tanked two) was the downstream symptom.

Fix: a dying mate (TTD<8s) within 40y that the healer CANNOT SEE
outranks the dance - anchor onto him ("ward-sight walk" log line),
walk until LoS opens, finding-61 plant takes over instantly (61
requires LoS+range; once true, reposition is USELESS and flash/GH
finally fire). Ordered after 108's scream rescue: fear the train
first, then sight-and-plant. Booked for H-P slice 2 on top: TTD-aware
heal pick (greater heal when the window allows, flash under pressure)
+ Inner Focus binding (free greater heal - it was READY on her death
line AGAIN).

### Finding 112 — fear is the exit, not the setup (Mike's correction, rides build49)

Mike on "walk in → fear → plant → greater heals": "not so sure about
that one... fearing and then being on top of all of the enemies (one
of which can berserker it) is a good way to get punished at the end
of a long cast, or start casting then get a new instruction to hide
because the rogue's dps broke one of the fears." The greaters were
fine where she already stood: long range, in LoS.

Three changes:
- Scream rescue (108) SKIPS a warrior with Berserker Rage up or ready
  (64a's privileged read) - he rages out at will and her walk-in just
  delivers the punish. Applied to both the anchor and the trigger.
- The 105 free-window plant now requires CLEAR GROUND: no enemy,
  locked down or not, within 12y. Inside that radius she keeps walking
  OUT (the fear makes the walk free) and plants once clear - post-
  scream flow is fear → walk back out → cast from range.
- Finish the cast (ArenaRepositionAction): movement orders no longer
  cancel an in-flight heal (wand autorepeat excluded) unless a melee
  is committed to HER within 8y or her own TTD < 4s.

### Finding 113 — hard-cast discipline (Mike's heal-pick policy, rides build49)

Mike: "you only really want to cast greaters when there's super low
chance of being interrupted or needing to move, when turreting at
long range and the DPS isn't super high (you can weave in penance
anyway for burst, or a flash if penance is up in 1.2-1.4s)."

ArenaHardCastDisciplineMultiplier zeroes the 3s bets (greater heal,
heal, prayer of healing) unless SafeToHardCast: own TTD > 8s AND no
living enemy within 20y with LoS - CC'd counts as close too (a feared
warrior 5y away breaks out exactly at the end of the cast). Penance,
flash, renew, shield stay free: they ARE the pressure kit. Net flow
under pressure: penance/flash triage; quiet turret at range: greaters
at ~2.9 HP/mana. BOOKED for H-P slice 2: the penance weave (prefer
flash over greater when penance is <1.5s from ready - the flash
finishes as penance comes up).

### Finding 114 — fear economics (Mike's correction of 112's rage-skip)

Mike: "the fact a warrior can zerk it NOW doesn't mean we don't use
it. You'll never get berserker rage on CD if you never use it. The DR
will reset by the next fear regardless and maybe on the next one you
can fear the enemy healer at the same time. Your goal is always to
try to get something feared in a position it can't be dispelled, or
also control the healer so that it can't dispel (cheap, blind, gouge,
whatever)."

- 112's rage-skip REVERTED in both 108 sites: the scream goes out at
  rage-ready warriors - the cast EXTRACTS the rage, DR resets before
  the next fear, and that one sticks (possibly wrapping their healer).
- The rage read moved to the AFTERMATH where it belongs: a feared
  warrior with Berserker Rage up/ready does not count as "locked down"
  in InFreeCastWindow - she won't plant next to him (112's clear-
  ground rule and 113's turret check already keep the hard casts
  away).
- BOOKED to the CC-chain workstream (with blind→dance-sap/vanish-sap):
  DISPEL DENIAL - fear placement prefers moments when the enemy healer
  cannot answer (healer simultaneously controlled: cheap/blind/gouge/
  kick, or healer inside the same scream, or no LoS to the victims);
  team-brain version: scream landing should CUE the rogue onto the
  enemy healer for the fear's duration.

### Finding 115 — double fear+ (Mike doctrine, rides build49)

Mike: "the best scenario is to always double fear+ where possible.
If you catch a warrior at the same time and burn his fear break then
that's great - it gives you a lot more options in 30s time (fear the
warrior again, blind the healer -> kill the last dps)."

The 108 rescue anchor now targets the midpoint of the tightest
catchable PAIR (13y max separation - the 8y radius covers both from
the middle), preferring their HEALER as the second body (dispel
denial built into the positioning). Log line shows the wrap:
"scream rescue -> Yaigehpuch + Mami (on Katalina...)". The lone-
attacker anchor remains the fallback. The 30s-later sequencing
(re-fear the broken warrior / blind healer -> kill last dps) is the
CC-chain workstream's opening chapter.

## Batch 28 — findings 116-118: the door bug take 3 = A PET (2026-07-16, build50)

First build49 match (won pieces working: greedy sap+cheap double
opener, ward-sight walk firing). Mike: priest off the pillar at start
and charged AGAIN; should shield the rogue heading out then self
behind the pillar; and cast holy nova on herself at range from the
dying rogue.

- **116 — pet-proof holds (the REAL door-charge chain)**: at 22:00:43
  and again 23:08:43 (+2s after gates both matches), "dps assist OK →
  shoot OK" while enemy healer Almovad (same code!) held perfectly.
  Asymmetry cracked it: every hold call site was gated
  `target->IsPlayer()` — team H has a PET, team A doesn't. The pet
  sailed through dps assist → AttackAction::Attack →
  ChangeEngine(BOT_STATE_COMBAT) — and the engine flip alone kills the
  opener walk (arena tactics is a non-combat node): she stands near
  the door, gets charged. Shoot's OK/USELESS flip-flop in the same
  second was the gate seeing player vs pet targets alternately. Fix:
  all 7 call sites drop the IsPlayer gate; ShouldHoldAttack resolves
  GetCharmerOrOwnerPlayerOrPlayerItself — pets and minions answer for
  their owners.
- **117 — nova self-tickle**: ArenaHolyNovaTrigger's radius check
  counts SELF at distance zero - at 84% she trips her own <85% and
  novas while the real patient dies outside the blast. Nova now
  requires the LOWEST-hp teammate to be inside the 10y radius;
  otherwise the GCD belongs to the 40y instants and the walk.
- **118 — opening shield protocol (Mike)**: "should be shielding the
  rogue too as it heads out towards mid before shielding itself as
  soon as it's behind the pillar to get the CD running." New
  "arena opening shields" (non-combat node @30): InOpenerPhase (false
  until doors open - bg status gate - so no wasted weakened-soul
  pre-gate), rogue first (no shield/WS, 38y+LoS), then self once
  stationary at the plant.

PILOT MODE agreed: Mike will pilot the priest for demo matches - the
replay recorder captures humans at 4Hz; diff his positions vs the
anchor doctrine afterwards for findings.

## Batch 29 — finding 119: who broke the 1-second sap (2026-07-16, build51)

First piloted matches (Mike ON Priestie, no keybinds yet — brains
correctly ceded healer control: zero healer lines both games). Arena 3
won 112s vs rogue+warrior, Arena 5 won 152s vs double warrior —
Katalina effectively 1v2'd both. Replay forensics on Arena 3: greedy
sap LANDED at t=73.8 (Amarisca frozen+revealed, Katalina still
stealthed — proof the cast pipeline is clean), then broke at t=74.9
after ~1.05s with a 9% hp hit; Katalina unstealthed the same instant;
brain answered with a then-legal defensive blind. Every guarded path
HELD on the tick log (melee USELESS, ambush USELESS, backstab FAILED)
— the leak was outside the gates:

- **119a — dismantle is ungated**: CastDismantleAction derives from
  plain CastSpellAction (no arena hold anywhere) and
  FindDisarmableTrainer picks from getAttackers() — a sapped enemy
  STAYS in that set because her own armed Attack persists through the
  CC (her "dps assist - OK" fired the same second the sap landed).
  `A:dismantle - OK` at :24 = a hostile cast at the sapped rogue in
  the break window; the cast alone broke Katalina's stealth. Fix:
  trainer scan skips ShouldHoldSpecials targets; fallback path gated;
  shiv's attacker scan (shiv DOES damage) gets the same skip.
- **119b — armed swings outlive the gates**: isUseful gates run at
  action-selection; an auto-attack armed BEFORE the sap existed fires
  the moment the bot walks into reach. Both sap paths (greedy opener
  sap branch + CastSapAction) now AttackStop() the instant a sap cast
  succeeds.
- Sap DBC verified this pass (Spell.dbc parse): aura 12 MOD_STUN,
  AuraInterruptFlags 0x00480002 (TAKE_DAMAGE set) — IsBreakablyCcd DOES
  cover sap; the 54-era guard logic was sound, the callers weren't.
  The exact 9% damage packet is below log resolution — watch the next
  sapped opener for a clean 10s ride.

Same build: CORE patch Group.cpp (Create) — arena BG groups stay
party-type like retail (GROUPTYPE_BG, not BGRAID); only true
battlegrounds promote to raid. This is Mike's "party frames vanish
during the fight" bug: the 3.3.5 default UI hides party frames
whenever you're in a raid group. Client-side stopgap if it recurs:
O → Raid tab → untick "Hide Party Interface".

QUEUED NEXT: audit docs/arena-priest-guide.md (921 lines, landed
2026-07-16) against the code → H-P gap ledger; drill command
(.playerbots debug arena drill) for challenge science; plot piloted
replays vs anchor doctrine.

## Batch 30 — pilot tooling: replay cast events + the drill command (2026-07-16, build52)

Mike after the piloted wins ("no frames, no binds, still trivial not
to lose"): wants his own play recordable and a hardcoded 2v3 he can
demo into without invite/queue busywork.

- **Replay cast events**: the 4Hz sampler misses instant casts — and a
  piloting human's presses are the whole point of a demo. New
  PLAYERHOOK_ON_SPELL_CAST → ArenaBrainMgr::RecordCastEvent appends
  `{"t":..,"ev":"cast","n":..,"id":..,"tgt":..}` lines into the match
  replay JSONL for EVERY player cast in the arena (bots + humans,
  spectators excluded). Positions were always recorded for humans;
  now the buttons are too.
- **`.playerbots debug arena drill <enemy1> [enemy2 ...] [with <ally1> ...]`**:
  one command = enemy bots ungrouped→regrouped under the first name →
  queued; commander + "with" allies grouped under the commander →
  queued. Bracket picked from the LARGER side (2v3 ⇒ 3v3 skirmish;
  under-size groups queue fine — only a max check exists in
  CanJoinBattlegroundQueue). Queue entry via CMSG_BATTLEMASTER_JOIN_ARENA
  packets (no interact-range check in the core handler; battlemaster
  resolved per leader via GetBattleMasterGUID, same-map required —
  stand in a city). Mike's demo: pilot Priestie, run
  `.playerbots debug arena drill Aingech Peflydis Benellis with Katalina`.
  v1 limits: names must be ONLINE and not already queued (no
  force-login / queue-eject yet); enemy trio must share a faction;
  human accepts his own queue pop. Booked next: survive-N directive,
  repeat-until-pass, comp ladder, mounted enemies.

### Drill v2 (build53) — force-login for offline names

Mike validated the drill live (2v2 popped first try; one name was
offline). Offline names now trigger a bot login instead of erroring:
random bots come up masterless, the commander's alts come up under
his account (his manager), and the attempt re-runs every 2s (max 8)
until everyone is online — map-thread-safe via the commander's event
processor queueing a world-thread RetryOperation. Names that can
never log in (someone else's character) exhaust the retries with a
"gave up" message.

## Batch 31 — findings 121-122: the kidney that no node could cast (2026-07-16, build57)

First TRUE 2v3 via the private-arena drill (Priestie piloted by Mike,
WON 273s): kill order correct (fury 90s, arms 123s, prot last), then
Katalina spent 71 SECONDS dying to the lone prot warrior through
full-bar pocket heals, and Mike finished the 7% prot with dots after
she fell. Death audit: kidney/gouge/vanish/dance/step ALL READY.
Replay cast events (first harvest, incl. Mike's presses): zero kidney,
zero gouge, zero rupture all match; Peflydis' damage = Shield Slam x11
+ Revenge x11 + Devastate x20 + DAMAGE SHIELD x77 (Katalina's own
swings fed it) + Glyph of Blocking - the WotLK prot kit at level-60 hp
pools is simply a monster, and evisc/whites into 10k armor is not a
damage plan.

- **121 THE ROOT: AiFactory maps Assassination AND Subtlety to the
  "melee" strategy (= AssassinationRogueStrategy); Combat gets "dps"
  (= DpsRogueStrategy)**. Every batch-24/27 node - arena kidney chain
  @58, arena self peel @57 - went into DpsRogueStrategy ONLY. Katalina
  (sub) has NEVER had them: zero PUSH lines in every log ever, while
  the arena-wide chain MULTIPLIER dutifully blocked her eviscerate/
  SnD/envenom to hoard CP for a kidney no node of hers could cast (CP
  deadlock live at 10:29). The defensive ladder worked all along only
  because prep/blind/vanish nodes were added to BOTH files in earlier
  batches. Fix: chain + self-peel + rupture nodes now in
  AssassinationRogueStrategy too. LESSON: any rogue strategy node must
  land in BOTH "melee" and "dps" strategy files (grep AiFactory before
  assuming reach).
- **121b**: chain multiplier protected CP but not ENERGY - builders on
  the cheap tail could leave the kidney unaffordable; builders now
  wait while energy < 2x kidney cost (CalcPowerCost) during a live
  chain window.
- **121c**: self-peel's "<25% hp attacker = kill not peel" skip read a
  16% prot (real TTD 8s+) as nearly dead - replaced with
  TimeToKill < 4s.
- **122**: "arena rupture" trigger (both strategies, @56): current
  target armor >= 7000 (heuristic: prot+shield territory at 60), CP>=4,
  no chain pending, ShouldHoldSpecials-clean, our rupture not rolling
  -> stock rupture action. Bleeds ignore armor and feed neither Damage
  Shield nor Revenge.
- BOOKED (123): lone-tank endgame doctrine - vanish-reset loop (vanish
  sat READY her whole 69s grind), autos-off during Shield Block
  windows, poison swap vs healer-less comps (Wound Poison x42 wasted).

VALIDATED this match: private drill end-to-end, cast-event recorder on
a human, Reflective Shield procs x29 (batch 19 respec), greedy opener
premed->cheap on Benellis, defensive ladder cycling (evasion->vanish->
prep->evasion), Mike's disc play (PWS x11/renew/penance + GH x7 from
quiet turret + SW:P/DP x14 = the actual wincon).

## Drill v5 — watch mode + conscription + forced ports (2026-07-16, build58)

Mike ran the build57 drill from his hunter to WATCH the bot pair and got
"a 2v1 to do instead": the replay (instance 3, 11:07 UTC) shows team 1
was only ever Peflydis+Indifosh, Peflydis entered the arena ALREADY DEAD
(alive=0 from his first countdown snapshot), and Nethanial (the hunter)
was drafted onto team 0 because the drill always queued the commander.
Playerbots.log completed the picture: Benellis force-logged fine but got
jumped in the world, and the WAIT_JOIN accept refused him ("in combat
with a player, cannot accept Arena port") until he died and the invite
rotted. Katalina+Priestie beat Indifosh 2v1. Three fixes:

- **watch mode**: `.playerbots debug arena drill watch <enemies> with
  <allies>` leaves the commander out entirely - the ally side mirrors
  the enemy side (fresh group under its first bot, faction/bracket
  anchored on allies[0], not the commander). The reply hands him the
  core spectator: `.spect spectate <ally1>` / `.spect leave` (real
  ArenaSpectator - not a bg participant, invisible to bots and pets,
  skipped by the replay recorder). Without `watch`, behaviour is
  unchanged (commander plays, enter dialog).
- **Conscript()**: every resolved bot is yanked out of world life at
  queue time AND at port time - taxi expired, resurrected
  (ResurrectPlayer + SpawnCorpseBones), PvE combat dropped
  (CombatStop + RemoveMeFromThreatLists), res sickness stripped, HP and
  mana topped. Drills grab random bots mid-grind; the core port handler
  refuses in-combat players and never checks IsAlive.
- **PortEnforceOperation**: the drill no longer waits on the bots' own
  accept ticks (Indifosh took 20s; Benellis never made it). ~1.5s after
  StartBattleground it conscripts each bot member and sends the same
  CMSG_BATTLEFIELD_PORT accept the AI would (arena instance's REAL bg
  type + arena type - queue id comes purely from arena type), retrying
  up to 4x1.5s for stragglers. Real players are excluded and keep the
  dialog.
- **Generic accept fix** (BattleGroundJoinAction WAIT_JOIN): revive
  dead bots before ANY bg/arena port accept - a corpse that ports into
  an arena stays a corpse all match (no spirit healer there).

## Batch 32 — findings 124-127 from the first WATCHED drill games (2026-07-16, build59)

First two watch-mode drills (Nagrand, Katalina+Priestie vs Peflydis+
Benellis+Indifosh = TRIPLE WARRIOR): both WON (149s, 165s), drill v5
machinery clean — all three enemies in, on time, alive. Mike's sightings,
all root-caused:

- **124 — EMFH burned on the opening charge stun (both games, t+0.3s)**:
  ShouldBreakCc's healer-cover clause ("break when the healer is CC'd")
  is a tautology for the healer HERSELF - any stun on her approved its
  own break instantly, so the 2min racial went on a 1.5s charge stun at
  full health and the real 8s Intimidating Shout 80s later ran its full
  course. Fix: (a) short-control guard - control expiring in <2s is
  never broken unless actively dying through it (attackers + hp<40 or
  recent damage >=20%); (b) healer-self clause - her own real-length
  control breaks once the fight is live (not in GATES/OPENER: gate saps
  ride). Enemy bots share the code - Benellis EMFH-ing Katalina's blind
  at 0.1s was the same disease.
- **125 — healer charged in BOTH openings ("do we need more accurate
  pillars?" - NO)**: the pillars are accurate and the opener anchor was
  computed correctly (far-side shoulder, the pillar between her and the
  enemy gate). The replay shows her walking the correct line for 25y,
  then veering along the pillar's NORTH face to the MID-FACING corner
  the moment the leg dropped under 25y - the hug-flag tail. The hug
  router bent her the wrong way around and died at the corner (arena
  tactics FAILED every tick after, statue in the open, identical spot
  both games, anchor 8-9y away). Fix: the pre-contact park walk never
  uses the hug pipeline - nobody is even visible yet. Plain path all
  the way.
- **126 (BOOKED) — HUNTED anchor churn vs pure-melee cleave**: vs 3
  warriors the healer's HUNTED dance re-anchored every 1-2s all match
  (the fan is chaser-anchored; heal-tank hold requires <=1 committed
  melee so it never engages vs a cleave train). Won anyway, but the
  constant open-ground transit is what fed Benellis's in-combat
  re-charges (Juggernaut). Wants a cleave-posture: plant + fear economy
  + LoS hop, not a dance built for ranged lanes.
- **127 — the "whiffed" restealth opener on the last warrior**: replay +
  brain log: restealth -> premeditation at 28 energy -> cheap shot
  blocked NOT_READY (code 67) 0.7y behind Peflydis, and he died to the
  team while she pooled. Premed is free but spends the moment. Fix: the
  opener press (premed included) holds until the opener spell is paid
  for (CalcPowerCost); pooling now happens BEFORE the button, logged
  "opener pooling".
- ALSO VISIBLE: Fear Ward never cast either game (it's baseline for all
  priests in wotlk, 3min CD) - vs triple warrior it pre-answers the IS.
  Already on the H-P worklist as predictive Fear Ward; this comp is the
  poster child.

## Finding 128 — the door statue, TAKE 4 (2026-07-16, build60; first drill LOSS, 179s)

Build59 game (play-mode drill, Nethanial drafted): the 125 fix WORKED -
she walked the clean plain-path line - then froze at (4025.9, 2957.5),
15y from the door, for 5.3 seconds, resumed at first contact and got
double-charged 1y short of the pillar. Root (CORRECTED after Mike
challenged the mechanics - core is faithful to retail, arming an auto
at 100y puts NOBODY in combat and a rogue could still stealth): all
three warriors Bloodrage + arm autos on their FOCUS as they leave
their gate; core Unit::Attack() only does _addAttacker() bookkeeping -
at any range - and that populated her attacker set. OUR latch misread
it, released her opening attack-hold, and her own "dps assist"
AttackAction did StopMoving() + ChangeEngine(COMBAT) mid-walk
(AttackAction.cpp:205-215). She never swung; pure state damage.
The chain, and the fixes:

- The 106 latch (`getAttackers().empty()`) tripped on the 80y armed
  autos -> home lock + opening attack-hold released for phantom
  pressure. **128a**: an attacker counts only inside 30y
  (OPENING_ATTACKED_RANGE), or when anything actually lands (hp < 99%).
- The combat-state flip swapped her to the combat nodeset, where the
  doorway-park walk (non-combat bg-tactics node) doesn't exist -
  combat formation move FAILED every tick = the statue. **128b**: the
  opener anchor is now also served through GetRepositionPoint for a
  healer in the unattacked opening window - "arena reposition" lives in
  the combat engine, so the walk survives the flip. Hug stays off for
  these legs (125's corner death, same guard).
- New shared gate: ArenaBrainMgr::InUnattackedOpening() - one condition
  for the home lock, the attack-hold and the park walk (99/106/125/128
  were all drifting copies of it).

Scream note from the same game: the t=72 Psychic Scream hit BOTH
chargers (Berserker Rage 0.1s and 0.2s later) - it read as "one
warrior" because both broke instantly. That's the 114 extraction
doctrine working as designed (never sit on scream because BR is ready);
vs double-BR the CD race is a wash, but the fear-DR clock stays ours.
The real pre-answer vs warrior comps remains predictive Fear Ward (H-P,
still unwired - third game running with it never cast).

### 128 addendum (build61)

- Drill QoL: a commander flagged with `.playerbots debug arena spectate`
  is auto-treated as watch mode (Mike flags it before every match); with
  no "with" list it errors instead of drafting him.
- 128b comment corrected in code: the walk dies whenever the bot lands
  in the COMBAT engine during the opening - in the observed game that
  was HER OWN dps-assist AttackAction (StopMoving + ChangeEngine) after
  the latch released, not a core combat flag. Core Attack() only
  registers the attacker relationship; retail-faithful.

## Batch 33 — findings 129a-c from the build61 triple-warrior set (2026-07-16, build62)

Four games: WIN 136s (watch), LOSS 118s, LOSS 128s, WIN 186s (Mike
piloting Priestie). Auto-watch validated ("slot 1, watch" in the DRILL
lines). Both losses identical anatomy: priest dead ~25s after contact
under the 3-warrior train; her audit PI/IF/FEAR WARD all READY, the
rogue's audit kidney/gouge/dismantle/dance all READY, one defensive
blind + one scream the only CC that fired.

- **The "broken" sap (Mike: "rogue broke her own sap... game winning
  move if the DR had gone from fear")**: replay forensics say NOBODY
  broke it - Peflydis's hp stayed flat 79 the whole window - and DR
  never touched it either. The sap simply never stuck (hit-roll
  miss/resist, invisible in our logs: we log cast success, not landing).
  His 2.5s "freeze" was re-target lag after Priestie died mid-cast, and
  Katalina's re-sap 1s later blocked (he was chasing her by then). DR
  facts verified in SpellMgr: sap -> DIMINISHING_DISORIENT (gouge/poly),
  blind -> DIMINISHING_FEAR (with Psychic Scream). So scream -> blind ->
  sap is a THREE-GROUP chain and the play was full-value. The dice ate
  it. 129a: greedy sap remembers its victim and logs "sap did not stick
  (missed/resisted/immune)" next tick; greedy blocked lines now carry
  the CheckCast code (probe pattern).
- **129b — a disarm IS a peel**: FindDisarmableTrainer only watched the
  rogue's OWN attackers, so warriors killing the HEALER never became
  candidates - dismantle sat READY through both deaths. The scan (now
  shared by trigger and action - the trigger had its own drifted inline
  copy) also serves the team healer's attackers in arena, own-attackers
  first.
- **129c — Fear Ward wired at last**: trigger + action existed and were
  registered; NO strategy ever added a node. Now: PriestNonCombatStrategy
  (pre-fight upkeep @11) + HealPriestStrategy (in-fight upkeep at
  LIGHT_HEAL+0.5, fills quiet globals). 3min CD = 3min duration, free
  100% uptime; vs warrior comps it pre-answers Intimidating Shout.

BOOKED (the structural cleave answer, next batch candidates): 126
cleave posture (plant + fear economy + LoS hop vs pure melee; heal-tank
hold never engages vs >=2 committed); peel CONVERSION audit
(ArenaPeelAction calls logged, zero casts - kidney needs CP on the peel
target, gouge needs frontal arc; walking eats the window);
CROSS_KIDNEY executor (H3.5); PI/IF usage (both READY on every death
line); priest survivability triage vs 1.2k+ incoming dps.

## Finding 130 — KITE posture: the safety IS the motion (2026-07-16, build63)

Mike, piloting the same triple-warrior comp: "as she's not slowed right
now I don't have much issue taking no damage until I try to also help
with dps... not sure what more we can do to optimise her movement."
That's the design brief for the booked 126 cleave posture, realized:
these warriors have no hamstring and both sides run at the same speed,
so an unslowed healer who keeps moving is nearly untouchable - and the
pillar dance was the opposite of that (every anchor a stop, every stop
fed the train, a surrounded pillar has no safe arc).

New HealerPosture::KITING, entered from HUNTED when: >=2 committed
melee + zero living enemy ranged (non-healer) + healer unslowed.
Behaviour:
- Continuous 16y open-field legs directly away from the pack centroid,
  republished every think - never a parked anchor. Legs are ring-clamped
  34y around the arena mid: at the ring edge she runs the TANGENT (the
  side still moving away from the pack) so straight-line flight can't
  corner her at a wall. PathGenerator-validated like every anchor.
- Reposition legs face-lock backwards automatically (Workstream M) -
  dodge/parry live, instants (PWS/renew/nova/scream/dispel) on the move.
- Hug router OFF for kite legs (93/125 corner-death class).
- ShouldHoldAttack: a KITING healer never attacks (AttackAction's
  StopMoving would stutter the kite at every re-target).
- The finding-61 "plant to flash a dying mate" veto is skipped while
  >=2 uncontrolled melee are in her reach - the cast lands at the next
  window instead of trading the kite for three eaten swings a global.
- WINDOW = every pack melee controlled, disarmed or >12y: anchor clears,
  she plants, cast-time heals flow (finish-the-cast rule 112 protects
  the in-flight one), and the kite resumes when they close. This is the
  rhythm fear/blind/kidney/DISMANTLE (129b) exist to create - scream
  opens 8s of full-speed distance, the walk-back is the greater-heal
  window, repeat.
Falls back to the pillar dance whenever a ranged enemy lives or she is
slowed (open-field kiting vs a mage is death; that comp keeps the
dance/cover doctrine).

NOTE for the difficulty ladder: enemy warriors never hamstring their
CHASE target (only the peel action knows it) - real warriors hamstring
on cooldown. Booked as an enemy-side upgrade once our side stops dying
to unslowed trains.

### 130 rev 2 — the wall walk (build64)

First live kite (13:28 game, LOST 135s): "priest just decided to go to
the outside wall and walk around that". The ring clamp's tangent-run
was a CHORD - pos + tangent*16y always grows the radius
(sqrt(30^2+16^2)=34 -> 37.6 -> 41...) - so she spiralled outward until
the wall stopped her, PathGenerator clamped every subsequent leg to the
same wall point (identical kite anchor logged 4x/sec for seconds), and
she crept the perimeter with two warriors glued to her. Rev 2 replaces
the away-vector + ring-clamp geometry with the PILLAR CIRCUIT: the
covers sit on a belt around arena mid (Nagrand ~31y), the kite target
arc-advances along that belt circle (16y arcs, sticky direction with
flip-only-when-pack-is-angularly-ahead hysteresis via
brain.healerKiteDir). Any position converges back onto the belt, and
every lap threads pillar after pillar - each one a wall of stone
against the chord-cut a same-speed chaser needs, plus free LoS breaks
that stutter bot chase pathing. Windows/plants unchanged.

### 130 rev 3 — the engine lockout (build65)

Rev 2's first live game (13:41, LOST 116s): total statue. Priestie
never took ONE kite step - she stood at her cover spot from before
contact until 1.5s before death while three warriors beat her from
100% to zero, kite anchors publishing 4x/sec the whole time
(identical coords again, but this time because SHE never moved, so
herTheta never advanced).

Root cause is finding 128's lesson read in the other direction:
- "arena reposition" - the ONLY consumer of brain healer anchors -
  lives in the COMBAT engine.
- A bot enters the combat engine solely through its own AttackAction
  (dps assist -> ChangeEngine(BOT_STATE_COMBAT)).
- Rev 2's ShouldHoldAttack clause ("a KITING healer never attacks")
  made dps assist permanently USELESS - so the engine never flipped,
  and the kite anchor had no server. 128 was "the engine flipped and
  killed the non-combat walk"; 130 rev 3 is "the engine never flipped
  and the combat walk never ran".
- The lockout starved far more than movement: arena defend (pain
  suppression), scream answer, SW:P, dispel, trinket all live in the
  combat nodeset. Her only casts while dying were the NON-combat
  strategy's bare penance/greater-heal nodes. The proof is grotesque:
  the tick she fell back KITING -> HUNTED (:54), dps assist went OK,
  and within ONE second arena reposition, arena defend, SW:P and
  trinket all fired. Dead 4s later anyway.

Fix:
- ShouldHoldAttack KITING clause REMOVED. The engine flip is the
  point; dps assist was live one second after the kite began.
- The stutter that clause guarded against is handled by PRIORITY
  instead: kite legs run at MOVEMENT_COMBAT. AttackAction's
  StopMoving only clears movement BELOW combat priority, and lower-
  priority MoveTos (the dps-assist LoS chase) are blocked while a
  combat-priority leg is in flight. Same-priority re-plans >8y still
  supersede (finding 30), so the advancing arc target keeps flowing.
- Hysteresis on the kite gate: ENTER at closeCommitted >= 2, STAY at
  >= 1. Blind/gouge landing mid-kite clears the victims' target and
  dropped committed below 2 - flapping her back to the pillar dance
  at the very moment the kite's own plant-window logic would have
  said "stop and cast".

RULE (pair with 128's): any new movement source must name its SERVER.
An anchor is a wish; the engine whose action consumes it must
demonstrably run in the state the bot will actually be in - a healer
under melee attack who has never attacked is in the NON-combat engine
until something flips her.

### 130 rev 4 — KITING REVERTED + findings 131-133 (build66)

Mike watched build65 and called it: "a priest that stands in the open,
waits for two warriors to just walk up to her, then proceeds to just
back peddle out in the open around the map from pillar to pillar. If
our warriors weren't entirely braindead they'd stop for half a second
then charge her out in the open." The kite CONCEPT was wrong, not just
the plumbing: charge/intercept are 8-25y gap-closers with stuns, so
open ground at that range from a free warrior is the worst place on
the map, and the belt circuit routed her along exactly those lanes at
equal run speed. It only ever looked survivable because drill warriors
never press those buttons mid-chase. Process lesson booked in the new
module CLAUDE.md: findings before code, and every design must pass the
enemy-kit test.

**KITING posture deleted** (enum value, branch, healerKiteDir, KITE_*
constants, IsKitingHealer, priority/hug special cases). Movement
baseline is the HUNTED dance again.

**Finding 131 — approach rotation (Mike's design)**: "same mechanism
from when the gates open to 30s+ in the match: working out which
direction the majority of her pursuers are going and keeping away from
the majority." Three parts:
- COVERED far-side anchor now hides from the MEAN position of all
  IsThreatToHealer enemies (>=2), not the single sticky threat - the
  pillar stays between her and the pack, continuously rotating her
  around its surface as they approach and round it.
- The HUNTED dance fan center gets the same majority substitution
  (single-chaser fan kept the pillar between her and ONE warrior while
  the other two rounded the far corner).
- THE SERVER (the actual statue fix): BattleGroundTactics healer block
  now serves GetRepositionPoint anchors in the NON-combat engine -
  live proof of the gap: her far-side anchor updated to dist 4.7y as
  three warriors crossed the field and she stood still until contact
  flipped the engine, because "arena reposition" is a combat node and
  she had never attacked.

**Finding 132 — Fear Ward was silently disabling Psychic Scream**
(smoking gun line: "target is immuned to spell - target name:
Priestie, spellid: 10890, bot name: Priestie"). Scream is a PBAoE cast
on SELF; CanCastSpell ran the immunity check against the self target -
who has been fear-immune ~100% of the time since 129c wired Fear Ward
(3min duration = 3min CD). Every "psychic scream READY" death audit
since build62 is this bug: trigger pushing at 42, action IMPOSSIBLE
every tick, three warriors inside 8y for seven straight seconds in the
build65 game. Fix in PlayerbotAI.cpp CanCastSpell: skip the
target-immunity check when target == bot and the spell has
SRC/DEST_AREA_ENEMY effects (the self target is the AoE anchor, not a
victim). RULE: when a cooldown sits READY across multiple death
audits, suspect the cast-check pipeline before the trigger wiring.

**Finding 133 — pain suppression on predicted TTD (Mike's spec)**: "it
lasts 8 seconds so if the TTK is at 6s or the healing is simply
impossible otherwise then it gets used" - the hp% critical-health line
fired it at TTD 2s (dead anyway, 6 of 8 seconds unused). New
"arena pain suppression" trigger: attackers present && TimeToDie < 6s,
any hp. Generic critical-health node stays as the non-arena path.
Follow-up booked: PS-on-ward to force a switch when her heal line to a
dying target is cut.

### FLEE DRILL — segmented test #1 (build67)

Mike's build66 verdict: still idle until enemies get LoS, still stops
at corners, face-tanked a warrior she outran, and hard-cast HOLY
filler into kicks (finding 134: holy filler = her own HEAL school
locked out when kicked; offense must be shadow when interrupts live -
behavior fix booked for the normal path, offense simply OFF in flee).
New methodology (Mike): stop tuning the whole brain at once - force
single states and test them in isolation with an objective score.

**State 1: FLEE.** Her entire goal: take as few hits as possible
around ONE pillar. "Spend as little time in LoS of the highest number
of enemies as possible... predict UPCOMING removal of LoS... sometimes
running by one melee to not be getting hit by two."

Usage: `.playerbots debug arena drill watch flee Peflydis Benellis
Indifosh with Priestie` (1v3: enemies tunnel the lone healer for free;
no rogue). "FLEE DRILL engaged" + posture FLEEING + 1/s "flee anchor"
lines in ArenaBrain.log.

Engine (in UpdateHealerAnchor, brain.forceFlee):
- PREDICTION: per-enemy velocity from position deltas (EnemyTrack),
  advanced 0.8s/1.6s. Observed velocity bakes in slows/stuns/roots
  for free - a 70%-slowed warrior predicts as slow feet.
- 16 ring samples on the nearest pillar's corner-safe radius, scored
  against predicted futures: analytic occlusion (CoverBreaksLoS, no
  raycasts) weighted 1.0/0.8/0.6 by horizon + melee-reach penalty
  (<8y) weighted 3.0/2.4/1.8 (melee dominates LoS) + arc-midpoint
  transit cost (brushing one chaser = cost not veto - that IS the
  run-past-one trade) + mild travel cost + anchor stickiness.
- ANTI-STALL: candidates <3.5y from her are not candidates while
  anyone is closing - no more standing at corners while they catch up.
- PLANT WINDOW: nobody within 12y now AND nobody predicted within 9y
  -> anchor cleared, she stands and casts. Prediction closes the
  window BEFORE the chaser arrives, not after.
- Offense gated off via InFleeState (last-enemy + mana-burn triggers).
- Serves through both engines (build66 anchor serve) at NORMAL
  priority; pillar-adjacent legs ride the hug router.

**Scoring**: tools/flee_score.py <replay.jsonl> [healer] - melee
uptime (s + %), time-weighted avg enemies-with-LoS (pillar cylinder
model), hp floor, death time, cast counts. Baseline from the build65
watched game: 82.7% melee uptime, 1.32 avg LoS - the numbers to crush.

Rollout plan (Mike): tune FLEE until the score is right vs the warrior
cleave, then ramp comps, then next state - building toward per-bot
brain states + the team strategist as middle-man, tested part by part.

### FLEE rev 2 (build68)

First flee run (Mike: "still waited for all three to walk up to her...
eventually suicided by stopping to cast penance with them all about 1s
of movement away"; score: 81.8% melee uptime, 2.34 avg LoS, hp floor
2%). Three defects, all visible in the logs:
1. ANCHOR CHURN - all 16 ring spots scored 0.0-0.5 pre-contact, so the
   argmin teleported across the pillar every think and she dithered in
   place. The dance already learned this (findings 31/92); rev 2 adds
   both lessons: incumbency (committed leg kept while within 0.75 of
   best) and a sticky rotation direction (brain.fleeDir, reversing
   costs +0.9).
2. BLIND TO APPROACH - the plant test was proximity-only (12/9y), so
   first anchor came 14s after gates with the train already on her.
   Rev 2 un-plants when any CLOSING foe inside 40y holds or GAINS
   analytic LoS on her spot within the prediction horizon - she
   pre-rotates behind the pillar while they cross, which is the
   "predict upcoming removal of LoS" requirement.
3. THE PENANCE GRAVE - one flickered "safe" think cleared the anchor,
   reposition went inactive for a tick, and penance won: a 2s channel
   with three warriors 8y out. Rev 2: horizons extended to 2.4s (a
   full hard-cast must be survivable), and the anchor only clears
   after TWO consecutive safe thinks (fleePlantStreak).
Also: her own LoS is evaluated from her RING PROJECTION - hugging the
flat face puts her body inside the corner-radius cylinder and the
analytic test read "occluded from everyone" (the scorer had the same
artifact; flee_score.py now uses inscribed radii - corrected baselines:
build65 game and flee run 1 both ~82% melee uptime).

**Booked for the ranged step (Mike)**: FLEE_APPROACH_RANGE=40y encodes
"threat = melee train". A hunter (41y scoped range) could inch into
range and unload while the plant test reads safe. When comps ramp
beyond warriors, the exposure test must use PER-ENEMY threat range
(their kit's actual reach + closing speed), not one global radius.

### FLEE rev 3 (build69)

Run 2 (Mike: "still no preemptive movement and now even worse she
tried to wand them on approach, then when running kept running back
over the top of them"; score 74.3% melee uptime, 2.02 avg LoS). Four
root causes, each verified in the logs:
1. THE OPENER GATE - posture flipped FLEEING at gates+14s in BOTH runs
   because the GATES/OPENER early-out sits above the flee engine and
   OPENER lasts ~14s. The plant-test tuning (rev 2) never had a
   chance to matter. Fix: flee mode bypasses the early-out (engine
   runs from doors-open; GATES still idles), and the 128b opener-park
   serve in GetRepositionPoint no longer masks flee anchors.
2. CHURN SURVIVED REV 2 - incumbency died at every leg completion:
   reaching the anchor put it inside the 3.5y anti-stall filter,
   removing the incumbent sample from candidacy, and the next pick
   was a free argmin teleport again (log: anchors S->NE->W->E->N, dir
   flapping 1/-1). Fix: STEP-SHORT selection (finding 31's other
   lesson) - among spots within 0.6 of best, take the NEAREST, so the
   orbit is adjacent-sample hops; and the reverse-direction penalty
   raised 0.9 -> 2.5 (it was noise next to the score spread).
3. RUNNING OVER THE PACK - transit was one arc-midpoint sample; a
   half-ring flight's midpoint sits clean on the far side while the
   path runs straight through the pack. Fix: transit sampled at
   1/4, 1/2, 3/4 of the arc (x2 horizons).
4. THE WAND - "shoot" stood her still facing the train mid-approach
   (t=74.6 in the replay). Fix: ShouldHoldAttack holds the flee
   healer's attack ONLY once she is already in the combat engine -
   the dps-assist door in stays open (RULE 128/130 respected).

### FLEE rev 4 — the steering field (build70)

Run 3 half-worked: FLEEING flipped at gates+0s (opener-gate bypass
good), dir stable, adjacent hops early - then the anchor froze on ONE
ring point for 11s while she was pinned on it being hit (65.3% melee
uptime, died t=86), and the whole run was a full-lap BACKPEDAL (the
Workstream M 40y backwards window: chasers permanently behind = every
leg a backwards spline; Mike: "i guess backwards is a 'kind' of
direction").

Mike's structural verdict, adopted: "this whole intentional plant and
opener is a bit static and just an extra step to go wrong when what we
really want is just the behavior." Rev 4 DELETES the ring argmin, the
plant state machine and the opener special case from flee mode and
replaces them with a continuous potential field, re-evaluated every
think:
- repulsion from each foe's current and +0.8s predicted position
  (quadratic inside 20y),
- attraction to the pillar's occluded side vs the pack mean -
  pre-positioning is the DEFAULT from doors-open, not an opener plan
  (dominant while safe, secondary once repulsion exists: escape
  first, stone second),
- stray insurance: beyond ring+10y the pull back toward stone grows
  (the kite's wall-grave, remembered),
- legs that would cut through stone re-route via the analytic tangent
  point on the side the field prefers,
- danger ~0 for two straight thinks and nowhere better to be = NO
  movement order = she stands and casts. The cast window is emergent,
  not declared.
Steering targets are 12y ahead; leg commitment is inherited from the
finding-30 displacement rule (small drift keeps the leg, real
direction changes re-plan immediately) instead of bespoke machinery.
Backpedal fix: in flee, the backwards-spline window is 15y (real swing
threat), not 40y.
Log: "flee steer (x, y) danger D hide H" 1/s.
If this run fails too, next step per Mike is trying something else -
likely direct-drive movement outside the anchor pipeline.

**NEXT PRIMITIVE (Mike, agreed): TIME-TO-THREAT.** Per enemy: ETA until
they have BOTH range and LoS on her (observed speed, path bent around
stone - the LoS break is what buys seconds; a 41y hunter in the open =
~0). min over enemies = THE WINDOW, and every decision is a comparison
against it: flash heal 1.5s, greater ~3s, drink ~10s, scream pre-empt,
or keep running when the window fits nothing. Same logic at minute
zero and minute three - no opener plan, no plant state. Formalize
after the flee drill passes; the field's `danger` is its crude
instantaneous ancestor.

### FLEE rev 5 — the navmesh IS the map (build71)

Rev 4's field half-worked live: clean walk-out (hide 30.6 -> 3.4),
7s emergent plant behind the pillar, correct break on approach - then
DEAD in the pillar/wall pocket. Root cause: the WALL was never in any
model (the kite's grave, one abstraction up). The field ordered 12y
legs west, the navmesh clamped them to 1-3y stubs (identical steer
targets repeating in the log), and the heal ladder outranked every
escape leg once cornered (28 casts in 21 pinned seconds).

Rev 5, per Mike's direction ("go for the navmesh probes"):
- NOBODY AUTHORS WALLS. The navmesh already knows every boundary,
  ledge and ramp - the pathfinder's clamping, used deliberately,
  becomes the wall sensor. If the intended leg comes back clamped
  (ordered >=10y, walkable <6y), broken or missing, the intent
  ROTATES away from the blockage (preferring the side that also leads
  away from the pack) until a direction actually walks: 0, +-34, +-69,
  +-103 degrees. Cornering becomes sliding, on any map - Blade's Edge
  second floor and the Ruins mound are just walkable polygons and the
  same vmap LoS the spells use.
- CAST-TIME HEALS DO NOT START while a steering order stands
  (CastHealingSpellAction::isUseful + FleeWantsMotion): movement is
  the heal, instants ride along free, hard casts flow in the quiet
  windows. This kills the heal-vs-move deadlock that kept her planted
  under the train.
Log gains "probe {offset}" - nonzero = she felt around a blockage.

AGREED DIRECTION (Mike): the arena set is small, but per-map manual
survey is dead - navmesh probes at runtime now, and later a
`scanmap`-style auto-bake (grid-sample navmesh + vmap LoS at first
load) to auto-generate cover tables and boundary data for
Ruins/Blade's Edge instead of marker walks. Honorbuddy note: their
"mapping" was reading the same WMO geometry client-side; vmaps give
us the identical ground truth server-side.

### FLEE rev 6 — the CC-break was structurally dead (build72)

Rev 5 run (Mike: "some free will there but wasn't able to find the
pillar... danced around in the opening area then moved towards the
middle and stopped once caught"; 87.7% melee uptime). Two findings:

1. PILLAR FLAP: NearestCover from the alliance door - p4 at 36.6y, p1
   at 36.9y - flapped with every step, teleporting the hide target
   between two pillars (log: target jumps east at :47, back south at
   :49). That was the "door dance". Rev 6 pins the flee pillar to the
   team's HOME cover (the drill is one-pillar by design).

2. FINDING 135 - THE CC-BREAK COULD NEVER FIRE. The 13s freeze was a
   charge/intercept/concussion chain (27 "lost control" refusals in
   the window) with EMFH ready the entire time: the "loss of control"
   trigger only fires while CC'd, and CastEveryManForHimselfAction
   goes through CanCastSpell whose FIRST gate is
   HasUnitState(UNIT_STATE_LOST_CONTROL) -> false. The racial break
   was castable only in the gaps between CCs - i.e. never against a
   chain. Every EMFH use ever seen in an audit was a gap-cast. Fix:
   the lost-control gate now lets through spells flagged
   SPELL_ATTR5_ALLOW_WHILE_STUNNED/FLEEING/CONFUSED (EMFH, PvP
   trinket spell, ice block, divine shield...) and core CheckCast
   remains the arbiter of which control type each attribute permits.
   The 124 break-discipline (ShouldBreakCc) still gates WHEN.
   Related, still open: UseTrinketAction cannot fire on-use PvP
   trinkets at all (spammed PREREQ->FAILED 6x/s through the chain) -
   the Phase C gap, booked.

RULE (pairs with 132): when a lifesaver sits READY across death
audits, walk its FULL cast pipeline under the exact conditions it
exists for - "wired and triggering" is not "castable when needed".

## FLEE rev 6 run — every serve path was dead (finding 136, build73)

Rev 6 run (Mike: "left the door this time, then moved to the exact same
position she used to (didn't look at all dynamic) then stood still
until death"; 70.8% melee uptime, dead at t=89). The pinned pillar
worked — clean 5s walk, hide 30.6 -> 4.3. Then she stood at
(4024.2, 2942.4) with d=0.00 EVERY FRAME for 21s while the flee engine
published fresh anchors 11-23y away once a second. The field never got
tested: all three anchor-serve paths were dead, one per phase.

1. Pre-contact, enemy outside scan range (t=65-72): arena tactics'
   !enemy branch served the OPENER park — the THIRD copy of it (the
   brain early-out and GetRepositionPoint copies were flee-gated in
   rev 3/4, this one missed). The park point is the same face of p4 as
   the flee hide spot, <3y away -> "holding at the pillar edge",
   return false, every tick. Also why the run looked identical to the
   old opener behaviour.

2. Pre-contact, enemy in scan range (t=72-75): still OPENER phase (no
   contact yet), so the healer block's own opener park — a FOURTH
   copy, above the flee serve — ate the tick the same way.

3. Post-contact (t=75-death): 3-tick oscillator. arena hold attack
   (INTERRUPT+6) clears "current target" -> "invalid target" ->
   drop target ChangeEngine(NON_COMBAT) -> dps assist re-attacks (the
   flee hold clause only holds in the COMBAT state) -> AttackAction
   flips back -> hold clears again. arena reposition (CRITICAL_HEAL-1)
   triggered every tick and never once executed. 17 straight seconds.

Fixes (all InFleeState-gated, zero normal-path impact): flee serve at
the top of the !enemy branch (plain path); !InFleeState on the healer
block opener park; hold-attack keeps the target values in flee
(AttackStop only) so the combat engine holds still and reposition gets
the tick; hug router bypassed for flee legs in both serves (probe loop
is already the pathing authority; hug has known wall-pocket failures
93/96/125).

RULE: a movement subsystem isn't tested until its anchors are CONSUMED.
"Publisher runs + log prints" proves nothing — verify the serving
action EXECUTES (A:... - OK in the tick log), in every engine state the
bot passes through, before judging the behaviour it drives. (Fourth
copy corollary of 128/130 "name your server", and the opener-park now
has FOUR serve sites — grep them all when gating a new state.)

Color: shield ate everything until t=83 (hp pinned at 100, 22
Reflective Shield procs), then 100 -> dead in 6s under triple warrior.
Pain Suppression fired once (TTD trigger works). Scorecard 70.8%
melee / 2.17 avg LoS is a serve-failure number, not a field number.

## Build73 run + THE GOLD TRACE (findings 137-139, pre-build74)

Serves work — she moves (Mike). Two replays: bot (89.4% melee uptime,
avg LoS 3.00, hp floor 8%) and MIKE PILOTING Priestie ("could survive
forever, got bored and started trying to kill": 136s window, 61.1%
melee uptime, avg LoS 0.85, hp floor 7%, instants only — renew/shield/
holy nova/3 screams, ZERO hard casts).

Trajectory diff (t=68+, dist to nearest pillar):
  bot:  mean 15.2y, within ring+4 17% of frames, backpedal 19% of
        moving frames, brushed p4 twice and was pushed back out
  Mike: mean 5.8y (ring is 6.3 — ON the stone), within ring+4 100%,
        backpedal 0%, one pillar the entire match

FINDING 137 (structural): under pressure the steering field is
repulsion-dominated (hide attraction drops to 0.6 vs ~3/foe repulsion)
→ net direction is radially AWAY from the pack → open-field flight =
the kite, re-derived one abstraction up. avg LoS 3.00 means the
"orbit" never used the stone at all. Mike's trace is the spec: the
flee position lives ON the pillar ring; movement is TANGENTIAL
(rotate away from the pack's angular mass); radial legs exist only to
reach the ring or transfer pillars. His 61% melee uptime with 0.85
LoS also reframes the metric: eating ONE warrior while the stone
blocks two IS the win condition ("run by one melee to not be hit by
two") — avg-enemies-with-LoS is the primary score, not melee uptime.

FINDING 138 (walk-out friction): she left the door at gates+0 but
arrived 12.8y short of the ring at contact and got charged in the
open. Causes: the field orders 12y probe legs, every leg boundary
needs a fresh serve, pre-contact serves ride ~5s trigger cadence
("no possible targets"/"often"), and one leg-boundary MoveTo refusal
at :49 cost a flat 5s (25 empty ticks, zero arena tactics attempts).
Fix direction: while danger≈0 publish the anchor AT the hide point
(one 30y spline, no boundaries), plus flee legs should not depend on
5s triggers.

FINDING 139 = 132b: the Fear Ward/scream fix NEVER WORKED — psychic
scream anchors TargetA=TARGET_SRC_CASTER(22) and selects victims in
TargetB=TARGET_UNIT_SRC_AREA_ENEMY(15); the 132 bypass scanned
TargetA only, so IsImmunedToSpell(self) still refused it ("target is
immuned ... 10890 ... Priestie" again this run; zero bot screams in
ANY run since 132 "shipped"; Mike cast it 3x piloting the same
character). Fixed: bypass scans TargetA and TargetB. RULE: the 136
consume rule applies to fixes too — a fix isn't shipped until the
behaviour it unblocks is OBSERVED (one successful scream in a log).

Backpedal: bot 19% of moving frames vs Mike 0% — the 15y flee
backpedal window should die entirely if the ring design is adopted.

## FLEE v2 — TIME-TO-THREAT MOVER (finding 137 adopted, build74)

Mike killed the ring proposal ("hard coded rings... might as well be a
hard coded set of points on the floor it runs a circle on. there's no
way this isn't already solved maths") and endorsed the general form:
tactical position selection with visibility scoring (the shooter-AI
standard; pursuit-evasion theory underneath). He then added the missing
term himself: angular cover — "when you're at the mid point touching a
pillar you've got 180 degrees protection, 5y off it that's gone down."

The mover (ArenaBrain.cpp flee engine, replaces the steering field
wholesale; NO authored geometry anywhere in the flee path — must work
unchanged on the Blade's Edge bridge and Ruins mound):

- Candidates: STAY + 12 directions x {7,16}y, ground-projected.
- Per enemy per candidate: march the enemy's straight approach in 3y
  steps; first marched point that is inside the enemy's KIT reach
  (melee 8y, hunter 41y, caster 36y — intent doesn't matter, the
  enemy-kit test does) AND has 3D vmap sight of the candidate = its
  attack point; time-to-threat = distance to it / their speed (speed =
  max of base run and tracked velocity). Straight line never gains
  sight inside reach → flat detour tax (total*1.5+8)/speed; >60y out →
  pure closure time. Range-gate skips raycasts outside kit reach, so
  the marching is cheap (~4 raycasts per melee threat per candidate).
- Cover fan (Mike's term): 12 short rays (8y, eye height) from the
  candidate; fraction blocked, weighted by threat bearings (rays no
  enemy occupies earn nothing). Touching a pillar face ≈ 0.5, open
  ground 0. This is the robustness term arrival times can't see:
  time-to-threat trusts the tracked futures, the fan pays for how
  wrong they're allowed to be.
- Score = window − 0.4·travel + 2.5·coverFrac. Travel discounted
  because arrival cost is one-off; the sustained window is what she
  buys — this also makes the gates walk-out emerge (far occluded spots
  beat the door immediately, no opener plan, no far-anchor special
  case).
- Incumbency (rev-2 RULE): standing anchor re-scored through the same
  composite, kept unless beaten by 1.0s.
- Plant: stay.window ≥ 4s AND stay.score within 1.5s of best, two
  thinks → anchor cleared, she stands and casts. The stay window IS
  the cast/drink budget (Mike's primitive doing all jobs). Un-plant is
  pre-emptive by construction: the window shrinks seconds before an
  attacker arrives.
- Chosen leg still navmesh-validated down the score order (rev 5:
  mover proposes, navmesh disposes; clamp check kept).
- Backpedal in flee: 15y → 0 (gold trace: the pilot backpedaled ZERO
  frames in 137s).

Also in build74: finding 139/132b scream fix (TargetB scan). Metric
for the next run: avg enemies-with-LoS is primary (gold = 0.85), melee
uptime secondary (gold = 61%!), plus watch for "flee ttt" log lines —
window/stay/cover — and at least one successful psychic scream.

## FLEE v2 runs 1-2 — the door-pocket coffin (finding 140, build75)

Both build74 runs identical (Mike: "left the map by the back door,
eventually runs down the middle to meet them charging her"). Mover log
tells it straight: gates order to (4021.5, 2976.3) — the DOOR line —
window 17s cover 1.00, plant behind the door (alcove, z drop), plant
windows counting down 15.6 -> 12.1 as they closed, an 11s SILENT gap
(incumbent refreshes didn't log) while she ran a committed 16y leg
east into the approach lane, contact in the open, pinned at the door
wall, dead. VERIFIED WORKING in the same runs: psychic scream cast in
BOTH (first bot screams ever - 132b confirmed by observation), EMFH
fired through a stun in run 2 (135 confirmed), pain suppression in
both. The toolkit is alive; only the mover was wrong. Three term bugs:

1. RAW WINDOW DOMINATES AT GATES: at 100y everything is safe for 10+s
   and the alcove's detour-taxed 15s beat the pillar's 12s. The 15th
   safe second is worth nothing over the 9th -> WINDOW_CAP 8s in the
   score; position quality decides pre-contact.
2. THE COVER FAN REWARDED COFFINS: Mike's number was 180 DEGREES - a
   pillar FACE. The alcove is ~360 minus a slit and scored 1.00 with
   full credit. Credit now triangular: 2*min(cover, 1-cover) - peaks
   at half-cover, zero when walled in.
3. 16y HORIZON + TRANSIT BLINDNESS: the candidate set never contained
   the pillar (door->p4 = 35y) so the walk-out couldn't emerge; and
   endpoint-only scoring walks her through the pack. Radii now
   {7,16,26,36} (far candidates cheap - >60y march early-out), and
   legs with travel>=1s are also scored at their midpoint, worse of
   the two wins.
+ incumbent refreshes now log ("flee hold ...") - no more silent gaps.

RULE (observability): every anchor-pipeline decision path logs, or the
next diagnosis is archaeology. The 11s gap hid exactly the leg that
killed her.

## Mike's threat-side shadow proposal (booked, post-140)

Mike (googling independently): cast rays outward from EACH ENEMY to
learn the shadow (safe inverse side) of every blocker; also cast from
a ring around each enemy - smaller behind, larger in front (velocity-
biased) - so direction changes are covered; union = "an entire area
safe for the next X positional ticks". This is the PUSH form of the
current mover (threat-side visibility field / influence map). The
current implementation is the PULL form: the marched approach points
ARE enemy-future samples, each raycast enemy-sample -> candidate, so
shadow membership is evaluated lazily at only the ~49 points she'd
actually move to, and the per-candidate WINDOW is "safe for X ticks"
as a number instead of a binary region. Same rays, opposite origin.

Mike's scope correction: "i'm not after cheap i'm after good. we
have at MOST 10 units in an arena and geometry from 15 years ago."
STANDING RULE: compute budget is NOT a constraint at arena scale -
build the good version, skip the cheap approximation.

Plan (one variable at a time - lands as the rev AFTER build75's run
is scored on its own):
- THE FIELD, push form proper: per think, velocity-biased origin ring
  per enemy (smaller behind, larger ahead - direction changes
  covered), full-direction ray sweep from each origin over a grid of
  the arena floor; per-cell min time-to-threat from real arrival
  math. Whole-map safe-area picture: no candidate horizon, the mover
  picks from the entire field, and the team strategist reads the
  same field for every bot. Static geometry visibility can be baked
  per map at first load (scanmap) purely as a warm-start - the
  dynamic overlay is affordable live at arena scale.

## Build75 run + FLEE FIELD (finding 141, build76)

Build75 run (Mike: "charged straight down the middle at them, got
charged, ALMOST a tight pillar path but brushed by it, parked between
the pillar and the wall, died"). Log decode: triangular cover DID kill
the alcove and she DID pick p4's north face at cover 0.50 - progress -
but (a) the capped-window plateau made STAY the argmax at gates, so
she planted at the door for 3s (windows ticking 15->12s) and the leg
she finally took ran toward the SE approach = "charged down the
middle"; (b) the (3994.8, 2940.7) anchor sat BEYOND the west fence -
straight-line travel priced it at 5s, the real path was fence-blocked,
so she pressed into the wall while the incumbent held a fantasy 2.3s
window. Gladiator doctrine (Mike): "we're never going to get to 1500
capable bots with lazy shortcuts."

FLEE FIELD (finding 141, Mike's push-form design, build76) replaces
the candidate sampler wholesale:
- Baked once per map from the NAVMESH (no authored geometry): 64x64
  grid at 2y, walkability + ground z via findNearestPoly, plus
  per-cell stone directions (12-dir march) for touch-cover.
- Per think per enemy: velocity ring of ray-sweep origins - current,
  ahead (speed x horizon, never past her), 2y behind (direction flip)
  - each sweeping 120 first-hit rays painting every visible cell; and
  a grid dijkstra pricing every cell's TRUE walking distance.
- Window per cell = min over threats of (origin lead + sight-range
  arrival) or real-path arrival - so a fence pocket "5y away" that
  the mesh only reaches around the map costs its true time (140's
  x=3994 anchor is structurally impossible now).
- HORIZON scoring: threats evaluated where they WILL be within the
  time the fight takes to reach her - at gates the question is
  "where do I want to be when they arrive", killing the door plateau
  without any window cap.
- Cover = baked stone dirs weighted by live bearings, triangular.
  Score = window - 0.4*travel(dijkstra) + 2.5*cover, midpoint transit
  answer required, incumbency 1.0s, plant/un-plant unchanged.
- Log: "flee field (x,y) window/stay/score/horizon" + hold/plant; the
  bake logs "flee field baked for map X: N/4096 cells walkable".
Future (booked): layered cells for Blade's Edge bridge verticality;
the same field exposed to the team strategist for every bot.

## Build76 run — findings 142-145 (2026-07-16, VERIFIED in code+log, fixes PENDING discussion)

Run: ArenaReplay-3-1784227161 + ArenaBrain.log 18:39-18:40. Scorecard:
avg enemies-with-LoS 3.00 (the maximum - never occluded for a single
frame), melee uptime 86%, 14.6s from contact to loss. Mike's eyes:
"runs down the middle towards the enemies then ping pongs around in
the middle between two pillars, never attempting to go to any of the
locations that the enemy bots rays would say are out of line of sight."
The log agrees with him exactly. What DID work: bake healthy (2506/4096
cells), anchors served AND consumed every think (she moved constantly -
finding 136's pipeline is finally alive), plant machinery, DEFEND on
ttd 5.9s. This is the first run where the scorer's output is the ONLY
thing wrong - which is what makes these findable.

FINDING 142 (structural - the objective): window = MIN over enemies of
arrival time re-derives radial flight at contact (finding 137 in
arrival-time clothes). Once the pack is on her, horizon=0 and every
cell's min-arrival is just distance-from-the-pack: the gradient points
at the far corners, everywhere, forever. The gold-trace position (on
the ring, stone denying 2 of 3, eating the third) scores ~0 window
because the eaten warrior zeroes the min. The scorer CANNOT prefer the
spec position over open field. The primary metric is avg-enemies-with-
LoS; the score term is time-to-FIRST-threat. Different objectives.
Log: every post-contact think shows stay 0.0s horizon 0.0s with chosen
windows 1.5-6.4s = far cells only.

FINDING 143 (cover inversion): coverCredit computes frac = blocked
share of THREAT-WEIGHTED bearings, then triangular 2*min(f,1-f).
Fully hiding from every pursuer -> frac=1.0 -> credit 0.0, identical
to standing in the open; half-exposed earns the maximum (+2.5). The
build75 triangular fix aimed at the door-alcove coffin, but coffin-ness
is a property of the full 360-degree mask (no escape arc), not of the
threat-blocked fraction - folding them together made "occluded from
everyone" worth nothing. This alone explains "never goes to the spots
the enemy rays say are dark": those cells earn zero cover AND (by 142)
near-zero window.

FINDING 144 (the oscillator): post-contact anchors alternate NE
(x~4053-4087, around p1) <-> SW (x~4005-4019, 20-30y PAST p4) - 50-80y
apart, every 1-2 thinks, each leg crossing mid-map through the pack.
Three combining causes: (a) raw argmax selection - rev 3's step-short
protection (nearest within slack of best) was not carried into the
field rewrite; (b) INCUMBENT_EDGE 1.0s vs window estimates that swing
+/-2s per think as velocity-ring origins move; (c) positive feedback:
running toward anchor A drags the pack with her, which IMPROVES the
opposite corner's score - the scorer is a structural oscillator under
pursuit. RULE (rev 2) violated by the rewrite itself: any argmin/argmax
over near-equal spatial candidates needs incumbency + hysteresis
SCALED TO THE NOISE, and commitment until a leg is consumed/invalidated.

FINDING 145 (gates door-plant, finding 138/140 third appearance):
first anchor (4021.5, 2972.8) is 6y from the alliance gate; she PLANTED
there for ~7s (window ticking 17.8 -> 11.0) while the train crossed.
Cause: `advance = min(horizon, 4.0f)` - the code caps threat
advancement at 4s, but the train was 13s out, so the whole west half
scored a flat ~15-18s window and the travel discount made STAY the
argmax (the plateau is in travel-space; no window cap needed). The
ledger's build76 claim "HORIZON scoring kills the door plateau" did not
survive implementation - the 4s cap IS a window cap in disguise.
Head start burned again; contact arrived with her at the door.

PROPOSED DIRECTION (pending Mike):
1. (142) Score the metric itself: per-enemy DENIAL over the horizon -
   sum/count of enemies without (sight AND reach) access within H
   seconds - replaces min-arrival as the main term. Gold position then
   scores 2/3 denied vs any corner's 0/3-in-4s. Min-arrival survives
   only as the STAY/cast-budget window (a cast budget IS min-based).
2. (143) Cover monotonic-increasing in threat-blocked fraction;
   coffin handled separately as an escape-arc test on the full 360
   mask (require some unblocked walkable arc, else penalize).
3. (144) Leg commitment: hold the committed anchor until reached,
   invalidated (path blocked/window collapsed), or beaten by
   noise-scaled margin; reinstate step-short selection.
4. (145) Evaluate the gates/pre-contact configuration at ARRIVAL:
   advance origins by full horizon (or a much larger cap) so "where do
   I want to be when they get here" actually computes; walk-out to
   p4's far side should emerge with no opener special-casing.

## Build77 — scorer rewrite, findings 142-145 landed (one formula = one variable)

Mike approved all four (142 graded, 143 split, 144 commitment+step-
short, 145 full horizon): "let's see if we can get the priest just
walking straight to a pillar from gate open, then making small
adjustments as they close in."

- 142 DENIAL OBJECTIVE: per threat clamp(arrival, 0, 5s)/5s summed =
  graded "how many are denied for how much of the next 5s" - THE
  metric (avg-LoS) as the score. Weight 4.0. Min-arrival kept ONLY as
  the true-time stay window (plant/cast budget, commit invalidation).
- 143: cover monotonic in threat-side stone (weighted fraction, no
  triangle); coffin = separate escape-arc test on the raw 360 mask
  (longest open arc < 90 degrees -> -3.0).
- 144: commit edge 2.5 (was 1.0) + anchor keeps its job until reached,
  a full edge worse, or its cell goes hot (window < 1s true time);
  step-short reinstated - nearest of everything within 0.75 of best.
- 145 TWO VIEWS OF ONE FIELD: denial scored with enemies at their
  FULL-horizon advanced positions with NO lead ("the fight as it will
  be"), stay window in true time with real leads; both from per-origin
  dijkstras (now + advanced) + sight paints (now/advanced/behind).
  Advance direction = tracked velocity, or straight at her when
  stationary (a drill bot that hasn't started is still coming).
  NOTE: naive full-horizon advancement would have added 13s of lead
  into arrivals and re-flattened the field - the no-lead future view
  is the fix's actual content.

Log format: "flee field/hold (x,y) denial D window W stay S [score/
horizon]" + "flee plant (denial D window W)".

BOOKED (Mike, this session, later work): corridor deadlocks between
paired pillars = resolution/accuracy problem; pincer split = choose
which enemy to accept closing on (needs a cheat/heuristic); pillar
SWAP option graded on enemies' available gap closers.

## Build77 run — distance-denial marathon (finding 146, build78)

Mike: "ran out and to the back wall out of LoS (progress?) but again
that's the inverse of closing in on the thing that's providing
cover." Log: first anchor at the back wall, denial 2.5-2.9, window
ticking 12.6 -> 2.8 as they closed; then a chain of denial-3.00
anchors across the map (4087/2904 horde side, 4060/2888 p3, 4099 east
wall), each decaying as the pack followed. Commitment worked; the
DESTINATION was wrong: at DENIAL_HORIZON 5s, "40y of open ground"
prices identically to true occlusion - distance substitutes for stone
and the argmax is a permanent marathon.

Finding 146: the horizon constant defines what "denied" MEANS.
2.5s = the melee-relevant scale; beyond ~20y distance stops buying
more than stone, ties break on cover and travel. COVER_WEIGHT
2.5 -> 3.5 so touching the occluder wins those ties decisively
(Mike's "closing in on the thing that's providing cover").
Two constants, one meaning - build78.

Positive from the run: the objective itself works (she found and held
denial), commitment held one anchor 12s (no ping-pong), horizon/
window/denial telemetry made the diagnosis one grep.

## Build78 run — findings 146-148 (2026-07-16, log+replay+code verified, NO code shipped)

Run: ArenaReplay-3-1784230011 (container 19:26-19:28). Scorecard: avg
enemies-with-LoS 3.00 AGAIN (third consecutive run at the theoretical
maximum), melee uptime 83.7%, dead ~14s after contact. Mike's eyes:
"dancing around in the middle and then standing still until death."
Replay ground truth: she NEVER touched the p4 ring (closest 7.8y
outside it), and at t=69.0 - nearest warrior still 29.1y out - she set
move=0 and never moved again: 12.3 seconds immobile while they walked
up and killed her, with a fresh anchor 27.1y away being refreshed by
the brain every second (flee hold, denial 3.00 window 3.0s, constant).

FINDING 146 (CONFIRMED - the plateau): DENIAL_HORIZON = 2.5s. Warrior
closing speed ~7y/s + 8y reach means ANY cell >=~25y from every
warrior scores full denial 3.00 - open mid-map ties perfectly with
pillar shadow. Distance and occlusion are interchangeable currencies
and distance is everywhere. On the flat plateau the discriminators are
cover credit (now monotonic - which rewards BOUNDARY WALLS, hence the
"back wall, then horde side, then east wall" anchors) and travel
(prefers near cells - hence dancing in the middle). The escape-arc
penalty ("the weird anti wall push") treats a SYMPTOM of the flat
objective; the disease is the horizon. Churn mechanics: cover credit
depends on live threat bearings, so on a flat denial field the scored
best swings more than COMMIT_EDGE 2.5 every think - holds show the
anchor teleporting 60y+ (4055 -> 4081 horde corner -> 4022 gate) with
each leg crossing the approach lane ("runs down the middle at them").

FINDING 147 (the terminal 12s, decomposed): position failure, then
mechanics. She met contact in open ground 12.6y off the ring; vs 3
warriors that is checkmate at t=69 (charge 25y, intercept, concussion
blow, intimidating shout COWER - the hp trace matches: stun-chain
damage 70.8-76, damage PAUSE with hp rising 76-79.5 = shout-cower
while H waits, then H's own Phase D kill window opens at 19:28:11 and
bursts 71% -> dead in 1.7s; EMFH fired once = 135 works). Whether
reposition serves were ALSO starved post-contact (heal ladder + GCD
yield vs relevance-29 reposition) is UNVERIFIABLE: no tick logs were
captured this run (Playerbots.log/Server.log both stale - logging
config regression). Two actions: (a) restore tick-log capture before
the next run (consume rule requires it); (b) the gold pilot survived
the same drill indefinitely WITHOUT a trinket - position that denies
the chain SETUP is the fix, not more CC answers (trinket gap stays
booked as Phase C).

FINDING 148 (structural - why four objective functions in a row failed
the same way): STATIC CELL SCORING CANNOT REPRESENT A PILLAR'S VALUE
TO A MOBILE DEFENDER. Every cell near stone is individually reachable
by chasing melee in <5s, so its static safety is genuinely low; the
pillar's real value is RENEWABLE - on the ring, 2y of tangential
movement re-buys the corner every second, forever (the gold policy:
mean 5.8y from center, ONE pillar, tangential motion, instants only).
A cell scorer prices the position, not the policy, so open distance
always ties or wins -> min-arrival, potential field, and graded denial
all collapsed to open-field flight/dancing. No horizon/weight tuning
fixes a wrong state space.

PROPOSED DIRECTION (pending Mike) - split the two jobs the field is
being asked to do:
- STRATEGIC layer (~1/s, the FIELD survives here): which cover object
  to own (default homeCover; swap only under CC cover/clean window -
  existing doctrine), when to drink/reset, team-wide threat picture
  (already booked for the strategist).
- TACTICAL layer (per think, a SERVO not a search): own pillar = ring
  (center+radius from ArenaCoverData now, auto-baked boundary cells
  from the field's dirBlocked later - zero authored geometry stays
  true for Ruins/BEA). Control law: setpoint = ring point at the
  bearing opposite the pursuer-majority mean (finding 131's math),
  approach TANGENTIALLY (arc not chord - finding 130 rule), expose
  only to cast, plant when predicted min-arrival >= cast budget (the
  existing stay-window). ~30 lines on existing helpers (TangentPoints
  / OppositePoint / EnemyTrack). Structurally cannot ping-pong
  (setpoint continuous in bearings), cannot pick walls or open ground
  (constrained to the ring), and the gates walk-out is just "ring
  point opposite the enemy approach" - Mike's stated bar verbatim
  ("walk straight to pillar at gates then small adjustments").
- This is also the industry-standard division: EQS-style scoring
  picks strategic spots; close-quarters cover play ships as dedicated
  cover-edge controllers (peek/strafe servos), never as a per-tick
  re-run of the global search.
- Honest note: this vindicates the build67-73 ring instinct. The
  general-maths detour wasn't waste - it PROVED the policy (three
  independent objectives all collapse without the geometry
  constraint, and the gold trace IS a ring servo) and it built the
  strategic field + the serve pipeline the servo needs. But the ring
  is the tactical answer on this map class: flat floor, 4 occluders.

## FINDING 149 — HIDE AT COVER: the shadow follower (build79)

Mike's verdicts: build78 horizon constants = "a cludge... the goal
isn't an allergy to walls, we're trying to program a 'hide at cover'
mechanic we can turn on. the AT COVER part is pretty crucial"; and on
both Claudes' ring framings: "why both of you keep trying to insist on
turning a square into a circle and not handle the base concept at all
still confounds me." The Nagrand pillars ARE squares. The base
concept, his words: "she shoots rays back and moves towards the
blocker... the blocker might be the floor underneath the enemy."

Build79 replaces the field-argmax mover with a SHADOW FOLLOWER that
has no shape model anywhere in the tactical path - the vmap hit point
IS the cover, whatever it is (square face, corner, wall, mound,
bridge deck under a low enemy):

- Threat eyes at current AND +1.2s predicted positions (capped at
  her); dark = a point whose ray from BOTH eyes is blocked - rotating
  pursuers un-darken a spot before they arrive, so she arcs ahead of
  them like the gold pilot.
- Candidates each think: STAY, DEEPEN (toward the nearest blocker hit
  point, stop 1.5y off the face - the AT COVER part), ARC (+-3.5/7y
  along the face = perpendicular of her->hit, hugged 0.8y in),
  SEARCH fan (16 dirs x 6/12y, only when nothing local is dark).
  Pick max dark count, ties to the shortest step (arcs not sprints).
- dark 0 everywhere in reach -> APPROACH the owned cover object
  (strategic layer's only contribution: WHICH object, never its
  shape) - rays go dark en route and the shadow behaviours take over.
  At gates this IS "walk straight to the pillar".
- Plant when staying already buys max darkness (2 thinks); anyone
  still lit is the accepted cost ("run by one melee..."). Incumbency:
  the committed leg holds while it still buys best darkness.
- Path-validated publishes, clamp check kept. ~40-230 rays/think.
- Log per decision: "flee shadow DEEPEN/ARC/SEARCH/APPROACH/PLANT/
  HOLD (x,y) dark N/M stay K blocker Dy" - every decision is "this
  ray, this hit point".

The field machinery (bake/dijkstra/vis paint) stays compiled,
[[maybe_unused]], demoted to the future strategic layer (object
choice, resets, team picture) per finding 148: a cell scorer prices
positions; the pillar's value is a POLICY (renewable denial via
rotation) - four scoring schemes (min-arrival, potential field,
graded denial x2 horizons) all collapsed into open-field flight for
this one structural reason.

Logging note: Playerbots.log appender is mode `w` (truncate per boot)
- the "stale logs" of the build78 analysis were a restart, not a
config regression. Capture logs before restarting when a run matters.

## GUARD design note (2026-07-16, Mike's spec, pre-implementation)

Mike: as a healer, cover use is staying JUST BEHIND it with a very
short time to exit; peek out to apply instants/heals when the ward is
attacked; instantly retreat if the enemy looks like they'll swap; know
when to reposition when available cover is degrading. "Basic play but
it's not going to happen with shortcuts in the bot's cover
understanding." Translation to mechanism (all on build79's ray
machinery, no new constants-as-vibes):

1. HOLD POINT != deepest shadow (that's FLEE's objective). Guard hold
   = dark from all predicted eyes AND adjacent to the lit edge facing
   the ward - corner camping. Tracked quantity: EXIT TIME = arc
   distance from hold to nearest ward-castable point / speed; target
   <= ~1 GCD. Preference: dark+ward-LoS (cast from cover, exit 0) >
   dark+min-exit corner > reposition. Build79's DEEPEN is the too-deep
   attractor for this - expect retune for GUARD even if FLEE passes.
2. PEEK = timed transaction: HOLD -> step to cast point -> spend
   budget -> RETREAT before it expires. Budget = stay-window/TTT math
   AT the cast point. Instants always fit; hard casts need budget >=
   cast + retreat, prefer post-kick windows (finding 134 + Phase D
   enemy-CD ledger) and closed gap-closer envelopes (build77 booked
   item, same computation).
3. SWAP DETECTION = three observables, any one aborts the peek:
   victim/target flips to her; EnemyTrack velocity rotates toward her
   corner; live gap-closer + she's inside its envelope while lit.
   Flagship may read enemy brain focus directly (OUTRAGEOUS doctrine);
   movement-inference version = lower difficulty preset later.
4. COVER DEGRADATION = predicted time-to-zero-darkness on the owned
   object (extend build79's +1.2s eyes) < travel to next viable
   object + margin -> swap, under scream/CC cover per doctrine.
5. TEAM SIDE (base play is two-body): DPS get a "fight inside the
   healer's serviceable cone" directive (dpsAnchors machinery) or
   guard tests will report unwinnable geometry as peek failures.

Sequencing (Mike's segmented methodology): pass FLEE on build79
first; then GUARD drill = Priestie + Katalina vs 3 warriors, scored
on ward uptime / her avg-LoS / exposure-seconds-per-heal-landed /
exit latency after last cast; Mike pilots one gold guard trace for
the spec numbers before any tuning.

## Build79 run — findings 150-152 (2026-07-16, log+replay+tick-log verified)

Run: ArenaReplay-3-1784232994, ArenaBrain.log 20:16-20:17, Playerbots
tick log ALIVE this run. Sequence reconstructed to the tick:

Doors 20:17:35: SEARCH wiggle to (4022.1,2975.1), dark 3/3 - CORRECT:
the warriors were still inside their raised start box 120y away,
their own gate walls blocked the rays ("blocker 57.9y"). PLANT at :36
(stay bought max darkness - also correct at that instant). Then:

FINDING 150 (the death march, CONFIRMED): PLANT cleared the anchor,
and the very next arena-tactics tick went "OK" - with no flee anchor
standing and the enemy "visible" via arena full-range targeting, the
tick fell through the flee serve into the healer ADVANCE tail
(huntEnemy: walk toward nearest enemy, hold at 25y with LoS) = the
FIFTH un-flee-gated fallthrough of the finding-136 family. She walked
a single straight spline down the gate-gate axis - past p4 at 7.6y
off the ring - until dps assist (:42 OK) stopped her at 28y from
three incoming warriors: the finding-147 checkmate spot, reproduced.
RULE (136 extended): a PLANTED mover still owns the tick. Planting
must publish "stand here" (or the serving action returns handled),
never release the tick to the pre-flee behaviour stack; and the
advance tail needs the flee gate regardless.

FINDING 151 (the unconsumed escape): from :37 the mover CORRECTLY
un-planted and published/held a door-pocket escape (4020.2,2968.7)
25-30y away, refreshed every second for 14s - and arena tactics went
PREREQ/FAILED every tick (serve MoveTo never executed; mechanism
UNRESOLVED - needs a fail-reason log on the flee serve path). After
dps assist flipped her to the combat engine (:42), every tick went to
casts (EMFH :44, pain suppression :45, psychic scream :46, USE
TRINKET :47 - the Phase C trinket gap is CLOSED, first observed fire
- SW:P :48/:49) and arena reposition never executed once: the
finding-147 starvation suspicion is now OBSERVED. Consume rule
extension: serves must log their own failure reason; "FAILED" alone
made this the slowest finding of the day.

FINDING 152 (STRUCTURAL - Mike's "manual start point" observation):
the door plateau has now killed FIVE consecutive movers (140 pocket,
141 field, 145 advance-cap, 146 denial, now ray-shadow of the enemy
start box), each through the same truth: AT GATES THE DOOR IS
GENUINELY SAFE NOW. Every present-time evaluator - however good its
geometry - will sit there, because the opening has zero threat signal.
The opening is not a reactive problem; it is the one fully PLANNABLE
moment. Industry answer everywhere (chess books, football set plays,
shooter spawn routines): openings are SET PLAYS. Mike's manual start
point worked because it encoded exactly that - and it IS recreatable
programmatically as a ONE-SHOT computation, not per-tick emergence:
at doors, compute the opening STATION = point near the owned object
that is dark from enemies ADVANCED TO THEIR ENGAGEMENT POSITIONS
(build77's two-views/no-lead trick - the only build that ever walked
out on its own initiative), with short exit + escape arc; walk there
in ONE spline (finding-138 far anchor); hand off to the shadow
follower when any enemy TTT < ~5s. The shadow follower is VINDICATED
as the in-fight layer - its rays were correct all run, including at
the door.

PROPOSED (pending Mike): (1) opening set-play as above; (2) plant
owns the tick + flee-gate the advance tail (150); (3) serve
fail-reason logging + combat-engine reposition starvation fix (151).

## Build80 — findings 150-152 implemented (set-play + tick ownership + serve priority)

All three of the build79 review's changes, Mike-forwarded:

1. FINDING 152 - THE OPENING SET-PLAY (Mike's manual start point as
   architecture: plans for the start, emergence for the fight). While
   no threat can reach her for >5s, the shadow follower's rays are
   cast from the enemies' ENGAGEMENT positions - advanced down their
   approach (velocity when moving, straight at her when not), stopped
   a yard short of the first stone (an eye never advances through
   geometry - it stands where the runner would) or 10y short of her.
   "Dark" during the opening means dark when the fight arrives: the
   door pocket reads lit, the station behind the owned pillar emerges,
   one committed leg, plant on station. Horizon <=5s -> eyes snap to
   present, follower takes over. SAME code path both phases - only
   the eye positions differ. Logs gain "horizon Xs OPENING".

2. FINDING 150 - PLANT OWNS THE TICK. The healer-block flee serve is
   now TERMINAL: InFleeState with no reposition point (planted or
   mid-cast) returns false with nothing downstream inheriting the
   tick. This was the FIFTH un-flee-gated fallthrough of the 136
   family - the freed tick reached the advance tail ("walk toward
   nearest visible enemy, hold at 25y", armed by arena full-range
   targeting) and walked her down the gate axis past p4 into three
   warriors.

3. FINDING 151 - MOVEMENT IS THE HEAL. New "arena flee motion"
   trigger node at ACTION_INTERRUPT+1 (41): InFleeState && reposition
   point stands -> serve outranks the heal ladder (<=30) and routine
   instants that starved it for 14 straight seconds; life-savers stay
   above (PS 91, hold 46, scream 42). The weave emerges from the
   movement pipeline itself: re-issue refused (already walking the
   leg) -> action false -> tick falls through to scream/heals.
   Plus serve fail-reason logging at every flee serve site ("flee
   serve refused (reposition/bg tactics) to (x,y)") - "FAILED with no
   reason made 151 the slowest finding of the day".

Also verified in the build79 run: the on-use PVP TRINKET FIRED for
the first time ever (the Phase C gap appears closed by the 135
attribute pass) - EMFH, PS, scream and trinket all live in one death.
The shadow follower's rays were CORRECT all run: the door pocket
genuinely was dark 3/3 present-time (warriors inside their start
boxes, gate walls blocking at 57.9y) - the mover sensed truthfully
and was failed by the plumbing and the plannable moment.

## Build80 runs x2 — finding 153 (2026-07-16, both games identical)

Both games: OPENING SEARCH picked (4038.4, 2972.1) dark 3/3 horizon
16.1s, then held/deepened at the doorway edge (game 1: behind-gate
pockets, 60+ serve refusals; game 2: (4023.2, 2963.4), 10y SW of the
gate) and never left. Mike: "both games just moved to the doorway
edge at start then stopped."

FINDING 153: the opening set-play was implemented as THE SAME LOCAL
FAN with advanced eyes ("same code path both phases, only eyes
differ") - but the 152 spec's load-bearing constraint was that the
STATION IS COMPUTED FROM CANDIDATES AROUND THE OWNED OBJECT, walked
in ONE spline, with no local fan until handoff. Two compounding
consequences: (a) the fan (16 dirs x 6/12y around HER) cannot contain
p4 at 36y - the pillar is never a candidate (finding 140's radius
lesson, third appearance); (b) eyes advanced "capped at her" put the
arrival eyes essentially at her own gate, for which the most
occluded local spots are the door arch pockets - so the doorway
reads dark 3/3 AT ARRIVAL and APPROACH (dark==0) never fires. The
door is unbeatable by any her-local darkness search; the opening
station must be constrained to the owned object by construction,
and engagement eyes belong at fight range near the OBJECT, not at
her spawn.

FINDING 154 (secondary): 70x "flee serve refused (reposition)" - the
publish-time path validation and serve-time MoveTo disagree (door-
pocket/behind-gate anchors publish fine, refuse to walk). Moot for
the opening once 153 lands, but the refusal log needs the WHY
(nopath/too-close/smoothing) - and any point that refuses twice
should be blacklisted for a few seconds so the mover stops
republishing it.

Fix list (pending Mike): opening station candidates = ring of points
around the owned cover object only, scored by arrival-eye darkness +
exit arc (GUARD spec terms), ONE spline, local fan suppressed until
TTT handoff; engagement eyes at fight-range positions near the
object; refusal reasons + short blacklist.

## build81 — findings 153+154 landed (2026-07-16, second Claude, untested)

153 - THE OPENING STATION, constrained to the owned object by
construction. During opening (horizon > 5s) the local fan does not
run at all. Station = best of 32 hug-ring candidates (16 angles x
radii {r+1.5, r+4}) around homeCover, scored by darkness from
ENGAGEMENT EYES - each threat advanced down its approach to
losRadius + kit reach + 2y from the OBJECT center (never her spawn),
clamped a yard short of stone (an eye never advances through a wall).
Ties: deeper from the arrivals, then the shorter walk. Computed ONCE
per opening (brain.fleeStation*), path-validated, published every
think as one committed anchor; arrival (<3y) makes the serves no-ops
and the finding-150 terminal serve owns the tick = the plant.
Handoff: horizon <= 5s clears the station and the present-time
follower takes over. Maps without cover data fall back to the
build80 advanced-eye fan unchanged. Log: "flee shadow STATION (x,y)
dark N/M horizon Xs" once per compute.
FleeWantsMotion fix folded in: arrived (<3y) = order spent even while
the station anchor stays published - hard casts free while standing
on it (was: gated the entire opening).

154 - REFUSAL FEEDBACK LOOP. ArenaBrainMgr::ReportFleeServeRefused
(all three serve sites: reposition / bg tactics / bg pre-contact,
which previously had no refusal log at all): merges refusals within
3y manhattan, two strikes -> point blacklisted 5s. The mover prunes
expired entries per think and skips blacklisted points in the
station pick, the publish loop, AND incumbency (a held anchor the
legs refuse twice is dropped, not refreshed). The report returns a
coarse reason logged at the site: too-close / cc / path-calc-failed
/ nopath / incomplete-path / already-moving / moveto-refused.

Test bar unchanged (Mike): straight walk to the pillar's far side at
gates, small adjustments as they close, scored vs the gold trace
(avg LoS 0.85). Watch for: STATION log picks the SW/far side of p4
(arrival eyes NE of it), one clean spline, no doorway loitering; any
"flee serve refused" lines now carry a reason.

## Target architecture note — the spatial query layer (Mike, 2026-07-16)

Mike's end-state: cover work becomes GOALS the team brain issues -
"find nearest safe LoS to hide", "find furthest LoS to drink", "find
LoS near your rogue to heal", "LoS nearest your team while best
keeping distance from the ranged enemies". This is EQS (Unreal's
Environment Query System) shape: GENERATOR (candidate points) +
HARD FILTERS (reject) + SOFT SCORERS (rank), one query engine,
behaviours = parameterizations. Status of the pieces:
- Generators: cover-object rings (built - station), local fan
  (built - follower), map-wide cells (built - the demoted field
  bake), ring around a TEAMMATE (new, needed for GUARD heal query).
- Hard filters: darkness from a parameterized EYE SET (built -
  present/predicted/engagement eyes are the three existing sets),
  walkability/path (built), refusal blacklist (built, 154),
  escape-arc (built, 143).
- Scorers: travel, distance-to-subject, distance-from-threat-class,
  depth-from-arrivals - arithmetic on top.
- Delivery: the anchor/serve/consume/refusal pipeline (findings
  136/150/151/154) sits BELOW the query layer - every future goal
  inherits commitment, consumption verification and refusal feedback
  for free. That is what the 14-build detour actually bought.
DISCIPLINE (where all five mover deaths lived): each query is a new
OBJECTIVE and objectives fail silently. "Furthest LoS to drink"
naively scored = the door-alcove coffin re-derived (needs escape arc
+ approach awareness). Every new query gets its own drill state,
scorecard metric, and ideally a gold trace BEFORE tuning - one at a
time, per the segmented methodology. Sequence stays: FLEE passes ->
GUARD (peek cycle + heal query) -> drink/reset query -> team-brain
goal issuing.

## Build81 runs x2 — findings 155-156, build82 fixes (2026-07-16)

Game 1 "meandered in the middle until charged"; game 2 "moved to that
old hard-coded looking spot near a pillar and waited, zero adjustment
as they closed in". What WORKED: station computed correctly both
games ((4023.1, 2942.3) = p4 far side, dark 3/3 - the manual start
point, recreated programmatically), game 2 walked it, refusal reasons
live ("- cc" during charge stuns, "- moveto-refused" on bad points).

FINDING 156 (game 1, CONFIRMED via tick log): "A:follow - OK" ate the
opening - the generic FOLLOW action walked her around after the
SPECTATING COMMANDER (Mike's watching toon) in every serve gap; the
station was never consumed. The SIXTH un-flee-gated movement
fallthrough. Fix (build82): FollowAction::isUseful returns false in
flee state. The 136-family ledger now reads: opener parks x2, advance
tail, healer-block park, plant fallthrough, follow.

FINDING 155 (game 2, CONFIRMED by geometry): PHANTOM DARKNESS - a
candidate inside stone reads dark 3/3 (the rock blocks every ray TO
it) and its ground probe lands on TOP of the model; the post-handoff
SEARCH/HOLD anchors clustered within 4y of p4's center (one at 1.6y
- inside the 4.5y footprint) while "blocker -1.0y" showed her
standing LIT beside the pillar; path clamps collapsed the serves to
<3y no-ops = "zero adjustment as they closed in". Fixes (build82):
(a) same-floor test - candidate ground z within 4y of hers, else
dark = -1 and never published (no shape model needed: the ground
probe's own lie is the tell); (b) station rings moved outside the
CORNER radius (blockR+0.8 / blockR+3.0 - the old r+1.5 inner ring
put 4 of 16 candidates inside Nagrand's square corners) + same-floor
test vs the cover's authored z; (c) APPROACH requires the object
>12y away (was 6) - nearer, the path clamp lands inside the <3y
serve filter and she loops a no-op jog at the pillar wall (the
all-lit-at-the-object pincer case stays booked for its own pass).

Still to watch next run: game 1's handoff came with her mid-walk
(follow theft) - with 156 fixed the station should be reached ~8s
before contact; then the follower's first real test at the pillar.

## Build82 runs x3 — findings 157-158, build83 fixes (2026-07-16)

Three identical games: walk to (4022.5, 2942.9) = 9.3y from p4 center
(the OUTER station ring - 4.8y off the flat face, "clearly hardcoded
spot"), PLANT x3 standing off-face while horizon fell 4s->2s ("zero
adjustment as they closed"), last-second scramble incl. a DEEPEN
toward the enemy side ("charged towards them"), then HOLD to death on
an anchor 1.0-1.6y from p4 center - INSIDE the pillar again.

FINDING 157 (phantom darkness round two - why the 155 z-guard never
fired): UpdateGroundPositionZ returns the FLOOR BENEATH the pillar
model, not its top (z delta 0), and the Nagrand navmesh RUNS THROUGH
the pillar footprints (path validation blessed 1y-from-center
anchors; also explains historical pillar-clipping and why smoothing
grew wall centering). Neither ground z nor pathing can reject
in-stone points on this map. Build83 rejector: ENCASEMENT RAYS -
approach the candidate horizontally from 2y out on 4 sides at eye
height; stone that contains it blocks >=3/4 (wall-flush = 1, corner
arcs unaffected). No shape model. Applied to fan + station.

FINDING 158 (the off-face station + last-second reaction, three
parts): (a) uniform circle ring around a SQUARE pillar = 2.5-4.8y off
the flat faces, and the deeper-from-arrivals tie-break always picked
the OUTER ring; build83 probes the TRUE surface per bearing (vmap ray
from outside toward center; flat faces answer at the inscribed
radius) and offsets 1.2/3.0y - gold trace mean is 5.8y from center,
new flat-face inner ring is 5.7y. (b) plant was satisfiable OFF the
stone ("dark now" 4.8y off a face is one enemy step from lit) -
build83 plant requires the blocker within 2.5y: off the stone she
keeps tightening, which IS the "adjust slightly as they close"
behaviour. (c) DEEPEN targeted the recorded blocker hit = the
ENEMY-FACING surface (eye rays hit their side first) - walking her
toward the train; build83 probes HER side of the stone with her own
eye and hugs that. Plus: predicted eye look-ahead 1.2s ->
clamp(horizon, 1.2, 3.0)s with the stop-short-of-stone clamp (fixed
1.2s never rotated the dark test during a 5s approach - the actual
"zero adjustment" driver), so pre-rotation ahead of their bearing
emerges.

Consume-side note: "already-moving" refusals x4 during the terminal
scramble = anchors churning mid-leg; expected to quiet once the
phantom attractors are gone; revisit commitment only if it persists.

## Build83 runs x3 — findings 159-162, build84 fixes (2026-07-16)

Mike: game 3 closest yet, but the initial point is STILL not on the
pillar ("she has so long to adjust and surely by our own goal's rules
can SEE from the ray that she's not touching it"); the others mixed
no-adjustment-then-charged with "lots of moving away and then
straight back into the pack".

FINDING 159 (station still off the stone, two causes): (a) the
surface probe worked (surfR ~5.3 on the picked bearing) but the
nearestEye tie-break chose the OUTER +3.0y offset ring for the third
build running - outer is now a walkability fallback only (score
penalizes offset at 20/y); (b) during the whole opening the station
served as-is - no AT-COVER logic ran until handoff despite 10+ spare
seconds. New arrival refine: once at the station, her own eye probes
the near surface of the owned object and the station tightens to
1.2y off it. Supporting: the arrived/movement floors (3y) swallowed
sub-3y tightening legs - flee floors now 1.5y (serve gate + publish
loop).

FINDING 160 (Mike's rule, verbatim): "she can SEE from the ray."
Game 3's death anchor sat 1.2y from p4 center - INSIDE the pillar
for the third time; encasement missed it because its 2y approach
origins were also inside the stone. New rule: a local candidate must
be VISIBLE TO HER OWN EYE (rayHit her->cand clear). Interior points
and through-the-pillar teleport plans both die; corner rounding
emerges as successive visible arc steps. Encasement stays as
belt-and-braces for open-field models.

FINDING 161 (through-the-pack legs): the fan scored candidates at
the DESTINATION only - genuinely-dark far-side points published legs
straight through three warriors (the build74 midpoint-transit lesson
was dropped in the shadow-follower rewrite). Legs >=5y are rejected
when their line passes within 4y of any threat; short adjacent arcs
stay legal (corner dancing past a foe is the spec).

FINDING 162 (anchor churn mid-leg): "already-moving" refusals x12
with HOLD coords changing every second - short arc legs crossed the
3y incumbency line mid-walk, lapsing into a fresh argmax every
think. Incumbency now holds from 1.5y.

Expected next run: station ON the flat face (~5.7y from center /
1.2y off stone), tightening during the opening if displaced, arcs
that never cross the pack, and stable anchors held to completion.

## FINDING 163 — THE CLOCK SERVO (Mike's design, build85, 2026-07-16)

Build84 run: closer to the pillar, then "randomly walked off the
pillar and into LoS when they got nearer". Mike's structural verdict
(the rant that redefines the mover): "i don't get why you're just
having her stand around at the start... ZERO reason for her to be
standing completely still... this system should be swinging her
around that pillar like it's two clock hands glued together opposite
sides, slowly as they're far off and faster on approach... remember
it's a SQUARE she's tracing (don't fix it with yet another circle in
a square hole)... she's just encouraged to be as close to the object
she's tracing as possible while they close in... If it hit an
equilibrium they'd all be standing on opposite sides moving in
lockstep... her goal is essentially to cause such a perfectly
opposite sides breakage." Plus: compute is a non-issue (5000 bots
server-wide; 3-9 in an arena; arena tick rate can even be raised).

THE CONCEPT INVERSION: thirty builds programmed "find a good spot,
stand on it" (candidates, stations, plants, holds - all standing
states with movement as the exception). The correct model is a
SERVO: motion is the default, standing still is only the servo at
zero error. There is no opening/fight split - the same loop runs
slow when they're far and fast when the bearing sweeps.

Build85 implementation (replaces station + plant + fan-first for any
map with cover data; the fan survives as the no-cover fallback):
- Her bearing on the owned object chases the midpoint of the LARGEST
  ANGULAR GAP in the velocity-led (+1.2s) enemy bearings: one
  pursuer = its antipode, a pincer = the widest remaining slice (she
  always occupies the biggest gap = always working to restore the
  opposite-sides equilibrium).
- Position per bearing = vmap SURFACE PROBE + 1.2y - the SQUARE
  emerges from the probe, nothing is parameterized.
- Rate limit ~6y/think, 0.25 rad dead zone + 1.5y floor = the only
  standstill; never sweeps THROUGH an enemy bearing (takes the long
  way); far-from-object = one direct leg to the slot with the
  through-pack check, else perimeter-steps like everything else.
- Zero error -> no order -> FleeWantsMotion false -> hard casts free.
  Casting windows are emergent, never planned.
- Log: "flee clock (x,y) err E leg Ly rd Ry horizon Hs" / "flee
  clock AT bearing B err E".
Vestigial after this build: fleeStation* fields, plant streak,
DEEPEN/ARC/incumbency (dead code on covered maps - clean up once the
servo passes). Test bar: continuous shadowing from doors-open, gold
trace comparison (avg LoS 0.85, mean 5.8y from center, tangential).

## FINDING 164 — the servo's legs, build86 (2026-07-16)

Build85 1v1: the maneuver is THERE (Mike: "sort of trying to do the
manoeuvre now") but execution sloppy - "will walk around a corner
then randomly walk backwards closer to it". Mike's diagnostic: the
ORIGINAL playerbots navigated corners pixel-perfect ("to the point
that it looked stupid") - what changed?

ANSWER: the original's cornering IS the raw string-pulled navmesh
path - one long spline through the corner vertices, no re-planning.
Two of our own layers degraded it: (1) the movement-smoothing
pipeline (corner widening/fuzz/wobble/fillets, built for open-world
immersion) still runs on flee legs - arena "tight" mode (finding 41)
drops the widening but KEEPS wobble+fillets, so every leg lands with
fuzz and rounds corners wide; (2) the servo micro-managed the
pathfinder - a new ~6y leg every think = a chain of tiny jittered
splines, and when a fillet left her wide after a corner the next
order was a pure RADIAL correction (dead zone target = surface+1.2
at her current bearing) = the "walked backwards closer to it".

Build86: (1) flee legs bypass BotPathSmoothing entirely - raw
string-pulled paths, the original's cornering restored for her;
(2) longer arcs (~9y/think) + ANCHOR-MOVE HYSTERESIS: no new spline
until the sliding target moves 2y+ - the pathfinder walks the
corner, the servo only names destinations; (3) pure radial tidy-up
requires 2.5y of error (post-fillet slack no longer reads as
backtracking).

RULE: the immersion smoothing layer and precision arena play are
mutually exclusive on the same leg - flagship arena movement runs
raw paths; smoothing is for the audience, not the athlete.

## CORRECTION (2026-07-17) — smoothing was never off; build discipline

Two process errors Mike caught, both on build86:

1. SMOOTHING NEVER DISABLED. Mike had asked (several builds back, via
   the prior session) to turn ALL movement smoothing off. It was never
   executed: source default `AiPlayerbot.SmoothBotMovement` still read
   `true`, .dist still `1`, no live override, sole call site
   (MovementActions.cpp MoveTo) still firing every leg. Finding 164's
   "bypass smoothing in flee" was a band-aid over an unexecuted
   directive - worse than nothing, it looked handled. REAL FIX: default
   flipped to `false` (PlayerbotAIConfig.cpp + conf .dist = 0), band-aid
   reverted. Raw string-pulled navmesh = the "pixel-perfect" cornering
   from the original system. The finding-164 ArenaBrain changes (servo
   arc hysteresis, longer legs, radial-tidy threshold) STAY - they stop
   the servo micro-managing the pathfinder regardless of smoothing.
   RULE: when a symptom points at a subsystem the user said to disable,
   VERIFY it's actually disabled before designing around it - don't
   assume a past instruction took effect.

2. BUILD DISCIPLINE. CLAUDE.md rule #1: do not build unless explicitly
   asked. Built ~6x this session unbid (Mike rebuilds - shared cache).
   Stop: leave correct source, Mike builds.

## FINDING 165 — clock servo option A (2026-07-17, built by 2nd Claude, NOT compiled)

Replay (ArenaReplay-3-1784244115) decoded the 1v1 "runs back over the
top of him": angular separation her-vs-enemy around p4 oscillated
between ~170 deg (opposite, correct) and ~0 deg / dist 0.2-1.3y (ON
him) every ~2s for 60+s. Consecutive brain anchors landed in opposite
quadrants (NE, W, E, S) each second. Three compounding causes:
- maxStep = 9/max(rd,3) = 1.5 rad (86 deg) at rd 6 -> an 8y leg that
  overshoots the antipode straight onto the enemy. Backwards scaling
  too (bigger step when closer).
- sweepCrosses inverted err into the reflex angle -> she moved OPPOSITE
  the shortest correction (verified: err -1.24 at t=79.5, she moved +).
- no cover check at all - pure bearing chase; "opposite in angle" != 
  "behind the flat face" and she never held even when safe.
Plus the angular-velocity race: enemy hugged tighter (rd ~5) than her
(rd ~5.5-7.5) so he out-rotated the gap.

OPTION A (Mike chose A over a face model, "don't fake a circle"):
- COVER is the setpoint. New LoS hold: if the stone blocks every
  threat's sight to her now AND at their +1.2s lead, and she is
  roughly opposite (|err|<1.2), clear the anchor, plant, cast. Log
  "flee clock COVERED". The opposite-sides equilibrium now HOLDS
  instead of hunting the exact 180.
- MAX_STEP 0.5 rad (~her physical max at a tight hug), replacing the
  1.5-rad 9/rd law - smooth glide, no cross-pillar fling.
- sweepCrosses DELETED. err stays the shortest signed angle. The
  antipode-wrap ambiguity (|err|>pi-0.4, i.e. she's been caught and
  both ways are ~180) is resolved by committed direction
  (brain.fleeClockDir, int8 +1/-1), reset on cover-hold - no more
  flip-flop into the pack.
- surfacePoint offset unchanged (1.2y off the probed surface = 5.7y
  from centre on a flat face, matches the gold trace's 5.8).
NOT built (Mike cleared a 125GB cache, needs a full compile). Test:
1v1 first. Expect: continuous glide staying opposite, COVERED holds
with casts, no over-the-top crossings, angSep pinned near 180.
Vestigial (clean up after it passes): fleeStation*/plant streak/
DEEPEN/ARC dead paths on covered maps.

## PIVOT to a clean ArenaBrain module (2026-07-17)

Mike's reference sim (sight-rays-2.html) + its binding porting brief settle
it: build a SEPARATE module, brain owns MotionMaster exclusively; playerbots
is reference only. The two-day cost was movement-AUTHORITY firefighting (six
un-flee-gated fallthroughs: 128/131/136/150/151/156 + smoothing) — the exact
bug class the sim brief says is structural to extending playerbots. Geometry,
kit, harness and doctrine transfer; the servo/station/field accretion is cut.
Positioning is simple and was never the hard part: re-target the opposite-
outline point (touching the stone) every tick, pathfind, orbit emerges; score
candidates with the transit-exposure term all our scorers lacked. Full keep/
cut + clean-session order (AUTHORITY TEST FIRST) in arena-clean-session-brief.md.
This ledger (findings 1-165) is now the post-mortem source, not the roadmap.
