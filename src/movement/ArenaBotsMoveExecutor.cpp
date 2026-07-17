/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// GATE 1 ✅ — the verify-reassert loop, moved verbatim from
// ArenaBrain::IssueOrders (finding A1).

#include "ArenaBotsMoveExecutor.h"

#include "ArenaBotsFightLog.h"
#include "Log.h"
#include "Map.h"
#include "MotionMaster.h"
#include "Player.h"

#include <algorithm>
#include <limits>

namespace Arenabots
{

void MoveExecutor::Execute(Player* bot, BotOrder& order, FightLog& log)
{
    if (!order.move.active)
        return;

    // Feared/stunned/confused/charging: the engine owns movement — issuing
    // against it is wasted (and fear's fleeing generator is not an
    // arbitration bug). The first re-issue after control returns is
    // likewise forgiven, not counted as a reassert.
    if (bot->HasUnitState(UNIT_STATE_LOST_CONTROL))    // includes stunned/feared/confused (CONTROLLED) + charging
    {
        order.lostControl = true;
        return;
    }

    // A hard cast in progress owns her feet: a move order would cancel it,
    // and the cast executor only starts one the planner's safety window
    // paid for. Reuses the lost-control forgiveness so the resume re-issue
    // is not counted as a reassert.
    if (bot->HasUnitState(UNIT_STATE_CASTING))
    {
        order.lostControl = true;
        return;
    }

    MotionMaster* mm = bot->GetMotionMaster();

    // Read-back: is our last physical order still standing? (design §3
    // amended by finding A1: verified every tick, reasserted on deviation —
    // an unconditional per-tick re-send restarts the client spline every
    // tick and renders as stutter.)
    bool legRunning = false;
    bool legOurs = false;
    if (order.everIssued && mm->GetCurrentMovementGeneratorType() == POINT_MOTION_TYPE)
    {
        legRunning = true;
        float dx, dy, dz;
        if (mm->GetDestination(dx, dy, dz))
            legOurs = order.lastIssued.GetExactDist2d(dx, dy) < 0.5f;
    }

    // Orbit keeps the gate-1 carrot cadence. Planner legs run at PRECISION
    // cadence (A23, Mike's directive: bots that are TOO GOOD first,
    // aesthetics later): the 1.2y re-issue quantum was the gate-1
    // anti-stutter guard hard-coded as a movement property — the reference
    // sim re-orders every 50ms and so do we now. Spline-restart shimmer is
    // an accepted cost until a dedicated smoothing pass.
    float const refreshDist = order.orbiting ? std::max(2.0f, order.orbitLead * 0.4f) : 0.25f;
    bool const nearLegEnd =
        bot->GetExactDist2d(order.lastIssued.GetPositionX(), order.lastIssued.GetPositionY()) <= refreshDist;

    // Planner legs: how far the ordered destination has drifted from the
    // last physical order. Sub-refresh slides ride the current spline (no
    // stutter); a real plan change re-issues mid-leg (invariant a). Orbit
    // legs keep the pure carrot cadence — the gate-1 regression must not
    // change shape.
    float const destDrift = order.everIssued
        ? order.lastIssued.GetExactDist2d(order.move.dest.GetPositionX(), order.move.dest.GetPositionY())
        : std::numeric_limits<float>::max();

    // Planted: the plan still points at the last physical order and either
    // the bot stands on it or its leg already ran to completion — nothing to
    // send (a per-tick MovePoint to your own feet renders as stutter-in-
    // place, and re-sending a finished leg can never move the bot further).
    // A23: epsilon tightened 1.0y → 0.25y — she corrects sub-yard drift.
    if (!order.orbiting && destDrift <= 0.25f
        && ((!legRunning && nearLegEnd)
            || bot->GetExactDist2d(order.move.dest.GetPositionX(), order.move.dest.GetPositionY()) <= 0.25f))
        return;

    // Order standing and the leg not nearly consumed: nothing to send.
    if (order.everIssued && legRunning && legOurs && !nearLegEnd
        && (order.orbiting || destDrift <= refreshDist))
        return;

    // Fresh out of CC: the fleeing/stun generator legitimately replaced our
    // leg — re-issue without judgement and clear the flag.
    if (order.lostControl)
    {
        order.lostControl = false;
    }
    // A leg that vanished or was overwritten away from its endpoint is an
    // authority violation — exactly what the orbit test exists to catch.
    else if (order.everIssued && !(legRunning && legOurs) && !nearLegEnd)
    {
        ++order.reasserts;
        LOG_INFO("arenabots", "A:REASSERT bot={} mmtop={} legRunning={} legOurs={} reasserts={}",
            bot->GetName(), uint32(mm->GetCurrentMovementGeneratorType()), legRunning, legOurs,
            order.reasserts);
        log.Event("A:REASSERT", bot->GetName());
    }

    float x = order.move.dest.GetPositionX();
    float y = order.move.dest.GetPositionY();
    float z = bot->GetMapHeight(x, y, order.move.dest.GetPositionZ() + 2.0f);
    if (z <= INVALID_HEIGHT)
        z = order.move.dest.GetPositionZ();

    mm->MovePoint(ARENABRAIN_MOVE_ORDER_ID, x, y, z);
    order.lastIssued.Relocate(x, y, z);
    order.everIssued = true;
    ++order.ordersIssued;

    LOG_DEBUG("arenabots", "A:MOVE-OK bot={} -> ({:.1f}, {:.1f}, {:.1f}) mmtop={} orders={}",
        bot->GetName(), x, y, z, uint32(mm->GetCurrentMovementGeneratorType()), order.ordersIssued);
}

} // namespace Arenabots
