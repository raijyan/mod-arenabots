/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSSCOREUNITS_H
#define MOD_ARENABOTS_ARENABOTSSCOREUNITS_H

/*
 * GATE 5.4 — the score-seconds EXCHANGE RATES both planners price the
 * handshake with. One header, deliberately: if movement and the decision
 * engine ever disagree on what a stationary second costs, the budget
 * handshake silently stops being an argmax over one currency (anti-drift).
 */

namespace Arenabots
{

// Movement's price for the engine's stationary seconds spent beyond the
// exported stay-window (engine term 6, positionDeficit): score-seconds
// per exposed second. 1:1 — the window IS seconds of safety.
constexpr float POSITION_DEFICIT_RATE = 1.0f;

// Cap on the cast-anchored incumbency a standing CastBid can buy inside
// the movement argmax (A19b mechanism, cast flavour). Kept BELOW the
// contact-hinge horizon's worth so a collapsing threat window always
// outbids a heal-in-progress.
constexpr float CAST_BID_HOLD_CAP_SEC = 1.2f;

// Stand-still margin the engine (and the interim kit policy) demands on
// top of a cast time before starting a hard cast: order latency + one
// brain tick + spline start.
constexpr float CAST_SAFETY_MARGIN_SEC = 0.35f;

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSSCOREUNITS_H
