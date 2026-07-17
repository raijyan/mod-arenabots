/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSDIFFICULTY_H
#define MOD_ARENABOTS_ARENABOTSDIFFICULTY_H

/*
 * GATE 6 — the difficulty filter. CHEAT FIRST, HUMANISE LATER
 * (docs/arenabrain-design.md §4d): the brain always plays its perfect game;
 * difficulty is deliberate degradation applied at exactly TWO choke points —
 * what the planners may see (FilterPerception) and what the executors may do
 * (FilterOrders). No knob is ever read inside decision code; ccChainDepth /
 * stratagemTier reach TeamPlay only through the PerceptionView capability
 * fields, which this filter owns. Every intervention is logged DIFF:* so a
 * fight log always explains why a bot "missed" something.
 *
 * Ships as a WORKING IDENTITY PASS-THROUGH so the pipeline shape is real
 * from gate 2 onward.
 */

#include "ArenaBotsDirectives.h"
#include "ArenaBotsPerception.h"

namespace Arenabots
{

class FightLog;

class DifficultyFilter
{
public:
    struct Profile
    {
        uint32 reactionLatencyMs = 0;       // orders held in a timestamped delay queue before emission
        float aimErrorYd = 0.0f;            // move-destination perturbation (intentional movement mistakes)
        float mistakeRate = 0.0f;           // p(an eligible cast is fumbled: skipped, or a plausible-but-worse entry)
        float jukeProbability = 1.0f;       // interrupt-juke discipline (1 = never baited)
        uint8 ccChainDepth = 255;           // max CC links TeamPlay may plan
        uint8 ledgerFidelity = 0;           // 0 = perfect info … N = observed-only inference
        float positioningDiscipline = 1.0f; // hysteresis inflation / candidate thinning
        uint8 stratagemTier = 255;          // basic / skilled / cutthroat play unlock
    };

    void SetProfile(Profile const& profile) { _profile = profile; }
    [[nodiscard]] Profile const& GetProfile() const { return _profile; }

    // Choke point IN: what the planners may see this tick.
    [[nodiscard]] PerceptionView FilterPerception(Perception const& truth) const;

    // Choke point OUT: delay / perturb / veto the desired orders in place.
    void FilterOrders(uint32 now, ObjectGuid bot, BotOrder& desired, FightLog& log);

private:
    Profile _profile;   // defaults = identity (top-tier play)
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSDIFFICULTY_H
