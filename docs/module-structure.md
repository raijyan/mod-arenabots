# mod-arenabots — module structure

*The map for anyone (human or AI) opening this module. The behavioural canon is
[arenabrain-design.md](arenabrain-design.md); this file says where everything
lives and when it comes alive.*

## The pipeline

Every brain tick is one pass, left to right across the source tree:

```
perception → brain (team play → directives) → movement/casting planners
           → difficulty filter → executors → harness logs
```

The brain owns decisions; the core engine owns physics. Orders crossing the
boundary are idempotent absolute state, **verified** every tick and reasserted
on deviation (finding A1 — deviations are counted, `reasserts` must stay 0
while nothing external fights the brain).

## Structural rules (enforced physically)

1. **One directory = one subsystem.** If a change spans directories, it spans
   subsystems — say so in the commit.
2. **`src/harness/` is the only directory allowed to include mod-playerbots
   headers.** Everything playerbots-shaped goes through
   `harness/ArenaBotsBridge.h`.
   `grep -rln "#include.*[Pp]layerbot\|GET_PLAYERBOT_AI(" src/ | grep -v harness/`
   must stay empty (comments may name Bridge functions; includes may not).
3. **Difficulty has exactly two choke points**: `FilterPerception` (what the
   planners may see) and `FilterOrders` (what the executors may do). No knob
   is ever read inside decision code. The brain always plays its perfect game;
   difficulty degrades it afterwards — *cheat first, humanise later* (§4d).
4. **Humanisation ≠ difficulty.** The MoveExecutor's Humaniser shapes HOW an
   order is emitted (strafe, facing, turn rate) and never WHERE — it makes
   top-tier bots look human, not weaker.
5. **Kits are data.** One `.cpp` per class/spec in `casting/kits/`, one static
   table, one entry per ability, priority = table order, conditions return the
   why-not string. Nothing can be silently unwired; the CAST-PICK log falls
   out of the data. The old attempt's trigger/action sprawl is rejected.
6. **File names carry the `ArenaBots` prefix** — all modules share one include
   path, so basenames must be globally unique across modules.

## Build-order gates (design doc §5 — do not skip)

| Gate | Deliverable | Status |
|---|---|---|
| 1 | AUTHORITY TEST — clean orbit under attack, brain sole mover, reasserts=0 | ✅ passed 2026-07-17 |
| 3′ | HIDE-NEAREST CONCEPT PROOF — movement control in a real match (runner + chasers, drill lifecycle, fight log); pulled ahead of gate 2 by Mike's call 2026-07-17 (docs/handoff-hide-nearest.md) | built, awaiting live run |
| 2 | CAST TEST — one disc priest kit entry through CastPlanner/CastExecutor | |
| 3 | Full destination scoring (grids, invariants beyond reasserts) | |
| 4 | Transit exposure + cooldown-aware hold | |
| 5 | Full brain layer: team play, kits, humaniser | |
| 6 | Difficulty knobs (the filter goes from identity to active) | |

## The tree

```
src/
├── arenabots_loader.cpp          module script registration
├── ArenaBotsScripts.cpp          WorldScript tick → BrainMgr; .arenabots command table
├── brain/
│   ├── ArenaBotsBrainMgr.h/.cpp  singleton: per-match brains + the drill brain; match lifecycle handoff (g5)
│   ├── ArenaBotsBrain.h/.cpp     per-match brain; the tick pipeline; orbit = permanent gate-1 regression drill
│   ├── ArenaBotsDirectives.h     the order model: Objective/Directive, MoveOrder/CastOrder/BotOrder, Roster
│   └── ArenaBotsTeamPlay.h/.cpp  phase machine, focus, DR-aware CC, interrupt tokens, stratagems (g5)
├── perception/
│   ├── ArenaBotsPerception.h/.cpp  truth store: unit tracks, ray LoS, ray occupiability (the ONLY authority) (g3)
│   ├── ArenaBotsLedger.h/.cpp      enemy cooldown ledger + DR tracker; perfect-info first (g4/g5)
│   └── ArenaBotsCoverData.h/.cpp   per-map cover + ring samples, Nagrand first (g3)
├── movement/
│   ├── ArenaBotsMovePlanner.h/.cpp   SAMPLE-DON'T-SOLVE candidate scoring incl. transit exposure (g3/g4)
│   └── ArenaBotsMoveExecutor.h/.cpp  A1 verify-reassert emission (live) + Humaniser (strafe/facing/turn-rate, g5)
├── casting/
│   ├── ArenaBotsKit.h                kit declaration format + condition-helper library (g2)
│   ├── ArenaBotsCastPlanner.h/.cpp   top-down kit evaluation, CAST-PICK logging, kit registry (g2/g5)
│   ├── ArenaBotsCastExecutor.h/.cpp  cast emission through the core spell hook, verified like movement (g2)
│   └── kits/
│       ├── ArenaBotsKitPriestDisc.cpp  disc priest table (one entry at g2; full kit g5)
│       └── ArenaBotsKitRogueSub.cpp    sub rogue table (g5)   ← +1 file per class/spec, nothing else changes
├── difficulty/
│   └── ArenaBotsDifficulty.h/.cpp  Profile knobs + the two choke points; identity pass-through until g6
└── harness/                        ← the only playerbots-including directory
    ├── ArenaBotsDrill.h/.cpp       .arenabots drill — bot login + sealed private arena (live)
    ├── ArenaBotsBridge.h/.cpp      quarantined playerbots shims; AI suspend/resume handoff (g5)
    └── ArenaBotsFightLog.h/.cpp    JSON-lines replay log + per-fight invariants that fail loudly (g2/g3)

tools/
├── flee_score.py                   heritage gold-reference positional scorer
└── fight_report.py                 fight-*.jsonl → score/invariants/reasserts summary (g3)
```

## Difficulty knob vocabulary (gate 6, `DifficultyFilter::Profile`)

`reactionLatencyMs` (order delay queue) · `aimErrorYd` (movement mistakes) ·
`mistakeRate` (fumbled/suboptimal casts) · `jukeProbability` (interrupt
discipline) · `ccChainDepth` · `ledgerFidelity` (perfect info → observed-only)
· `positioningDiscipline` · `stratagemTier` (play unlock: basic/skilled/
cutthroat). Every intervention logs `DIFF:*` so a fight log always explains
why a bot "missed" something.
