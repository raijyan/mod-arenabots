/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Paladin kit — the Holy gladiator fill from
 * docs/class-guides/wotlk-holy-paladin-gladiator-guide.md (fifth proper
 * class, 2026-07-18, after warrior/priest/hunter/rogue). One decl line
 * per ability; conditions are POLICY over model queries (gate 5.2) — the
 * physics (cooldown, Forbearance/marker gates, range windows, LoS, DR)
 * stays derived. Entries gate on the bot's real spellbook, so the
 * talent actives (Beacon, Aura Mastery, Divine Favor, Divine
 * Illumination, Divine Sacrifice, Holy Shock) switch off on builds that
 * lack them — the book is the spec detector at ability granularity.
 *
 * THE ONE-SCHOOL PROBLEM (§2, the defining constraint): every paladin
 * spell is Holy. A landed kick on ANY hardcast locks the WHOLE kit —
 * heals, Cleanse, Hands, HoJ, even the "instant" Holy Shock are all
 * Holy school. This makes the kick ledger existential, not garnish: the
 * KickSafe gate below is the same one the priest uses, but for the
 * paladin there is no off-school fallback behind it. The engine gaps
 * that hurt the priest a little (P8 school-lockout planning, P11
 * fake-casting) hurt the paladin structurally — see
 * docs/paladin-kit-engine-gaps.md, headline PA-list.
 *
 * WHAT THE ENGINE CANNOT EXPRESS YET (drained through the gaps doc):
 *  - PA1 Beacon-of-Light heal-splash: a heal on the partner is copied to
 *    the self-beacon — the search under-values partner heals and the
 *    self/partner flip is walk-only state. Beacon is MAINTAINED here
 *    (buff decl); the splash happens in-game regardless, so the pump
 *    works, only the valuation/flip is dark.
 *  - PA2 the mutual-lock lookahead: bubble/DP/BoP/LoH share the 61988
 *    Forbearance marker and wings shares the 61987 lock — the PHYSICS
 *    gate is derived (ExcludeCasterAuraSpell, verified), so T1 refuses
 *    an illegal cast correctly; the missing half is the RESERVATION
 *    ("don't spend wings now, bubble is needed within 30s"). Wings is
 *    hand-guarded to a coarse "not while I'm the one dying" proxy.
 *  - PA3 Sacred-Shield → FoL 12s HoT rider: Project can't value a
 *    target-aura-gated proc, so FoL-on-the-shielded-mate reads as a
 *    plain flash. The kit prefers the shielded target by hand.
 *  - PA4 Judgement-of-Justice speed-cap: an anti-kite value that lives
 *    in the movement scorer, not a heal/damage term (extends W5).
 *  - PA5 talent/glyph range: GetMaxRange(false) drops the +30y
 *    Enlightened-Judgements mod — JoJ reads 10y not 40y. Range-gated
 *    entries below carry the caveat.
 *  - PA6 damage redirection (Divine Sacrifice / Hand of Sacrifice /
 *    Divine Guardian) couples two health bars — TTD stays per-unit, so
 *    these fire on coarse partner-TTD/party-pressure proxies.
 *  - PA7 cancel-aura: Divine Plea (−50% healing) and Divine Sacrifice
 *    want a drop-my-own-buff action the executor lacks — they are cast,
 *    never cancelled, so both gate conservatively.
 *  - PA8 auras/seals are exclusive self-buff GROUPS, not stances — the
 *    kit maintains exactly one of each (Concentration, Seal of Wisdom)
 *    by decl'ing only that one; the Aura-Mastery Shadow-Res swap is
 *    BLOCKED (no aura-swap primitive).
 *  - PA9 Aura Mastery as a kick-gate-lift enabler (the license to
 *    hardcast into live kicks) — no enabler-window concept; fired here
 *    on a coarse "kick pressure is blocking a needed heal" trigger.
 *
 * Doctrine encoded from the guide:
 *  - §1 win condition: outlast. Trade renewables (mana, position, short
 *    cds) to bank non-renewables (trinket, bubble, BoP, LoH).
 *  - §5.1 heal priority: emergency (Divine Favor + Holy Shock instant)
 *    → Sacred Shield upkeep → stabilize (FoL on the shielded target) →
 *    stop at topped. Predicted-HP via the perception TTD clock.
 *  - §6 survival ladder, threshold-driven: standing mitigation (Sacred
 *    Shield self, self-Salv) → self-Salv/HoJ peel → trinket → Divine
 *    Shield → BoP self → LoH self, each Forbearance-aware.
 *  - §7 Cleanse: landed magic CC off the team first, never a UA carrier.
 *  - §8 HoJ is never a reflex (cross-CC / peel / interrupt), JoJ is the
 *    anti-kite tag, Hammer of Wrath is execute-only pressure.
 *  - §2 kick ledger: hardcasts (HL/FoL) legal iff no interrupt connects
 *    inside the cast window; instants (Holy Shock, Cleanse, Hands) live
 *    on when kickers are live.
 */

#include "ArenaBotsKit.h"

#include "ArenaBotsAbilityBook.h"
#include "ArenaBotsScoreUnits.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "SharedDefines.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Unit.h"

#include <algorithm>

namespace Arenabots
{

namespace
{
    // Heals (§4).
    constexpr uint32 SPELL_HOLY_LIGHT_R1 = 635;
    constexpr uint32 SPELL_FLASH_OF_LIGHT_R1 = 19750;
    constexpr uint32 SPELL_HOLY_SHOCK_R1 = 20473;
    constexpr uint32 SPELL_LAY_ON_HANDS_R1 = 633;
    constexpr uint32 SPELL_SACRED_SHIELD = 53601;
    constexpr uint32 SPELL_BEACON_OF_LIGHT = 53563;

    // Defensives / Hands (§4, §6).
    constexpr uint32 SPELL_DIVINE_SHIELD = 642;
    constexpr uint32 SPELL_DIVINE_PROTECTION = 498;
    constexpr uint32 SPELL_HAND_OF_PROTECTION_R1 = 1022;
    constexpr uint32 SPELL_HAND_OF_FREEDOM = 1044;
    constexpr uint32 SPELL_HAND_OF_SACRIFICE = 6940;
    constexpr uint32 SPELL_HAND_OF_SALVATION = 1038;
    constexpr uint32 SPELL_DIVINE_SACRIFICE = 64205;
    constexpr uint32 SPELL_AURA_MASTERY = 31821;
    constexpr uint32 SPELL_EMFH = 59752;

