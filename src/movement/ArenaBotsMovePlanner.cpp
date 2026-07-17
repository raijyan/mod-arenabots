/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsMovePlanner.h"

#include "ArenaBotsCoverData.h"
#include "Log.h"
#include "Map.h"
#include "Player.h"

#include <cmath>
#include <limits>

namespace Arenabots
{

namespace
{
// Lead the nearest chaser by its measured velocity: the hide point faces
// where the chaser will be, not where it was (sim spec: "opposite the
// velocity-led nearest chaser").
constexpr float THREAT_LEAD_SEC = 0.5f;

// Tight hug ON the stone: body radius + 0.5 (sitting yards off is the old
// bug — the pillar only shadows a runner pressed against it).
constexpr float HIDE_GAP = 1.0f;

// The probe ray starts this far outside the authored corner extent, so it
// begins in guaranteed-clear air on every bearing.
constexpr float PROBE_START = 3.0f;

// Sim's +50px stay-put bonus, converted to score units (seconds of travel).
constexpr float HYSTERESIS_SEC = 0.5f;

// Bearing offsets (radians) tried in order when the exact opposite point
// fails RayOccupiable — ring samples sliding around the pillar face.
constexpr float RING_FALLBACKS[] = { 0.0f, 0.35f, -0.35f, 0.7f, -0.7f, 1.05f, -1.05f };

// No cover data: plain keep-away runs this far dead away from the threat.
constexpr float KEEP_AWAY_LEG = 15.0f;

// The hide point a pillar offers at a bearing: vmap-probe the true surface
// (the table radii are hints; pillars are square) and stand HIDE_GAP off it.
Position HidePointAt(Perception const& truth, CoverObject const& pillar, float bearing)
{
    float const dx = std::cos(bearing);
    float const dy = std::sin(bearing);
    Position const& centre = pillar.centre;

    Position const start(centre.GetPositionX() + dx * (pillar.cornerRadius + PROBE_START),
                         centre.GetPositionY() + dy * (pillar.cornerRadius + PROBE_START),
                         centre.GetPositionZ());

    float surfaceDist = pillar.cornerRadius;    // probe miss: the authored hint
    Position hit;
    if (truth.RayHit(start, centre, hit))
        surfaceDist = centre.GetExactDist2d(&hit);

    float const t = surfaceDist + HIDE_GAP;
    return Position(centre.GetPositionX() + dx * t, centre.GetPositionY() + dy * t, centre.GetPositionZ());
}
}

MoveOrder MovePlanner::Plan(Player* bot, BotState const& state, PerceptionView const& view)
{
    if (!view.truth)
        return {};

    switch (state.directive.objective)
    {
        case Objective::KILL:
            return PlanChase(bot, state, *view.truth);
        case Objective::HIDE:
            return PlanHide(bot, state, *view.truth);
        default:
            return {};
    }
}

// The whole chaser (sim: yellow — order = blue.pos every tick).
MoveOrder MovePlanner::PlanChase(Player* /*bot*/, BotState const& state, Perception const& truth)
{
    UnitTrack const* target = truth.Track(state.directive.focus);
    if (!target || !target->alive)
        return {};

    MoveOrder order;
    order.active = true;
    order.dest = target->pos;
    return order;
}

// The runner (sim: computeBlueTarget) — one hide point per pillar, scored.
MoveOrder MovePlanner::PlanHide(Player* bot, BotState const& state, Perception const& truth)
{
    UnitTrack const* nearest = nullptr;
    float nearestDist = std::numeric_limits<float>::max();
    for (UnitTrack const& enemy : truth.OpponentsOf(state.team))
    {
        if (!enemy.alive)
            continue;
        float const d = bot->GetExactDist2d(&enemy.pos);
        if (d < nearestDist)
        {
            nearestDist = d;
            nearest = &enemy;
        }
    }
    if (!nearest)
        return {};

    Position const threat(nearest->pos.GetPositionX() + nearest->vx * THREAT_LEAD_SEC,
                          nearest->pos.GetPositionY() + nearest->vy * THREAT_LEAD_SEC,
                          nearest->pos.GetPositionZ());

    CoverMap const* cover = truth.Cover();
    if (!cover)
    {
        if (_warnedNoCover.insert(bot->GetGUID()).second)
            LOG_ERROR("arenabots", "planner: NO COVER DATA for map {} — {} falls back to plain keep-away",
                truth.GetMap() ? truth.GetMap()->GetId() : 0, bot->GetName());
        return PlanKeepAway(bot, threat);
    }

    float const botSpeed = std::max(bot->GetSpeed(MOVE_RUN), 0.1f);
    auto itr = _currentCover.find(bot->GetGUID());
    uint32 const currentCover = itr != _currentCover.end() ? itr->second : std::numeric_limits<uint32>::max();

    MoveOrder best;
    float bestScore = -std::numeric_limits<float>::max();
    uint32 bestIndex = 0;

    for (uint32 i = 0; i < cover->objects.size(); ++i)
    {
        CoverObject const& pillar = cover->objects[i];
        float const baseBearing = std::atan2(pillar.centre.GetPositionY() - threat.GetPositionY(),
                                             pillar.centre.GetPositionX() - threat.GetPositionX());

        // Exact opposite point first, ring samples as fallbacks; rays are
        // the only occupiability authority.
        Position hide;
        bool found = false;
        for (float delta : RING_FALLBACKS)
        {
            hide = HidePointAt(truth, pillar, baseBearing + delta);
            if (truth.RayOccupiable(bot->GetPosition(), hide))
            {
                found = true;
                break;
            }
        }
        if (!found)
            continue;

        // The sim's three terms, in seconds.
        float travel = bot->GetExactDist2d(&hide) / botSpeed;
        if (!truth.RayLoS(bot->GetPosition(), hide))
            travel += (pillar.flatRadius * 2.0f) * 1.5f / botSpeed;     // sim: +BLOCK*1.5 detour when the straight run is blocked

        float minChaserTime = std::numeric_limits<float>::max();
        for (UnitTrack const& enemy : truth.OpponentsOf(state.team))
        {
            if (!enemy.alive)
                continue;
            minChaserTime = std::min(minChaserTime, enemy.pos.GetExactDist2d(&hide) / std::max(enemy.runSpeed, 0.1f));
        }

        float score = minChaserTime - travel;
        if (i == currentCover)
            score += HYSTERESIS_SEC;

        if (score > bestScore)
        {
            bestScore = score;
            bestIndex = i;
            best.active = true;
            best.dest = hide;
        }
    }

    if (!best.active)
    {
        // Every pillar rejected (should not happen on an authored map): at
        // least stay mobile rather than parking.
        LOG_ERROR("arenabots", "planner: every hide candidate failed occupiability for {} — keep-away leg", bot->GetName());
        return PlanKeepAway(bot, threat);
    }

    _currentCover[bot->GetGUID()] = bestIndex;
    best.reasonTag = bestIndex + 1;
    return best;
}

MoveOrder MovePlanner::PlanKeepAway(Player* bot, Position const& threat)
{
    float dx = bot->GetPositionX() - threat.GetPositionX();
    float dy = bot->GetPositionY() - threat.GetPositionY();
    float const len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.01f)
    {
        dx = 1.0f;
        dy = 0.0f;
    }
    else
    {
        dx /= len;
        dy /= len;
    }

    MoveOrder order;
    order.active = true;
    order.dest.Relocate(bot->GetPositionX() + dx * KEEP_AWAY_LEG,
                        bot->GetPositionY() + dy * KEEP_AWAY_LEG,
                        bot->GetPositionZ());
    return order;
}

} // namespace Arenabots
