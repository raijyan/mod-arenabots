/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsBrainMgr.h"
#include "ArenaBotsDecisionEngine.h"
#include "ArenaBotsDrill.h"

#include "AllBattlegroundScript.h"
#include "ArenaScript.h"
#include "Chat.h"
#include "ChatCommand.h"
#include "CommandScript.h"
#include "Common.h"
#include "Log.h"
#include "Player.h"
#include "UnitScript.h"
#include "WorldScript.h"

#include <algorithm>

using namespace Acore::ChatCommands;

class ArenaBotsWorldScript : public WorldScript
{
public:
    ArenaBotsWorldScript() : WorldScript("ArenaBotsWorldScript", {
        WORLDHOOK_ON_AFTER_CONFIG_LOAD,
        WORLDHOOK_ON_UPDATE }) { }

    void OnAfterConfigLoad(bool /*reload*/) override
    {
        sArenaBrainMgr->LoadConfig();
    }

    void OnUpdate(uint32 diff) override
    {
        sArenaBrainMgr->Update(diff);
    }
};

// B15: ground-truth damage feed for the fight log. Run 6's melee autopsy
// had to infer connects from 50ms hp deltas; DealDamage is the actual
// answer. Fires server-wide but ObserveDamage early-outs unless a brain
// has an open fight log and the unit is rostered.
class ArenaBotsUnitScript : public UnitScript
{
public:
    ArenaBotsUnitScript() : UnitScript("ArenaBotsUnitScript", true, {
        UNITHOOK_ON_DAMAGE }) { }

    void OnDamage(Unit* attacker, Unit* victim, uint32& damage) override
    {
        sArenaBrainMgr->ObserveDamage(attacker, victim, damage);
    }
};

// The match lifecycle rides these hooks (design doc §6.2 — every toggle is
// scoped to the match, never server-wide). FINDING A2: arenas NEVER fire
// AllBattlegroundScript::OnBattlegroundStart — Battleground::_ProcessJoin
// branches to sScriptMgr->OnArenaStart (ArenaScript) for arenas and only
// calls OnBattlegroundStart in the non-arena else-branch. The first concept
// run sailed through with playerbots still driving because of exactly this
// silent gap. End AND destroy are unconditional for all battleground types
// and both route to the same idempotent teardown, so an arena that ends
// abnormally still resumes its bots.
class ArenaBotsArenaScript : public ArenaScript
{
public:
    ArenaBotsArenaScript() : ArenaScript("ArenaBotsArenaScript", {
        ARENAHOOK_ON_ARENA_START }) { }

    void OnArenaStart(Battleground* bg) override
    {
        sArenaBrainMgr->OnArenaStart(bg);
    }
};

class ArenaBotsBattlegroundScript : public AllBattlegroundScript
{
public:
    ArenaBotsBattlegroundScript() : AllBattlegroundScript("ArenaBotsBattlegroundScript", {
        ALLBATTLEGROUNDHOOK_ON_BATTLEGROUND_ADD_PLAYER,
        ALLBATTLEGROUNDHOOK_ON_BATTLEGROUND_END,
        ALLBATTLEGROUNDHOOK_ON_BATTLEGROUND_DESTROY,
        ALLBATTLEGROUNDHOOK_ON_BATTLEGROUND_REMOVE_PLAYER_AT_LEAVE }) { }

    // A bot arriving in the holding area (gates still closed) is taken off
    // playerbots and adopted into a standing HOLD — the handoff moves from
    // gate-open to start-area arrival so nothing else drives the bot there.
    void OnBattlegroundAddPlayer(Battleground* bg, Player* player) override
    {
        sArenaBrainMgr->OnArenaWarmupArrival(bg, player);
    }

    void OnBattlegroundEnd(Battleground* bg, TeamId /*winnerTeamId*/) override
    {
        sArenaBrainMgr->OnArenaEnd(bg);
    }

    void OnBattlegroundDestroy(Battleground* bg) override
    {
        sArenaBrainMgr->OnArenaDestroyed(bg);
    }

    // End freezes the drill bots on the score screen (playerbots suspended);
    // this is the thaw — fires per bot on the 2-min auto-remove, the
    // endmatch march-out, and logout.
    void OnBattlegroundRemovePlayerAtLeave(Battleground* bg, Player* player) override
    {
        sArenaBrainMgr->OnPlayerRemovedFromArena(bg, player);
    }
};

class arenabots_commandscript : public CommandScript
{
public:
    arenabots_commandscript() : CommandScript("arenabots_commandscript") { }

