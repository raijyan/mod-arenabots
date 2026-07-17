/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSCASTPLANNER_H
#define MOD_ARENABOTS_ARENABOTSCASTPLANNER_H

/*
 * GATE 5 — the casting decision boundary. The body is an ADAPTER: at
 * ArenaBots.Engine.SearchDepth >= 1 the DecisionEngine's beam search
 * decides (PLAN lines); at 0 the migrated priority walk runs instead —
 * the reactive ablation baseline, A/B-able in the same fight log. The
 * CastOrder boundary (spell + target, idempotent standing state) is
 * unchanged either way.
 */

#include "ArenaBotsDecisionEngine.h"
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
    CastPlanner();

    [[nodiscard]] CastOrder Plan(Player* bot, BotState& state, PerceptionView const& view, FightLog& log);

private:
    // The searchDepth=0 ablation baseline: the migrated kit walk.
    [[nodiscard]] CastOrder PlanLegacy(Player* bot, BotState& state, PerceptionView const& view, FightLog& log);

    // Shadow-stage comparator (kept: it still guards any residual hand
    // physics and future kits during their own migrations).
    void ShadowCompare(Player* bot, uint32 entryIndex, KitEntry const& entry, char const* handReason,
        KitContext const& ctx, FightLog& log);

    // Divergence transitions per (bot, entry) — the 50ms retry stream
    // must not repeat an unchanged disagreement every tick.
    std::unordered_map<uint64, std::string> _lastDiverge;

    DecisionEngine _engine;
    uint8 _searchDepth = 2;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSCASTPLANNER_H
