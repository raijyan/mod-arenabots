/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSBRAIN_H
#define MOD_ARENABOTS_ARENABOTSBRAIN_H

#include "ObjectGuid.h"
#include "Position.h"

#include <unordered_map>

class ChatHandler;
class Player;

/*
 * ArenaBrain — one brain, many bodies (docs/arenabrain-design.md §3).
 *
 * The brain runs on a fixed tick and computes orders for every controlled
 * bot centrally; bots do not negotiate. Orders crossing the brain/core
 * boundary are idempotent absolute state (a coordinate to stand at, a cast
 * to make), re-issued every tick, unconditionally — never deltas, never
 * once-and-wait.
 *
 * Build order (design §5) — currently at gate 1, the AUTHORITY TEST: a bot
 * must trace a clean circle via re-issued MovePoint while attacked, with the
 * brain as sole MotionMaster writer, before ANY geometry work is permitted.
 *
 * The brain is a process-wide singleton for now; when match lifecycle
 * arrives (`.arenabots enable` on arena entry), instancing per match — and
 * possibly ticking from the map update instead of the world update — is the
 * expected evolution.
 *
 * Everything lives in namespace Arenabots and file names carry the module
 * prefix: all modules compile into one target with a shared include path,
 * and mod-playerbots ships its own (legacy, post-mortem) ArenaBrain.h whose
 * names must not collide with ours.
 */

namespace Arenabots
{

// Distinctive point-move id so brain-issued moves are identifiable in logs.
constexpr uint32 ARENABRAIN_MOVE_ORDER_ID = 0xB071;

struct BotOrder
{
    // Idempotent movement order: the absolute coordinate to hold or reach.
    bool hasMove = false;
    Position moveTo;

    // Authority test (gate 1): orbit a fixed centre. The circle must be
    // clean before any other movement logic is written. The carrot leads the
    // bot's ACTUAL ring bearing, so the circle is emergent — knockbacks and
    // roots change where the bot is, never where the ring is.
    bool orbiting = false;
    Position orbitCentre;
    float orbitRadius = 10.0f;
    float orbitLead = 8.0f;     // carrot arc-distance ahead of the bot, yards

    // Physical-order bookkeeping (finding A1): the LOGICAL order stands every
    // tick, but a spline is only re-sent when read-back shows it is not
    // standing or the leg is nearly consumed — an unconditional per-tick
    // MovePoint restarts the client spline every tick and renders as a
    // constant stutter-step.
    Position lastIssued;
    bool everIssued = false;
    uint32 ordersIssued = 0;
    uint32 reasserts = 0;       // authority violations observed and repaired
};

class ArenaBrain
{
public:
    static ArenaBrain* instance();

    void LoadConfig();
    void Update(uint32 diff);

    bool Enable(Player* bot, ChatHandler* handler);
    bool Disable(ObjectGuid guid, ChatHandler* handler);
    void StartOrbit(float radius, float leadYards, ChatHandler* handler);
    void StopOrbit(ChatHandler* handler);
    void ReportStatus(ChatHandler* handler);

    [[nodiscard]] bool IsControlled(ObjectGuid guid) const { return _roster.contains(guid); }

private:
    void Think();
    void IssueOrders();
    void LogReadBack(Player* bot, BotOrder const& order, char const* context, ChatHandler* handler = nullptr);

    bool _enabled = true;
    uint32 _tickMs = 100;
    uint32 _timer = 0;
    std::unordered_map<ObjectGuid, BotOrder> _roster;
};

} // namespace Arenabots

#define sArenaBrain Arenabots::ArenaBrain::instance()

#endif // MOD_ARENABOTS_ARENABOTSBRAIN_H
