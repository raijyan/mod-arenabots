/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSFIGHTLOG_H
#define MOD_ARENABOTS_ARENABOTSFIGHTLOG_H

/*
 * GATE 2 (skeleton) / GATE 3 (invariants) — the replay recorder and the
 * per-fight invariant checks. Doctrine (docs/arenabrain-design.md §6):
 * every fight opens with a runtime READ-BACK header (what is ACTUALLY
 * running, never what we believe we configured); each brain tick records
 * every bot's ORDERED coordinate alongside its position so "the target
 * never moved" is a one-glance diagnosis; invariants are asserted
 * automatically against the recording and a violating run FAILS LOUDLY,
 * the run it happens. Output: JSON-lines, consumed by tools/fight_report.py.
 */

#include "ObjectGuid.h"
#include "Position.h"

#include <span>
#include <string>
#include <vector>

namespace Arenabots
{

struct ReadBackHeader
{
    uint32 tickMs = 0;
    std::string notes;          // difficulty profile, smoothing state, MM owners per bot
};

struct BotTickRecord
{
    ObjectGuid bot;
    Position pos;
    Position orderedDest;
    bool orderActive = false;
    uint32 mmType = 0;
    uint32 castOrderSpell = 0;
    uint16 firedKitEntry = 0;
    uint32 reasserts = 0;
};

struct Violation
{
    std::string invariant;
    std::string detail;
};

class FightLog
{
public:
    void Open(uint32 matchId, ReadBackHeader const& header);
    void Tick(uint32 tickNo, std::span<BotTickRecord const> records);
    void Event(char const* tag, std::string const& detail);     // A:REASSERT, CAST-PICK, DIFF:*, STRAT:*
    void Close();                                               // runs Invariants; violations LOG_ERROR + chat

    [[nodiscard]] bool IsOpen() const { return _open; }

private:
    bool _open = false;
    uint32 _matchId = 0;
};

// GATE 3 — auto-checked per fight (design doc §6.3):
//  (a) each bot's ordered coordinate changes when its primary threat moves > ~2yd
//  (b) orders verified every brain tick / reassert count bounded
//  (c) once in cover, pursuer→bot LoS broken for the majority of ticks
class Invariants
{
public:
    std::vector<Violation> Check() const;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSFIGHTLOG_H
