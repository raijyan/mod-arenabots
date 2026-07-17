/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// GATE 6 — identity pass-through until then (the perfect game goes through
// unmodified; the pipeline shape is already real).

#include "ArenaBotsDifficulty.h"

namespace Arenabots
{

PerceptionView DifficultyFilter::FilterPerception(Perception const& truth) const
{
    PerceptionView view;
    view.truth = &truth;
    view.ccChainDepth = _profile.ccChainDepth;
    view.stratagemTier = _profile.stratagemTier;
    return view;
}

void DifficultyFilter::FilterOrders(uint32 /*now*/, ObjectGuid /*bot*/, BotOrder& /*desired*/, FightLog& /*log*/)
{
}

} // namespace Arenabots
