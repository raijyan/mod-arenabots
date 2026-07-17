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

    KitEntry const PRIEST[] =
    {
        { "PsychicScream", 8122, &ScreamUsable, &ScreamTarget, KIT_PBAOE_SCAN_BOTH_SLOTS },
    };

    Kit const KIT{ "priest", PRIEST };
}

// Called from RegisterAllKits() (kits/ArenaBotsKits.cpp) — the explicit
// registration chain that survives static-lib linking (finding A6).
void RegisterKitPriest()
{
    RegisterKit(CLASS_PRIEST, 0, KIT);
}

} // namespace Arenabots
