/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// GATE 3 — neutral no-op bodies until destination scoring lands.

#include "ArenaBotsPerception.h"

namespace Arenabots
{

void Perception::Refresh(Map* map, Roster const& /*roster*/)
{
    _map = map;
    _enemies.clear();
    _allies.clear();
}

bool Perception::RayLoS(Position const& /*a*/, Position const& /*b*/) const
{
    return true;    // GATE 3: Map::isInLineOfSight at eye height
}

bool Perception::RayOccupiable(Position const& /*eye*/, Position const& /*p*/) const
{
    return true;    // GATE 3: 4-side approach rays + visible-to-own-eye rule
}

} // namespace Arenabots
