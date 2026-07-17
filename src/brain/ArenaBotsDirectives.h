/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSDIRECTIVES_H
#define MOD_ARENABOTS_ARENABOTSDIRECTIVES_H

/*
 * The order model — everything that crosses the brain/engine boundary.
 * GATE 2 wires CastOrder; MoveOrder + bookkeeping are live since gate 1.
 * Implements docs/arenabrain-design.md §3 (idempotent absolute state,
 * verified every tick, reasserted on deviation — finding A1).
 */

#include "ObjectGuid.h"
#include "Position.h"
#include "SharedDefines.h"

#include <unordered_map>

namespace Arenabots
{

// Distinctive point-move id so brain-issued moves are identifiable in logs.
constexpr uint32 ARENABRAIN_MOVE_ORDER_ID = 0xB071;

// Team-layer state machine (GATE 5) — design doc §4c.
enum class MatchPhase : uint8
{
    GATES,
    OPENER,
    NEUTRAL,
    KILL_WINDOW,
    TURTLE,
    RESET
};

// What the team layer wants ONE bot doing right now (GATE 5).
enum class Objective : uint8
{
    HOLD,       // stand ground / free-cast
    HIDE,       // break LoS, hug cover
    PEEL,       // get the assigned enemy off the assigned ally
    PRESSURE,   // damage the focus without committing cooldowns
    KILL,       // full commit on the focus
    ESCAPE      // personal survival overrides the plan
};

// How a KILL-objective chaser pursues — the reference sim's three hunter
// brains (yellow/green/purple). The pincer emerges from mixing styles.
enum class ChaseStyle : uint8
{
    DIRECT,     // order = target's position, every tick
    INTERCEPT,  // camp the runner's INTENDED hide point (perfect info)
    LEAD        // lead the target's velocity, lead shrinking to zero up close
};

// Team layer → one bot, recomputed per tick (GATE 5).
struct Directive
{
    Objective objective = Objective::HOLD;
    MatchPhase phase = MatchPhase::GATES;
    ChaseStyle chaseStyle = ChaseStyle::DIRECT;
    ObjectGuid focus;           // kill target (or heal target for healers)
    ObjectGuid ccAssignment;    // victim this bot should CC, if any
    uint8 ccDrSchool = 0;       // DR group the planned CC belongs to
};

// Idempotent movement order: the absolute coordinate to hold or reach.
struct MoveOrder
{
    bool active = false;
    Position dest;
    float facing = 0.0f;        // 0 = pathing decides; else the humaniser holds this facing (strafe)
    uint32 reasonTag = 0;       // planner-assigned tag for the fight log
};

// Idempotent cast order: spell + target, re-verified until it lands (GATE 2).
struct CastOrder
{
    bool active = false;
    uint32 spellId = 0;
    ObjectGuid target;
    uint16 kitEntry = 0;        // index into the kit that picked it (for CAST-PICK logs)
};

// Everything the brain holds per bot: the standing orders plus the physical-
// emission bookkeeping (finding A1: the LOGICAL order stands every tick; a
// spline/cast is only re-sent when read-back shows it is not standing).
struct BotOrder
{
    MoveOrder move;
    CastOrder cast;

    // Authority test (gate 1, kept as the permanent regression drill): orbit
    // a fixed centre via a bearing-led carrot.
    bool orbiting = false;
    Position orbitCentre;
    float orbitRadius = 10.0f;
    float orbitLead = 8.0f;     // carrot arc-distance ahead of the bot, yards

    // Physical-order bookkeeping.
    Position lastIssued;
    bool everIssued = false;
    bool lostControl = false;   // was CC'd last tick — first recovery re-issue is not a violation
    uint32 ordersIssued = 0;
    uint32 reasserts = 0;       // authority violations observed and repaired
};

struct BotState
{
    Directive directive;
    BotOrder order;
    TeamId team = TEAM_NEUTRAL;     // arena side; opponents = the other team's tracks
};

using Roster = std::unordered_map<ObjectGuid, BotState>;

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSDIRECTIVES_H
