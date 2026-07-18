/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Warrior kit — the full arms flagship pass from
 * docs/class-guides/wotlk-arms-warrior-gladiator-guide.md (first proper
 * class fill, 2026-07-18). One decl line per ability; conditions are
 * POLICY over model queries (gate 5.2) — the physics (cooldown, stance,
 * rage, the reach-mirrored range window, LoS, DR) stays derived.
 *
 * TOOLSET REFRESH (engine slice 1, W1/W2/W3-slice/W4/W8/W9/W10-lite
 * landed): the full 33-decl book is searchable (MAX_SPECS 32), weapon
 * damage projects through the real melee pipelines, and the model now
 * DERIVES the facts the first pass hand-encoded — Juggernaut's
 * in-combat Charge (IGNORE_AURASTATE misc-1 in T1 + enumeration),
 * Overpower's combo gate (needsComboPoints + the TfB-class lift),
 * Execute's HEALTHLESS_20 (snapshot bar + Sudden Death lift), Heroic
 * Strike's swing-rider (onNextSwing). The legacy-walk conditions below
 * mirror those gates as policy OVER the derived facts (ctx.spec fields
 * + HasIgnoreAuraState), never re-encoding spell ids.
 *
 * DECL ORDER still matters twice: Battle Stance must stay the FIRST
 * posture decl (run-14 doctrine: only the kit's first posture may camp
 * out of combat), and order remains the book/enabler-edge order.
 *
 * Still-open gaps this kit is written against (status tracked in
 * docs/warrior-kit-engine-gaps.md): W5 — no value term for the
 * buff/debuff class (MS's healing debuff, snares, Disarm, every
 * self-buff), so those entries fire on the legacy walk only; W6 — no
 * weapon-swap action (shield kit gated "no-shield"); W7 — the legacy
 * walk's blanket lost-control gate (Berserker Rage/EMFH fear-breaks);
 * W9-remainder — hostile lane is focus-only (ccAssignment unread) and
 * the ally lane covers heals/absorbs, not Intervene.
 *
 * Doctrine encoded from the guide:
 *  - §7 priority: MS on cooldown always; OP on proc; Execute on SD/20%;
 *    Rend refreshed <3s, never clipped; Hamstring keeps the target snared.
 *  - §6 rage ledger (lite): dumps (Heroic Strike, shout upkeep, Thunder
 *    Clap) never spend below the next Mortal Strike's 30 rage.
 *  - §9 closers: Charge opener/in-combat (Juggernaut), Intercept behind
 *    the same stance as Pummel; banking doctrine is team-brain material.
 *  - §8 defense: Berserker Rage breaks fear, Enraged Regeneration fires
 *    early in a soak, shield abilities gate honestly on the shield the
 *    2H arms warrior is not holding (weapon-swap = gaps doc W6).
 */

#include "ArenaBotsKit.h"

#include "ArenaBotsAbilityBook.h"
#include "ArenaBotsScoreUnits.h"
#include "Item.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "SharedDefines.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Unit.h"

#include <cstring>

namespace Arenabots
{

namespace
{
    // Stances.
    constexpr uint32 SPELL_BATTLE_STANCE = 2457;
    constexpr uint32 SPELL_DEFENSIVE_STANCE = 71;
    constexpr uint32 SPELL_BERSERKER_STANCE = 2458;

    // Closers / mobility.
    constexpr uint32 SPELL_CHARGE_R1 = 100;
    constexpr uint32 SPELL_INTERCEPT_R1 = 20252;
    constexpr uint32 SPELL_INTERVENE = 3411;

    // The damage jobs (§7).
    constexpr uint32 SPELL_MORTAL_STRIKE_R1 = 12294;
    constexpr uint32 SPELL_OVERPOWER_R1 = 7384;
    constexpr uint32 SPELL_EXECUTE_R1 = 5308;
    constexpr uint32 SPELL_REVENGE_R1 = 6572;
    constexpr uint32 SPELL_REND_R1 = 772;
    constexpr uint32 SPELL_HEROIC_STRIKE_R1 = 78;
    constexpr uint32 SPELL_HEROIC_THROW = 57755;
    constexpr uint32 SPELL_SHATTERING_THROW = 64382;
    constexpr uint32 SPELL_SWEEPING_STRIKES = 12328;
    constexpr uint32 SPELL_BLADESTORM = 46924;
    constexpr uint32 SPELL_RECKLESSNESS = 1719;

