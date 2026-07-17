/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// GATE 2/3 — skeleton bodies; the JSON-lines writer lands with the cast test.

#include "ArenaBotsFightLog.h"

namespace Arenabots
{

void FightLog::Open(uint32 matchId, ReadBackHeader const& /*header*/)
{
    _matchId = matchId;
    _open = true;
}

void FightLog::Tick(uint32 /*tickNo*/, std::span<BotTickRecord const> /*records*/)
{
}

void FightLog::Event(char const* /*tag*/, std::string const& /*detail*/)
{
}

void FightLog::Close()
{
    _open = false;
}

std::vector<Violation> Invariants::Check() const
{
    return {};
}

} // namespace Arenabots
