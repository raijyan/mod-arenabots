/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSTEAMPLAY_H
#define MOD_ARENABOTS_ARENABOTSTEAMPLAY_H

/*
 * GATE 5 — the team layer (docs/arenabrain-design.md §4c): phase machine
 * (GATES→OPENER→NEUTRAL→KILL_WINDOW→TURTLE→RESET), focus selection with
 * immunity vetoes, DR-aware CC assignment, interrupt-token rotation, and the
 * named-stratagem table (docs/arena-stratagem-catalogue.md — each play =
 * trigger conditions + ordered sequence + unlock tier). Writes one Directive
 * per bot per tick; never touches MotionMaster or casts directly.
 *
 * Capability limits (ccChainDepth, stratagemTier) are read from the
 * PerceptionView — owned by the difficulty filter, never from config here.
 * The stratagem table splits into its own file only when it outgrows this
 * one.
 */

#include "ArenaBotsDirectives.h"
#include "ArenaBotsPerception.h"

namespace Arenabots
{

class TeamPlay
{
public:
    // Rewrites every roster entry's Directive in place. No-op until gate 5
    // (directives stay HOLD/GATES; the drill brain drives orbit directly).
    void Decide(PerceptionView const& view, Roster& roster);

    [[nodiscard]] MatchPhase Phase() const { return _phase; }

private:
    MatchPhase _phase = MatchPhase::GATES;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSTEAMPLAY_H
