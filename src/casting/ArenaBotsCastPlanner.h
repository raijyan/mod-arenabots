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

#include <string>
#include <unordered_map>

class Player;

namespace Arenabots
{

class FightLog;

class CastPlanner
{
public:
    // Returns an inactive order until gate 2 wires the first kit entry.
    [[nodiscard]] CastOrder Plan(Player* bot, BotState const& state, PerceptionView const& view, FightLog& log);

private:
    // GATE 5 migration, shadow stage: cross-check each evaluated entry's
    // hand condition against the ability model and log MODEL-DIVERGE on
    // disagreement — behaviour unchanged, divergences burned down before
    // any condition is swapped.
    void ShadowCompare(Player* bot, uint32 entryIndex, KitEntry const& entry, char const* handReason,
        KitContext const& ctx, FightLog& log);

    // Divergence transitions per (bot, entry) — the 50ms retry stream
    // must not repeat an unchanged disagreement every tick.
    std::unordered_map<uint64, std::string> _lastDiverge;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSCASTPLANNER_H
