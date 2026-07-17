/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSMOVEEXECUTOR_H
#define MOD_ARENABOTS_ARENABOTSMOVEEXECUTOR_H

/*
 * GATE 1 ✅ — physical movement emission, and nothing else. Owns the
 * finding-A1 verify-reassert loop: the logical order stands every tick, a
 * spline is only re-sent when read-back (generator type + destination)
 * shows it is not standing or the leg is nearly consumed; deviations are
 * counted (reasserts) and logged A:REASSERT.
 *
 * The Humaniser (GATE 5, knobs GATE 6) shapes HOW an order is emitted —
 * strafe vs run from the required facing, turn-rate-clamped reorientation,
 * camera-plausible reactions — and never WHERE. Strafe is not optional
 * polish: real players strafe to hold facing while repositioning, and bots
 * that cannot look wrong at any difficulty.
 */

#include "ArenaBotsDirectives.h"

class Player;

namespace Arenabots
{

class FightLog;

class MoveExecutor
{
public:
    class Humaniser
    {
    public:
        struct Profile
        {
            bool strafe = true;         // emit strafe legs when facing must hold on a target
            float turnRateCap = 0.0f;   // rad/sec; 0 = uncapped (server-instant)
            uint32 facingSettleMs = 0;  // delay before a stationary re-face
        };

        // GATE 5: rewrite the emission (movement flags, facing, spline shape)
        // for the given order. Identity until then.
    };

    // The A1 loop. Reads order.move; updates the bookkeeping fields in-place.
    void Execute(Player* bot, BotOrder& order, FightLog& log);
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSMOVEEXECUTOR_H