    // Snares / CC / kicks (§9-§10).
    constexpr uint32 SPELL_HAMSTRING_R1 = 1715;
    constexpr uint32 SPELL_PIERCING_HOWL = 12323;
    constexpr uint32 SPELL_INTIMIDATING_SHOUT = 5246;
    constexpr uint32 SPELL_PUMMEL_R1 = 6552;
    constexpr uint32 SPELL_SHIELD_BASH_R1 = 72;

    // Resources / defense (§6, §8).
    constexpr uint32 SPELL_BLOODRAGE = 2687;
    constexpr uint32 SPELL_BERSERKER_RAGE = 18499;
    constexpr uint32 SPELL_ENRAGED_REGENERATION = 55694;
    constexpr uint32 SPELL_THUNDER_CLAP_R1 = 6343;
    constexpr uint32 SPELL_DEMORALIZING_SHOUT_R1 = 1160;
    constexpr uint32 SPELL_BATTLE_SHOUT_R1 = 6673;
    constexpr uint32 SPELL_RETALIATION = 20230;
    constexpr uint32 SPELL_SPELL_REFLECTION = 23920;
    constexpr uint32 SPELL_DISARM = 676;
    constexpr uint32 SPELL_SHIELD_WALL = 871;
    constexpr uint32 SPELL_SHIELD_BLOCK = 2565;

    // §4: Human is the gladiator standard — EMFH is the trinket slot.
    constexpr uint32 SPELL_EMFH = 59752;

    // Physical-immunity bubbles Shattering Throw exists to delete (§7):
    // Divine Shield, Ice Block, Hand of Protection ranks.
    constexpr uint32 BUBBLE_AURAS[] = { 642, 45438, 1022, 5599, 10278 };

    // Policy numbers (all guide-sourced, none physics).
    constexpr float EXECUTE_HP_FRAC = 0.20f;
    constexpr int32 REND_REFRESH_MS = 3000;             // §7: refresh <3s, never clip
    constexpr uint32 MS_RESERVE_RAGE = 300;             // §6: never dump below the next MS (30 rage, x10 units)
    constexpr uint32 HS_SURPLUS_RAGE = 600;             // §6: >60 rage = Heroic Strike dump
    constexpr float RECK_WINDOW_HP_FRAC = 0.35f;        // §11: burst topper wants a closing kill
    constexpr float MELEE_JOB_YD = 8.0f;                // §9: inside 8y the walk is free — no closer, no throw
    constexpr float CLEAVE_RADIUS_YD = 8.0f;            // §7: Sweeping/Bladestorm want 2 stacked enemies
    constexpr float HOWL_RADIUS_YD = 10.0f;
    constexpr float SHOUT_RADIUS_YD = 10.0f;
    constexpr float ER_SOAK_HP_FRAC = 0.55f;            // §8: early in the soak, not a death rattle
    constexpr float SHIELD_WALL_TTD_SEC = 5.0f;
    constexpr float EMFH_TTD_SEC = 8.0f;                // §11: trinket only what the death clock says is lethal
    constexpr float REFLECT_LAST_REACT_MS = 700.0f;     // §8: raise inside the final ~0.4s + order latency
    constexpr uint64 SNARE_MECHANICS = (1ull << MECHANIC_SNARE) | (1ull << MECHANIC_ROOT)
        | (1ull << MECHANIC_DAZE);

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

    UnitTrack const* FocusTrack(KitContext const& ctx)
    {
        if (!ctx.directive || !ctx.view->truth)
            return nullptr;
        return ctx.view->truth->Track(ctx.directive->focus);
    }

    UnitTrack const* SelfTrack(KitContext const& ctx)
    {
        return ctx.view->truth ? ctx.view->truth->Track(ctx.self->GetGUID()) : nullptr;
    }

    // Half the class is shield-gated (§5); the 2H arms warrior fails here
    // until the engine grows a weapon-swap action (gaps doc W6).
    bool HasShield(KitContext const& ctx)
    {
        return ctx.self->GetShield(true) != nullptr;
    }

    uint32 FoesWithin(KitContext const& ctx, float radiusYd)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return 0;
        uint32 n = 0;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
            if (enemy.alive && ctx.self->GetExactDist2d(&enemy.pos) <= radiusYd
                && truth->RayLoS(ctx.self->GetPosition(), enemy.pos))
                ++n;
        return n;
    }