    ChatCommandTable GetCommands() const override
    {
        // SEC_PLAYER to match .playerbots — Mike drives everything from a
        // player account, and GM-gated commands read as "does not exist".
        static ChatCommandTable arenabotsCommandTable =
        {
            { "enable",  HandleEnableCommand,          SEC_PLAYER, Console::No },
            { "disable", HandleDisableCommand,         SEC_PLAYER, Console::No },
            { "orbit",   HandleOrbitCommand,           SEC_PLAYER, Console::No },
            { "stop",    HandleStopCommand,            SEC_PLAYER, Console::No },
            { "status",  HandleStatusCommand,          SEC_PLAYER, Console::No },
            { "drill",   Arenabots::HandleDrillCommand, SEC_PLAYER, Console::No },
            { "endmatch", HandleEndMatchCommand,       SEC_PLAYER, Console::No },
            { "explain", HandleExplainCommand,         SEC_PLAYER, Console::No },
        };

        static ChatCommandTable commandTable =
        {
            { "arenabots", arenabotsCommandTable },
        };

        return commandTable;
    }

    static bool HandleEnableCommand(ChatHandler* handler, Optional<PlayerIdentifier> target)
    {
        if (!target)
            target = PlayerIdentifier::FromTargetOrSelf(handler);

        if (!target || !target->IsConnected())
        {
            handler->SendSysMessage("ArenaBrain: select a player or give a name.");
            return true;
        }

        sArenaBrainMgr->DrillBrain()->Adopt(target->GetConnectedPlayer(), handler);
        return true;
    }

    static bool HandleDisableCommand(ChatHandler* handler, Optional<PlayerIdentifier> target)
    {
        if (!target)
            target = PlayerIdentifier::FromTargetOrSelf(handler);

        if (!target)
        {
            handler->SendSysMessage("ArenaBrain: select a player or give a name.");
            return true;
        }

        if (!sArenaBrainMgr->DrillBrain()->Release(target->GetGUID(), handler))
            handler->PSendSysMessage("ArenaBrain: {} is not controlled.", target->GetName());

        return true;
    }

    // Authority test (design §5 gate 1): all controlled bots orbit their
    // current position. Attack one and watch — a clean circle proves the
    // brain is the sole mover; parks or snap-backs (counted as reasserts)
    // are an arbitration bug that MUST be fixed before any geometry work.
    // lead = how far ahead along the ring the carrot sits, in yards.
    static bool HandleOrbitCommand(ChatHandler* handler, Optional<float> radius, Optional<float> leadYards)
    {
        float r = std::clamp(radius.value_or(10.0f), 2.0f, 40.0f);
        float lead = std::clamp(leadYards.value_or(8.0f), 3.0f, 15.0f);

        sArenaBrainMgr->DrillBrain()->StartOrbit(r, lead, handler);
        return true;
    }

    static bool HandleStopCommand(ChatHandler* handler)
    {
        sArenaBrainMgr->DrillBrain()->StopOrbit(handler);
        return true;
    }

    static bool HandleStatusCommand(ChatHandler* handler)
    {
        sArenaBrainMgr->DrillBrain()->ReportStatus(handler);
        return true;
    }

    // GATE 5.5: one-shot PLAN-REPLAY — the target bot's next full search
    // dumps every evaluated line with its full TermBreakdown to the fight
    // log. Off by default; steady state stays ~0.7 PLAN lines/sec/bot.
    static bool HandleExplainCommand(ChatHandler* handler, Optional<PlayerIdentifier> target)
    {
        if (!target)
            target = PlayerIdentifier::FromTargetOrSelf(handler);

        if (!target)
        {
            handler->SendSysMessage("ArenaBrain: select a bot or give a name.");
            return true;
        }

        Arenabots::RequestPlanExplain(target->GetGUID());
        handler->PSendSysMessage("ArenaBrain: {} will dump PLAN-REPLAY on its next full search.",
            target->GetName());
        return true;
    }

    // A no-combat drill never ends on its own — force the draw, which runs
    // the normal teardown (release bots, resume playerbots, close the log).
    static bool HandleEndMatchCommand(ChatHandler* handler)
    {
        LOG_INFO("arenabots", "command: endmatch invoked");
        uint32 const ended = sArenaBrainMgr->EndDrillMatches();
        if (ended)
            handler->PSendSysMessage("ArenaBrain: ended {} drill match(es) in a draw — fight log closed.", ended);
        else
            handler->SendSysMessage("ArenaBrain: no live drill match to end.");
        return true;
    }
};

void AddSC_arenabots()
{
    new ArenaBotsWorldScript();
    new ArenaBotsUnitScript();
    new ArenaBotsArenaScript();
    new ArenaBotsBattlegroundScript();
    new arenabots_commandscript();
}
