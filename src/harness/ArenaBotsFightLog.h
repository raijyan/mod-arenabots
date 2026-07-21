/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSFIGHTLOG_H
#define MOD_ARENABOTS_ARENABOTSFIGHTLOG_H

/*
 * The replay recorder (doctrine — docs/arenabrain-design.md §6): every fight
 * opens with a runtime READ-BACK header (what is ACTUALLY running, never
 * what we believe we configured); each brain tick records every bot's
 * ORDERED coordinate alongside its position so "the target never moved" is
 * a one-glance diagnosis; a closing summary fails loudly on authority
 * violations. Output: JSON-lines, consumed by tools/fight_report.py.
 */

#include "ObjectGuid.h"
#include "Position.h"

#include <fstream>
#include <map>
#include <span>
#include <string>

namespace Arenabots
{

struct ReadBackHeader
{
    uint32 tickMs = 0;
    std::string notes;          // roster, roles, map — composed by BrainMgr at handoff
};

struct BotTickRecord
{
    ObjectGuid bot;
    std::string name;
    char objective = '?';       // H(ide)/K(ill)/O(hold)/… one-letter role
    Position pos;
    Position orderedDest;
    bool orderActive = false;
    uint32 mmType = 0;
    uint32 castOrderSpell = 0;
    uint16 firedKitEntry = 0;
    uint32 ordersIssued = 0;
    uint32 reasserts = 0;

    // Runner truth metrics (server-side, cheap — a few rays per tick).
    // farthest matters vs 2+: "keep at least one of them away" is a bound
    // on the farthest chaser, not the nearest.
    float nearestEnemyDist = -1.0f;
    float farthestEnemyDist = -1.0f;
    uint32 enemiesWithLoS = 0;
    uint32 enemiesTotal = 0;
    // L0 audit: hostile units in this bot's VisibleView — the HONEST count
    // the snapshot actually plans against. enemiesTotal reads the shared
    // truth table, so visFoes < enemiesTotal is the stealth gate working
    // (e.g. priest at 120y from an undetected rogue: enemies=1, visFoes=0).
    uint32 visFoes = 0;

    // The death clock: hp% and net-dps-derived time-to-die (ttd capped in
    // the writer — 3600 means "not dying").
    float healthPct = 1.0f;
    float ttdSec = 3600.0f;

    // GATE 5.5 — the engine's standing decision + the budget handshake
    // (planAgeTicks is the flap diagnostic; stayWindow -1 = defaulted).
    uint32 planFirstSpell = 0;
    uint32 planSecondSpell = 0;
    float planScore = 0.0f;
    uint32 planAgeTicks = 0;
    float stayWindowSec = -1.0f;
    float castBidHoldSec = 0.0f;

    // B15 swing-gate telemetry (KILL bots vs their focus). Bitmask of the
    // core's white-swing gates: 0x1 UNIT_STATE_MELEE_ATTACKING, 0x2 victim
    // is focus, 0x4 in melee range, 0x8 in the 2pi/3 arc, 0x10 attack timer
    // ready. Timer is the raw base-attack countdown — pinned at <= 0 with
    // all gate bits set and no DMG events means swings fire and whiff;
    // a missing bit names the failing gate.
    uint32 swingMask = 0;
    int32 swingTimerMs = 0;

    // Opener diagnosis. "No Cheap Shot" is unreadable without these: a
    // pre-stealthed opener (stealth applied at the gate) casts no Stealth
    // spell to log, so cast-absence can NOT stand in for "unstealthed" —
    // this flag is the only ground truth. combat + power gate whether a
    // stealth opener is even a legal candidate.
    bool stealthed = false;
    bool inCombat = false;
    int32 power = 0;
};

class FightLog
{
public:
    void Open(uint32 matchId, ReadBackHeader const& header);
    void Tick(uint32 tickNo, std::span<BotTickRecord const> records);
    void Event(char const* tag, std::string const& detail);     // A:REASSERT, CAST-PICK, DIFF:*, STRAT:*
    void Close();                                               // summary + loud fail on reasserts > 0

    [[nodiscard]] bool IsOpen() const { return _open; }

private:
    bool _open = false;
    uint32 _matchId = 0;
    uint32 _ticks = 0;
    std::string _path;
    std::ofstream _out;
    std::map<std::string, uint32> _peakReasserts;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSFIGHTLOG_H
