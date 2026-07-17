/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSCASTEXECUTOR_H
#define MOD_ARENABOTS_ARENABOTSCASTEXECUTOR_H

/*
 * GATE 2 — physical cast emission through the core spell hook (never
 * through playerbots casting — design doc §3). Same contract as movement:
 * the CastOrder is idempotent standing state; the executor verifies what the
 * bot is actually casting and (re)issues when the order is not standing —
 * an order eaten by an interrupt or pushback is reasserted, not forgotten.
 */

#include "ArenaBotsDirectives.h"

#include <unordered_map>

class Player;

namespace Arenabots
{

class FightLog;

class CastExecutor
{
public:
    void Execute(Player* bot, BotOrder& order, FightLog& log);

private:
    // Last cast result per bot (+1 so "never cast" differs from result 0) —
    // the executor logs result transitions, not per-tick retries.
    std::unordered_map<ObjectGuid, uint32> _lastResult;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSCASTEXECUTOR_H
