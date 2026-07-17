/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSCASTPLANNER_H
#define MOD_ARENABOTS_ARENABOTSCASTPLANNER_H

/*
 * GATE 2 (single entry = the cast test) / GATE 5 (full kits) — evaluates the
 * bot's kit top-down each brain tick and emits a CastOrder for the first
 * usable entry. One CAST-PICK log line per decision: which entry fired and
 * the why-not reason for every entry above it
 * (docs/arenabrain-design.md §4b).
 */

#include "ArenaBotsDirectives.h"
#include "ArenaBotsKit.h"

class Player;

namespace Arenabots
{

class FightLog;

class CastPlanner
{
public:
    // Returns an inactive order until gate 2 wires the first kit entry.
    [[nodiscard]] CastOrder Plan(Player* bot, BotState const& state, PerceptionView const& view, FightLog& log);
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSCASTPLANNER_H
