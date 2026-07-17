/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsCastExecutor.h"

#include "ArenaBotsFightLog.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringFormat.h"

namespace Arenabots
{

void CastExecutor::Execute(Player* bot, BotOrder& order, FightLog& log)
{
    if (!order.cast.active)
        return;

    // Busy or CC'd: the order stands and is re-verified next tick. Entries
    // flagged KIT_ALLOW_WHILE_STUNNED get their lost-control bypass at
    // gate 5 — nothing in the current kits needs it.
    if (bot->HasUnitState(UNIT_STATE_CASTING) || bot->HasUnitState(UNIT_STATE_LOST_CONTROL))
        return;

    Unit* target = order.cast.target == bot->GetGUID()
        ? bot
        : ObjectAccessor::GetUnit(*bot, order.cast.target);
    if (!target)
        return;

    // A chasing bot's orientation lags its path on sharp turns and directed
    // casts fail UNIT_NOT_INFRONT (fight-3-1784302101, result 134) — face
    // the target before casting; the brain owns movement, so this is ours
    // to fix.
    if (target != bot)
        bot->SetFacingToObject(target);

    // Cast-time spells interrupt on movement: plant first. The move
    // executor holds while UNIT_STATE_CASTING and forgives the resume, so
    // the stand-still lasts exactly the cast the planner's safety window
    // budgeted for.
    if (SpellInfo const* info = sSpellMgr->GetSpellInfo(order.cast.spellId))
        if (info->CalcCastTime() > 0)
            bot->StopMoving();

    SpellCastResult const result = bot->CastSpell(target, order.cast.spellId, false);

    // Successes ALWAYS log; failures log on transition (per spell), so the
    // 50ms retry stream stays quiet but no landed cast ever goes missing.
    LastCast& last = _lastResult[bot->GetGUID()];
    bool const success = result == SPELL_CAST_OK;
    if (success || last.spellId != order.cast.spellId || last.result != uint32(result) + 1)
    {
        last.spellId = order.cast.spellId;
        last.result = success ? 0 : uint32(result) + 1;
        std::string const line = Acore::StringFormat("CAST bot={} spell={} result={}",
            bot->GetName(), order.cast.spellId, uint32(result));
        LOG_INFO("arenabots", "{}", line);
        log.Event("CAST", line);
    }
}

} // namespace Arenabots
