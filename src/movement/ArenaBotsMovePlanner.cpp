/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// GATE 3 — neutral no-op body until destination scoring lands.

#include "ArenaBotsMovePlanner.h"

namespace Arenabots
{

MoveOrder MovePlanner::Plan(Player* /*bot*/, BotState const& /*state*/, PerceptionView const& /*view*/)
{
    return {};
}

} // namespace Arenabots
