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

namespace Arenabots
{

void MoveExecutor::Execute(Player* bot, BotOrder& order, FightLog& log)
{
    if (!order.move.active)
        return;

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

    float const refreshDist = std::max(2.0f, order.orbitLead * 0.4f);
    bool const nearLegEnd =
        bot->GetExactDist2d(order.lastIssued.GetPositionX(), order.lastIssued.GetPositionY()) <= refreshDist;

    // Order standing and the leg not nearly consumed: nothing to send.
    if (order.everIssued && legRunning && legOurs && !nearLegEnd)
        return;

    // A leg that vanished or was overwritten away from its endpoint is an
    // authority violation — exactly what the orbit test exists to catch.
    if (order.everIssued && !(legRunning && legOurs) && !nearLegEnd)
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
