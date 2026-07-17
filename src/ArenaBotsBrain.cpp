/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsBrain.h"

#include "Chat.h"
#include "Config.h"
#include "Log.h"
#include "Map.h"
#include "MotionMaster.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "StringFormat.h"

#include <algorithm>
#include <cmath>

namespace Arenabots
{

ArenaBrain* ArenaBrain::instance()
{
    static ArenaBrain instance;
    return &instance;
}

void ArenaBrain::LoadConfig()
{
    _enabled = sConfigMgr->GetOption<bool>("ArenaBots.Enable", true);
    _tickMs = std::clamp(sConfigMgr->GetOption<uint32>("ArenaBots.Brain.TickMs", 100), 50u, 200u);

    LOG_INFO("arenabots", "brain: config loaded (enabled={}, tick={}ms)", _enabled, _tickMs);
}

void ArenaBrain::Update(uint32 diff)
{
    if (!_enabled || _roster.empty())
        return;

    _timer += diff;
    if (_timer < _tickMs)
        return;

    _timer = 0;
    Think();
    IssueOrders();
}

void ArenaBrain::Think()
{
    for (auto& [guid, order] : _roster)
    {
        if (!order.orbiting)
            continue;

        Player* bot = ObjectAccessor::FindPlayer(guid);
        if (!bot || !bot->IsInWorld())
            continue;

        float cx = order.orbitCentre.GetPositionX();
        float cy = order.orbitCentre.GetPositionY();
        float ang = bot->GetExactDist2d(cx, cy) < 0.5f
            ? bot->GetOrientation()
            : std::atan2(bot->GetPositionY() - cy, bot->GetPositionX() - cx);
        float leadRad = std::clamp(order.orbitLead / order.orbitRadius, 0.3f, 1.6f);

        order.hasMove = true;
        order.moveTo.Relocate(
            cx + order.orbitRadius * std::cos(ang + leadRad),
            cy + order.orbitRadius * std::sin(ang + leadRad),
            order.orbitCentre.GetPositionZ());
    }
}

void ArenaBrain::IssueOrders()
{
    for (auto& [guid, order] : _roster)
    {
        if (!order.hasMove)
            continue;

        Player* bot = ObjectAccessor::FindPlayer(guid);
        if (!bot || !bot->IsInWorld() || !bot->IsAlive())
            continue;

        MotionMaster* mm = bot->GetMotionMaster();

        // Read-back: is our last physical order still standing? (design §3
        // amended by finding A1: verified every tick, reasserted on
        // deviation — an unconditional per-tick re-send restarts the client
        // spline every tick and renders as stutter.)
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
            continue;

        // A leg that vanished or was overwritten away from its endpoint is an
        // authority violation — exactly what the orbit test exists to catch.
        if (order.everIssued && !(legRunning && legOurs) && !nearLegEnd)
        {
            ++order.reasserts;
            LOG_INFO("arenabots", "A:REASSERT bot={} mmtop={} legRunning={} legOurs={} reasserts={}",
                bot->GetName(), uint32(mm->GetCurrentMovementGeneratorType()), legRunning, legOurs,
                order.reasserts);
        }

        float x = order.moveTo.GetPositionX();
        float y = order.moveTo.GetPositionY();
        float z = bot->GetMapHeight(x, y, order.moveTo.GetPositionZ() + 2.0f);
        if (z <= INVALID_HEIGHT)
            z = order.moveTo.GetPositionZ();

        mm->MovePoint(ARENABRAIN_MOVE_ORDER_ID, x, y, z);
        order.lastIssued.Relocate(x, y, z);
        order.everIssued = true;
        ++order.ordersIssued;

        LOG_DEBUG("arenabots", "A:MOVE-OK bot={} -> ({:.1f}, {:.1f}, {:.1f}) mmtop={} orders={}",
            bot->GetName(), x, y, z, uint32(mm->GetCurrentMovementGeneratorType()), order.ordersIssued);
    }
}

bool ArenaBrain::Enable(Player* bot, ChatHandler* handler)
{
    if (!bot)
        return false;

    auto [itr, fresh] = _roster.try_emplace(bot->GetGUID());
    if (!fresh)
    {
        if (handler)
            handler->PSendSysMessage("ArenaBrain: {} is already controlled.", bot->GetName());
        return false;
    }

    LOG_INFO("arenabots", "brain: enable {} ({})", bot->GetName(), bot->GetGUID().ToString());
    LogReadBack(bot, itr->second, "enable", handler);
    return true;
}

bool ArenaBrain::Disable(ObjectGuid guid, ChatHandler* handler)
{
    auto itr = _roster.find(guid);
    if (itr == _roster.end())
        return false;

    if (Player* bot = ObjectAccessor::FindPlayer(guid))
    {
        bot->GetMotionMaster()->Clear();
        bot->GetMotionMaster()->MoveIdle();

        LOG_INFO("arenabots", "brain: disable {} ({})", bot->GetName(), guid.ToString());
        if (handler)
            handler->PSendSysMessage("ArenaBrain: released {}.", bot->GetName());
    }
    else
    {
        LOG_INFO("arenabots", "brain: disable {} (offline)", guid.ToString());
        if (handler)
            handler->PSendSysMessage("ArenaBrain: released {} (offline).", guid.ToString());
    }

    _roster.erase(itr);
    return true;
}

void ArenaBrain::StartOrbit(float radius, float leadYards, ChatHandler* handler)
{
    if (_roster.empty())
    {
        if (handler)
            handler->SendSysMessage("ArenaBrain: no controlled bots — `.arenabots enable` one first.");
        return;
    }

    for (auto& [guid, order] : _roster)
    {
        Player* bot = ObjectAccessor::FindPlayer(guid);
        if (!bot || !bot->IsInWorld())
            continue;

        order.orbiting = true;
        order.orbitCentre.Relocate(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
        order.orbitRadius = radius;
        order.orbitLead = leadYards;
        order.everIssued = false;
        order.ordersIssued = 0;
        order.reasserts = 0;

        LOG_INFO("arenabots", "brain: orbit-start {} radius={:.1f} lead={:.1f}y centre=({:.1f}, {:.1f}, {:.1f})",
            bot->GetName(), radius, leadYards,
            order.orbitCentre.GetPositionX(), order.orbitCentre.GetPositionY(), order.orbitCentre.GetPositionZ());
        LogReadBack(bot, order, "orbit-start", handler);
    }
}

void ArenaBrain::StopOrbit(ChatHandler* handler)
{
    for (auto& [guid, order] : _roster)
    {
        if (!order.orbiting && !order.hasMove)
            continue;

        order.orbiting = false;
        order.hasMove = false;
        order.everIssued = false;

        if (Player* bot = ObjectAccessor::FindPlayer(guid))
        {
            bot->GetMotionMaster()->Clear();
            bot->GetMotionMaster()->MoveIdle();
            LOG_INFO("arenabots", "brain: orbit-stop {} after {} orders, {} reasserts",
                bot->GetName(), order.ordersIssued, order.reasserts);
            if (handler)
                handler->PSendSysMessage("ArenaBrain: stopped {} ({} orders, {} reasserts).",
                    bot->GetName(), order.ordersIssued, order.reasserts);
        }
    }
}

void ArenaBrain::ReportStatus(ChatHandler* handler)
{
    if (handler)
        handler->PSendSysMessage("ArenaBrain: enabled={} tick={}ms controlled={}", _enabled, _tickMs, _roster.size());

    LOG_INFO("arenabots", "brain: status enabled={} tick={}ms controlled={}", _enabled, _tickMs, _roster.size());

    for (auto& [guid, order] : _roster)
    {
        if (Player* bot = ObjectAccessor::FindPlayer(guid))
            LogReadBack(bot, order, "status", handler);
        else if (handler)
            handler->PSendSysMessage("READBACK[status] bot={} OFFLINE", guid.ToString());
    }
}

// The runtime read-back header (design §6.1): config claims are hypotheses
// until a log proves them. Every state change prints what is ACTUALLY
// running — motion generator per slot, position, tick — never what we
// believe we configured.
void ArenaBrain::LogReadBack(Player* bot, BotOrder const& order, char const* context, ChatHandler* handler)
{
    MotionMaster* mm = bot->GetMotionMaster();
    std::string line = Acore::StringFormat(
        "READBACK[{}] bot={} guid={} map={} pos=({:.1f}, {:.1f}, {:.1f}) tick={}ms mmtop={} slots(idle/active/controlled)={}/{}/{} orbiting={} orders={} reasserts={}",
        context, bot->GetName(), bot->GetGUID().ToString(), bot->GetMapId(),
        bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ(), _tickMs,
        uint32(mm->GetCurrentMovementGeneratorType()),
        uint32(mm->GetMotionSlotType(MOTION_SLOT_IDLE)),
        uint32(mm->GetMotionSlotType(MOTION_SLOT_ACTIVE)),
        uint32(mm->GetMotionSlotType(MOTION_SLOT_CONTROLLED)),
        order.orbiting, order.ordersIssued, order.reasserts);

    LOG_INFO("arenabots", "{}", line);
    if (handler)
        handler->SendSysMessage(line);
}

} // namespace Arenabots
