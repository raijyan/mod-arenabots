/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Priest kit — per CLASS, like every kit: entries gate themselves on the
 * bot's actual spellbook (an unlearned rank resolves to "unknown" and is
 * skipped), so talent abilities like Pain Suppression simply switch off on
 * builds that lack them — the spellbook is the spec detector, at ability
 * granularity. One live entry so far — Psychic Scream (baseline, all
 * specs), the reference sim's SCARE and the module's first ability (Mike,
 * 2026-07-17). Full kit lands at gate 5 from
 * docs/wotlk-disc-priest-gladiator-guide.md (§3 kit buckets, §5.1
 * escalation ladder, §4 weave/DR/mana rules) — the flagship build is
 * disc, and the table's PRIORITY ORDER is tuned for it; a genuinely
 * different ordering for another build is what the registry's reserved
 * spec key is for, if ever needed.
 *
 * Paid-for kit facts that MUST be expressed as conditions here
 * (docs/arenabrain-design.md §7):
 *  - Pain Suppression fires on PREDICTED TIME-TO-DIE, not an hp% panic line.
 *  - Psychic Scream is a self-anchored PBAoE: immunity scan on BOTH target
 *    slots, and the priest's own Fear Ward silently blocks it
 *    (KIT_PBAOE_SCAN_BOTH_SLOTS — scan helper lands with gate 5; the drill
 *    chasers carry no fear immunity).
 *  - Offensive filler causes a heal-school lockout (HealSchoolOpen gate on
 *    every filler entry).
 *  - Every Man for Himself-class effects need KIT_ALLOW_WHILE_STUNNED.
 */

#include "ArenaBotsKit.h"

#include "Player.h"
#include "SharedDefines.h"

namespace Arenabots
{

namespace
{
    // Psychic Scream's aura radius is 8y; demand targets a little inside it
    // so latency and the next 50ms of chaser movement can't waste the cast.
    constexpr float SCREAM_RADIUS = 7.0f;
    constexpr uint32 SCREAM_MIN_VICTIMS = 2;

    constexpr uint32 SPELL_PW_SHIELD_R1 = 17;
    constexpr uint32 SPELL_RENEW_R1 = 139;
    constexpr uint32 SPELL_FLASH_HEAL_R1 = 2061;
    constexpr uint32 AURA_WEAKENED_SOUL = 6788;

    // Hard casts happen only inside a paid-for safety window: every live
    // threat far enough that the cast finishes before contact, or CC'd
    // past the cast's end.
    constexpr float SAFE_CAST_ENEMY_DIST = 15.0f;
    constexpr uint32 SAFE_CAST_CC_MS = 2000;

    UnitTrack const* SelfTrack(KitContext const& ctx)
    {
        return ctx.view->truth ? ctx.view->truth->Track(ctx.self->GetGUID()) : nullptr;
    }

    char const* SafeCastWindow(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || enemy.ccdRemainingMs >= SAFE_CAST_CC_MS)
                continue;
            if (ctx.self->GetExactDist2d(&enemy.pos) < SAFE_CAST_ENEMY_DIST)
                return "unsafe";
        }
        return nullptr;
    }

    // The sim's scare rule: fires only when it can hit TWO+ chasers at once
    // — each within range AND in the caster's line of sight. (Mike: later
    // it also fires on a single target when it reduces danger or assists a
    // kill — that arrives as a separate entry with its own condition, not a
    // loosening of this one.)
    char const* ScreamUsable(KitContext const& ctx)
    {
        if (char const* reason = OffCooldown(ctx))
            return reason;

        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";

        uint32 victims = 0;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive)
                continue;
            if (ctx.self->GetExactDist2d(&enemy.pos) > SCREAM_RADIUS)
                continue;
            if (!truth->RayLoS(ctx.self->GetPosition(), enemy.pos))
                continue;
            ++victims;
        }

        if (victims < SCREAM_MIN_VICTIMS)
            return victims == 0 ? "victims:0" : "victims:1";
        return nullptr;
    }

    ObjectGuid ScreamTarget(KitContext const& ctx)
    {
        return ctx.self->GetGUID();     // self-anchored PBAoE
    }

    char const* ShieldUsable(KitContext const& ctx)
    {
        if (char const* reason = OffCooldown(ctx))
            return reason;
        if (ctx.self->HasAura(AURA_WEAKENED_SOUL))
            return "weakened-soul";
        if (ctx.self->HasAura(ctx.spellId))
            return "active";

        UnitTrack const* self = SelfTrack(ctx);
        if (self && self->dps <= 0.0f && self->healthPct >= 0.99f)
            return "no-pressure";
        return nullptr;
    }

    char const* RenewUsable(KitContext const& ctx)
    {
        if (char const* reason = OffCooldown(ctx))
            return reason;
        if (ctx.self->HasAura(ctx.spellId))
            return "active";
        if (ctx.self->GetHealthPct() >= 90.0f)
            return "healthy";
        return nullptr;
    }

    char const* FlashHealUsable(KitContext const& ctx)
    {
        if (char const* reason = OffCooldown(ctx))
            return reason;
        if (ctx.self->GetHealthPct() >= 75.0f)
            return "healthy";
        return SafeCastWindow(ctx);
    }

    ObjectGuid SelfTarget(KitContext const& ctx)
    {
        return ctx.self->GetGUID();
    }

    // Scream on top, then the instant mitigation, then the safety-window
    // hard heal, then the ticking filler. Scream's TTD arithmetic (seconds
    // bought vs seconds to live, per-target immunity, team context) is a
    // future design pass — the metric is measured and logged, nothing
    // consumes it yet.
    KitEntry const PRIEST[] =
    {
        { "PsychicScream",   8122,                &ScreamUsable,    &ScreamTarget, KIT_PBAOE_SCAN_BOTH_SLOTS },
        { "PowerWordShield", SPELL_PW_SHIELD_R1,  &ShieldUsable,    &SelfTarget,   0 },
        { "FlashHeal",       SPELL_FLASH_HEAL_R1, &FlashHealUsable, &SelfTarget,   0 },
        { "Renew",           SPELL_RENEW_R1,      &RenewUsable,     &SelfTarget,   0 },
    };

    // GATE 5 model layer — the §7 paid-for facts live in the semantics
    // column: scream's per-victim PBAoE immunity scan (findings 132/132b).
    // Pain Suppression / EMFH pick up SEM_TTD_TRIGGER / SEM_ALLOW_WHILE_
    // STUNNED when their decl lines land with the full disc kit.
    AbilityDecl const PRIEST_DECLS[] =
    { // name              rank-1                  roles                          semantics
        { "PsychicScream",   8122,                ROLE_PEEL | ROLE_CC,           SEM_PBAOE_BOTH_SLOTS },
        { "PowerWordShield", SPELL_PW_SHIELD_R1,  ROLE_SURVIVAL,                 0 },
        { "FlashHeal",       SPELL_FLASH_HEAL_R1, ROLE_SURVIVAL | ROLE_SUSTAIN,  0 },
        { "Renew",           SPELL_RENEW_R1,      ROLE_SUSTAIN,                  0 },
    };

    Kit const KIT{ "priest", PRIEST, PRIEST_DECLS };
}

// Called from RegisterAllKits() (kits/ArenaBotsKits.cpp) — the explicit
// registration chain that survives static-lib linking (finding A6).
void RegisterKitPriest()
{
    RegisterKit(CLASS_PRIEST, 0, KIT);
}

} // namespace Arenabots
