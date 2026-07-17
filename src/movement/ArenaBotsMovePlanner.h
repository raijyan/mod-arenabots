/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSMOVEPLANNER_H
#define MOD_ARENABOTS_ARENABOTSMOVEPLANNER_H

/*
 * GATE 3 (destination scoring) / GATE 4 (transit exposure + hold) —
 * SAMPLE, DON'T SOLVE (docs/arenabrain-design.md §4a). Candidates are ring
 * samples around cover objects plus a coarse grid, every candidate scored
 * every tick:
 *
 *   score = min over enemies (time-to-reach, slowed/CC'd discounted)
 *         - own navmesh path cost to the candidate
 *         - TRANSIT EXPOSURE (path segments inside an enemy charge/intercept
 *           window WITH LoS, weighted by which enemy cooldowns are live)
 *         + hysteresis for the current spot, priced in real cost
 *
 * The hide point is ON the cover (gap ≈ body radius + 0.5), dead opposite
 * the velocity-led threat; the orbit is EMERGENT from re-targeting the
 * opposite point every tick. Candidates must pass RayOccupiable — rays are
 * the only occupiability authority. Holding position is a valid plan
 * (gate 4: cooldown-aware hold).
 */

#include "ArenaBotsDirectives.h"
#include "ArenaBotsPerception.h"

class Player;

namespace Arenabots
{

class MovePlanner
{
public:
    // Returns an inactive order until gate 3.
    [[nodiscard]] MoveOrder Plan(Player* bot, BotState const& state, PerceptionView const& view);
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSMOVEPLANNER_H
