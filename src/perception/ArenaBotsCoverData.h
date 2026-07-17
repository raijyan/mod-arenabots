/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSCOVERDATA_H
#define MOD_ARENABOTS_ARENABOTSCOVERDATA_H

/*
 * GATE 3 — per-map cover objects for candidate generation (SAMPLE, DON'T
 * SOLVE — docs/arenabrain-design.md §4a). Static tables, Nagrand (559)
 * first; a map's table splits into its own .cpp under perception/ only when
 * it outgrows this file. The tables are centre+radius HINTS: the true
 * surface per bearing comes from a vmap probe ray toward the centre, and
 * every candidate is validated by Perception::RayOccupiable — rays are
 * authority.
 */

#include "Position.h"

#include <span>

namespace Arenabots
{

// Pillars are SQUARE (finding 149): a single radius lies. flatRadius is the
// inscribed (face-midpoint) extent, cornerRadius the circumscribed (corner)
// extent — points generated inside cornerRadius on a diagonal bearing sit in
// solid stone (old finding 31), so probes start OUTSIDE cornerRadius.
struct CoverObject
{
    Position centre;
    float flatRadius = 0.0f;
    float cornerRadius = 0.0f;
    float height = 0.0f;        // 0 = sight-blocking at all heights
};

struct CoverMap
{
    uint32 mapId = 0;
    std::span<CoverObject const> objects;
};

// nullptr when the map has no authored cover data (open-field play only).
CoverMap const* CoverFor(uint32 mapId);

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSCOVERDATA_H