    // Cooldowns / mana (§4, §5.3).
    constexpr uint32 SPELL_AVENGING_WRATH = 31884;
    constexpr uint32 SPELL_DIVINE_FAVOR = 20216;
    constexpr uint32 SPELL_DIVINE_ILLUMINATION = 31842;
    constexpr uint32 SPELL_DIVINE_PLEA = 54428;

    // Offense / control (§8).
    constexpr uint32 SPELL_HAMMER_OF_JUSTICE_R1 = 853;
    constexpr uint32 SPELL_TURN_EVIL = 10326;
    constexpr uint32 SPELL_CLEANSE = 4987;
    constexpr uint32 SPELL_HAMMER_OF_WRATH_R1 = 24275;
    constexpr uint32 SPELL_JUDGEMENT_OF_JUSTICE = 53407;
    constexpr uint32 SPELL_JUDGEMENT_OF_WISDOM = 53408;
    constexpr uint32 SPELL_JUDGEMENT_OF_LIGHT = 20271;

    // Maintenance — the exclusive self-buff families (PA8) and blessings.
    constexpr uint32 SPELL_CONCENTRATION_AURA = 19746;
    constexpr uint32 SPELL_SEAL_OF_WISDOM = 20166;
    constexpr uint32 SPELL_BLESSING_OF_KINGS = 20217;

    // Auras the hand conditions read (facts the model does not surface).
    constexpr uint32 AURA_FORBEARANCE = 25771;          // §6: LoH has no DBC marker gate — hand-mirrored (PA2/P9)
    constexpr uint32 AURA_SACRED_SHIELD = 53601;        // §5.1: the FoL-HoT enabler (PA3)
    constexpr uint32 AURA_BEACON_OF_LIGHT = 53563;      // §5.1: rolling on self
    constexpr uint32 AURA_DIVINE_PLEA = 54428;          // §5.3: −50% healing while active

    // Undead & demon: the only Turn Evil-legal creature types (§8.2).
    constexpr uint32 TURN_EVIL_TYPES = (1u << (CREATURE_TYPE_UNDEAD - 1)) | (1u << (CREATURE_TYPE_DEMON - 1));

    // §3.4.4 (shared with the priest): dispelling a UA carrier = 5s
    // silence on YOU. Cleanse can hit the magic slot — never blind-clean
    // a UA-carrying friendly. Rank-1 head (30108).
    constexpr uint32 AURA_UNSTABLE_AFFLICTION_R1 = 30108;

    // Policy numbers (guide-sourced; none are physics).
    constexpr float SAVE_TTD_SEC = 5.0f;                // §6.2: trinket/bubble rung — dying inside CC
    constexpr float BUBBLE_TTD_SEC = 4.0f;              // §6.2: Divine Shield when no peer save is up
    constexpr float LOH_HP_FRAC = 0.20f;               // §6.2: Lay on Hands self/mate floor
    constexpr float BOP_TTD_SEC = 5.0f;                 // §6.2: BoP self under a physical train
    constexpr float DP_TTD_SEC = 7.0f;                  // §6.1: Divine Protection rotational band
    constexpr float DP_HP_FRAC = 0.55f;
    constexpr float SALV_HP_FRAC = 0.85f;               // §6.1: self-Salv ride whenever trained
    constexpr float SACRIFICE_TTD_SEC = 6.0f;           // §6.3: Hand of Sacrifice on the dying mate
    constexpr float DIVSAC_TTD_SEC = 8.0f;              // §6.3: party wall vs incoming burst
    constexpr float EMERGENCY_HP_FRAC = 0.35f;          // §5.1 emergency band (predicted)
    constexpr float STABILIZE_HP_FRAC = 0.75f;          // §5.1 stabilization band
    constexpr float HOLY_LIGHT_HP_FRAC = 0.55f;         // §5.1: the big, expensive heal
    constexpr float KICKER_RANGE_YD = 30.0f;            // §2: reachable-interrupt scan radius
    constexpr float KICK_SAFE_SLACK_SEC = 0.3f;
    constexpr float PLEA_MANA_PCT = 60.0f;              // §5.3: Plea only when mana actually wants it
    constexpr float ILLUM_MANA_PCT = 50.0f;             // §5.3: half-cost window when forced to pump
    constexpr float WINGS_PRESSURE_TTD_SEC = 15.0f;     // §4: sustain-through-window, not a panic
    constexpr float EXECUTE_HP_FRAC = 0.20f;            // §8: Hammer of Wrath execute band
    constexpr float TEAM_CALM_HP_FRAC = 0.90f;          // free-global gate for offense/judgement
    constexpr float TEAM_CALM_TTD_SEC = 12.0f;

    UnitTrack const* SelfTrack(KitContext const& ctx)
    {
        return ctx.view->truth ? ctx.view->truth->Track(ctx.self->GetGUID()) : nullptr;
    }

    Player* ResolvePlayer(ObjectGuid guid)
    {
        return ObjectAccessor::FindPlayer(guid);
    }

    ObjectGuid SelfTarget(KitContext const& ctx)
    {
        return ctx.self->GetGUID();
    }

    // The brain's focus is the HEAL target for healers (Directive
    // contract) — hostile entries must not aim at it. An opponent focus
    // is used as-is; else fall back to the nearest live opponent so
    // offense never idles for want of a target.
    ObjectGuid HostileFocusGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        if (ctx.directive)
            if (UnitTrack const* track = truth->Track(ctx.directive->focus))
                if (track->alive && track->team != ctx.team)
                    return track->guid;

