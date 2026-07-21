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
#include <cmath>
#include <limits>

namespace Arenabots
{

namespace
{
    // Layer A (facing-and-positioning-design.md): a hold-facing leg decouples
    // facing from heading. Price by the heading-vs-facing angle:
    constexpr float FACING_FORWARD_EPS = 0.26f;             // ~15°: facing ≈ heading → plain forward leg
    constexpr float FACING_DRIFT_RAD   = 0.20f;             // ~11°: held facing drifted from last emit → re-issue
    constexpr float BACKPEDAL_DELTA    = float(M_PI) * 0.5f; // heading >90° off facing = backward → MOVE_RUN_BACK

    // Smallest signed angle a−b, folded to [-pi, pi].
    float AngleDelta(float a, float b)
    {
        float d = a - b;
        while (d > float(M_PI))
            d -= 2.0f * float(M_PI);
        while (d < -float(M_PI))
            d += 2.0f * float(M_PI);
        return d;
    }
}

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
    // cadence (A23, directive: bots that are TOO GOOD first,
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

    // Layer A: while a hold-facing leg runs, a drifted desired facing (the target
    // moved) must re-issue — the dest is unchanged, so without this the held
    // facing would coast on a stale angle and the strafe would stop tracking.
    bool const facingDrifted = order.move.holdFacing && order.everIssued
        && std::fabs(AngleDelta(order.move.facing, order.lastIssuedFacing)) > FACING_DRIFT_RAD;

    // Planted: the plan still points at the last physical order and either
    // the bot stands on it or its leg already ran to completion — nothing to
    // send (a per-tick MovePoint to your own feet renders as stutter-in-
    // place, and re-sending a finished leg can never move the bot further).
    // A23: epsilon tightened 1.0y → 0.25y — she corrects sub-yard drift.
    if (!order.orbiting && destDrift <= 0.25f
        && ((!legRunning && nearLegEnd)
            || bot->GetExactDist2d(order.move.dest.GetPositionX(), order.move.dest.GetPositionY()) <= 0.25f))
        return;

    // Order standing and the leg not nearly consumed: nothing to send — unless
    // the held facing drifted (Layer A), which re-issues to track the target.
    if (order.everIssued && legRunning && legOurs && !nearLegEnd
        && (order.orbiting || destDrift <= refreshDist) && !facingDrifted)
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

    // Layer A realisation: a hold-facing leg whose heading differs from the
    // desired facing is a STRAFE (full run) or BACKPEDAL (MOVE_RUN_BACK) — emit
    // the leg with a held facing (orientation) and the priced speed. Otherwise
    // (facing ≈ heading, or no hold order) fall to the plain forward leg, byte-
    // for-byte today's behaviour so the A1 authority loop is untouched.
    float const heading = bot->GetAngle(x, y);
    float const faceDelta = order.move.holdFacing ? std::fabs(AngleDelta(heading, order.move.facing)) : 0.0f;
    if (order.move.holdFacing && faceDelta > FACING_FORWARD_EPS)
    {
        float const speed = faceDelta > BACKPEDAL_DELTA ? bot->GetSpeed(MOVE_RUN_BACK) : 0.0f;  // 0 = default run
        float ori = order.move.facing;
        if (ori <= 0.0f)
            ori = 0.0001f;      // the core applies SetFacing only for orientation > 0
        mm->MovePoint(ARENABRAIN_MOVE_ORDER_ID, x, y, z, FORCED_MOVEMENT_NONE, speed, ori, true, true);
        order.lastIssuedFacing = order.move.facing;
    }
    else
    {
        mm->MovePoint(ARENABRAIN_MOVE_ORDER_ID, x, y, z);
        order.lastIssuedFacing = heading;
    }
    order.lastIssued.Relocate(x, y, z);
    order.everIssued = true;
    ++order.ordersIssued;

    LOG_DEBUG("arenabots", "A:MOVE-OK bot={} -> ({:.1f}, {:.1f}, {:.1f}) mmtop={} orders={} facing={}",
        bot->GetName(), x, y, z, uint32(mm->GetCurrentMovementGeneratorType()), order.ordersIssued,
        order.move.holdFacing && faceDelta > FACING_FORWARD_EPS
            ? (faceDelta > BACKPEDAL_DELTA ? "backpedal" : "strafe") : "forward");
}

} // namespace Arenabots
