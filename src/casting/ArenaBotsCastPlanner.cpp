/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// GATE 2 — kit registry lives here; Plan() is a no-op until the cast test
// wires the first disc priest entry.

#include "ArenaBotsCastPlanner.h"

#include <unordered_map>

namespace Arenabots
{

namespace
{
    std::unordered_map<uint16, Kit>& Registry()
    {
        static std::unordered_map<uint16, Kit> registry;
        return registry;
    }

    uint16 KitKey(uint8 cls, uint8 spec)
    {
        return uint16(cls) << 8 | spec;
    }
}

void RegisterKit(uint8 cls, uint8 spec, Kit kit)
{
    Registry()[KitKey(cls, spec)] = kit;
}

Kit const* KitFor(uint8 cls, uint8 spec)
{
    auto itr = Registry().find(KitKey(cls, spec));
    return itr != Registry().end() ? &itr->second : nullptr;
}

CastOrder CastPlanner::Plan(Player* /*bot*/, BotState const& /*state*/, PerceptionView const& /*view*/,
                            FightLog& /*log*/)
{
    return {};
}

} // namespace Arenabots
