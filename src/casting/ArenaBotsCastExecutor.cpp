/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsCastExecutor.h"

#include "ArenaBotsAbilityBook.h"
#include "ArenaBotsFightLog.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "Spell.h"
#include "SpellAuraDefines.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringFormat.h"
#include "Timer.h"

namespace Arenabots
{

namespace
{
// Mirrors AbilitySpec::directHit (book derivation): the cast delivers a
// DIRECT on-hit payload (school/weapon damage or a direct heal), not a pure
// periodic. Hemorrhage is a weapon strike carrying a debuff rider, so the
// no-clip refresh gate below must NOT hold it — re-pressing lands full
// damage + a combo point and the core accepts the recast. Only pure DoT/HoT
// spells (SW:P/Rend/Renew/Garrote) lose value when their ticks are clipped.
bool SpellDeliversDirectHit(SpellInfo const* info)
{
    for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
    {
        switch (info->Effects[i].Effect)
        {
            case SPELL_EFFECT_SCHOOL_DAMAGE:
            case SPELL_EFFECT_WEAPON_DAMAGE:
            case SPELL_EFFECT_WEAPON_DAMAGE_NOSCHOOL:
            case SPELL_EFFECT_WEAPON_PERCENT_DAMAGE:
            case SPELL_EFFECT_NORMALIZED_WEAPON_DMG:
            case SPELL_EFFECT_HEAL:
            case SPELL_EFFECT_HEAL_PCT:
            case SPELL_EFFECT_HEAL_MAX_HEALTH:
                return true;
            default:
                break;
        }
    }
    return false;
}
}

void CastExecutor::Execute(Player* bot, BotOrder& order, FightLog& log)
{
    // GATE 5.5 abort: ONE-SHOT, consumed here — never re-verified, or the
    // idempotent re-check would re-interrupt the replacement cast.
    if (order.cast.abortCurrent)
    {
        if (bot->HasUnitState(UNIT_STATE_CASTING))
            bot->InterruptNonMeleeSpells(false);
        order.cast.abortCurrent = false;
    }

    if (!order.cast.active)
        return;

    if (bot->HasUnitState(UNIT_STATE_CASTING))
        return;

    // Per-spell lost-control gate (finding 135 generalised): ALLOW_WHILE_*
    // spells pass exactly the states they are flagged for; everything else
    // stands and is re-verified next tick. W13: also honour the immunity-
    // purge lift (Berserker Rage breaks its own fear) — this gate read raw
    // DBC attrs only, so BR's fear-break was refused here even when the
    // spec derivation had opened it. One authority (DeriveImmunityPurgeLift)
    // now feeds both places.
    if (bot->HasUnitState(UNIT_STATE_LOST_CONTROL))
    {
        SpellInfo const* info = sSpellMgr->GetSpellInfo(order.cast.spellId);
        ControlLift const lift = DeriveImmunityPurgeLift(info);
        bool const allowed = info
            && (!bot->HasUnitState(UNIT_STATE_STUNNED) || info->HasAttribute(SPELL_ATTR5_ALLOW_WHILE_STUNNED) || lift.stunned)
            && (!bot->HasUnitState(UNIT_STATE_FLEEING) || info->HasAttribute(SPELL_ATTR5_ALLOW_WHILE_FLEEING) || lift.feared)
            && (!bot->HasUnitState(UNIT_STATE_CONFUSED) || info->HasAttribute(SPELL_ATTR5_ALLOW_WHILE_CONFUSED) || lift.confused);
        if (!allowed)
            return;
    }

    Unit* target = order.cast.target == bot->GetGUID()
        ? bot
        : ObjectAccessor::GetUnit(*bot, order.cast.target);
    if (!target)
        return;

    // Run-8 follow-up: NEVER clip a ticking aura. Orders may arm a
    // tick early (gate slack + pump), and the core happily accepts a
    // same-aura refresh — overwriting a Renew 10ms before expiry eats its
    // final tick to save 10ms. Non-absorb duration spells wait until OUR
    // standing copy on the target is actually gone; the order stays armed
    // and the pump lands it milliseconds after the drop. Absorbs refresh
    // legally through (their gate is Weakened Soul, which the core
    // enforces at the exact boundary itself).
    SpellInfo const* info = sSpellMgr->GetSpellInfo(order.cast.spellId);
    if (!info)
        return;

    // Run 18: the tick path pressed during its own GCD — twelve NOT_READY
    // fails, each one a fresh-emitted order whose 50ms-old predecessor had
    // already triggered the GCD. The engine's emission slack is the PUMP's
    // queue to absorb, and a blind press is worse than noise: the plant
    // below stopped a moving runner for a cast that could not fire. Mirror
    // the pump's clocks-open gate; the order stays armed.
    if (bot->GetGlobalCooldownMgr().GetGlobalCooldown(info) > 0
        || bot->HasSpellCooldown(order.cast.spellId))
        return;

    // R16.1 (rogue W5-run: 85 NO_POWER builder spam): power drops between
    // the decide and the pump (a regen tick, a prior press), so the
    // engine's power gate can read affordable and the executor fire a
    // builder we can no longer pay for. Re-check live, same as the GCD
    // gate; the order stays armed for the regen tick that funds it.
    if (info->PowerType < MAX_POWERS)
    {
        int32 const cost = info->CalcPowerCost(bot, info->GetSchoolMask());
        if (cost > 0 && bot->GetPower(Powers(info->PowerType)) < cost)
            return;
    }

    if (info->GetMaxDuration() > 0 && !info->HasAura(SPELL_AURA_SCHOOL_ABSORB)
        && !SpellDeliversDirectHit(info)
        && target->GetAura(order.cast.spellId, bot->GetGUID()))
        return;

    // Cast-time spells interrupt on movement: plant first. The move
    // executor holds while UNIT_STATE_CASTING and forgives the resume, so
    // the stand-still lasts exactly the cast the planner's safety window
    // budgeted for. The stop itself rides the same forgiveness channel —
    // a first attempt can still fail SPELL_FAILED_MOVING (the movement
    // flag outlives StopMoving within the tick) and without the flag the
    // eaten leg was counted as an authority violation (finding B8: three
    // runner reasserts, one per failed-then-retried hard cast). Channels
    // count too (run 18: Penance pressed on the run — CalcCastTime reads
    // 0 for every channel, so the plant never fired and the cast died
    // SPELL_FAILED_MOVING).
    if (info->CalcCastTime() > 0 || (info->IsChanneled() && info->GetMaxDuration() > 0))
    {
        bot->StopMoving();
        order.lostControl = true;
    }

    // A chasing bot's orientation lags its path on sharp turns and directed
    // casts fail UNIT_NOT_INFRONT (fight-3-1784302101, result 134) — face
    // the target before casting; the brain owns movement, so this is ours
    // to fix. Run 18: core SetFacingToObject silently no-ops while MOVING
    // ("never face when already moving"), which is exactly when a fleeing
    // caster needs it — every surviving 134 was a mid-move press. SetInFront
    // writes the orientation the cast check reads regardless of movement;
    // the spline call stays for the client-visible turn once planted.
    if (target != bot)
    {
        bot->SetInFront(target);
        bot->SetFacingToObject(target);
    }

    SpellCastResult const result = bot->CastSpell(target, order.cast.spellId, false);

    // Successes ALWAYS log; failures log on transition (per spell), so the
    // 50ms retry stream stays quiet but no landed cast ever goes missing.
    LastCast& last = _lastResult[bot->GetGUID()];
    bool const success = result == SPELL_CAST_OK;
    if (success || last.spellId != order.cast.spellId || last.result != uint32(result) + 1)
    {
        last.spellId = order.cast.spellId;
        last.result = success ? 0 : uint32(result) + 1;
        std::string line = Acore::StringFormat("CAST bot={} spell={} result={}",
            bot->GetName(), order.cast.spellId, uint32(result));
        // Run 16 (ally lane live): a non-self target is part of the
        // decision — the tgt field below was the only proof the shield
        // went to the mate.
        if (order.cast.target && order.cast.target != bot->GetGUID())
            if (Unit* targetUnit = ObjectAccessor::GetUnit(*bot, order.cast.target))
            {
                line += Acore::StringFormat(" tgt={}", targetUnit->GetName());
                // Kick poker visibility: when we land something on a caster,
                // record HOW LATE into the bar it hit (hard cast) or that it
                // was a channel (kick-on-sight) — the only way to read whether
                // the poker is timing the kick or firing blind.
                Spell* vc = targetUnit->GetCurrentSpell(CURRENT_GENERIC_SPELL);
                if (!vc)
                    vc = targetUnit->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
                if (vc && targetUnit->HasUnitState(UNIT_STATE_CASTING))
                    line += Acore::StringFormat(" victimCast={} rem={}ms chan={}",
                        vc->GetSpellInfo()->Id,
                        uint32(std::max(0, vc->GetCastTimeRemaining())),
                        vc->GetSpellInfo()->IsChanneled() ? 1 : 0);
            }
        LOG_INFO("arenabots", "{}", line);
        log.Event("CAST", line);
    }
}

void CastExecutor::Pump(Player* bot, BotOrder& order, FightLog& log)
{
    // Aborts are the tick's business (one-shot semantics); an order mid-
    // abort or already casting has nothing to gain from the fast path.
    if (!order.cast.active || order.cast.abortCurrent
        || bot->HasUnitState(UNIT_STATE_CASTING))
        return;

    uint32 const nowMs = getMSTime();
    uint32& lastMs = _lastPumpMs[bot->GetGUID()];
    if (nowMs - lastMs < 10)
        return;

    // Fire only when the core's own clocks read open — this is what makes
    // the pump a queue and not a spam loop: between events every call
    // exits on the GCD check.
    SpellInfo const* info = sSpellMgr->GetSpellInfo(order.cast.spellId);
    if (!info || bot->GetGlobalCooldownMgr().GetGlobalCooldown(info) > 0
        || bot->HasSpellCooldown(order.cast.spellId))
        return;

    lastMs = nowMs;
    Execute(bot, order, log);
}

} // namespace Arenabots
