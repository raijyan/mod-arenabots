/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsFightLog.h"

#include "Config.h"
#include "Log.h"
#include "StringFormat.h"

#include <algorithm>
#include <ctime>

namespace Arenabots
{

namespace
{
std::string EscapeJson(std::string const& in)
{
    std::string out;
    out.reserve(in.size());
    for (char c : in)
    {
        if (c == '"' || c == '\\')
            out += '\\';
        if (c == '\n' || c == '\r')
        {
            out += ' ';
            continue;
        }
        out += c;
    }
    return out;
}
}

void FightLog::Open(uint32 matchId, ReadBackHeader const& header)
{
    if (_open)
        Close();

    _matchId = matchId;
    _ticks = 0;
    _peakReasserts.clear();

    std::string dir = sConfigMgr->GetOption<std::string>("ArenaBots.FightLog.Dir",
        sConfigMgr->GetOption<std::string>("LogsDir", "."));
    if (dir.empty())
        dir = ".";

    _path = Acore::StringFormat("{}/fight-{}-{}.jsonl", dir, matchId, uint64(std::time(nullptr)));
    _out.open(_path, std::ios::out | std::ios::trunc);
    if (!_out.is_open())
    {
        LOG_ERROR("arenabots", "fightlog: cannot open {} — match {} runs UNRECORDED", _path, matchId);
        return;
    }

    _open = true;
    _out << Acore::StringFormat("{{\"kind\":\"header\",\"match\":{},\"tickMs\":{},\"notes\":\"{}\"}}\n",
        matchId, header.tickMs, EscapeJson(header.notes));
    _out.flush();
    LOG_INFO("arenabots", "fightlog: match {} recording to {}", matchId, _path);
}

void FightLog::Tick(uint32 tickNo, std::span<BotTickRecord const> records)
{
    if (!_open)
        return;

    ++_ticks;
    _out << "{\"kind\":\"tick\",\"t\":" << tickNo << ",\"bots\":[";
    bool first = true;
    for (BotTickRecord const& rec : records)
    {
        if (!first)
            _out << ',';
        first = false;

        _out << Acore::StringFormat(
            "{{\"name\":\"{}\",\"obj\":\"{}\",\"x\":{:.2f},\"y\":{:.2f},\"z\":{:.2f},"
            "\"dx\":{:.2f},\"dy\":{:.2f},\"dz\":{:.2f},\"active\":{},\"mm\":{},"
            "\"orders\":{},\"reasserts\":{},\"nearest\":{:.2f},\"farthest\":{:.2f},\"los\":{},\"enemies\":{},\"visFoes\":{},"
            "\"hp\":{:.2f},\"ttd\":{:.1f},"
            "\"plan1\":{},\"plan2\":{},\"planScore\":{:.2f},\"planAge\":{},\"stay\":{:.1f},\"bidHold\":{:.1f},"
            "\"sw\":{},\"swt\":{},\"stealth\":{},\"combat\":{},\"pow\":{}}}",
            EscapeJson(rec.name), rec.objective,
            rec.pos.GetPositionX(), rec.pos.GetPositionY(), rec.pos.GetPositionZ(),
            rec.orderedDest.GetPositionX(), rec.orderedDest.GetPositionY(), rec.orderedDest.GetPositionZ(),
            rec.orderActive, rec.mmType, rec.ordersIssued, rec.reasserts,
            rec.nearestEnemyDist, rec.farthestEnemyDist, rec.enemiesWithLoS, rec.enemiesTotal, rec.visFoes,
            rec.healthPct, std::min(rec.ttdSec, 3600.0f),
            rec.planFirstSpell, rec.planSecondSpell, rec.planScore, rec.planAgeTicks,
            rec.stayWindowSec, rec.castBidHoldSec,
            rec.swingMask, rec.swingTimerMs,
            rec.stealthed, rec.inCombat, rec.power);

        uint32& peak = _peakReasserts[rec.name];
        peak = std::max(peak, rec.reasserts);
    }
    _out << "]}\n";
    _out.flush();
}

void FightLog::Event(char const* tag, std::string const& detail)
{
    if (!_open)
        return;

    // Tick-stamped: event timing had to be reconstructed from file order
    // during the fight-3-1784300899 stance-pick diagnosis — never again.
    _out << Acore::StringFormat("{{\"kind\":\"event\",\"t\":{},\"tag\":\"{}\",\"detail\":\"{}\"}}\n",
        _ticks, EscapeJson(tag), EscapeJson(detail));
    _out.flush();
}

void FightLog::Close()
{
    if (!_open)
        return;

    // The one invariant this gate enforces in-process: reasserts must be 0
    // for every bot, every match — anything else is an AUTHORITY problem,
    // not a geometry problem, and it fails the run it happens.
    for (auto const& [name, peak] : _peakReasserts)
        if (peak > 0)
            LOG_ERROR("arenabots", "fightlog: INVARIANT VIOLATED — {} finished with {} reasserts (authority bug; fix suspension before geometry)",
                name, peak);

    _out << Acore::StringFormat("{{\"kind\":\"close\",\"match\":{},\"ticks\":{}}}\n", _matchId, _ticks);
    _out.close();
    _open = false;
    LOG_INFO("arenabots", "fightlog: match {} closed after {} ticks — report: python3 tools/fight_report.py {}",
        _matchId, _ticks, _path);
}

} // namespace Arenabots
