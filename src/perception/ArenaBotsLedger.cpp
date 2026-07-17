/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// GATE 4/5 — neutral no-op bodies (everything reads "ready"/"open").

#include "ArenaBotsLedger.h"

namespace Arenabots
{

bool CooldownLedger::IsReady(ObjectGuid /*enemy*/, uint32 /*spellId*/) const
{
    return true;
}

uint32 CooldownLedger::ReadyInMs(ObjectGuid /*enemy*/, uint32 /*spellId*/) const
{
    return 0;
}

uint8 DRTracker::Level(ObjectGuid /*victim*/, uint8 /*drGroup*/) const
{
    return 0;
}

uint32 DRTracker::ResetInMs(ObjectGuid /*victim*/, uint8 /*drGroup*/) const
{
    return 0;
}

} // namespace Arenabots
