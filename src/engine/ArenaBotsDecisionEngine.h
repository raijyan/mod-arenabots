/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSDECISIONENGINE_H
#define MOD_ARENABOTS_ARENABOTSDECISIONENGINE_H

/*
 * GATE 5.5 — the decision engine: at each decision point, enumerate
 * candidates from the ability book, search depth-searchDepth plan-lines
 * over a cheap clock-only WorldSnapshot, score terminals with the closed
 * eight-term registry, emit the best line's first action as the CastOrder
 * and bid movement for the stillness it needs (CastBid).
 *
 * Re-derived every decision point (sample-don't-solve — the movement
 * planner's proven architecture lifted from one destination to a 2-slot
 * sequence); incumbency + PLAN/PLAN-SWITCH logging guard against flap.
 *
 * TWO-SPEED (compute budget: target <=0.5ms/bot worst): a full search
 * runs only when the GCD slot is about to open, a cast is completing, or
 * an invalidation event fires (focus death, HP shock, stay-window
 * collapse below the standing need, directive change, hazard clock
 * crossing zero, enemy CC flip). Other ticks cheaply revalidate the
 * standing line and run the abort compare.
 *
 * Directives enter as term WEIGHTS, never gates — the team layer (next
 * gate) will change what bots value, never how they search.
 */

#include "ArenaBotsDirectives.h"
#include "ArenaBotsPlanLine.h"

#include <string>
#include <unordered_map>

class Player;

namespace Arenabots
{

class FightLog;
struct PerceptionView;

// One-shot `.arenabots explain` flag: the next full search for this bot
// dumps every evaluated line with its full TermBreakdown as PLAN-REPLAY.
void RequestPlanExplain(ObjectGuid bot);

class DecisionEngine
{
public:
    // searchDepth: 0 = caller keeps the legacy priority walk (ablation
    // baseline — the engine is not consulted), 1 = reactive utility,
    // 2 = act + follow-up (v1 default), 3 = compiled-in rogue upgrade.
    [[nodiscard]] CastOrder Decide(Player* bot, BotState& state, PerceptionView const& view,
        uint8 searchDepth, FightLog& log);

private:
    struct Standing
    {
        bool has = false;
        PlanLine line;
        uint32 sinceMs = 0;
        uint32 ageTicks = 0;
        float neededWindowSec = 0.0f;   // stillness the line still needs (invalidation trigger)
        float lastBidValue = 0.0f;      // cheap-tick bid upkeep
        float lastHp = 0.0f;
        ObjectGuid lastFocus;
        bool lastAnyCcd = false;
        bool lastCloserArmed = false;
        bool lastKickArmed = false;
        bool lastAnyCasting = false;
        uint32 castStartMs = 0;         // observed start of our own cast (remaining-time tracking)
        uint32 castSpellId = 0;
        uint32 busyUntilMs = 0;         // MOVE/HOLD slot pacing: no idle full search inside it
        uint32 nextClockEdgeMs = 0;     // B16: earliest own-button unlock (cd or aura gate) — full-search trigger
        uint32 lastCcPassMs = 0;        // throttle for the CC-PASS tracer (run-11 held scream)
        // Oracle-refusal backoff: buttons the server just refused, keyed
        // spellId → grey-out expiry. A SET, not one slot — W6's Shield
        // Wall/Shield Block storm proved two ping-ponging refused spells
        // defeat a single slot (each refusal overwrote the other's grey-
        // out, so the argmax re-picked whichever was live). Pruned on write.
        std::unordered_map<uint32, uint32> refusedUntilMs;
        std::string lastPlanLog;        // transition filter for PLAN lines
        std::string lastOracleMiss;     // transition filter for ORACLE-MISS
    };

    std::unordered_map<ObjectGuid, Standing> _standing;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSDECISIONENGINE_H
