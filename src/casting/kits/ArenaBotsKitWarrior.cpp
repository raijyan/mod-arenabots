/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Warrior kit — the charge buttons plus Pummel (gate 5.2: conditions are
 * POLICY over model queries; the physics — cooldown, stance requirement,
 * rage cost, the reach-mirrored 8-25y window, LoS — is derived by the
 * ability book and asked for, never re-encoded by hand. The old 12y
 * empirical closer floor is now EffectiveMinRange doing the same
 * arithmetic core Spell::CheckRange does).
 *
 * Stance dancing stays expressed as ordinary entries, but the sibling
 * gates are the book's derived enabler edges: a stance switch fires only
 * when some ability it SERVES (Berserker Stance → Intercept AND Pummel —
 * the one-to-many edge) is ready in every other respect. CAST-PICK still
 * explains why the stance changed.
 *
 * Pummel is load-bearing, not garnish: without it no enemy in the 1v3
 * carries an interrupt, so the engine's interruptRisk term and the kick
 * halves of the casting bench would be untestable.
 */

#include "ArenaBotsKit.h"

#include "ArenaBotsAbilityBook.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "SharedDefines.h"
#include "Unit.h"

#include <cstring>

namespace Arenabots
{

namespace
{
    constexpr uint32 SPELL_CHARGE_R1 = 100;
    constexpr uint32 SPELL_INTERCEPT_R1 = 20252;
    constexpr uint32 SPELL_PUMMEL_R1 = 6552;
    constexpr uint32 SPELL_BLOODRAGE = 2687;
    constexpr uint32 SPELL_BATTLE_STANCE = 2457;
    constexpr uint32 SPELL_BERSERKER_STANCE = 2458;

    ObjectGuid FocusGuid(KitContext const& ctx)
    {
        if (!ctx.directive || !ctx.view->truth)
            return ObjectGuid::Empty;
        UnitTrack const* track = ctx.view->truth->Track(ctx.directive->focus);
        return track && track->alive ? track->guid : ObjectGuid::Empty;
    }

    ObjectGuid FocusTarget(KitContext const& ctx)
    {
        return ctx.directive ? ctx.directive->focus : ObjectGuid::Empty;
    }

    ObjectGuid SelfTarget(KitContext const& ctx)
    {
        return ctx.self->GetGUID();
    }

    // ---- the closers: pure model — every gate is derived physics ----

    char const* ChargeUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        return ModelUsable(ctx, focus);
    }

