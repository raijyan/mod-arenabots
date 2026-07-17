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

    // Match lifecycle handoff: suspend playerbots AI + adopt at start,
    // release + resume at end/destroy (idempotent).
    void OnArenaStart(Battleground* bg);
    void OnArenaEnd(Battleground* bg);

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

    bool _enabled = true;
    uint32 _tickMs = 100;
    std::unique_ptr<ArenaBrain> _drillBrain;
    std::unordered_map<uint32 /*bg instance id*/, std::unique_ptr<ArenaBrain>> _brains;
    std::unordered_map<uint32 /*bg instance id*/, PendingMatch> _pending;
    std::unordered_map<uint32 /*bg instance id*/, uint32 /*BattlegroundTypeId*/> _matchTypes;
};

} // namespace Arenabots

#define sArenaBrainMgr Arenabots::BrainMgr::instance()

#endif // MOD_ARENABOTS_ARENABOTSBRAINMGR_H
