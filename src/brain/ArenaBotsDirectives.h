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

    // The passive↔aggressive scalar (docs/positioning-and-aggression-design.md
    // Part 2). ONE dial in [-1,+1] that re-weights the CLOSED term registry —
    // it never spawns a term. 0 = neutral (identity; existing benches
    // unchanged). +1 = fully aggressive (commit for the kill, discount own
    // survival/reserve); -1 = fully passive (survive, pool, position safe).
    //   aggression = baselineAggression (per-bot, static) + momentum (per-team,
    //   dynamic). AssignRole seeds the baseline; TeamPlay::Decide recomputes
    //   the effective `aggression` each tick from the team advantage signal.
    // The ENGINE reads `aggression` (effective); `baselineAggression` is kept
    // so the split is observable (log "aggression=0.8 (base 0.3 + mom 0.5)").
    float aggression = 0.0f;             // effective — what Weighted() re-weights on
    float baselineAggression = 0.0f;     // static per-bot temperament (the momentum floor)
};

// Idempotent movement order: the absolute coordinate to hold or reach.
struct MoveOrder
{
    bool active = false;
    Position dest;
    // Layer A (facing-and-positioning-design.md) — facing decoupled from heading.
    // When holdFacing, the Humaniser holds `facing` (an absolute angle) while the
    // leg travels, and prices the leg by the heading-vs-facing angle: forward /
    // strafe run full (7.0), backpedal at MOVE_RUN_BACK (4.5). When false, the
    // leg faces its own movement direction (default — today's behaviour).
    float facing = 0.0f;        // desired absolute facing angle (radians) when holdFacing
    bool holdFacing = false;    // strafe/backpedal: hold `facing` instead of facing the heading
    uint32 reasonTag = 0;       // planner-assigned tag for the fight log
};

// Idempotent cast order: spell + target, re-verified until it lands (GATE 2).
struct CastOrder
{
    bool active = false;
    uint32 spellId = 0;
    ObjectGuid target;
    uint16 kitEntry = 0;        // index into the kit that picked it (for CAST-PICK logs)

    // GATE 5 abort path: ONE-SHOT, consumed by the executor on the
    // interrupt — never part of the re-verified standing state, or the
    // idempotent re-check would re-interrupt every tick including the
    // replacement cast.
    bool abortCurrent = false;
};

// GATE 5.4 — the time-budget handshake, movement's side: MovePlanner
// writes every tick (same tick the engine reads). All clocks are
// release-then-travel with the closer-flight collapse (A11/A18) — the
// same arithmetic the hide scorer prices candidates with.
struct MoveBudget
{
    static constexpr float FREE_SEC = 3600.0f;      // no computed threat window (HOLD / defaulted)

    float stayWindowSec = FREE_SEC;     // stand still NOW -> first contact in N sec, at the CURRENT pos
    float destWindowSec = FREE_SEC;     // the same clock at the ordered dest, on arrival
    float repositionGainSec = 0.0f;     // best stay-window within ~1 GCD of movement, minus stayWindowSec
    uint32 computedMs = 0;              // 0 = defaulted, never computed — the log must not lie
};

// The engine's side, read by MovePlanner NEXT tick (one-tick lag, 50ms —
// below every relevant clock): "the winning line still needs holdSec of
// stillness, worth valueSec in score-seconds over its best moving
// alternative". Movement's argmax — not a veto — decides.
struct CastBid
{
    bool active = false;
    float holdSec = 0.0f;
    float valueSec = 0.0f;
    uint32 spellId = 0;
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
    float lastIssuedFacing = 0.0f;  // Layer A: facing of the last emitted strafe/backpedal leg (drift → re-emit)
    bool everIssued = false;
    bool lostControl = false;   // was CC'd last tick — first recovery re-issue is not a violation
    uint32 ordersIssued = 0;
    uint32 reasserts = 0;       // authority violations observed and repaired
};

// GATE 5.5 — what the engine last decided, surfaced for the fight log's
// per-tick columns (flap diagnosis = planAgeTicks, the same idiom that
// caught movement's stutter-in-place).
struct PlanTelemetry
{
    uint32 firstSpell = 0;
    uint32 secondSpell = 0;
    float score = 0.0f;
    uint32 ageTicks = 0;
};

// L1/L2 EQS — the last positioning commit, surfaced for the fight log (one
// EQS event per commit: the brain logs when `fresh` and clears it). The
// drill loop reads WHERE she committed and WHY the score chose it.
struct EqsNote
{
    bool fresh = false;
    char mode = '?';        // 'H' hold / 'C' close
    float x = 0.0f;
    float y = 0.0f;
    float bearingDeg = 0.0f;
    float score = 0.0f;
    float exposure = 0.0f;  // the exposure term of the winning candidate
    bool novelPath = false; // novelty penalty was live (a new-sequence commit)
    uint8 candidates = 0;   // valid candidates the sample drew from
};

struct BotState
{
    Directive directive;
    BotOrder order;
    TeamId team = TEAM_NEUTRAL;     // arena side; opponents = the other team's tracks

    // GATE 5.4 handshake state (see MoveBudget/CastBid above).
    MoveBudget budget;
    CastBid castBid;
    PlanTelemetry plan;
    EqsNote eqs;
};

using Roster = std::unordered_map<ObjectGuid, BotState>;

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSDIRECTIVES_H
