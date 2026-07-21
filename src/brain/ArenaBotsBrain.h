/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSBRAIN_H
#define MOD_ARENABOTS_ARENABOTSBRAIN_H

/*
 * ArenaBrain — one brain, many bodies (docs/arenabrain-design.md §3).
 * One instance per match (plus BrainMgr's free-standing drill brain); runs
 * on a fixed tick and computes orders for every controlled bot centrally.
 * Bots do not negotiate; the brain commands.
 *
 * The tick is the whole pipeline, left to right across the source tree:
 *
 *   perception.Refresh → difficulty.FilterPerception → teamPlay.Decide
 *     → per bot: movePlanner.Plan + castPlanner.Plan
 *     → difficulty.FilterOrders → moveExec/castExec.Execute → fight log
 *
 * Gates: 1 authority ✅ (orbit mode kept below as the permanent regression
 * drill) · 2 cast test · 3 destination scoring · 4 transit exposure/hold ·
 * 5 full team layer · 6 difficulty knobs. Stage calls for future gates are
 * present but their implementations are neutral no-ops.
 */

#include "ArenaBotsCastExecutor.h"
#include "ArenaBotsCastPlanner.h"
#include "ArenaBotsDifficulty.h"
#include "ArenaBotsDirectives.h"
#include "ArenaBotsFightLog.h"
#include "ArenaBotsMoveExecutor.h"
#include "ArenaBotsMovePlanner.h"
#include "ArenaBotsPerception.h"
#include "ArenaBotsTeamPlay.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class ChatHandler;
class Player;
class Unit;

namespace Arenabots
{

class ArenaBrain
{
public:
    explicit ArenaBrain(uint32 matchId = 0) : _matchId(matchId) { }

    void SetTickMs(uint32 tickMs) { _tickMs = tickMs; }
    void Update(uint32 diff);

    bool Adopt(Player* bot, ChatHandler* handler = nullptr);
    bool Release(ObjectGuid guid, ChatHandler* handler = nullptr);

    // Match lifecycle (BrainMgr): fix a bot's standing directive + side. The
    // drill sets roles once; TeamPlay stays a no-op until gate 5.
    void AssignRole(ObjectGuid guid, Objective objective, ObjectGuid focus, TeamId team,
                    ChaseStyle chaseStyle = ChaseStyle::DIRECT, float aggression = 0.0f);
    [[nodiscard]] std::vector<ObjectGuid> ControlledGuids() const;

    // The per-match replay recorder (doctrine §6: numbers, not vibes).
    void OpenFightLog(uint32 matchId, std::string const& notes);
    void CloseFightLog();

    // B15: ground-truth damage attribution — every DealDamage touching a
    // rostered bot lands in the replay as a DMG event (run 6 burned a whole
    // evening inferring "who actually connected" from hp deltas).
    void ObserveDamage(Unit* attacker, Unit* victim, uint32 damage);

    // Gate-1 regression drill: all adopted bots orbit their current position
    // via a bearing-led carrot. Must stay green forever (clean circle,
    // reasserts == 0 with no external mover).
    void StartOrbit(float radius, float leadYards, ChatHandler* handler);
    void StopOrbit(ChatHandler* handler);

    void ReportStatus(ChatHandler* handler);

    [[nodiscard]] bool IsControlled(ObjectGuid guid) const { return _roster.contains(guid); }
    [[nodiscard]] bool Empty() const { return _roster.empty(); }

    // Set when the arena ended from inside this brain's own Update (a
    // controlled bot landed the killing blow). BrainMgr defers the teardown
    // to the next safe tick; meanwhile the brain must stop ticking so it
    // does not touch a roster that is about to be torn down.
    void MarkRetiring() { _retiring = true; }
    [[nodiscard]] bool IsRetiring() const { return _retiring; }

private:
    void Think();
    void ThinkOrbit(Player* bot, BotOrder& order) const;
    BotTickRecord MakeRecord(Player* bot, BotState const& state);
    void LogReadBack(Player* bot, BotOrder const& order, char const* context, ChatHandler* handler = nullptr);

    uint32 _matchId;
    uint32 _tickMs = 100;
    uint32 _timer = 0;
    uint32 _tickNo = 0;
    bool _retiring = false;
    Roster _roster;

    // B14 instrumentation: per-player loss-of-control transitions logged
    // as CC events (run 6: a scream feared one of three STACKED warriors
    // and no log could say whether the aura ever touched the other two).
    std::unordered_map<ObjectGuid, bool> _lastCcd;
    // Run 19: last silent Auto-Shot refusal per bot (0 = firing clean) —
    // transition-filters the AUTO-MISS diagnostic.
    std::unordered_map<ObjectGuid, uint32> _lastAutoMiss;
    // Aura gain/loss transitions logged as AURA events. Steady-state passive
    // and item auras appear once (first sighting) then go quiet — only real
    // changes emit after. Ground truth a pre-gate stealth leaves nowhere
    // else: it casts no Stealth spell, so the loss event is the only record
    // of exactly when the opener window closed.
    std::unordered_map<ObjectGuid, std::unordered_set<uint32>> _lastAuras;

    // The pipeline, in tick order.
    Perception _perception;
    DifficultyFilter _difficulty;
    TeamPlay _teamPlay;
    MovePlanner _movePlanner;
    CastPlanner _castPlanner;
    MoveExecutor _moveExec;
    CastExecutor _castExec;
    FightLog _log;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSBRAIN_H
