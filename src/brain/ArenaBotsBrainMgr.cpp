/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsBrainMgr.h"

#include "Config.h"
#include "Log.h"

#include <algorithm>

namespace Arenabots
{

BrainMgr* BrainMgr::instance()
{
    static BrainMgr instance;
    return &instance;
}

void BrainMgr::LoadConfig()
{
    _enabled = sConfigMgr->GetOption<bool>("ArenaBots.Enable", true);
    _tickMs = std::clamp(sConfigMgr->GetOption<uint32>("ArenaBots.Brain.TickMs", 100), 50u, 200u);

    if (_drillBrain)
        _drillBrain->SetTickMs(_tickMs);
    for (auto& [id, brain] : _brains)
        brain->SetTickMs(_tickMs);

    LOG_INFO("arenabots", "brainmgr: config loaded (enabled={}, tick={}ms)", _enabled, _tickMs);
}

void BrainMgr::Update(uint32 diff)
{
    if (!_enabled)
        return;

    if (_drillBrain)
        _drillBrain->Update(diff);

    for (auto& [id, brain] : _brains)
        brain->Update(diff);
}

ArenaBrain* BrainMgr::DrillBrain()
{
    if (!_drillBrain)
    {
        _drillBrain = std::make_unique<ArenaBrain>(0);
        _drillBrain->SetTickMs(_tickMs);
    }
    return _drillBrain.get();
}

ArenaBrain* BrainMgr::BrainOf(ObjectGuid guid)
{
    if (_drillBrain && _drillBrain->IsControlled(guid))
        return _drillBrain.get();

    for (auto& [id, brain] : _brains)
        if (brain->IsControlled(guid))
            return brain.get();

    return nullptr;
}

void BrainMgr::OnArenaStart(Battleground* /*bg*/)
{
    // GATE 5: create the match brain, Bridge::SuspendPlayerbotAi per bot,
    // Adopt both rosters, open the fight log with the read-back header.
}

void BrainMgr::OnArenaEnd(Battleground* /*bg*/)
{
    // GATE 5: close the fight log (runs invariants), Release every bot,
    // Bridge::ResumePlayerbotAi, destroy the match brain.
}

} // namespace Arenabots
