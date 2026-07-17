/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// The two trivial shims are live (Drill already performs them inline and
// refactors onto these at gate 5); the AI handoff pair is GATE 5.

#include "ArenaBotsBridge.h"

#include "Playerbots.h"
#include "RandomPlayerbotMgr.h"

namespace Arenabots::Bridge
{

bool ForceLogin(ObjectGuid guid, uint32 masterAccountId)
{
    sRandomPlayerbotMgr.AddPlayerBot(guid, masterAccountId);
    return true;
}

bool IsManagedBot(Player* player)
{
    return player && GET_PLAYERBOT_AI(player);
}

void SuspendPlayerbotAi(Player* /*bot*/)
{
    // GATE 5: the hard handoff — playerbots AI update stops while the brain
    // owns the bot; nothing to police in between (design doc §3).
}

void ResumePlayerbotAi(Player* /*bot*/)
{
    // GATE 5.
}

} // namespace Arenabots::Bridge
