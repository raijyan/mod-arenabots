/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSEQS_H
#define MOD_ARENABOTS_ARENABOTSEQS_H

/*
 * L1/L2 — stochastic tactical positioning (perception-and-opening-movement-
 * design §L1/L2). Candidate destinations are generated (8-ring at the
 * commit-horizon radius + 4 biased: objective, continuation, rear arc,
 * cover), pre-filtered to tactically valid (occupiable, never inside a
 * detection boundary, never away from the objective), scored on
 * position − exposure + cover − novelty, then SAMPLED from the top-K via
 * urand/frand — top-K = sane, sampled = unpredictable.
 *
 * Commit discipline (Mike's redline): sampling happens only at COMMIT
 * EVENTS (first call, mode change, sight change, objective displaced,
 * waypoint arrival, revalidation failure); the ~600ms revalidate between
 * events only confirms the committed point still holds. Novelty is
 * SEQUENCE-level: the chosen arc is remembered (last 2, per bot, across
 * matches) and penalised only when a NEW approach starts — within one
 * approach the bot is smooth and committed, because per-step jitter is the
 * bot tell, not the human one.
 *
 * Class-agnostic: objective / standoff / arriveRadius vocabulary only.
 */

#include "ArenaBotsDirectives.h"
#include "Position.h"

class Player;

namespace Arenabots
{

class Perception;
struct VisibleView;

enum class EqsMode : uint8
{
    HOLD,       // wait near the standoff ring around the objective, unseen
    CLOSE,      // advance toward arriveRadius of the objective, on a curve
    // Test 2 — the defensive dual: a bot facing a threat it CANNOT SEE
    // (roster says stealthies exist; the view says none visible) postures
    // instead of chasing truth it doesn't own. Exposure dominates: hug
    // cover so no unseen opener comes from an arc it cannot watch, keep
    // the ally heal-range + LoS floor, never stand in the open.
    GUARD
};

struct EqsQuery
{
    EqsMode mode = EqsMode::HOLD;
    Position objective;             // the focus target's position (GUARD: anchor)
    float objVx = 0.0f;             // its velocity — CLOSE times the lead-intercept
    float objVy = 0.0f;
    float objFacing = 0.0f;         // its orientation — the rear-arc bias candidate
    float standoffYd = 18.0f;       // HOLD: preferred ring radius
    float arriveRadius = 9.0f;      // CLOSE: range to arrive within
    // GUARD: the ally floor — stay healable (range + LoS). Absent in the
    // solo drills; live in pair/2v2.
    bool hasAlly = false;
    Position ally;
};

// Picks (or re-confirms) the committed destination for this bot. Returns
// false when no valid candidate exists (caller keeps its legacy geometry).
// `note` is stamped fresh on every new commit for the fight log.
bool EqsPickDest(Player* bot, Perception const& truth, VisibleView const* view,
                 EqsQuery const& q, Position& dest, EqsNote& note);

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSEQS_H
