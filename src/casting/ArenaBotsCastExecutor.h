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

    // The spell queue, server-side edition (Mike, run-8 review): the brain
    // tick is a 50ms quantum but the world loop runs ~every ms — an armed
    // order whose clocks open BETWEEN ticks fires here, the moment the
    // core's own cooldown/GCD/aura state reads open, instead of waiting
    // for the next tick (0-50ms shaved off every cast). Pre-checks keep
    // it near-free between events; aborts stay tick-owned.
    void Pump(Player* bot, BotOrder& order, FightLog& log);

private:
    // Last cast result per bot (+1 so "never cast" differs from result 0) —
    // the executor logs result transitions, not per-tick retries.
    // Failure-transition memory per bot: {spellId, result+1}. Successes are
    // always logged (they are rare and they are the story — the per-bot
    // result filter silently swallowed every landed Charge and repeat
    // scream in fight-3-1784302767).
    struct LastCast
    {
        uint32 spellId = 0;
        uint32 result = 0;
    };
    std::unordered_map<ObjectGuid, LastCast> _lastResult;
    std::unordered_map<ObjectGuid, uint32> _lastPumpMs;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSCASTEXECUTOR_H
