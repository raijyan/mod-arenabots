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

    // GATE 5: match lifecycle handoff.
    void OnArenaStart(Battleground* bg);
    void OnArenaEnd(Battleground* bg);

    [[nodiscard]] bool IsEnabled() const { return _enabled; }

private:
    bool _enabled = true;
    uint32 _tickMs = 100;
    std::unique_ptr<ArenaBrain> _drillBrain;
    std::unordered_map<uint32 /*bg instance id*/, std::unique_ptr<ArenaBrain>> _brains;
};

} // namespace Arenabots

#define sArenaBrainMgr Arenabots::BrainMgr::instance()

#endif // MOD_ARENABOTS_ARENABOTSBRAINMGR_H
