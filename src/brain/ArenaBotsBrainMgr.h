/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSBRAINMGR_H
#define MOD_ARENABOTS_ARENABOTSBRAINMGR_H

/*
 * GATE 5 (match lifecycle) — owns every ArenaBrain instance: one per live
 * arena match, plus the free-standing DRILL brain that the .arenabots
 * commands drive for the gate benches (orbit, cast test). Arena entry runs
 * the hard AI handoff — Bridge::SuspendPlayerbotAi per bot, then
 * brain->Adopt — and arena end reverses it; every toggle rides the match
 * lifecycle, never server-wide (design doc §6.2). Ticking from the world
 * update now; moving per-match ticking onto map updates is the noted
 * evolution.
 */

#include "ArenaBotsBrain.h"

#include <memory>
#include <unordered_map>
#include <vector>

class Battleground;
class Player;

namespace Arenabots
{

class BrainMgr
{
public:
    static BrainMgr* instance();

    void LoadConfig();
    void Update(uint32 diff);

    // The gate bench: commands adopt/orbit/cast against this brain.
    ArenaBrain* DrillBrain();

    // Which brain (drill or match) controls this bot, if any.
    ArenaBrain* BrainOf(ObjectGuid guid);

    // B15: DealDamage observer (UnitScript hook) — fans out to every live
    // brain; each one records DMG events for its own rostered bots.
    void ObserveDamage(Unit* attacker, Unit* victim, uint32 damage);

    // Drill → lifecycle handshake: the drill knows the created arena and both
    // rosters; the match brain takes over when the gates open (OnArenaStart).
    void RegisterPendingDrill(uint32 instanceId, std::vector<ObjectGuid> runners, std::vector<ObjectGuid> chasers);

    // Match lifecycle handoff: suspend playerbots AI + adopt when each bot
    // ARRIVES in the holding area (OnBattlegroundAddPlayer) into a standing
    // HOLD, flip to real roles at gate-open (OnArenaStart), release at end
    // (idempotent). Bots stay SUSPENDED through WAIT_LEAVE — frozen on the
    // score screen like a real client — and playerbots AI resumes as the
    // core removes each one from the arena.
    void OnArenaWarmupArrival(Battleground* bg, Player* player);
    void OnArenaStart(Battleground* bg);
    void OnArenaEnd(Battleground* bg);
    void OnArenaDestroyed(Battleground* bg);
    void OnPlayerRemovedFromArena(Battleground* bg, Player* player);

    // .arenabots endmatch — force every live brain-run match to a draw (a
    // no-combat drill never ends on its own). Returns matches ended.
    uint32 EndDrillMatches();

    [[nodiscard]] bool IsEnabled() const { return _enabled; }

private:
    struct PendingMatch
    {
        std::vector<ObjectGuid> runners;    // the "with" side — Objective::HIDE
        std::vector<ObjectGuid> chasers;    // the enemy side — Objective::KILL
    };

    // Suspend playerbots + adopt one arriving bot into `objective` (HOLD at
    // warmup, real role at gate). Idempotent: a re-role of an already-
    // adopted bot just reassigns the directive. Returns false if the bot is
    // not yet on the arena map (caller falls back to the gate pass).
    bool AdoptOne(ArenaBrain* brain, Battleground* bg, ObjectGuid guid,
        Objective objective, ObjectGuid focus, ChaseStyle style);

    bool _enabled = true;
    uint32 _tickMs = 100;
    std::unique_ptr<ArenaBrain> _drillBrain;
    std::unordered_map<uint32 /*bg instance id*/, std::unique_ptr<ArenaBrain>> _brains;
    std::unordered_map<uint32 /*bg instance id*/, PendingMatch> _pending;
    std::unordered_map<uint32 /*bg instance id*/, uint32 /*BattlegroundTypeId*/> _matchTypes;

    // Bots of an ended drill match, frozen (playerbots AI still suspended)
    // through the WAIT_LEAVE score screen. Keyed to the instance so a
    // destroy can flush stragglers; unfrozen one by one as the core removes
    // them (2-min auto-remove, endmatch march-out, logout).
    std::unordered_map<ObjectGuid, uint32 /*bg instance id*/> _frozen;
};

} // namespace Arenabots

#define sArenaBrainMgr Arenabots::BrainMgr::instance()

#endif // MOD_ARENABOTS_ARENABOTSBRAINMGR_H
