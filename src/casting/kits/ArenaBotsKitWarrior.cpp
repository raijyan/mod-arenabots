/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Warrior kit — the CHARGE BUTTONS (Mike, 2026-07-17): the first chaser
 * abilities, and the reason open ground finally costs what the runner's
 * planner already prices it at (A15 sight, transit exposure). No combat
 * rotation yet — just the two gap closers and the rage that feeds them:
 *
 *   Charge     — out of combat, Battle Stance, 8-25y. The opener.
 *   Intercept  — Berserker Stance, 10 rage, 8-25y. The in-combat closer.
 *   Bloodrage  — the rage generator, pooled FOR Intercept.
 *
 * Stance dancing is expressed as ordinary kit entries: a stance switch only
 * fires when the closer it serves is otherwise ready (known, off cooldown,
 * target in the window), so the CAST-PICK log always explains WHY the stance
 * changed. Rank-1 ids throughout; HighestKnownRank resolves.
 */

#include "ArenaBotsKit.h"

#include "Player.h"
#include "SharedDefines.h"

namespace Arenabots
{

namespace
{
    constexpr uint32 SPELL_CHARGE_R1 = 100;
    constexpr uint32 SPELL_INTERCEPT_R1 = 20252;
    constexpr uint32 SPELL_BLOODRAGE = 2687;
    constexpr uint32 SPELL_BATTLE_STANCE = 2457;
    constexpr uint32 SPELL_BERSERKER_STANCE = 2458;

    // Both closers are 8-25y — but core's range check subtracts the
    // combined combat reach (~3y), so a 9y centre-to-centre pick is ~6y at
    // check time and fails TOO_CLOSE (fight-3-1784302101: every Charge
    // attempt, result 128). The floor holds the reach-adjusted distance
    // above the 8y minimum with a yard of closing margin.
    constexpr float CLOSER_MIN_RANGE = 12.0f;
    constexpr float CLOSER_MAX_RANGE = 24.0f;

    // Intercept costs 10 rage; GetPower(POWER_RAGE) is rage x10.
    constexpr uint32 INTERCEPT_RAGE = 100;

    UnitTrack const* FocusTrack(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth || !ctx.directive)
            return nullptr;
        UnitTrack const* track = truth->Track(ctx.directive->focus);
        return track && track->alive ? track : nullptr;
    }

    // Shared geometry gate for both closers: focus alive, inside the spell
    // window, in line of sight.
    char const* CloserWindow(KitContext const& ctx)
    {
        UnitTrack const* focus = FocusTrack(ctx);
        if (!focus)
            return "no-focus";

        float const d = ctx.self->GetExactDist2d(&focus->pos);
        if (d < CLOSER_MIN_RANGE)
            return "too-close";
        if (d > CLOSER_MAX_RANGE)
            return "out-of-range";
        if (!ctx.view->truth->RayLoS(ctx.self->GetPosition(), focus->pos))
            return "no-los";
        return nullptr;
    }

    ObjectGuid FocusTarget(KitContext const& ctx)
    {
        return ctx.directive ? ctx.directive->focus : ObjectGuid::Empty;
    }

    ObjectGuid SelfTarget(KitContext const& ctx)
    {
        return ctx.self->GetGUID();
    }

    // ---- Charge (the opener: out of combat only, Battle Stance) ----

    // Battle Stance is POSTURE, not reaction (fight-3-1784300899: the
    // window-gated dance meant stance+Charge had to fit inside the runner's
    // brief LoS dips, and no closer ever fired). Out of combat, a warrior
    // camps Battle Stance ready to open — the window then only has to fit
    // the Charge itself.
    char const* BattleStanceUsable(KitContext const& ctx)
    {
        if (ctx.self->GetShapeshiftForm() == FORM_BATTLESTANCE)
            return "already";
        if (ctx.self->IsInCombat())
            return "in-combat";
        if (!HighestKnownRank(ctx.self, SPELL_CHARGE_R1))
            return "no-charge";
        return nullptr;
    }

    char const* ChargeUsable(KitContext const& ctx)
    {
        if (ctx.self->GetShapeshiftForm() != FORM_BATTLESTANCE)
            return "stance";
        if (ctx.self->IsInCombat())
            return "in-combat";
        if (char const* reason = OffCooldown(ctx))
            return reason;
        return CloserWindow(ctx);
    }

    // ---- Intercept (the in-combat closer: Berserker Stance, 10 rage) ----

