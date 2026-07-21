/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSMOVEPLANNER_H
#define MOD_ARENABOTS_ARENABOTSMOVEPLANNER_H

/*
 * GATE 3 (destination scoring) — the hide-nearest concept, ported from the
 * reference sim (docs/cat-and-mouse-concept-demo.html — port it, don't
 * re-derive it). Branches on Directive::objective:
 *
 *   KILL (chaser): dest = the focus target's tracked position, re-planned
 *   every tick. That is ALL a chaser does (sim: order = blue.pos).
 *
 *   HIDE (runner): one hide point per pillar — ON the pillar ring
 *   (surface-probed, gap ≈ body radius + 0.5), dead opposite the
 *   velocity-led nearest chaser, RayOccupiable-validated with ring-sample
 *   fallbacks — scored with the sim's three terms:
 *
 *     score = min over chasers (time-to-point)
 *           - own travel cost (detour-penalised when the straight line is blocked)
 *           + hysteresis for the current cover
 *
 *   NO transit exposure yet (gate 4) — "cut off vs 3" is expected and fine.
 *   The emergent orbit comes from re-targeting the opposite point every
 *   tick; never-caught vs one same-speed chaser needs no special code.
 */

#include "ArenaBotsDirectives.h"
#include "ArenaBotsPerception.h"

#include <unordered_map>
#include <unordered_set>

class Player;

namespace Arenabots
{

class MovePlanner
{
public:
    // GATE 5.4: also writes state.budget (the exported stay-window — the
    // engine's time-budget side of the handshake) and reads LAST tick's
    // state.castBid as a cast-anchored incumbency inside the argmax.
    [[nodiscard]] MoveOrder Plan(Player* bot, BotState& state, PerceptionView const& view);

private:
    MoveOrder PlanChase(Player* bot, BotState& state, Perception const& truth);
    MoveOrder PlanHide(Player* bot, BotState& state, Perception const& truth);
    MoveOrder PlanKeepAway(Player* bot, Position const& threat);

    // Per-bot pillar commitment: a swap must win for a sustained run of
    // ticks before the order changes — single-tick score flickers otherwise
    // become false-start jinks (17 one-tick flashes in run 2's log).
    struct CoverState
    {
        uint32 committed = 0xFFFFFFFF;
        uint32 pending = 0xFFFFFFFF;
        uint8 pendingTicks = 0;
        int8 ringDir = 0;       // current rotation direction on the hugged ring (+1 ccw / -1 cw)
    };

    std::unordered_map<ObjectGuid, CoverState> _cover;
    std::unordered_set<ObjectGuid> _warnedNoCover;

    // B9: chasers holding at melee reach (hysteresis between the hold and
    // resume radii so the boundary doesn't flap).
    std::unordered_set<ObjectGuid> _meleeHold;

    // Stealth-opener hold latch (drills 8/9, human priest): the hold-vs-
    // close decision races the shield/energy clock against TimeToClose of
    // a MOVING target — a human's strafing jitters the close-time across a
    // single threshold every tick, and each flip re-rolled the EQS (the
    // corner "glitch dance"). Two defences: entering a hold needs the
    // window clearly closed (+hysteresis margin), and a flipped posture
    // DWELLS — it cannot flip again for STEALTH_POSTURE_DWELL_MS, because
    // a jinking human spikes the TimeToClose estimate by >1s tick-to-tick
    // and no threshold band beats an unbounded estimator spike.
    struct StealthHoldState
    {
        bool holding = false;
        uint32 flipMs = 0;
    };
    std::unordered_map<ObjectGuid, StealthHoldState> _stealthHold;
    bool LatchStealthHold(ObjectGuid guid, bool want);

    // Last ordered destination per HIDE bot (previous tick at worst) — the
    // INTERCEPT chase style camps its focus target's intended hide point,
    // the sim's green hunter with the brain's perfect information.
    std::unordered_map<ObjectGuid, Position> _plannedDest;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSMOVEPLANNER_H
