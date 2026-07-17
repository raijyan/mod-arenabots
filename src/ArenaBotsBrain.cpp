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

namespace
{
    constexpr float TWO_PI = 6.2831853f;
}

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

        order.orbitAngle += order.orbitStep;
        if (order.orbitAngle > TWO_PI)
            order.orbitAngle -= TWO_PI;

        order.hasMove = true;
        order.moveTo.Relocate(
            order.orbitCentre.GetPositionX() + order.orbitRadius * std::cos(order.orbitAngle),
            order.orbitCentre.GetPositionY() + order.orbitRadius * std::sin(order.orbitAngle),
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

        float x = order.moveTo.GetPositionX();
        float y = order.moveTo.GetPositionY();
        float z = bot->GetMapHeight(x, y, order.moveTo.GetPositionZ() + 2.0f);
        if (z <= INVALID_HEIGHT)
            z = order.moveTo.GetPositionZ();

        // Re-issued every tick, unconditionally (design §3): if anything
        // else stomps the generator, the next tick reasserts it and the
        // read-back log shows the fight.
        bot->GetMotionMaster()->MovePoint(ARENABRAIN_MOVE_ORDER_ID, x, y, z);
        ++order.ordersIssued;

        LOG_DEBUG("arenabots", "A:MOVE-OK bot={} -> ({:.1f}, {:.1f}, {:.1f}) mmtop={} orders={}",
            bot->GetName(), x, y, z,
            uint32(bot->GetMotionMaster()->GetCurrentMovementGeneratorType()), order.ordersIssued);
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

void ArenaBrain::StartOrbit(float radius, uint32 periodMs, ChatHandler* handler)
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
        order.orbitStep = TWO_PI * float(_tickMs) / float(periodMs);
        order.orbitAngle = 0.0f;
        order.ordersIssued = 0;

        LOG_INFO("arenabots", "brain: orbit-start {} radius={:.1f} period={}ms step={:.4f}rad/tick centre=({:.1f}, {:.1f}, {:.1f})",
            bot->GetName(), radius, periodMs, order.orbitStep,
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

        if (Player* bot = ObjectAccessor::FindPlayer(guid))
        {
            bot->GetMotionMaster()->Clear();
            bot->GetMotionMaster()->MoveIdle();
            LOG_INFO("arenabots", "brain: orbit-stop {} after {} orders", bot->GetName(), order.ordersIssued);
            if (handler)
                handler->PSendSysMessage("ArenaBrain: stopped {} ({} orders issued).", bot->GetName(), order.ordersIssued);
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
        "READBACK[{}] bot={} guid={} map={} pos=({:.1f}, {:.1f}, {:.1f}) tick={}ms mmtop={} slots(idle/active/controlled)={}/{}/{} orbiting={} orders={}",
        context, bot->GetName(), bot->GetGUID().ToString(), bot->GetMapId(),
        bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ(), _tickMs,
        uint32(mm->GetCurrentMovementGeneratorType()),
        uint32(mm->GetMotionSlotType(MOTION_SLOT_IDLE)),
        uint32(mm->GetMotionSlotType(MOTION_SLOT_ACTIVE)),
        uint32(mm->GetMotionSlotType(MOTION_SLOT_CONTROLLED)),
        order.orbiting, order.ordersIssued);

    LOG_INFO("arenabots", "{}", line);
    if (handler)
        handler->SendSysMessage(line);
}

} // namespace Arenabots