    char const* InterceptReadyExceptStance(KitContext const& ctx, uint32& interceptId)
    {
        interceptId = HighestKnownRank(ctx.self, SPELL_INTERCEPT_R1);
        if (!interceptId)
            return "no-intercept";
        if (ctx.self->HasSpellCooldown(interceptId))
            return "intercept-cd";
        if (ctx.self->GetPower(POWER_RAGE) < INTERCEPT_RAGE)
            return "rage";
        return CloserWindow(ctx);
    }

    char const* BerserkerStanceUsable(KitContext const& ctx)
    {
        if (ctx.self->GetShapeshiftForm() == FORM_BERSERKERSTANCE)
            return "already";
        uint32 interceptId = 0;
        if (char const* reason = InterceptReadyExceptStance(ctx, interceptId))
            return reason;    // only dance INTO berserker for an Intercept that will fire
        return nullptr;
    }

    char const* InterceptUsable(KitContext const& ctx)
    {
        if (ctx.self->GetShapeshiftForm() != FORM_BERSERKERSTANCE)
            return "stance";
        if (char const* reason = OffCooldown(ctx))
            return reason;
        if (ctx.self->GetPower(POWER_RAGE) < INTERCEPT_RAGE)
            return "rage";
        return CloserWindow(ctx);
    }

    // ---- Bloodrage (pool rage FOR Intercept, not on reflex) ----

    char const* BloodrageUsable(KitContext const& ctx)
    {
        // In combat only: out of combat the plan is Charge (which generates
        // its own rage), pooled rage decays anyway, and the gate-open burn
        // wasted the cooldown a minute before it could matter.
        if (!ctx.self->IsInCombat())
            return "not-in-combat";
        if (char const* reason = OffCooldown(ctx))
            return reason;
        if (ctx.self->GetPower(POWER_RAGE) >= INTERCEPT_RAGE)
            return "rage-full";

        uint32 const interceptId = HighestKnownRank(ctx.self, SPELL_INTERCEPT_R1);
        if (!interceptId)
            return "no-intercept";
        if (ctx.self->HasSpellCooldown(interceptId))
            return "intercept-cd";      // nothing to pool for (it costs health)

        UnitTrack const* focus = FocusTrack(ctx);
        if (!focus)
            return "no-focus";
        return nullptr;
    }

    // Top-down priority: the opener first (with its stance served just
    // above it), then the rage pool, then the in-combat closer (with its
    // stance served just above it).
    KitEntry const WARRIOR[] =
    {
        { "BattleStance",    SPELL_BATTLE_STANCE,    &BattleStanceUsable,    &SelfTarget,  0 },
        { "Charge",          SPELL_CHARGE_R1,        &ChargeUsable,          &FocusTarget, 0 },
        { "Bloodrage",       SPELL_BLOODRAGE,        &BloodrageUsable,       &SelfTarget,  0 },
        { "BerserkerStance", SPELL_BERSERKER_STANCE, &BerserkerStanceUsable, &SelfTarget,  0 },
        { "Intercept",       SPELL_INTERCEPT_R1,     &InterceptUsable,       &FocusTarget, 0 },
    };

    // GATE 5 model layer — one hand-authored line per ability: roles are
    // intent, semantics are the script-not-DBC escape hatch, everything
    // else (cooldown, range window, stance, rage cost, the stance/rage
    // enabler edges) is DERIVED by the book builder.
    AbilityDecl const WARRIOR_DECLS[] =
    { // name              rank-1                  roles                       semantics
        { "BattleStance",    SPELL_BATTLE_STANCE,    ROLE_POSTURE,               0 },
        { "Charge",          SPELL_CHARGE_R1,        ROLE_OPENER | ROLE_CLOSER,  0 },
        { "Bloodrage",       SPELL_BLOODRAGE,        ROLE_RESOURCE,              0 },
        { "BerserkerStance", SPELL_BERSERKER_STANCE, ROLE_POSTURE,               0 },
        { "Intercept",       SPELL_INTERCEPT_R1,     ROLE_CLOSER,                0 },
    };

    Kit const KIT{ "warrior", WARRIOR, WARRIOR_DECLS };
}

// Called from RegisterAllKits() (kits/ArenaBotsKits.cpp) — the explicit
// registration chain that survives static-lib linking (finding A6).
void RegisterKitWarrior()
{
    RegisterKit(CLASS_WARRIOR, 0, KIT);
}

} // namespace Arenabots