    uint32 UnsnaredFoesWithin(KitContext const& ctx, float radiusYd)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return 0;
        uint32 n = 0;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || ctx.self->GetExactDist2d(&enemy.pos) > radiusYd
                || !truth->RayLoS(ctx.self->GetPosition(), enemy.pos))
                continue;
            Unit* victim = ObjectAccessor::FindPlayer(enemy.guid);
            if (victim && victim->HasAuraWithMechanic(SNARE_MECHANICS))
                continue;
            ++n;
        }
        return n;
    }

    // Gate 5.4: hard casts price against movement's exported stay-window
    // (same contract as the priest kit's Flash Heal).
    char const* CastFitsWindow(KitContext const& ctx)
    {
        if (!ctx.budget || !ctx.spec)
            return nullptr;
        float const castSec = float(ctx.spec->info->CalcCastTime(ctx.self)) / 1000.0f;
        if (castSec <= 0.0f)
            return nullptr;
        return ctx.budget->stayWindowSec >= castSec + CAST_SAFETY_MARGIN_SEC ? nullptr : "no-window";
    }

    // ---- stances: policy over the DERIVED enabler edges ----

    // A sibling this posture serves that is blocked ONLY by the stance
    // (its ModelUsable verdict is exactly "stance"), with its own target
    // physics passing. A sibling castable in the CURRENT form needs no
    // dance and must not trigger one — the enabler edges now include
    // multi-stance abilities (Execute is battle AND berserker), so the
    // old fall-through on a fully-castable sibling would have danced
    // for nothing.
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
            if (!servedReason || std::strcmp(servedReason, "stance") != 0)
            {
                reason = servedReason ? servedReason : "no-dance-needed";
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

    // Berserker is a place you VISIT (§5): only dance in for a served
    // sibling that will fire — Intercept in its window, Pummel with a
    // cast to kick.
    char const* BerserkerStanceUsable(KitContext const& ctx)
    {
        if (ctx.self->GetShapeshiftForm() == FORM_BERSERKERSTANCE)
            return "already";
        if (char const* reason = ModelT1(ctx))
            return reason;
        return ServedSiblingReady(ctx, true);
    }

    // Defensive is the survival posture you COMMIT to under focus (§5) —
    // but commitment is a team-brain read; until then the dance fires
    // only for a served sibling (Disarm, Intervene), never as a camp.
    char const* DefensiveStanceUsable(KitContext const& ctx)
    {
        if (ctx.self->GetShapeshiftForm() == FORM_DEFENSIVESTANCE)
            return "already";
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (!ctx.self->IsInCombat())
            return "battle-camps";
        return ServedSiblingReady(ctx, true);
    }

    // ---- closers ----

    // W4 RESOLVED: CheckT1 lifts the out-of-combat requirement itself
    // when Juggernaut's IGNORE_AURASTATE misc-1 aura stands (the hand
    // shim that re-ran the post-combat-verdict checks is deleted; its
    // MODEL-DIVERGE evidence stream served its purpose).
    char const* ChargeUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        return ModelUsable(ctx, focus);
    }

    // §9 banking doctrine ("never spend the second while the first is on
    // cooldown") emerges from table order: Charge sits above, so Intercept
    // is only reached when Charge cannot fire. Kill/save exceptions are
    // team-brain calls.
    char const* InterceptUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        return ModelUsable(ctx, focus);
    }

    // ---- interrupts (§10) ----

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

    char const* ShieldBashUsable(KitContext const& ctx)
    {
        if (!HasShield(ctx))
            return "no-shield";
        return PummelUsable(ctx);
    }

    // ---- the damage jobs (§7 priority list) ----

    // §7.1: on cooldown, on the kill target, always. The weapon hit
    // prices since W2; the 50% healing debuff — the actual job — still
    // has no value term (gaps doc W5), so the engine currently picks MS
    // for its damage alone.
    char const* MortalStrikeUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        return ModelUsable(ctx, focus);
    }

    // §7.2: only after a dodge (the core's hidden combo point on the
    // victim) or a Taste for Blood-class proc. W3-slice refresh: the
    // requirement and its lift are DERIVED now (spec.needsComboPoints +
    // HasIgnoreAuraState — the same pair the engine's enumeration
    // checks); this condition is the legacy walk's mirror of that gate,
    // no spell ids re-encoded.
    char const* OverpowerUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        if (ctx.spec->needsComboPoints && ctx.self->GetComboPoints(focus) == 0
            && !HasIgnoreAuraState(ctx.self, ctx.spec->info, -1))
            return "no-proc";
        return nullptr;
    }

    // §7.3: <20% target HP, or any HP on a Sudden Death-class proc.
    // W3-slice refresh: HEALTHLESS gates and their IGNORE_AURASTATE lift
    // are derived — this mirrors the engine's enumeration gate for the
    // legacy walk (the perception bar stands in for the snapshot bar).
    char const* ExecuteUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;

        UnitTrack const* track = FocusTrack(ctx);
        if (ctx.spec->targetAuraState == AURA_STATE_HEALTHLESS_20_PERCENT
            && track && track->healthPct > EXECUTE_HP_FRAC
            && !HasIgnoreAuraState(ctx.self, ctx.spec->info, -1))
            return "hp>20";
        return nullptr;
    }

    // Revenge (baseline, Defensive stance): a cheap, hard instant gated
    // by the DEFENSE aura state — set on block/dodge/parry — and thus a
    // soak-posture filler (§1 damage-soak bot, up to ~70% of a hard
    // match in Defensive). W3-REMAINDER example: the model derives
    // HEALTHLESS *target* states but not *caster* aura states, so the
    // proc gate is hand-read here; on the engine path it falls to the
    // oracle+backoff the W3 slice built for exactly the non-health
    // states. ModelUsable's CheckShapeshift enforces the stance, so the
    // entry stays quiet ("stance") whenever the warrior is in Battle.
    char const* RevengeUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        if (!ctx.self->HasAuraState(AURA_STATE_DEFENSE))
            return "no-proc";
        return nullptr;
    }

    // §7.4: refresh only when missing or <3s remaining — never clip a
    // healthy Rend (it is the Taste for Blood metronome).
    char const* RendUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;

        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!target)
            return "no-target";
        if (Aura* rend = target->GetAura(ctx.spellId, ctx.self->GetGUID()))
            if (rend->GetDuration() > REND_REFRESH_MS)
                return "ticking";
        return nullptr;
    }

    // §9 snare doctrine: the kill target is ALWAYS snared; never
    // overwrite a standing snare/root for zero gain (rage ledger).
    char const* HamstringUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;

        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!target)
            return "no-target";
        if (target->HasAuraWithMechanic(SNARE_MECHANICS))
            return "snared";
        return nullptr;
    }

    // §9: the AoE snare for what Hamstring can't cover — stacked enemies,
    // or a runner outside melee reach but inside the 10y howl.
    char const* PiercingHowlUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        return UnsnaredFoesWithin(ctx, HOWL_RADIUS_YD) > 0 ? nullptr : "victims:0";
    }

    // §8: the targeted cower is a pseudo-Polymorph — 8s incapacitate that
    // does not displace. DR economy (≥50% duration, fear-DR calendar with
    // the partner) is the projection/team layer; the hand policy only
    // refuses to stack it on a target already controlled.
    char const* IntimidatingShoutUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        UnitTrack const* track = FocusTrack(ctx);
        if (track && track->ccd)
            return "already-ccd";
        return nullptr;
    }

    // ---- rage economy (§6) ----

    // Pool only while some served spender is short of rage and off
    // cooldown — in combat, never as a gate ritual (finding B2/A16).
    char const* BloodrageUsable(KitContext const& ctx)
    {
        if (!ctx.self->IsInCombat())
            return "not-in-combat";
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (!ctx.spec || !ctx.book)
            return "no-spec";
        if (!ctx.spec->enableCount)
            return "serves-nothing";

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

    // §6: the rage dump — queue only above the surplus line so the next
    // MS is never starved (HS-clipping MS is the classic error). The
    // armed-rider check mirrors the engine's W10-lite gate off the
    // derived onNextSwing fact.
    char const* HeroicStrikeUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        if (ctx.spec->onNextSwing && ctx.self->GetCurrentSpell(CURRENT_MELEE_SPELL))
            return "queued";
        if (ctx.self->GetPower(POWER_RAGE) < HS_SURPLUS_RAGE)
            return "pooling";
        return nullptr;
    }

    // ---- offensive cooldowns (§7/§11) ----

    char const* SweepingStrikesUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        return FoesWithin(ctx, CLEAVE_RADIUS_YD) >= 2 ? nullptr : "victims<2";
    }

    // §7: scripted-window preconditions (healer answered, disarm ledger)
    // are team-brain; the hand policy demands the stacked pair that makes
    // the 6s of whirlwinds pay.
    char const* BladestormUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        return FoesWithin(ctx, CLEAVE_RADIUS_YD) >= 2 ? nullptr : "victims<2";
    }

    // §11: the burst topper — only into a closing kill in contact.
    char const* RecklessnessUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        UnitTrack const* track = FocusTrack(ctx);
        if (!track || !track->alive)
            return "no-focus";
        if (track->healthPct > RECK_WINDOW_HP_FRAC
            || ctx.self->GetExactDist2d(&track->pos) > MELEE_JOB_YD)
            return "no-window";
        return nullptr;
    }

    // §7: exists to delete the paladin bubble at the kill moment; the
    // pre-aimed cast (start as the bubble goes up) needs the enemy
    // cooldown ledger — hand policy fires on the standing bubble.
    char const* ShatteringThrowUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!target)
            return "no-target";
        bool bubbled = false;
        for (uint32 aura : BUBBLE_AURAS)
            bubbled = bubbled || target->HasAura(aura);
        if (!bubbled)
            return "no-bubble";
        // T2 immunity would veto the whole point of the cast — check T1
        // + range facts only (the bubble IS the "immune" verdict).
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (char const* reason = CastFitsWindow(ctx))
            return reason;
        float const dist = ctx.self->GetExactDist(target);
        if (ctx.spec->maxRangeYd > 0.0f && dist > ctx.spec->maxRangeYd)
            return "range:max";
        return nullptr;
    }

    // §7: drink denial / pillar tag / pre-gap pressure — melee range owns
    // the global once inside the dead band.
    char const* HeroicThrowUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        UnitTrack const* track = FocusTrack(ctx);
        if (track && ctx.self->GetExactDist2d(&track->pos) <= MELEE_JOB_YD)
            return "in-contact";
        return nullptr;
    }

    // ---- pressure-relief AoE (§7/§8) ----

    char const* ThunderClapUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelUsable(ctx, ctx.self->GetGUID()))
            return reason;
        if (ctx.self->GetPower(POWER_RAGE) < MS_RESERVE_RAGE + ctx.spec->powerCost)
            return "pooling";
        return FoesWithin(ctx, CLEAVE_RADIUS_YD) > 0 ? nullptr : "victims:0";
    }

    char const* DemoralizingShoutUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelUsable(ctx, ctx.self->GetGUID()))
            return reason;
        if (ctx.self->GetPower(POWER_RAGE) < MS_RESERVE_RAGE + ctx.spec->powerCost)
            return "pooling";

        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || ctx.self->GetExactDist2d(&enemy.pos) > SHOUT_RADIUS_YD)
                continue;
            Unit* victim = ObjectAccessor::FindPlayer(enemy.guid);
            if (victim && !victim->HasAura(ctx.spellId))
                return nullptr;
        }
        return "debuffed";
    }

    char const* BattleShoutUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (ctx.self->HasAura(ctx.spellId))
            return "active";
        if (ctx.self->IsInCombat()
            && ctx.self->GetPower(POWER_RAGE) < MS_RESERVE_RAGE + ctx.spec->powerCost)
            return "pooling";
        return nullptr;
    }

    // ---- defense (§8) ----

    // Breaks fear from INSIDE it. Post-refresh status: the search SEES
    // this spec now (W1 resolved) and the per-spell control gate lets it
    // through while feared, but as EffectKind::Buff it still prices zero
    // (W5) and the legacy walk's blanket gate still blocks it (W7) — the
    // fear-break has no live path until either lands. ROLE_ANSWER (P12)
    // is tagged so ENEMY models at least see our fear answer as a clock.
    char const* BerserkerRageUsable(KitContext const& ctx)
    {
        if (!ctx.self->HasUnitState(UNIT_STATE_FLEEING))
            return "not-feared";
        return ModelT1(ctx);
    }

    // §4/§11: EMFH is the trinket slot — break CC only when the death
    // clock says the chain is lethal (mirrors the priest kit's EMFH;
    // Second Wind makes eating non-lethal CC actively fine).
    char const* EmfhUsable(KitContext const& ctx)
    {
        if (!ctx.self->HasUnitState(UNIT_STATE_LOST_CONTROL))
            return "not-ccd";
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > EMFH_TTD_SEC)
            return "not-dying";
        return ModelT1(ctx);
    }

    // §8: early in the soak, not as a death rattle. The predicted-TTD
    // trigger (SEM_TTD_TRIGGER) is the real design; net-dps + hp band is
    // the interim hand read.
    char const* EnragedRegenerationUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->dps <= 0.0f || self->healthPct > ER_SOAK_HP_FRAC)
            return "healthy";
        return nullptr;
    }

    // §8: answer to a scripted enemy burst; fires off the death clock.
    char const* ShieldWallUsable(KitContext const& ctx)
    {
        if (!HasShield(ctx))
            return "no-shield";
        if (char const* reason = ModelT1(ctx))
            return reason;
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > SHIELD_WALL_TTD_SEC)
            return "not-dying";
        return nullptr;
    }

    char const* ShieldBlockUsable(KitContext const& ctx)
    {
        if (!HasShield(ctx))
            return "no-shield";
        if (char const* reason = ModelT1(ctx))
            return reason;
        return FoesWithin(ctx, MELEE_JOB_YD) > 0 ? nullptr : "no-melee";
    }

    // §8: deletes an enemy melee's burst window. Timing it to the actual
    // burst activation event is the ledger's job; the hand gate only
    // refuses targets with nothing to disarm.
    char const* DisarmUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        Player* target = ObjectAccessor::FindPlayer(focus);
        if (target && !target->GetWeaponForAttack(BASE_ATTACK, true))
            return "no-weapon";
        return nullptr;
    }

    // The core's reflect rule (Spell::m_canReflect): magic dmg-class,
    // not an ability, no NO_REFLECTION/NO_IMMUNITIES attrs, hostile.
    bool Reflectable(uint32 spellId)
    {
        SpellInfo const* info = sSpellMgr->GetSpellInfo(spellId);
        if (!info)
            return false;
        return info->DmgClass == SPELL_DAMAGE_CLASS_MAGIC
            && !info->HasAttribute(SPELL_ATTR0_IS_ABILITY)
            && !info->HasAttribute(SPELL_ATTR1_NO_REFLECTION)
            && !info->HasAttribute(SPELL_ATTR0_NO_IMMUNITIES)
            && !info->IsPositive();
    }

    // §8: the frame-perfect reflect — W8 RESOLVED gave the track cast
    // IDENTITY (castSpellId + castTargetGuid), so this now fires only on
    // a genuinely reflectable cast aimed at ME, inside the last-react
    // window no human fake-cast can beat. Still dead for a 2H arms
    // warrior until weapon-swap (W6) puts the shield on.
    char const* SpellReflectionUsable(KitContext const& ctx)
    {
        if (!HasShield(ctx))
            return "no-shield";
        if (char const* reason = ModelT1(ctx))
            return reason;

        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
            if (enemy.alive && enemy.castingNow
                && float(enemy.castRemainMs) <= REFLECT_LAST_REACT_MS
                && enemy.castTargetGuid == ctx.self->GetGUID()
                && Reflectable(enemy.castSpellId))
                return nullptr;
        return "no-cast";
    }

    // §7: niche anti-cleave — needs the melee pile actually on us.
    char const* RetaliationUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        return FoesWithin(ctx, MELEE_JOB_YD) >= 2 ? nullptr : "victims<2";
    }

    // §13: peel-charge to the pressured partner; also the snare-immune
    // reposition. W9's ally lane covers explicit-target HEALS/ABSORBS
    // only — ally-target utility (Intervene's Movement kind) still has
    // no engine lane (gaps doc W11), so this stays legacy-walk only,
    // ally picked by worst net dps in Intervene's window.
    ObjectGuid PeelAllyGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        ObjectGuid best;
        float bestDps = 0.0f;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive || ally.guid == ctx.self->GetGUID())
                continue;
            float const dist = ctx.self->GetExactDist2d(&ally.pos);
            if (dist < 8.0f || dist > 25.0f)
                continue;
            if (ally.dps > bestDps)
            {
                bestDps = ally.dps;
                best = ally.guid;
            }
        }
        return best;
    }

    char const* InterveneUsable(KitContext const& ctx)
    {
        ObjectGuid const ally = PeelAllyGuid(ctx);
        if (!ally)
            return "no-peel";
        return ModelUsable(ctx, ally);
    }

    ObjectGuid InterveneTarget(KitContext const& ctx)
    {
        return PeelAllyGuid(ctx);
    }

    // Priority = table order (legacy walk top-down; the engine reads it
    // only as a tie-break prior). Emergency reflexes first — each guards
    // itself to its trigger, so they no-op when calm — then posture/
    // closers/kicks, then the §7 damage list, then windows and upkeep,
    // then the shield-side kit that waits on weapon-swap support.
    KitEntry const WARRIOR[] =
    {
        { "EveryManForHimself", SPELL_EMFH,                 &EmfhUsable,               &SelfTarget,      KIT_ALLOW_WHILE_STUNNED },
        { "BerserkerRage",      SPELL_BERSERKER_RAGE,       &BerserkerRageUsable,      &SelfTarget,      0 },
        { "EnragedRegen",       SPELL_ENRAGED_REGENERATION, &EnragedRegenerationUsable, &SelfTarget,     0 },
        { "ShieldWall",         SPELL_SHIELD_WALL,          &ShieldWallUsable,         &SelfTarget,      0 },
        { "BattleStance",       SPELL_BATTLE_STANCE,        &BattleStanceUsable,       &SelfTarget,      0 },
        { "Charge",             SPELL_CHARGE_R1,            &ChargeUsable,             &FocusTarget,     0 },
        { "BerserkerStance",    SPELL_BERSERKER_STANCE,     &BerserkerStanceUsable,    &SelfTarget,      0 },
        { "Pummel",             SPELL_PUMMEL_R1,            &PummelUsable,             &FocusTarget,     0 },
        { "Intercept",          SPELL_INTERCEPT_R1,         &InterceptUsable,          &FocusTarget,     0 },
        { "MortalStrike",       SPELL_MORTAL_STRIKE_R1,     &MortalStrikeUsable,       &FocusTarget,     0 },
        { "Overpower",          SPELL_OVERPOWER_R1,         &OverpowerUsable,          &FocusTarget,     0 },
        { "Execute",            SPELL_EXECUTE_R1,           &ExecuteUsable,            &FocusTarget,     0 },
        { "Revenge",            SPELL_REVENGE_R1,           &RevengeUsable,            &FocusTarget,     0 },
        { "Rend",               SPELL_REND_R1,              &RendUsable,               &FocusTarget,     0 },
        { "Hamstring",          SPELL_HAMSTRING_R1,         &HamstringUsable,          &FocusTarget,     0 },
        { "IntimidatingShout",  SPELL_INTIMIDATING_SHOUT,   &IntimidatingShoutUsable,  &FocusTarget,     0 },
        { "PiercingHowl",       SPELL_PIERCING_HOWL,        &PiercingHowlUsable,       &SelfTarget,      KIT_PBAOE_SCAN_BOTH_SLOTS },
        { "Bloodrage",          SPELL_BLOODRAGE,            &BloodrageUsable,          &SelfTarget,      0 },
        { "SweepingStrikes",    SPELL_SWEEPING_STRIKES,     &SweepingStrikesUsable,    &SelfTarget,      0 },
        { "Recklessness",       SPELL_RECKLESSNESS,         &RecklessnessUsable,       &SelfTarget,      0 },
        { "Bladestorm",         SPELL_BLADESTORM,           &BladestormUsable,         &SelfTarget,      0 },
        { "ShatteringThrow",    SPELL_SHATTERING_THROW,     &ShatteringThrowUsable,    &FocusTarget,     0 },
        { "HeroicThrow",        SPELL_HEROIC_THROW,         &HeroicThrowUsable,        &FocusTarget,     0 },
        { "ThunderClap",        SPELL_THUNDER_CLAP_R1,      &ThunderClapUsable,        &SelfTarget,      KIT_PBAOE_SCAN_BOTH_SLOTS },
        { "DemoralizingShout",  SPELL_DEMORALIZING_SHOUT_R1, &DemoralizingShoutUsable, &SelfTarget,      KIT_PBAOE_SCAN_BOTH_SLOTS },
        { "HeroicStrike",       SPELL_HEROIC_STRIKE_R1,     &HeroicStrikeUsable,       &FocusTarget,     0 },
        { "BattleShout",        SPELL_BATTLE_SHOUT_R1,      &BattleShoutUsable,        &SelfTarget,      0 },
        { "DefensiveStance",    SPELL_DEFENSIVE_STANCE,     &DefensiveStanceUsable,    &SelfTarget,      0 },
        { "Disarm",             SPELL_DISARM,               &DisarmUsable,             &FocusTarget,     0 },
        { "SpellReflection",    SPELL_SPELL_REFLECTION,     &SpellReflectionUsable,    &SelfTarget,      0 },
        { "Intervene",          SPELL_INTERVENE,            &InterveneUsable,          &InterveneTarget, 0 },
        { "ShieldBlock",        SPELL_SHIELD_BLOCK,         &ShieldBlockUsable,        &SelfTarget,      0 },
        { "ShieldBash",         SPELL_SHIELD_BASH_R1,       &ShieldBashUsable,         &FocusTarget,     0 },
        { "Retaliation",        SPELL_RETALIATION,          &RetaliationUsable,        &SelfTarget,      0 },
    };

    // GATE 5 model layer — one line per ability, ALL searchable since W1
    // raised MAX_SPECS to 32. Order still binds two doctrines: Battle
    // Stance stays the FIRST posture decl (run-14: only the kit's first
    // posture may camp out of combat), and decl order is book/enabler-
    // edge order. Slam is deliberately absent (§7: skip in PvP).
    // ROLE_ANSWER (P12): tagged on the fear/CC answers so ENEMY
    // perception builds answer clocks from this same table.
    AbilityDecl const WARRIOR_DECLS[] =
    { // name                  rank-1                       roles                            semantics
        // ---- the murder core ----
        { "BattleStance",       SPELL_BATTLE_STANCE,        ROLE_POSTURE,                    0 },
        { "Charge",             SPELL_CHARGE_R1,            ROLE_OPENER | ROLE_CLOSER,       0 },
        { "MortalStrike",       SPELL_MORTAL_STRIKE_R1,     ROLE_SUSTAIN | ROLE_BURST,       0 },
        { "Rend",               SPELL_REND_R1,              ROLE_SUSTAIN | ROLE_SETUP,       0 },
        { "Overpower",          SPELL_OVERPOWER_R1,         ROLE_BURST,                      0 },
        { "Execute",            SPELL_EXECUTE_R1,           ROLE_BURST,                      0 },
        { "Revenge",            SPELL_REVENGE_R1,           ROLE_SUSTAIN,                    0 },
        { "Hamstring",          SPELL_HAMSTRING_R1,         ROLE_PEEL | ROLE_SETUP,          0 },
        { "IntimidatingShout",  SPELL_INTIMIDATING_SHOUT,   ROLE_CC | ROLE_PEEL,             0 },
        { "BerserkerStance",    SPELL_BERSERKER_STANCE,     ROLE_POSTURE,                    0 },
        { "Pummel",             SPELL_PUMMEL_R1,            ROLE_INTERRUPT,                  0 },
        { "Intercept",          SPELL_INTERCEPT_R1,         ROLE_CLOSER,                     0 },
        { "Bloodrage",          SPELL_BLOODRAGE,            ROLE_RESOURCE,                   0 },
        // ---- answers, windows, upkeep, the shield kit ----
        { "EveryManForHimself", SPELL_EMFH,                 ROLE_SURVIVAL | ROLE_ANSWER,     SEM_ALLOW_WHILE_STUNNED },
        { "BerserkerRage",      SPELL_BERSERKER_RAGE,       ROLE_SURVIVAL | ROLE_ANSWER,     0 },
        { "PiercingHowl",       SPELL_PIERCING_HOWL,        ROLE_PEEL,                       SEM_PBAOE_BOTH_SLOTS },
        { "HeroicThrow",        SPELL_HEROIC_THROW,         ROLE_SETUP,                      0 },
        { "ThunderClap",        SPELL_THUNDER_CLAP_R1,      ROLE_PEEL,                       SEM_PBAOE_BOTH_SLOTS },
        { "DemoralizingShout",  SPELL_DEMORALIZING_SHOUT_R1, ROLE_SURVIVAL,                  SEM_PBAOE_BOTH_SLOTS },
        { "SweepingStrikes",    SPELL_SWEEPING_STRIKES,     ROLE_BURST,                      0 },
        { "Bladestorm",         SPELL_BLADESTORM,           ROLE_BURST,                      0 },
        { "Recklessness",       SPELL_RECKLESSNESS,         ROLE_BURST,                      0 },
        { "HeroicStrike",       SPELL_HEROIC_STRIKE_R1,     ROLE_SUSTAIN,                    0 },
        { "ShatteringThrow",    SPELL_SHATTERING_THROW,     ROLE_SETUP | ROLE_BURST,         0 },
        { "EnragedRegen",       SPELL_ENRAGED_REGENERATION, ROLE_SURVIVAL,                   0 },
        { "BattleShout",        SPELL_BATTLE_SHOUT_R1,      ROLE_SETUP,                      0 },
        { "DefensiveStance",    SPELL_DEFENSIVE_STANCE,     ROLE_POSTURE,                    0 },
        { "Disarm",             SPELL_DISARM,               ROLE_PEEL | ROLE_SURVIVAL,       0 },
        { "SpellReflection",    SPELL_SPELL_REFLECTION,     ROLE_SURVIVAL,                   0 },
        { "Intervene",          SPELL_INTERVENE,            ROLE_PEEL | ROLE_MOBILITY,       0 },
        { "ShieldWall",         SPELL_SHIELD_WALL,          ROLE_SURVIVAL,                   0 },
        { "ShieldBlock",        SPELL_SHIELD_BLOCK,         ROLE_SURVIVAL,                   0 },
        { "ShieldBash",         SPELL_SHIELD_BASH_R1,       ROLE_INTERRUPT,                  0 },
        { "Retaliation",        SPELL_RETALIATION,          ROLE_SURVIVAL,                   0 },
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