    char const* InterceptUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        return ModelUsable(ctx, focus);
    }

    // ---- Pummel: model physics + one line of policy (only kick a cast) ----

    char const* PummelUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;

        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!target || !target->HasUnitState(UNIT_STATE_CASTING))
            return "not-casting";
        return nullptr;
    }

    // ---- the stances: policy over the DERIVED enabler edges ----

    // A sibling this spec serves that is ready in every respect EXCEPT the
    // stance itself (its T1 fails only on "stance"), with its own target
    // physics passing. Returns the blocking reason of the best sibling, or
    // nullptr when some sibling genuinely awaits the dance.
    char const* ServedSiblingReady(KitContext const& ctx, bool requireCasting)
    {
        if (!ctx.spec || !ctx.book)
            return "no-spec";
        if (!ctx.spec->enableCount)
            return "serves-nothing";

        char const* reason = "serves-nothing";
        for (uint8 i = 0; i < ctx.spec->enableCount; ++i)
        {
            AbilitySpec const& served = ctx.book->Specs()[ctx.spec->enables[i]];

            KitContext servedCtx = ctx;
            servedCtx.spellId = served.spellId;
            servedCtx.spec = &served;

            ObjectGuid const target = served.hostile ? FocusGuid(ctx) : ctx.self->GetGUID();
            if (served.hostile && !target)
            {
                reason = "no-focus";
                continue;
            }

            char const* servedReason = ModelUsable(servedCtx, target);
            if (servedReason && std::strcmp(servedReason, "stance") != 0)
            {
                reason = servedReason;
                continue;
            }

            if (requireCasting && served.HasKind(EffectKind::Interrupt))
            {
                Unit* targetUnit = ObjectAccessor::GetUnit(*ctx.self, target);
                if (!targetUnit || !targetUnit->HasUnitState(UNIT_STATE_CASTING))
                {
                    reason = "not-casting";
                    continue;
                }
            }
            return nullptr;
        }
        return reason;
    }

    // Battle Stance is POSTURE, not reaction (fight-3-1784300899): out of
    // combat a warrior camps it so the window only has to fit the Charge
    // itself. In combat the dance must pay for itself via a served sibling.
    char const* BattleStanceUsable(KitContext const& ctx)
    {
        if (ctx.self->GetShapeshiftForm() == FORM_BATTLESTANCE)
            return "already";
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (!ctx.self->IsInCombat())
            return ctx.spec && ctx.spec->enableCount ? nullptr : "serves-nothing";
        return ServedSiblingReady(ctx, false);
    }

    // Only dance INTO berserker for a served sibling that will fire —
    // Intercept in its window, or Pummel with a cast to kick.
    char const* BerserkerStanceUsable(KitContext const& ctx)
    {
        if (ctx.self->GetShapeshiftForm() == FORM_BERSERKERSTANCE)
            return "already";
        if (char const* reason = ModelT1(ctx))
            return reason;
        return ServedSiblingReady(ctx, true);
    }

    // ---- Bloodrage: pool rage FOR a served spender, not on reflex ----

    char const* BloodrageUsable(KitContext const& ctx)
    {
        // In combat only: out of combat the plan is Charge (which generates
        // its own rage), pooled rage decays anyway, and the gate-open burn
        // wasted the cooldown a minute before it could matter.
        if (!ctx.self->IsInCombat())
            return "not-in-combat";
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (!ctx.spec || !ctx.book)
            return "no-spec";
        if (!ctx.spec->enableCount)
            return "serves-nothing";

        // Pool only while some served spender is short of rage and not on
        // cooldown — the derived form of "nothing to pool for (it costs
        // health)".
        char const* reason = "rage-full";
        for (uint8 i = 0; i < ctx.spec->enableCount; ++i)
        {
            AbilitySpec const& served = ctx.book->Specs()[ctx.spec->enables[i]];
            if (ctx.self->GetPower(served.powerType) >= int32(served.powerCost))
                continue;
            if (ctx.self->HasSpellCooldown(served.spellId))
            {
                reason = "served-cd";
                continue;
            }
            if (served.hostile && !FocusGuid(ctx))
            {
                reason = "no-focus";
                continue;
            }
            return nullptr;
        }
        return reason;
    }

    // Top-down priority: the opener first (with its stance served just
    // above it), the kick ahead of the second closer (a cast you can stop
    // beats distance you can close — both live behind the same stance),
    // then the rage pool and the in-combat closer.
    KitEntry const WARRIOR[] =
    {
        { "BattleStance",    SPELL_BATTLE_STANCE,    &BattleStanceUsable,    &SelfTarget,  0 },
        { "Charge",          SPELL_CHARGE_R1,        &ChargeUsable,          &FocusTarget, 0 },
        { "Bloodrage",       SPELL_BLOODRAGE,        &BloodrageUsable,       &SelfTarget,  0 },
        { "BerserkerStance", SPELL_BERSERKER_STANCE, &BerserkerStanceUsable, &SelfTarget,  0 },
        { "Pummel",          SPELL_PUMMEL_R1,        &PummelUsable,          &FocusTarget, 0 },
        { "Intercept",       SPELL_INTERCEPT_R1,     &InterceptUsable,       &FocusTarget, 0 },
    };

    // GATE 5 model layer — one hand-authored line per ability: roles are
    // intent, semantics the script-not-DBC escape hatch, everything else
    // (cooldown, range window, stance, rage cost, the stance/rage enabler
    // edges) DERIVED by the book builder.
    AbilityDecl const WARRIOR_DECLS[] =
    { // name              rank-1                  roles                       semantics
        { "BattleStance",    SPELL_BATTLE_STANCE,    ROLE_POSTURE,               0 },
        { "Charge",          SPELL_CHARGE_R1,        ROLE_OPENER | ROLE_CLOSER,  0 },
        { "Bloodrage",       SPELL_BLOODRAGE,        ROLE_RESOURCE,              0 },
        { "BerserkerStance", SPELL_BERSERKER_STANCE, ROLE_POSTURE,               0 },
        { "Pummel",          SPELL_PUMMEL_R1,        ROLE_INTERRUPT,             0 },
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