        ObjectGuid best;
        float bestDist = 1e9f;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive)
                continue;
            float const dist = ctx.self->GetExactDist2d(&enemy.pos);
            if (dist < bestDist)
            {
                bestDist = dist;
                best = enemy.guid;
            }
        }
        return best;
    }

    ObjectGuid HostileFocusTarget(KitContext const& ctx)
    {
        return HostileFocusGuid(ctx);
    }

    // Triage pick (§5.1): the friendly the ladder is about — lowest TTD
    // first (net-dps clock), health as the tie-break. Team() includes
    // self. NOTE (PA1): this ignores the Beacon splash — a partner heal
    // that also tops the self-beacon is worth more than its own bar
    // says; the engine cannot see that yet.
    UnitTrack const* WorstFriendly(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return nullptr;

        UnitTrack const* best = nullptr;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive)
                continue;
            if (!best || ally.ttdSec < best->ttdSec
                || (ally.ttdSec == best->ttdSec && ally.healthPct < best->healthPct))
                best = &ally;
        }
        return best;
    }

    ObjectGuid HurtFriendlyGuid(KitContext const& ctx, float hpFrac)
    {
        UnitTrack const* worst = WorstFriendly(ctx);
        return worst && worst->healthPct <= hpFrac ? worst->guid : ObjectGuid::Empty;
    }

    // The most-pressured ally (highest incoming dps) — the Sacred Shield /
    // Salvation home per §6.1. Self counts.
    UnitTrack const* TrainedFriendly(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return nullptr;
        UnitTrack const* best = nullptr;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive || ally.dps <= 0.0f)
                continue;
            if (!best || ally.dps > best->dps)
                best = &ally;
        }
        return best;
    }

    // §3.2 free-global gate: offense/judgement only while nobody needs a
    // heal soon.
    char const* TeamCalm(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";
        for (UnitTrack const& ally : truth->Team(ctx.team))
            if (ally.alive && (ally.healthPct < TEAM_CALM_HP_FRAC || ally.ttdSec < TEAM_CALM_TTD_SEC))
                return "team-hurt";
        return nullptr;
    }

    // A hard cast's exposure: cast time (channels n/a for the paladin).
    float ExposureSec(KitContext const& ctx)
    {
        if (!ctx.spec)
            return 0.0f;
        return float(ctx.spec->info->CalcCastTime(ctx.self)) / 1000.0f;
    }

    // Gate 5.4: hard casts price against movement's exported stay-window.
    char const* CastFitsWindow(KitContext const& ctx)
    {
        if (!ctx.budget)
            return nullptr;
        float const castSec = ExposureSec(ctx);
        if (castSec <= 0.0f)
            return nullptr;
        return ctx.budget->stayWindowSec >= castSec + CAST_SAFETY_MARGIN_SEC ? nullptr : "no-window";
    }

    // §2 (the golden rule): never expose a HOLY cast to a ready kick.
    // For the paladin EVERY cast is holy, so this gate protects the whole
    // kit, not one school. Enemy kick ledger is on the tracks
    // (kickReadyInSec, still the flat lockout stub — P8). Instants
    // (Holy Shock, Cleanse, Hands) return nullptr — cannot be pre-kicked.
    char const* KickSafe(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";

        float const castSec = ExposureSec(ctx);
        if (castSec <= 0.0f)
            return nullptr;

        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || enemy.ccd)
                continue;
            if (enemy.kickReadyInSec > castSec + KICK_SAFE_SLACK_SEC)
                continue;
            if (ctx.self->GetExactDist2d(&enemy.pos) > KICKER_RANGE_YD)
                continue;
            if (truth->RayLoS(ctx.self->GetPosition(), enemy.pos))
                return "kick-ready";
        }
        return nullptr;
    }

    bool SelfForbearance(KitContext const& ctx)
    {
        return ctx.self->HasAura(AURA_FORBEARANCE);
    }

    // ---- the survival ladder (§6) — reflexes first, each self-guarded ----

    // §6.2: the LAST cheap break — trinket only when dying INSIDE CC
    // (never the opener; the TTD gate encodes §6.4's "bank it" rule).
    char const* EmfhUsable(KitContext const& ctx)
    {
        if (!ctx.self->HasUnitState(UNIT_STATE_LOST_CONTROL))
            return "not-ccd";
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > SAVE_TTD_SEC)
            return "not-dying";
        return ModelT1(ctx);
    }

    // §6.2/§11: Divine Shield is the panic wall — cast at window-open when
    // dying and no cheaper save is up. Bubble clears CC as a side effect,
    // so it is not stun-gated (SEM_ALLOW_WHILE_STUNNED). The 61988 marker
    // (Forbearance / mutual bubble-lock) is a DERIVED ExcludeCasterAura
    // gate, so ModelT1 refuses it correctly when locked — no hand mirror
    // needed. PA2: the missing half is the LOOKAHEAD (bubble on the
    // predicted stun-kill window, not the health bar) — approximated by
    // the TTD trigger until the scheduled-cast primitive exists (N5).
    char const* DivineShieldUsable(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > BUBBLE_TTD_SEC)
            return "not-dying";
        return ModelT1(ctx);
    }

    // §6.1: the nearly-free rotational 50% (Glyph of Salvation makes
    // self-Salvation −20% taken; base Divine Protection is a real button
    // the guide §4 wrongly parks as "not available" — it is BASELINE, not
    // a Prot talent, so this kit rides it whenever trained). Forbearance-
    // aware: DP shares the 61988 marker (ExcludeCasterAuraSpell — derived,
    // T1 handles it), but we also hold it back while a real emergency
    // wants the bubble slot instead.
    char const* DivineProtectionUsable(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->dps <= 0.0f)
            return "calm";
        if (self->healthPct > DP_HP_FRAC && self->ttdSec > DP_TTD_SEC)
            return "healthy";
        if (self->ttdSec <= BUBBLE_TTD_SEC)
            return "save-bubble";   // let Divine Shield take this window
        return ModelT1(ctx);
    }

    // §6.1: Hand of Salvation on SELF while trained — glyphed −20% taken,
    // ~1 min cadence, no Forbearance. Ride it whenever we are the kill
    // target.
    char const* SelfSalvationUsable(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->dps <= 0.0f || self->healthPct > SALV_HP_FRAC)
            return "calm";
        return ModelUsable(ctx, ctx.self->GetGUID());
    }

    // §6.2/§6.3: BoP the physically-trained victim (self or mate). Physical
    // immunity + strips bleeds; applies Forbearance to the TARGET (61988 in
    // ExcludeTargetAuraSpell — derived). PA10 caveat: BoP on a melee mate
    // turns his OWN offense off, so it is a pure emergency here, self first.
    ObjectGuid BopVictimGuid(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (self && self->dps > 0.0f && self->ttdSec <= BOP_TTD_SEC && !SelfForbearance(ctx))
            return ctx.self->GetGUID();
        // partner: only when dying and their own defensives are the last
        // resort — coarse TTD proxy (PA6: no per-source physical/magic split).
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive || ally.guid == ctx.self->GetGUID())
                continue;
            if (ally.ttdSec <= BOP_TTD_SEC)
            {
                Player* unit = ResolvePlayer(ally.guid);
                if (unit && !unit->HasAura(AURA_FORBEARANCE))
                    return ally.guid;
            }
        }
        return ObjectGuid::Empty;
    }

    char const* BopUsable(KitContext const& ctx)
    {
        ObjectGuid const target = BopVictimGuid(ctx);
        if (!target)
            return "calm";
        return ModelUsable(ctx, target);
    }

    ObjectGuid BopTarget(KitContext const& ctx)
    {
        return BopVictimGuid(ctx);
    }

    // §6.2/§6.3: Lay on Hands — full heal, once, LONG cd, applies
    // Forbearance to the target. Self only after bubble/BoP are spent
    // (the Forbearance guard encodes it: if we already bubbled/BoP'd,
    // self carries Forbearance and this refuses — recompute, don't
    // assume). Mate LoH is free of OUR Forbearance and game-saving.
    ObjectGuid LohVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        UnitTrack const* best = nullptr;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive || ally.healthPct > LOH_HP_FRAC)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            if (!unit)
                continue;
            // LoH cannot land on a Forbearance carrier (script/spell-group
            // gate with no DBC marker — hand-mirrored, PA2/P9).
            if (unit->HasAura(AURA_FORBEARANCE))
                continue;
            if (!best || ally.healthPct < best->healthPct)
                best = &ally;
        }
        return best ? best->guid : ObjectGuid::Empty;
    }

    char const* LohUsable(KitContext const& ctx)
    {
        ObjectGuid const target = LohVictimGuid(ctx);
        if (!target)
            return "calm";
        return ModelUsable(ctx, target);
    }

    ObjectGuid LohTarget(KitContext const& ctx)
    {
        return LohVictimGuid(ctx);
    }

    // §6.1/§12.1: Freedom on whoever is snared and must move — the
    // highest-value global in melee comps ON THE WARRIOR. No dispellable-
    // aura surface (P5), so "snared" is proxied by the movement layer's
    // stuck signal on the ally; today: cast on the trained mate on
    // cooldown when melee pressure is live. Coarse until P5 lands.
    ObjectGuid FreedomVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        // Prefer a mate who is being chased (a live closer/melee on them);
        // fall back to self if we are the snare victim needing to kite.
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            if (!unit)
                continue;
            for (auto const& itr : unit->GetAppliedAuras())
            {
                AuraApplication const* app = itr.second;
                if (app->IsPositive())
                    continue;
                SpellInfo const* info = app->GetBase()->GetSpellInfo();
                if (info->GetAllEffectsMechanicMask() & ((1ull << MECHANIC_SNARE) | (1ull << MECHANIC_ROOT)))
                    return ally.guid;
            }
        }
        return ObjectGuid::Empty;
    }

    char const* FreedomUsable(KitContext const& ctx)
    {
        ObjectGuid const target = FreedomVictimGuid(ctx);
        if (!target)
            return "no-snare";
        return ModelUsable(ctx, target);
    }

    ObjectGuid FreedomTarget(KitContext const& ctx)
    {
        return FreedomVictimGuid(ctx);
    }

    // §6.3: Hand of Sacrifice — 30% of the mate's damage to us while we
    // still have the pool. PA6: no redirection model, so the trigger is
    // the mate's raw TTD; cancel-below-safety (§6.3) is unavailable
    // (PA7 cancel-aura), so we gate on our OWN health being healthy
    // enough to eat the redirect.
    ObjectGuid SacrificeMateGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive || ally.guid == ctx.self->GetGUID())
                continue;
            if (ally.ttdSec <= SACRIFICE_TTD_SEC)
                return ally.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* HandOfSacrificeUsable(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (self && self->healthPct < 0.60f)
            return "self-low";      // no pool to eat the redirect (PA6/PA7)
        ObjectGuid const mate = SacrificeMateGuid(ctx);
        if (!mate)
            return "calm";
        return ModelUsable(ctx, mate);
    }

    ObjectGuid HandOfSacrificeTarget(KitContext const& ctx)
    {
        return SacrificeMateGuid(ctx);
    }

    // §6.3: Divine Sacrifice (+Divine Guardian) — party −20% and 30%
    // redirected, the designed answer to enemy offensive cooldowns on the
    // team. PA6: the "enemy cooldowns starting" read and the cancel
    // threshold are unmodeled; fired on a coarse "a mate is entering
    // danger while I am healthy" proxy.
    char const* DivineSacrificeUsable(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (self && self->healthPct < 0.55f)
            return "self-low";      // would redirect into our own death
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";
        bool danger = false;
        for (UnitTrack const& ally : truth->Team(ctx.team))
            if (ally.alive && ally.ttdSec <= DIVSAC_TTD_SEC)
                danger = true;
        if (!danger)
            return "calm";
        return ModelT1(ctx);
    }

    // §6.3/§2: Aura Mastery — 6s party interrupt/silence immunity, the
    // license to hardcast into a live kicker. PA9: no enabler-window
    // concept, so the trigger is "a hardcast heal is needed but a kick is
    // ready" — pop AM to open the window. Fires when the worst friendly
    // is in the stabilize band AND KickSafe would forbid a Holy Light.
    char const* AuraMasteryUsable(KitContext const& ctx)
    {
        UnitTrack const* worst = WorstFriendly(ctx);
        if (!worst || worst->healthPct > STABILIZE_HP_FRAC)
            return "no-heal-need";
        // Is a kick actually blocking us right now? Reuse the Holy Light
        // exposure to ask KickSafe.
        KitContext hlCtx = ctx;
        if (ctx.book)
        {
            hlCtx.spec = ctx.book->SpecFor(SPELL_HOLY_LIGHT_R1);
            if (hlCtx.spec)
                hlCtx.spellId = hlCtx.spec->spellId;
        }
        if (!KickSafe(hlCtx))
            return "no-kick-pressure";
        return ModelT1(ctx);
    }

    // ---- Cleanse (§7) ----

    // Priority 1-3: landed magic/poison/disease CC off the team, poly/fear
    // first. Never a UA carrier (§7 caveat). No dispellable-aura surface
    // on the tracks (P5) — hand-scan GetAppliedAuras live, same as the
    // priest. Cleanse removes 1 magic + 1 poison + 1 disease, so all three
    // dispel types are in scope (unlike the priest's magic-only Dispel).
    ObjectGuid CleanseVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        constexpr uint64 CC_MECHANICS = (1ull << MECHANIC_CHARM) | (1ull << MECHANIC_FEAR)
            | (1ull << MECHANIC_ROOT) | (1ull << MECHANIC_SILENCE) | (1ull << MECHANIC_SLEEP)
            | (1ull << MECHANIC_POLYMORPH) | (1ull << MECHANIC_HORROR) | (1ull << MECHANIC_SNARE);

        ObjectGuid fallback;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            if (!unit)
                continue;
            if (unit->GetAuraOfRankedSpell(AURA_UNSTABLE_AFFLICTION_R1))
                continue;   // §7: the 5s-silence punish — heal through instead
            for (auto const& itr : unit->GetAppliedAuras())
            {
                AuraApplication const* app = itr.second;
                if (app->IsPositive())
                    continue;
                SpellInfo const* info = app->GetBase()->GetSpellInfo();
                if (info->Dispel != DISPEL_MAGIC && info->Dispel != DISPEL_POISON
                    && info->Dispel != DISPEL_DISEASE)
                    continue;
                // Priority 1: hard CC — return immediately.
                if (info->GetAllEffectsMechanicMask() & CC_MECHANICS)
                    return ally.guid;
                // Priority 3: any other cleansable debuff — bank as fallback.
                if (!fallback)
                    fallback = ally.guid;
            }
        }
        return fallback;
    }

    char const* CleanseUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = CleanseVictimGuid(ctx);
        if (!victim)
            return "clean";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid CleanseTarget(KitContext const& ctx)
    {
        return CleanseVictimGuid(ctx);
    }

    // ---- the healing engine (§5) ----

    // §5.1: Sacred Shield on the trained target, refreshed proactively —
    // mitigation AND the FoL-HoT enabler (PA3). One target at a time.
    ObjectGuid SacredShieldTargetGuid(KitContext const& ctx)
    {
        UnitTrack const* trained = TrainedFriendly(ctx);
        if (!trained)
            return ObjectGuid::Empty;
        Player* unit = ResolvePlayer(trained->guid);
        if (!unit)
            return ObjectGuid::Empty;
        // Proactive refresh: (re)cast when missing. The executor's clip
        // guard refuses to overwrite a fresh copy; the <6s refresh window
        // wants an aura-remaining read the model does not surface (P6) —
        // missing-only here, refresh-early is the P6 ask.
        if (unit->HasAura(AURA_SACRED_SHIELD))
            return ObjectGuid::Empty;
        return trained->guid;
    }

    char const* SacredShieldUsable(KitContext const& ctx)
    {
        ObjectGuid const target = SacredShieldTargetGuid(ctx);
        if (!target)
            return "rolling";
        return ModelUsable(ctx, target);
    }

    ObjectGuid SacredShieldTarget(KitContext const& ctx)
    {
        return SacredShieldTargetGuid(ctx);
    }

    // §5.2: Divine Favor welds to the next big heal (guaranteed crit →
    // Infusion proc + Illumination refund). No next-cast-modifier
    // primitive (P10, shared with priest Inner Focus); the adjacency hack:
    // fire Divine Favor only when an emergency Holy Shock is about to go,
    // sitting directly above Holy Shock so the pair lands across two ticks.
    char const* DivineFavorUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (!ctx.book || !ctx.book->SpecFor(SPELL_HOLY_SHOCK_R1))
            return "no-hs";
        if (!HurtFriendlyGuid(ctx, EMERGENCY_HP_FRAC))
            return "no-emergency";
        return nullptr;
    }

    // §5.1 emergency band: Holy Shock — instant, holy, the pillar. Heals
    // or damages; this entry is the HEAL job (dual-polarity like the
    // priest's Penance — the offensive weave shares the decl below). Never
    // pre-kickable (instant), so no KickSafe gate.
    char const* HolyShockHealUsable(KitContext const& ctx)
    {
        ObjectGuid const target = HurtFriendlyGuid(ctx, STABILIZE_HP_FRAC);
        if (!target)
            return "topped";
        return ModelUsable(ctx, target);
    }

    ObjectGuid HolyShockHealTarget(KitContext const& ctx)
    {
        return HurtFriendlyGuid(ctx, STABILIZE_HP_FRAC);
    }

    // §5.1 stabilization: Flash of Light — cheap 1.5s filler, prefer the
    // Sacred-Shield target (unlocks the 12s HoT, PA3). Hardcast → KickSafe
    // + window gated (§2). The shield preference is a hand tie-break the
    // model cannot value (PA3).
    ObjectGuid FlashTargetGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        UnitTrack const* best = nullptr;
        bool bestShielded = false;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive || ally.healthPct > STABILIZE_HP_FRAC)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            bool shielded = unit && unit->HasAura(AURA_SACRED_SHIELD);
            // Prefer lower TTD; break ties toward the shielded target (PA3).
            if (!best || ally.ttdSec < best->ttdSec
                || (ally.ttdSec == best->ttdSec && shielded && !bestShielded))
            {
                best = &ally;
                bestShielded = shielded;
            }
        }
        return best ? best->guid : ObjectGuid::Empty;
    }

    char const* FlashUsable(KitContext const& ctx)
    {
        ObjectGuid const target = FlashTargetGuid(ctx);
        if (!target)
            return "topped";
        if (char const* reason = ModelUsable(ctx, target))
            return reason;
        if (char const* reason = KickSafe(ctx))
            return reason;
        return CastFitsWindow(ctx);
    }

    ObjectGuid FlashTarget(KitContext const& ctx)
    {
        return FlashTargetGuid(ctx);
    }

    // §5.1: Holy Light — the big, expensive heal. Reserved for real
    // windows (Infusion-hastened / Divine Favor crits). Hardcast → the
    // full §2 kick discipline. Mana-war-losing if spammed, so a low HP
    // gate keeps it off filler duty.
    char const* HolyLightUsable(KitContext const& ctx)
    {
        ObjectGuid const target = HurtFriendlyGuid(ctx, HOLY_LIGHT_HP_FRAC);
        if (!target)
            return "no-deficit";
        if (char const* reason = ModelUsable(ctx, target))
            return reason;
        if (char const* reason = KickSafe(ctx))
            return reason;
        return CastFitsWindow(ctx);
    }

    ObjectGuid HolyLightTarget(KitContext const& ctx)
    {
        return HurtFriendlyGuid(ctx, HOLY_LIGHT_HP_FRAC);
    }

    // §5.1: Beacon of Light — MAINTAINED on self (default state: beacon
    // self, heal the partner, every partner heal splashes to us). PA1: the
    // splash is invisible to the heal valuation and the self↔partner flip
    // (beacon the partner when WE are trained and self-healing) is walk-
    // only — this entry only keeps the buff alive on self.
    char const* BeaconUsable(KitContext const& ctx)
    {
        if (ctx.self->HasAura(AURA_BEACON_OF_LIGHT))
            return "active";
        // Not in a panic — a GCD spent on beacon must not steal an
        // emergency heal.
        if (HurtFriendlyGuid(ctx, EMERGENCY_HP_FRAC))
            return "emergency";
        return ModelUsable(ctx, ctx.self->GetGUID());
    }

    // ---- offense / control (§8) ----

    // §8.1: Hammer of Justice — never a reflex. Peel/cross-CC/interrupt on
    // an enemy that is NOT already CC'd and NOT under a planned CC. DR is a
    // derived gate (ModelUsable prices dr:*). Fired when the team is under
    // pressure (a peel) — cross-CC-at-trinket-down scripting is team-brain
    // (needs N3/N4 answer lanes).
    ObjectGuid HojVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        ObjectGuid best;
        float bestDist = 1e9f;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || enemy.ccd)
                continue;
            if (ctx.directive && ctx.directive->ccAssignment == enemy.guid)
                continue;
            float const dist = ctx.self->GetExactDist2d(&enemy.pos);
            if (dist < bestDist)
            {
                bestDist = dist;
                best = enemy.guid;
            }
        }
        return best;
    }

    char const* HojUsable(KitContext const& ctx)
    {
        // Peel trigger: someone on the team is under real pressure.
        UnitTrack const* worst = WorstFriendly(ctx);
        if (!worst || worst->ttdSec > TEAM_CALM_TTD_SEC)
            return "calm";
        ObjectGuid const victim = HojVictimGuid(ctx);
        if (!victim)
            return "no-target";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid HojTarget(KitContext const& ctx)
    {
        return HojVictimGuid(ctx);
    }

    // §8.2: Turn Evil — fear undead/demon ONLY (DK ghoul/gargoyle, warlock
    // pets, Lichborne'd DK). The DBC target-creature-type is a derived
    // gate; arena foes are players until a pet lane exists, so this sits
    // mostly dark (same shape as the priest's Shackle Undead). Shares Fear
    // DR (derived).
    ObjectGuid TurnEvilVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || enemy.ccd)
                continue;
            Unit* unit = ObjectAccessor::GetUnit(*ctx.self, enemy.guid);
            if (!unit)
                continue;
            uint32 const typeBit = 1u << (unit->GetCreatureType() - 1);
            if (typeBit & TURN_EVIL_TYPES)
                return enemy.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* TurnEvilUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = TurnEvilVictimGuid(ctx);
        if (!victim)
            return "no-evil";
        if (char const* reason = ModelUsable(ctx, victim))
            return reason;
        return CastFitsWindow(ctx);     // 1.5s cast unglyphed (instant glyphed — derived)
    }

    ObjectGuid TurnEvilTarget(KitContext const& ctx)
    {
        return TurnEvilVictimGuid(ctx);
    }

    // §8.3: Judgement of Justice — the anti-kite tag (speed-capped at
    // 100%, no sprint/travel benefit). PA4: the speed-cap value lives in
    // the movement scorer (denied reconnect), not a heal/damage term, so
    // this fires on a free global at the focus. PA5: the range reads 10y
    // (DBC) not the 40y Enlightened-Judgements value — so the tag is
    // gated out at exactly the kite ranges it exists for until the range
    // mod is derived.
    char const* JudgementUsable(KitContext const& ctx)
    {
        if (char const* reason = TeamCalm(ctx))
            return reason;
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        UnitTrack const* track = ctx.view->truth ? ctx.view->truth->Track(focus) : nullptr;
        if (track && track->ccd)
            return "cc-hold";
        return ModelUsable(ctx, focus);
    }

    // §8.4: Hammer of Wrath — execute (<20%), 30y instant, free closing
    // pressure only when no heal is needed and the kill window is live.
    char const* HammerOfWrathUsable(KitContext const& ctx)
    {
        if (char const* reason = TeamCalm(ctx))
            return reason;
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        UnitTrack const* track = ctx.view->truth ? ctx.view->truth->Track(focus) : nullptr;
        if (!track || track->healthPct > EXECUTE_HP_FRAC)
            return "hp>20";
        if (track->ccd)
            return "cc-hold";
        return ModelUsable(ctx, focus);
    }

    // §8.4: offensive Holy Shock weave — the second policy on the Holy
    // Shock decl (heal job is above). Fires only in a free window at
    // execute-ish range, never stealing an instant heal.
    char const* HolyShockDamageUsable(KitContext const& ctx)
    {
        if (char const* reason = TeamCalm(ctx))
            return reason;
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        UnitTrack const* track = ctx.view->truth ? ctx.view->truth->Track(focus) : nullptr;
        if (track && track->ccd)
            return "cc-hold";
        return ModelUsable(ctx, focus);
    }

    // ---- cooldowns / the mana war (§5.3) ----

    // §4: Avenging Wrath — +20% healing/damage, 20s. Locks Divine Shield
    // 30s (61987 marker — a DERIVED ExcludeCasterAura gate, so T1 refuses
    // wings while locked and vice versa). PA2: the LOOKAHEAD ("never pop
    // wings when a bubble-forcing window is inside 30s") is unmodeled —
    // proxied by refusing wings while WE are the one dying (bubble should
    // win that window).
    char const* AvengingWrathUsable(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (self && self->ttdSec <= WINGS_PRESSURE_TTD_SEC)
            return "save-bubble";   // PA2 proxy: don't lock the bubble out
        // Sustain-through-window: a mate is under sustained (not lethal)
        // pressure and we must pump through it.
        UnitTrack const* worst = WorstFriendly(ctx);
        if (!worst || worst->healthPct > STABILIZE_HP_FRAC)
            return "calm";
        return ModelT1(ctx);
    }

    // §5.3: Divine Illumination — half-cost 15s, popped when FORCED to
    // pump (team hurt AND our mana is a live constraint).
    char const* DivineIlluminationUsable(KitContext const& ctx)
    {
        if (ctx.self->GetPowerPct(POWER_MANA) > ILLUM_MANA_PCT)
            return "mana-ok";
        if (char const* reason = TeamCalm(ctx))
            return reason;      // only in a forced high-throughput window
        return ModelT1(ctx);
    }

    // §5.3: Divine Plea — +25% mana over 15s, −50% healing while active.
    // Only in a lull (team calm) with mana actually wanting it. PA7: the
    // cancel-aura-on-burst rule is unavailable (no drop-my-buff action),
    // so this is deliberately conservative — never start Plea unless the
    // team is genuinely safe, because we cannot yank it when burst starts.
    char const* DivinePleaUsable(KitContext const& ctx)
    {
        if (ctx.self->HasAura(AURA_DIVINE_PLEA))
            return "active";
        if (ctx.self->GetPowerPct(POWER_MANA) > PLEA_MANA_PCT)
            return "mana-ok";
        if (char const* reason = TeamCalm(ctx))
            return reason;      // §5.3: PA7 makes this a hard gate, not a hint
        return ModelT1(ctx);
    }

    // ---- maintenance: the exclusive self-buff families + blessings ----

    // §4: Concentration Aura — the default, near-permanent aura (pushback
    // immunity + party −30% silence/interrupt). PA8: auras are an
    // exclusive self-buff GROUP the model does not model as such — the kit
    // maintains exactly this one by decl'ing only Concentration; the
    // Aura-Mastery Shadow-Resistance swap is BLOCKED (no aura-swap
    // primitive). OOC/on-missing upkeep, mirroring the priest's Inner Fire.
    char const* ConcentrationAuraUsable(KitContext const& ctx)
    {
        if (ctx.self->HasAura(SPELL_CONCENTRATION_AURA))
            return "active";
        return ModelT1(ctx);
    }

    // §4: Seal of Wisdom — set-and-forget mana return on melee (we rarely
    // swing; Wisdom is the default per §8.3). PA8: seals are a second
    // exclusive self-buff group — one maintained by decl'ing only this.
    char const* SealOfWisdomUsable(KitContext const& ctx)
    {
        if (ctx.self->HasAura(SPELL_SEAL_OF_WISDOM))
            return "active";
        return ModelT1(ctx);
    }

    // §4: Blessing of Kings — Kings on both (stamina vs burst). One
    // blessing per target. N1: ally-buff enumeration stops at Heal/Absorb,
    // so the mate-side cast is walk-only — hand-scan the team for who
    // lacks it.
    ObjectGuid BlessingTargetGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            if (unit && !unit->HasAura(SPELL_BLESSING_OF_KINGS))
                return ally.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* BlessingUsable(KitContext const& ctx)
    {
        ObjectGuid const target = BlessingTargetGuid(ctx);
        if (!target)
            return "buffed";
        return ModelUsable(ctx, target);
    }

    ObjectGuid BlessingTarget(KitContext const& ctx)
    {
        return BlessingTargetGuid(ctx);
    }

    // Priority = table order (legacy walk top-down; the engine reads it
    // only as a tie-break prior). The §1 game order is the spine:
    // survival reflexes (trinket→bubble→DP→Salv→BoP→LoH) → peels
    // (Freedom/Sac/DivSac/AuraMastery/HoJ) → Cleanse → the heal engine
    // (Sacred Shield → DivineFavor+HolyShock → Flash → Holy Light) →
    // Beacon upkeep → offense/judgement → the mana war → self-buff
    // upkeep. Every entry guards to its trigger, so the stack no-ops down
    // to maintenance when calm.
    KitEntry const PALADIN[] =
    {
        { "EveryManForHimself", SPELL_EMFH,                 &EmfhUsable,             &SelfTarget,             KIT_ALLOW_WHILE_STUNNED },
        { "DivineShield",       SPELL_DIVINE_SHIELD,        &DivineShieldUsable,     &SelfTarget,             KIT_ALLOW_WHILE_STUNNED },
        { "HandOfProtection",   SPELL_HAND_OF_PROTECTION_R1,&BopUsable,              &BopTarget,              0 },
        { "LayOnHands",         SPELL_LAY_ON_HANDS_R1,      &LohUsable,              &LohTarget,              0 },
        { "DivineProtection",   SPELL_DIVINE_PROTECTION,    &DivineProtectionUsable, &SelfTarget,             0 },
        { "HandOfSalvation",    SPELL_HAND_OF_SALVATION,    &SelfSalvationUsable,    &SelfTarget,             0 },
        { "HandOfFreedom",      SPELL_HAND_OF_FREEDOM,      &FreedomUsable,          &FreedomTarget,          0 },
        { "HandOfSacrifice",    SPELL_HAND_OF_SACRIFICE,    &HandOfSacrificeUsable,  &HandOfSacrificeTarget,  0 },
        { "DivineSacrifice",    SPELL_DIVINE_SACRIFICE,     &DivineSacrificeUsable,  &SelfTarget,             0 },
        { "AuraMastery",        SPELL_AURA_MASTERY,         &AuraMasteryUsable,      &SelfTarget,             0 },
        { "HammerOfJustice",    SPELL_HAMMER_OF_JUSTICE_R1, &HojUsable,              &HojTarget,              0 },
        { "Cleanse",            SPELL_CLEANSE,              &CleanseUsable,          &CleanseTarget,          0 },
        { "SacredShield",       SPELL_SACRED_SHIELD,        &SacredShieldUsable,     &SacredShieldTarget,     0 },
        { "DivineFavor",        SPELL_DIVINE_FAVOR,         &DivineFavorUsable,      &SelfTarget,             0 },
        { "HolyShock",          SPELL_HOLY_SHOCK_R1,        &HolyShockHealUsable,    &HolyShockHealTarget,    0 },
        { "FlashOfLight",       SPELL_FLASH_OF_LIGHT_R1,    &FlashUsable,            &FlashTarget,            0 },
        { "HolyLight",          SPELL_HOLY_LIGHT_R1,        &HolyLightUsable,        &HolyLightTarget,        0 },
        { "BeaconOfLight",      SPELL_BEACON_OF_LIGHT,      &BeaconUsable,           &SelfTarget,             0 },
        { "TurnEvil",           SPELL_TURN_EVIL,            &TurnEvilUsable,         &TurnEvilTarget,         0 },
        { "JudgementOfJustice", SPELL_JUDGEMENT_OF_JUSTICE, &JudgementUsable,        &HostileFocusTarget,     0 },
        { "JudgementOfWisdom",  SPELL_JUDGEMENT_OF_WISDOM,  &JudgementUsable,        &HostileFocusTarget,     0 },
        { "JudgementOfLight",   SPELL_JUDGEMENT_OF_LIGHT,   &JudgementUsable,        &HostileFocusTarget,     0 },
        { "HammerOfWrath",      SPELL_HAMMER_OF_WRATH_R1,   &HammerOfWrathUsable,    &HostileFocusTarget,     0 },
        { "HolyShockDamage",    SPELL_HOLY_SHOCK_R1,        &HolyShockDamageUsable,  &HostileFocusTarget,     0 },
        { "AvengingWrath",      SPELL_AVENGING_WRATH,       &AvengingWrathUsable,    &SelfTarget,             0 },
        { "DivineIllumination", SPELL_DIVINE_ILLUMINATION,  &DivineIlluminationUsable, &SelfTarget,           0 },
        { "DivinePlea",         SPELL_DIVINE_PLEA,          &DivinePleaUsable,       &SelfTarget,             0 },
        { "ConcentrationAura",  SPELL_CONCENTRATION_AURA,   &ConcentrationAuraUsable, &SelfTarget,            0 },
        { "SealOfWisdom",       SPELL_SEAL_OF_WISDOM,       &SealOfWisdomUsable,     &SelfTarget,             0 },
        { "BlessingOfKings",    SPELL_BLESSING_OF_KINGS,    &BlessingUsable,         &BlessingTarget,         0 },
    };

    // GATE 5 model layer — one line per ability (Judgement of Justice /
    // Wisdom share the walk's Judgement policy but each is its own spell;
    // Holy Shock carries two entries — heal + damage weave — on one decl).
    // Roles are search priors (candidate pruning, phase weighting), never
    // behaviour. ROLE_ANSWER (P12) tags the buttons that cancel an enemy
    // setup — EMFH is the paladin's universal break; Aura Mastery cancels
    // the enemy's silence/kick window (their §12.1 anti-caster kill-cast).
    // Cleanse tagged ROLE_ANSWER too: it cancels the enemy's landed-CC
    // setup on the team, which the enemy's forcing logic must price.
    AbilityDecl const PALADIN_DECLS[] =
    { // name                  rank-1                       roles                              semantics
        { "EveryManForHimself", SPELL_EMFH,                 ROLE_SURVIVAL | ROLE_ANSWER,       SEM_ALLOW_WHILE_STUNNED },
        { "DivineShield",       SPELL_DIVINE_SHIELD,        ROLE_SURVIVAL | ROLE_ANSWER,       SEM_ALLOW_WHILE_STUNNED },
        { "DivineProtection",   SPELL_DIVINE_PROTECTION,    ROLE_SURVIVAL,                     0 },
        { "HandOfProtection",   SPELL_HAND_OF_PROTECTION_R1,ROLE_SURVIVAL | ROLE_PEEL,         0 },
        { "HandOfFreedom",      SPELL_HAND_OF_FREEDOM,      ROLE_SURVIVAL | ROLE_MOBILITY,     0 },
        { "HandOfSacrifice",    SPELL_HAND_OF_SACRIFICE,    ROLE_SURVIVAL,                     0 },
        { "HandOfSalvation",    SPELL_HAND_OF_SALVATION,    ROLE_SURVIVAL,                     0 },
        { "DivineSacrifice",    SPELL_DIVINE_SACRIFICE,     ROLE_SURVIVAL | ROLE_PEEL,         0 },
        { "AuraMastery",        SPELL_AURA_MASTERY,         ROLE_SURVIVAL | ROLE_ANSWER,       0 },
        { "LayOnHands",         SPELL_LAY_ON_HANDS_R1,      ROLE_SURVIVAL,                     SEM_TTD_TRIGGER },
        { "SacredShield",       SPELL_SACRED_SHIELD,        ROLE_SURVIVAL | ROLE_SUSTAIN,      0 },
        { "HolyShock",          SPELL_HOLY_SHOCK_R1,        ROLE_SURVIVAL | ROLE_SUSTAIN | ROLE_BURST, 0 },
        { "FlashOfLight",       SPELL_FLASH_OF_LIGHT_R1,    ROLE_SUSTAIN,                      SEM_HEAL_LOCKOUT_RISK },
        { "HolyLight",          SPELL_HOLY_LIGHT_R1,        ROLE_SUSTAIN,                      SEM_HEAL_LOCKOUT_RISK },
        { "BeaconOfLight",      SPELL_BEACON_OF_LIGHT,      ROLE_SUSTAIN | ROLE_SETUP,         0 },
        { "DivineFavor",        SPELL_DIVINE_FAVOR,         ROLE_SETUP,                        0 },
        { "HammerOfJustice",    SPELL_HAMMER_OF_JUSTICE_R1, ROLE_CC | ROLE_PEEL | ROLE_INTERRUPT, 0 },
        { "TurnEvil",           SPELL_TURN_EVIL,            ROLE_CC | ROLE_PEEL,               0 },
        { "Cleanse",            SPELL_CLEANSE,              ROLE_DISPEL | ROLE_PEEL | ROLE_ANSWER, 0 },
        { "JudgementOfJustice", SPELL_JUDGEMENT_OF_JUSTICE, ROLE_PEEL | ROLE_SETUP,            0 },
        { "JudgementOfWisdom",  SPELL_JUDGEMENT_OF_WISDOM,  ROLE_RESOURCE | ROLE_SETUP,        0 },
        { "JudgementOfLight",   SPELL_JUDGEMENT_OF_LIGHT,   ROLE_SUSTAIN | ROLE_SETUP,         0 },
        { "HammerOfWrath",      SPELL_HAMMER_OF_WRATH_R1,   ROLE_BURST,                        0 },
        { "AvengingWrath",      SPELL_AVENGING_WRATH,       ROLE_BURST | ROLE_SURVIVAL,        0 },
        { "DivineIllumination", SPELL_DIVINE_ILLUMINATION,  ROLE_RESOURCE,                     0 },
        { "DivinePlea",         SPELL_DIVINE_PLEA,          ROLE_RESOURCE,                     0 },
        { "ConcentrationAura",  SPELL_CONCENTRATION_AURA,   ROLE_SETUP,                        0 },
        { "SealOfWisdom",       SPELL_SEAL_OF_WISDOM,       ROLE_SETUP | ROLE_RESOURCE,        0 },
        { "BlessingOfKings",    SPELL_BLESSING_OF_KINGS,    ROLE_SETUP,                        0 },
    };

    Kit const KIT{ "paladin", PALADIN, PALADIN_DECLS };
}

// Called from RegisterAllKits() (kits/ArenaBotsKits.cpp) — the explicit
// registration chain that survives static-lib linking (finding A6).
void RegisterKitPaladin()
{
    RegisterKit(CLASS_PALADIN, 0, KIT);
}

} // namespace Arenabots
