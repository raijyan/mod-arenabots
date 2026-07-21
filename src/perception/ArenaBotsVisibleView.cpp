/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsVisibleView.h"

#include "ArenaBotsPerception.h"
#include "Player.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace Arenabots
{

namespace
{
// The radius at which `detector` would detect `stealther`'s stealth — the
// player-vs-player slice of WorldObject::CanDetectStealthOf (Object.cpp),
// replicated as PURE ARITHMETIC so the exposure scorers get a smooth field
// (distance-to-boundary gradient) instead of a binary, at zero raycasts.
// Pinned to the core formula: one stealth point = 0.3yd of visibility range;
// any drift there must be mirrored here. The front-arc rule (HasInArc(M_PI))
// is deliberately NOT folded in — the caller carries it as its own bit,
// because "behind them" zeroes the radius and that fact is the rear-arc game.
float StealthDetectRange(Player* stealther, Player* detector)
{
    uint32 const flags = stealther->m_stealth.GetFlags();
    if (!flags)
        return 0.0f;

    // Dead players detect nothing in arena (core rule, same function).
    if (!detector->IsAlive())
        return 0.0f;

    float const combatReach = detector->GetCombatReach();
    float best = 0.0f;
    for (uint32 i = 0; i < TOTAL_STEALTH_TYPES; ++i)
    {
        if (!(flags & (1 << i)))
            continue;

        // A DETECT_STEALTH aura (Flare, Hunter's Mark class effects) sees
        // this stealth type outright — the boundary is the detector's whole
        // useful range, express it as the player cap.
        if (detector->HasAuraTypeWithMiscvalue(SPELL_AURA_DETECT_STEALTH, i))
            return MAX_PLAYER_STEALTH_DETECT_RANGE;

        int32 detectionValue = 30;
        detectionValue += int32(detector->getLevelForTarget(stealther) - 1) * 5;
        detectionValue += detector->m_stealthDetect.GetValue(StealthType(i));
        detectionValue -= stealther->m_stealth.GetValue(StealthType(i));

        float range = float(detectionValue) * 0.3f + combatReach;
        range = std::min(range, MAX_PLAYER_STEALTH_DETECT_RANGE);
        best = std::max(best, range);
    }
    // Inside combat reach the core detects unconditionally; the formula's
    // +combatReach already keeps the boundary at or beyond it.
    return std::max(best, 0.0f);
}

// Symmetric pair key for the LoS cache: sight rays don't care about
// direction, so each bot/unit pair is resolved at most once per refresh.
uint64 PairKey(ObjectGuid a, ObjectGuid b)
{
    uint32 const lo = std::min(a.GetCounter(), b.GetCounter());
    uint32 const hi = std::max(a.GetCounter(), b.GetCounter());
    return (uint64(hi) << 32) | lo;
}
}

VisibleUnit const* VisibleView::ByGuid(ObjectGuid guid) const
{
    for (VisibleUnit const& unit : units)
        if (unit.track->guid == guid)
            return &unit;
    return nullptr;
}

void Perception::BuildViews(Roster const& roster, std::vector<Player*> const& players)
{
    _views.clear();

    std::unordered_map<uint64, bool> losCache;
    for (auto const& entry : roster)
    {
        ObjectGuid const botGuid = entry.first;
        auto const obsIt = std::find_if(players.begin(), players.end(),
            [&](Player* p) { return p->GetGUID() == botGuid; });
        if (obsIt == players.end())
            continue;
        Player* observer = *obsIt;

        VisibleView& view = _views[botGuid];
        view.units.reserve(players.size() - 1);
        for (Player* target : players)
        {
            if (target == observer)
                continue;

            // THE honest-stealth boundary: a unit this bot cannot actually
            // see or detect does not enter the view at all, so nothing
            // downstream can react to it. CanSeeOrDetect applies the real
            // per-observer rules (range, front arc, stealth level,
            // invisibility) — the moment stealth drops the unit reappears
            // as a normal entry.
            if (!observer->CanSeeOrDetect(target))
                continue;

            UnitTrack const* track = Track(target->GetGUID());
            if (!track)
                continue;

            VisibleUnit unit;
            unit.track = track;
            unit.hostile = track->team != observer->GetBgTeamId();
            unit.distToMe = observer->GetExactDist2d(target);
            unit.detectRangeVsMe = StealthDetectRange(observer, target);
            unit.inTheirFrontArc = target->HasInArc(float(M_PI), observer);

            uint64 const key = PairKey(botGuid, track->guid);
            auto los = losCache.find(key);
            if (los == losCache.end())
                los = losCache.emplace(key, RayLoS(observer->GetPosition(), track->pos)).first;
            unit.losToMe = los->second;

            view.units.push_back(unit);
        }
    }
}

VisibleView const* Perception::ViewFor(ObjectGuid bot) const
{
    auto const it = _views.find(bot);
    return it != _views.end() ? &it->second : nullptr;
}

} // namespace Arenabots
