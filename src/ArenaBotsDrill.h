/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSDRILL_H
#define MOD_ARENABOTS_ARENABOTSDRILL_H

class ChatHandler;

namespace Arenabots
{
    // .arenabots drill [watch] <enemy1> [enemy2 ...] [with <ally1> ...]
    // Logs on the named bots (force-login with retries), forms both groups,
    // and creates a sealed private arena around them. Ported from the old
    // mod-playerbots drill harness; the login+match half only — brain-state
    // forcing (flee etc.) belongs to the new ArenaBrain when it needs it.
    bool HandleDrillCommand(ChatHandler* handler, char const* args);
}

#endif // MOD_ARENABOTS_ARENABOTSDRILL_H
