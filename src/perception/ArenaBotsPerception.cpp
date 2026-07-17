/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsPerception.h"

#include "ArenaBotsCoverData.h"
#include "Map.h"
#include "MapCollisionData.h"
#include "Player.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "Timer.h"

#include <algorithm>
#include <cmath>

namespace Arenabots
{

namespace
{
// Sight rays run at eye height, not at the feet — a ground-level ray grazes
// terrain bumps and reads walls where a standing character sees past them.
constexpr float EYE_HEIGHT = 2.0f;

// Approach rays for occupiability start this far out from the candidate.
constexpr float APPROACH_DIST = 2.0f;

// Net-dps window for the death clock.
constexpr uint32 TTD_WINDOW_MS = 3000;
}

void Perception::Refresh(Map* map, Roster const& /*roster*/)
{
    _map = map;
    _teams[TEAM_ALLIANCE].clear();
    _teams[TEAM_HORDE].clear();
    _cover = nullptr;

    if (!map)
        return;

    _cover = CoverFor(map->GetId());

    uint32 const nowMs = getMSTime();
    Map::PlayerList const& players = map->GetPlayers();
    for (Map::PlayerList::const_iterator itr = players.begin(); itr != players.end(); ++itr)
    {
        Player* player = itr->GetSource();
        if (!player || !player->IsInWorld() || player->IsSpectator() || player->IsGameMaster())
            continue;

        TeamId const team = player->GetBgTeamId();
        if (team != TEAM_ALLIANCE && team != TEAM_HORDE)
            continue;

        UnitTrack track;
        track.guid = player->GetGUID();
        track.name = player->GetName();
        track.team = team;
        track.pos = player->GetPosition();
        track.runSpeed = player->GetSpeed(MOVE_RUN);
        track.healthPct = player->GetHealthPct() / 100.0f;
        track.alive = player->IsAlive();
        track.ccd = player->HasUnitState(UNIT_STATE_LOST_CONTROL);
        track.stealthed = player->HasStealthAura();

        // The CC clock (perfect info first — gate 6 degrades): the longest
        // remaining loss-of-control aura. Planners answer "where must I be
        // when this breaks", not "is he harmless right now".
        if (track.ccd)
        {
            for (AuraType type : { SPELL_AURA_MOD_FEAR, SPELL_AURA_MOD_STUN, SPELL_AURA_MOD_CONFUSE })
                for (AuraEffect const* effect : player->GetAuraEffectsByType(type))
                    if (effect->GetBase()->GetDuration() > 0)
                        track.ccdRemainingMs = std::max(track.ccdRemainingMs, uint32(effect->GetBase()->GetDuration()));
        }

        // Gap-closer readiness (A18, perfect info — gate 6 degrades): a
        // warrior with Charge armed (off cd, out of combat) or Intercept
        // armed (off cd, 10 rage banked) collapses distance-time inside his
        // 8-25y window. Rank lists inline until the CooldownLedger
        // generalises this across classes (Feral Charge, Shadowstep, …).
        if (player->getClass() == CLASS_WARRIOR)
        {
            auto anyRankArmed = [player](std::initializer_list<uint32> ranks)
            {
                for (uint32 id : ranks)
                    if (player->HasSpell(id) && !player->HasSpellCooldown(id))
                        return true;
                return false;
            };
            bool const chargeArmed = !player->IsInCombat() && anyRankArmed({ 100, 6178, 11578 });
            bool const interceptArmed = player->GetPower(POWER_RAGE) >= 100
                && anyRankArmed({ 20252, 20616, 20617, 25272, 25275 });
            track.closerReady = chargeArmed || interceptArmed;
        }

        // The death clock: net health-loss rate across TTD_WINDOW_MS. Short
        // enough to react inside one fear's worth of time, long enough that
        // a single big hit doesn't read as sustained dps.
        {
            auto& hh = _healthHist[track.guid];
            hh.push_back({ nowMs, player->GetHealth() });
            while (hh.size() > 1 && getMSTimeDiff(hh.front().timeMs, nowMs) > TTD_WINDOW_MS)
                hh.pop_front();
            if (hh.size() > 1)
            {
                float const dt = float(getMSTimeDiff(hh.front().timeMs, nowMs)) / float(IN_MILLISECONDS);
                int64 const lost = int64(hh.front().health) - int64(player->GetHealth());
                if (dt >= 0.5f && lost > 0)
                {
                    track.dps = float(lost) / dt;
                    track.ttdSec = float(player->GetHealth()) / track.dps;
                }
            }
        }

        auto hist = _history.find(track.guid);
        if (hist != _history.end() && nowMs > hist->second.timeMs)
        {
            float const dt = float(getMSTimeDiff(hist->second.timeMs, nowMs)) / float(IN_MILLISECONDS);
            if (dt > 0.0f && dt <= 1.0f)
            {
                track.vx = (track.pos.GetPositionX() - hist->second.pos.GetPositionX()) / dt;
                track.vy = (track.pos.GetPositionY() - hist->second.pos.GetPositionY()) / dt;
            }
        }
        _history[track.guid] = { track.pos, nowMs };

        _teams[team].push_back(std::move(track));
    }
}

std::span<UnitTrack const> Perception::Team(TeamId team) const
{
    if (team != TEAM_ALLIANCE && team != TEAM_HORDE)
        return {};
    return _teams[team];
}

std::span<UnitTrack const> Perception::OpponentsOf(TeamId team) const
{
    if (team == TEAM_ALLIANCE)
        return _teams[TEAM_HORDE];
    if (team == TEAM_HORDE)
        return _teams[TEAM_ALLIANCE];
    return {};
}

UnitTrack const* Perception::Track(ObjectGuid guid) const
{
    for (auto const& side : _teams)
        for (UnitTrack const& track : side)
            if (track.guid == guid)
                return &track;
    return nullptr;
}

bool Perception::RayLoS(Position const& a, Position const& b) const
{
    if (!_map)
        return true;

    return _map->isInLineOfSight(
        a.GetPositionX(), a.GetPositionY(), a.GetPositionZ() + EYE_HEIGHT,
        b.GetPositionX(), b.GetPositionY(), b.GetPositionZ() + EYE_HEIGHT,
        PHASEMASK_NORMAL, LINEOFSIGHT_ALL_CHECKS, VMAP::ModelIgnoreFlags::Nothing);
}

bool Perception::RayHit(Position const& from, Position const& to, Position& hit) const
{
    if (!_map)
        return false;

    float hx, hy, hz;
    if (!_map->GetMapCollisionData().GetStaticTree().GetObjectHitPos(
            from.GetPositionX(), from.GetPositionY(), from.GetPositionZ() + EYE_HEIGHT,
            to.GetPositionX(), to.GetPositionY(), to.GetPositionZ() + EYE_HEIGHT,
            hx, hy, hz, -0.1f))
        return false;

    hit.Relocate(hx, hy, hz - EYE_HEIGHT);
    return true;
}

bool Perception::RayOccupiable(Position const& eye, Position const& p) const
{
    if (!_map)
        return true;

    // Approach rays from four bearings: a point that ≥3 of them cannot reach
    // is inside stone — the one signal navmesh and ground-z cannot give.
    int blocked = 0;
    for (int i = 0; i < 4; ++i)
    {
        float const a = float(i) * float(M_PI_2);
        Position const start(p.GetPositionX() + std::cos(a) * APPROACH_DIST,
                             p.GetPositionY() + std::sin(a) * APPROACH_DIST,
                             p.GetPositionZ());
        if (!RayLoS(start, p))
            ++blocked;
    }
    if (blocked >= 3)
        return false;

    return RayLoS(eye, p);
}

} // namespace Arenabots
