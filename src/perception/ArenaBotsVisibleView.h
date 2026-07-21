/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSVISIBLEVIEW_H
#define MOD_ARENABOTS_ARENABOTSVISIBLEVIEW_H

/*
 * L0 — the per-observer visible view (perception-and-opening-movement-design
 * §L0). One filter per bot over the shared UnitTrack truth: a unit this bot
 * cannot CanSeeOrDetect is simply ABSENT from the view, so no downstream
 * scorer can react to it (the honest-stealth rule, promoted from a use-site
 * check to the view boundary). Per-observer facts — distance, LoS, the
 * stealth-detection radius, the front-arc bit — are resolved ONCE at view
 * build; everything observer-independent stays in the UnitTrack the entry
 * points into.
 */

#include "ObjectGuid.h"

#include <vector>

namespace Arenabots
{

struct UnitTrack;

struct VisibleUnit                  // one per unit THIS bot can see
{
    // Shared truth: pos, vx/vy, facing, reachYd, every clock. Valid this
    // tick only — views and tracks are rebuilt together each refresh, so
    // the pointer's lifetime is exactly the view's.
    UnitTrack const* track = nullptr;

    float distToMe = 0.0f;          // 2d yards, computed once
    bool losToMe = false;           // vmap sight ray, pair-cached at build
    // The radius at which THEY would detect MY stealth — the exact core
    // arithmetic (Object.cpp CanDetectStealthOf), zero rays. 0 when I carry
    // no stealth. Applies only inside their front arc: dead behind them I
    // am undetectable at any range, which is the whole rear-arc game.
    float detectRangeVsMe = 0.0f;
    bool inTheirFrontArc = false;   // they face me (same M_PI arc the core uses)
    bool hostile = false;
};

struct VisibleView                  // per bot, rebuilt each perception refresh
{
    std::vector<VisibleUnit> units;

    [[nodiscard]] VisibleUnit const* ByGuid(ObjectGuid guid) const;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSVISIBLEVIEW_H
