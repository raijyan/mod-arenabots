/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSCOVERDATA_H
#define MOD_ARENABOTS_ARENABOTSCOVERDATA_H

/*
 * GATE 3 — per-map cover objects for candidate-ring generation (SAMPLE,
 * DON'T SOLVE — docs/arenabrain-design.md §4a). Static tables, Nagrand (559)
 * first; a map's table splits into its own .cpp under perception/ only when
 * it outgrows this file. Ring samples are validated at runtime by
 * Perception::RayOccupiable — the tables are hints, rays are authority.
 */

#include "Position.h"

#include <span>

namespace Arenabots
{

struct CoverObject
{
    Position centre;
    float radius = 0.0f;        // coarse bounding radius; true surface comes from rays
    float height = 0.0f;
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
