/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsCoverData.h"

namespace Arenabots
{

namespace
{
// 559 Nagrand Arena: four square pillars, fitted 2026-07-14 from 20 in-game
// marks (4 flat midpoints + 1 corner each; flat spread <= 0.14y) — carried
// over from the mod-playerbots snapshot (wip/arena-everything,
// ArenaCoverData.cpp); do not eyeball edits. Pillars sit diagonal to the map
// axes; p4<->p2 and p1<->p3 swap under the arena's 180° rotational symmetry.
// Gates: alliance NW (4027.6, 2972.8), horde SE (4085.5, 2866.8).
CoverObject const NAGRAND_PILLARS[] =
{
    { Position(4058.218f, 2952.335f, 12.673f), 4.50f, 6.25f, 0.0f },    // p1 N
    { Position(4082.773f, 2905.135f, 12.670f), 4.52f, 6.16f, 0.0f },    // p2 SE (horde home)
    { Position(4055.768f, 2889.818f, 12.662f), 4.52f, 6.21f, 0.0f },    // p3 S
    { Position(4029.068f, 2936.340f, 12.347f), 4.46f, 6.29f, 0.0f },    // p4 NW (alliance home)
};

CoverMap const NAGRAND_COVER = { 559, NAGRAND_PILLARS };
}

CoverMap const* CoverFor(uint32 mapId)
{
    switch (mapId)
    {
        case 559:
            return &NAGRAND_COVER;
        default:
            return nullptr;
    }
}

} // namespace Arenabots
