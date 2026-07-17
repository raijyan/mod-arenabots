/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// The two trivial shims are live (Drill already performs them inline and
// refactors onto these at gate 5); the AI handoff pair rides the suspension
// flag patched into PlayerbotAI (the hunks tagged ARENABOTS over there).

#include "ArenaBotsBridge.h"

#include "Log.h"
#include "PlayerbotAI.h"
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

void SuspendPlayerbotAi(Player* bot)
{
    if (PlayerbotAI* ai = GET_PLAYERBOT_AI(bot))
    {
        ai->SetArenabotsSuspended(true);
        LOG_INFO("arenabots", "bridge: playerbots AI SUSPENDED for {}", bot->GetName());
    }
}

void ResumePlayerbotAi(Player* bot)
{
    if (PlayerbotAI* ai = GET_PLAYERBOT_AI(bot))
    {
        ai->SetArenabotsSuspended(false);
        LOG_INFO("arenabots", "bridge: playerbots AI resumed for {}", bot->GetName());
    }
}

} // namespace Arenabots::Bridge
