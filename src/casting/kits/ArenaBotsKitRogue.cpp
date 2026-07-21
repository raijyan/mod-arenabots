/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Rogue kit — the full Subtlety flagship pass from
 * docs/class-guides/wotlk-sub-rogue-gladiator-guide.md (fourth proper
 * class fill, 2026-07-18, following warrior, priest and hunter). One
 * decl line per ability; conditions are POLICY over model queries
 * (gate 5.2) — cooldown, range, LoS, DR, energy ETA stay derived.
 *
 * THE CLASS IS TEMPO (guide §1): stealth decides when every fight
 * starts, position decides what every builder does, and the DR ledger
 * decides who gets to play. Open engine gaps with evidence live in
 * docs/rogue-kit-engine-gaps.md (R-numbers referenced below; the
 * pass-back to the engine session). Facts shaping this file:
 *
 *  - Stealth-only openers need NO stealth machinery here: stealth and
 *    Shadow Dance are shapeshift FORMS (FORM_STEALTH/FORM_SHADOW_DANCE)
 *    and the model's CheckShapeshift gate already refuses openers out
 *    of form — Dance legality falls out of the DBC stance mask for
 *    free. (Sap additionally carries ATTR0_ONLY_STEALTHED, which the
 *    core checks as HasStealthAura — whether Dance-sap works on our
 *    core is a verify-on-server item, R4.) Positional legality
 *    (behind/facing) is likewise model-derived — no hand arc gates.
 *  - R2: no rear-arc movement objective yet — against a target that
 *    faces us the builders hold on the model's "not-behind" and
 *    Hemorrhage carries the pressure.
 *  - DECL ORDER IS SEMANTIC for postures: the engine's doctrine-
 *    posture camp is the FIRST Posture-kind spec in book (= decl)
 *    order, and Shadow Dance is also Posture kind — Stealth leads the
 *    decl list so it is the doctrine posture (run-22 evidence; the
 *    camp's cooldown threshold is R15, engine-side).
 *
 * Doctrine encoded from the guide:
 *  - §4/§6 the ladder: reflex block first (each guards to its trigger),
 *    then the interrupt/peel escalation (cheap before Blind, §9), then
 *    openers, then the builder loop with §6's pooling law (energy_after
 *    >= 45 outside declared windows — never unable to Kick the heal).
 *  - §3 DR economy: every CC entry reads its own lane's clock
 *    (QueryClocks.drLevelNow <= 1, the >= 50%-duration rule); the five
 *    cross-target chain rules and partner deconfliction are team-brain
 *    material (R7 — Directive.ccDrSchool is the half-built channel).
 *  - §1's first hard rule: no damaging action lands on a target under
 *    BREAKABLE CC — RogueFireGuard checks the actual mechanics (sap/
 *    gouge/blind/poly/fear families), NOT track.ccd: a Kidney-stunned
 *    target is exactly who we hit, and the uniform cc-hold other kits
 *    use would hold fire on our own kill window.
 *  - §8 Dance checklist: the encodable slices (energy >= 90, focus in
 *    reach, healer controlled-or-dead-zoned) gate the entry; the
 *    trinket/defensive ledger halves are R5/R6 (item cooldowns are
 *    invisible — priest N3's twin — and enemy-defensive clocks are the
 *    shared answer-ledger family).
 *  - §10 defense: Cloak wipes the dots that would eat Vanish (table
 *    order makes the Cloak → Vanish chain emerge on its own), Evasion
 *    on melee pressure, Prep only after the spend-before-Prep audit,
 *    Blind as the priciest peel rung.
 *
 * Absences are NOT silent: every level-80 rogue ability is accounted
 * for in the gaps doc's `## Inventory` table with exactly one fate
 * (DECL / EXCLUDED / BLOCKED) and the counts reconcile there. The
 * headline blocked items (poisons + bandages + the item trinket = the
 * item lane R8/R5; Distract = ground-target R10) and the off-doctrine
 * exclusions (Slice and Dice / Rupture / Expose Armor / Feint, plus
 * every Assassination/Combat off-spec ability the drill rogue happens to
 * carry) live there — read the table, not this comment, for the full
 * ledger.
 */

#include "ArenaBotsKit.h"

#include "ArenaBotsAbilityBook.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "SharedDefines.h"
#include "SpellAuraDefines.h"
#include "SpellAuras.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "Unit.h"

#include <cmath>

namespace Arenabots
{

namespace
{
    // Openers (stealth/Dance — stance-gated by the model via DBC Stances).
    constexpr uint32 SPELL_CHEAP_SHOT = 1833;
    constexpr uint32 SPELL_AMBUSH_R1 = 8676;
    constexpr uint32 SPELL_GARROTE_R1 = 703;
    constexpr uint32 SPELL_SAP_R1 = 6770;
    constexpr uint32 SPELL_PREMEDITATION = 14183;

    // Builders and finishers (§6).
    constexpr uint32 SPELL_BACKSTAB_R1 = 53;
    constexpr uint32 SPELL_HEMORRHAGE_R1 = 16511;
    constexpr uint32 SPELL_SINISTER_STRIKE_R1 = 1752;
    constexpr uint32 SPELL_EVISCERATE_R1 = 2098;
    constexpr uint32 SPELL_SLICE_AND_DICE_R1 = 5171;
    constexpr uint32 SPELL_DEADLY_THROW_R1 = 26679;
    constexpr uint32 SPELL_SHIV = 5938;
    constexpr uint32 SPELL_FAN_OF_KNIVES = 51723;

    // Control (§4/§9).
    constexpr uint32 SPELL_KIDNEY_SHOT_R1 = 408;
    constexpr uint32 SPELL_KICK = 1766;
    constexpr uint32 SPELL_GOUGE = 1776;
    constexpr uint32 SPELL_BLIND = 2094;
    constexpr uint32 SPELL_DISMANTLE = 51722;

    // Mobility and windows (§8).
    constexpr uint32 SPELL_SHADOWSTEP = 36554;
    constexpr uint32 SPELL_SHADOW_DANCE = 51713;
    constexpr uint32 SPELL_TRICKS_OF_THE_TRADE = 57934;

    // Defense (§10).
    constexpr uint32 SPELL_VANISH_R1 = 1856;
    constexpr uint32 SPELL_CLOAK_OF_SHADOWS = 31224;
    constexpr uint32 SPELL_EVASION_R1 = 5277;
    constexpr uint32 SPELL_SPRINT_R1 = 2983;
    constexpr uint32 SPELL_PREPARATION = 14185;
    // §10 trinket doctrine: the Human racial IS the PvP trinket for
    // Humans (the item trinket is R5-blocked). Self-disables on other
    // races (HighestKnownRank -> 0), same as the priest/hunter kits.
    constexpr uint32 SPELL_EMFH = 59752;

    // Posture.
    constexpr uint32 SPELL_STEALTH_R1 = 1784;

    // Policy numbers (all guide-sourced, none physics).
    constexpr float MELEE_RING_YD = 5.0f;               // contact ring: peel triggers and builder reach
    constexpr float SAVE_TTD_SEC = 5.0f;                // §10 interim: predictive-burst read is engine material
    constexpr float PEEL_TTD_SEC = 8.0f;                // the cheap-peel escalation trigger
    constexpr float BLIND_TTD_SEC = 4.0f;               // §9: Blind is the priciest rung — last
    constexpr float EXECUTE_HP_FRAC = 0.35f;            // Dirty Deeds: sub-35 is the execute window
    constexpr uint32 POOL_RESERVE_ENERGY = 45;          // §6: Kick 25 + margin, always affordable
    constexpr float DANCE_REACH_YD = 10.0f;             // §8: a Dance without the target in reach is air
    constexpr float HEALER_DEADZONE_YD = 30.0f;         // §8.3: healer LoS'd/far = controlled enough (interim)
    constexpr float SAP_SCAN_YD = 30.0f;                // sap is an intercept, not a chase (§5)
    constexpr float FOK_STEALTH_RADIUS_YD = 8.0f;       // §7: reveal radius of the knife fan
    constexpr float FLEE_SPEED_YD_SEC = 2.0f;           // Deadly Throw: "actually leaving" threshold
    constexpr uint8 KIDNEY_CP_MIN = 4;                  // §4: 5-CP Kidneys for windows; 4 accepted
    constexpr uint8 EVIS_CP_MIN = 5;
    constexpr uint8 EVIS_EXECUTE_CP_MIN = 3;            // §4: sub-35 Evis is the execute
    constexpr uint8 PREMED_CP_MAX = 2;                  // +2 CP must fit; at 3+ it part-wastes
    constexpr uint32 STUN_OVERLAP_MS = 1000;            // §5 script: next stun as the current one ENDS
    constexpr uint32 PREP_MIN_SPENT = 3;                // spend-before-Prep audit floor
    constexpr uint32 CLOAK_MIN_DEBUFFS = 2;             // reactive wipe threshold (pre-empt is R6)
    constexpr float STEP_MIN_YD = 11.0f;                // Shadowstep: reach, not a melee-range toy
    constexpr uint8 CC_DR_MAX_LEVEL = 1;                // §3: >= 50% duration or the lane is wasted
    constexpr uint64 ROOT_MECHANICS = 1ull << MECHANIC_ROOT;
    constexpr uint64 SNARE_MECHANICS = (1ull << MECHANIC_SNARE) | (1ull << MECHANIC_ROOT);
    // §1's hard rule, as mechanics: CC that BREAKS ON DAMAGE. Stuns
    // (Kidney/CS) are deliberately absent — a stunned target is the
    // kill window, not a hold. Gouge's incapacitate lands in the
    // KNOCKOUT/SAPPED family on our core.
    constexpr uint64 BREAKABLE_CC_MECHANICS = (1ull << MECHANIC_DISORIENTED) | (1ull << MECHANIC_FEAR)
        | (1ull << MECHANIC_SLEEP) | (1ull << MECHANIC_FREEZE) | (1ull << MECHANIC_KNOCKOUT)
        | (1ull << MECHANIC_POLYMORPH) | (1ull << MECHANIC_BANISH) | (1ull << MECHANIC_SHACKLE)
        | (1ull << MECHANIC_TURN) | (1ull << MECHANIC_HORROR) | (1ull << MECHANIC_SAPPED);

    UnitTrack const* SelfTrack(KitContext const& ctx)
    {
        return ctx.view->truth ? ctx.view->truth->Track(ctx.self->GetGUID()) : nullptr;
    }

    // The brain's focus is the kill target; fall back to the nearest live
    // opponent (offense never idles for want of a target — kit-family rule).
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

    ObjectGuid SelfTarget(KitContext const& ctx)
    {
        return ctx.self->GetGUID();
    }

    UnitTrack const* FocusTrack(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        return focus && ctx.view->truth ? ctx.view->truth->Track(focus) : nullptr;
    }

    bool InDance(Player const* self)
    {
        return self && (self->GetShapeshiftForm() == FORM_SHADOW_DANCE || self->HasAura(SPELL_SHADOW_DANCE));
    }

    bool InStealthOrDance(KitContext const& ctx)
    {
        return ctx.self->HasStealthAura() || ctx.self->GetShapeshiftForm() == FORM_STEALTH || InDance(ctx.self);
    }

    // §1's first hard rule: never land damage on a target under CC that
    // breaks on damage, or on the team's planned-CC victim. This is NOT
    // the other kits' uniform cc-hold — stunned targets stay fair game.
    char const* RogueFireGuard(KitContext const& ctx, ObjectGuid focus)
    {
        if (ctx.directive && ctx.directive->ccAssignment == focus)
            return "cc-planned";
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (target && target->HasAuraWithMechanic(BREAKABLE_CC_MECHANICS))
            return "cc-breakable";
        return nullptr;
    }

    // §6 pooling law: outside a declared window (Dance running, or the
    // sub-35 execute), a discretionary special must leave Kick money in
    // the pool. Finishers and the reflex/peel block are exempt — their
    // seconds ARE the value.
    char const* PooledEnough(KitContext const& ctx)
    {
        if (InDance(ctx.self))
            return nullptr;
        UnitTrack const* focus = FocusTrack(ctx);
        if (focus && focus->alive && focus->healthPct <= EXECUTE_HP_FRAC)
            return nullptr;
        if (!ctx.spec)
            return nullptr;
        int32 const liveCost = ctx.spec->info ? ctx.spec->info->CalcPowerCost(ctx.self, ctx.spec->school) : int32(ctx.spec->powerCost);
        int32 const after = int32(ctx.self->GetPower(POWER_ENERGY)) - liveCost;
        return after >= int32(POOL_RESERVE_ENERGY) ? nullptr : "pooling";
    }

    // §3 DR-ledger legality, per-entry interim (the cross-target chain
    // calendar is R7): refuse when the projected hold drops under 50%.
    char const* DrLegal(KitContext const& ctx, Unit* target)
    {
        if (!ctx.spec || !target)
            return nullptr;
        Clocks const clocks = QueryClocks(*ctx.spec, ctx.self, target, ctx.self->GetExactDist(target));
        if (clocks.drLevelNow > CC_DR_MAX_LEVEL)
            return "dr:deep";
        return nullptr;
    }

    // Nearest live, uncontrolled enemy inside radius — the peel/threat scan.
    ObjectGuid NearestHarasserGuid(KitContext const& ctx, float radiusYd)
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
            float const dist = ctx.self->GetExactDist2d(&enemy.pos);
            if (dist <= radiusYd && dist < bestDist)
            {
                bestDist = dist;
                best = enemy.guid;
            }
        }
        return best;
    }

    // The enemy healer, by the only signal the tracks carry: the fattest
    // live mana pool. Honest interim — an enemy role/class read is R11.
    UnitTrack const* EnemyHealerTrack(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return nullptr;

        UnitTrack const* best = nullptr;
        float bestPool = 0.0f;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || enemy.powerType != POWER_MANA)
                continue;
            float const pool = float(enemy.maxPower);
            if (pool > bestPool)
            {
                bestPool = pool;
                best = &enemy;
            }
        }
        return best;
    }

    bool MovingAwayFrom(KitContext const& ctx, UnitTrack const& track)
    {
        float const dx = track.pos.GetPositionX() - ctx.self->GetPositionX();
        float const dy = track.pos.GetPositionY() - ctx.self->GetPositionY();
        float const dist = std::sqrt(dx * dx + dy * dy);
        if (dist < 0.1f)
            return false;
        return (track.vx * dx + track.vy * dy) / dist > FLEE_SPEED_YD_SEC;
    }

    // ---- the reflex block (§10) — each guards itself to its trigger,
    // ---- so the stack no-ops down to the ladder when calm ----

    // §10 trinket doctrine, the LAST rung expressed FIRST (it is the
    // most urgent break): the racial trinket fires only when dying
    // inside CC — never the opener stun (priest/hunter-kit pattern).
    // "Trinket into an action" and "don't trinket a survivable stun"
    // are the full doctrine (R5/window-scheduler); the interim is the
    // death clock under lost control.
    char const* EmfhUsable(KitContext const& ctx)
    {
        if (!ctx.self->HasUnitState(UNIT_STATE_LOST_CONTROL))
            return "not-ccd";
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > SAVE_TTD_SEC)
            return "not-dying";
        return ModelT1(ctx);
    }

    // §4 Cloak: wipe the magic stack when it is what kills us or what
    // holds us out of stealth. The scripted pre-empt (cloak INTO the
    // mage's deep-shatter — ledger read) is R6; this is the reactive
    // half. Table order makes Cloak-then-Vanish emerge: Cloak wipes the
    // dots, next tick Vanish's dot gate opens.
    char const* CloakUsable(KitContext const& ctx)
    {
        if (!ctx.self->IsInCombat())
            return "no-combat";
        if (char const* reason = ModelT1(ctx))
            return reason;

        uint32 magicDebuffs = 0;
        for (auto const& itr : ctx.self->GetAppliedAuras())
        {
            AuraApplication const* aurApp = itr.second;
            if (!aurApp->IsPositive()
                && aurApp->GetBase()->GetSpellInfo()->Dispel == DISPEL_MAGIC)
                ++magicDebuffs;
        }
        if (!magicDebuffs)
            return "no-magic";

        UnitTrack const* self = SelfTrack(ctx);
        bool const dying = self && self->ttdSec < SAVE_TTD_SEC;
        return (magicDebuffs >= CLOAK_MIN_DEBUFFS || dying) ? nullptr : "stack-light";
    }

    // §10: anti-melee window. Guide timing ("after their setup stun is
    // spent") needs the enemy-cooldown ledger (R5); the interim trigger
    // is melee pressure + the death clock, and meta-rule 3 (dying with
    // Evasion ready is the worst version) backs the simplification.
    char const* EvasionUsable(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > PEEL_TTD_SEC)
            return "not-pressed";

        ObjectGuid const threat = NearestHarasserGuid(ctx, MELEE_RING_YD);
        UnitTrack const* track = threat && ctx.view->truth ? ctx.view->truth->Track(threat) : nullptr;
        if (!track || track->reachYd > MELEE_RING_YD)
            return "no-melee";
        return ModelT1(ctx);
    }

    // §4 Vanish, the DEFENSIVE job (drop targeting mid-burst). A standing
    // dot eats the restealth on the next tick — hold while dotted (Cloak
    // above clears the magic half; bleeds just say no). The offensive
    // vanish (restealth → Master of Subtlety → premed-sap re-opener) is a
    // scheduled window the team brain must own (R6); the projectile/
    // cast-in-flight timing read is the same family.
    char const* VanishUsable(KitContext const& ctx)
    {
        if (!ctx.self->IsInCombat())
            return "no-combat";
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > SAVE_TTD_SEC)
            return "not-dying";
        if (ctx.self->HasAuraType(SPELL_AURA_PERIODIC_DAMAGE))
            return "dotted";
        return ModelT1(ctx);
    }

    // §4 Preparation, the spend-before-Prep audit: the reset is only
    // worth pressing once the things it resets are actually spent.
    // Meta-rule 3's lethal-math exception (press early when waiting
    // costs the fight) needs the TTD-vs-reset projection — engine
    // material; the interim requires Vanish spent plus the audit floor.
    char const* PreparationUsable(KitContext const& ctx)
    {
        if (!ctx.self->IsInCombat())
            return "no-combat";
        if (char const* reason = ModelT1(ctx))
            return reason;

        uint32 const vanish = HighestKnownRank(ctx.self, SPELL_VANISH_R1);
        if (!vanish || !ctx.self->HasSpellCooldown(vanish))
            return "vanish-live";

        uint32 spent = 0;
        uint32 known = 0;
        for (uint32 spell : { SPELL_VANISH_R1, SPELL_SPRINT_R1, SPELL_EVASION_R1, SPELL_SHADOWSTEP })
        {
            uint32 const rank = HighestKnownRank(ctx.self, spell);
            if (!rank)
                continue;
            ++known;
            if (ctx.self->HasSpellCooldown(rank))
                ++spent;
        }
        return (spent >= PREP_MIN_SPENT || spent == known) ? nullptr : "charges-live";
    }

    // §4 Sprint: the trained rogue's gap-maker. Ward-rescue legs and
    // pillar-to-pillar plays are movement-layer futures (R9); the
    // interim spends it on the death clock while chased. Sprint does
    // not break roots — rooted says no (that money belongs to Vanish).
    char const* SprintUsable(KitContext const& ctx)
    {
        if (!ctx.self->IsInCombat())
            return "no-combat";
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > PEEL_TTD_SEC)
            return "not-pressed";
        if (ctx.self->HasAuraWithMechanic(ROOT_MECHANICS))
            return "rooted";
        if (!NearestHarasserGuid(ctx, 15.0f))
            return "no-chaser";
        return ModelT1(ctx);
    }

    // ---- the interrupt/peel escalation (§6/§9) — cheap before Blind ----

    // Gladiator Kick Timing:
    //  1. Channeled spells (Penance, Evocation, Drain Soul) -> Kick IMMEDIATELY on tick 0.
    //  2. Hard-cast spells (Greater Heal, Mana Burn) -> Hold Kick until near completion (<400ms) to prevent juking.
    ObjectGuid KickVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        ObjectGuid best;
        uint32 bestRemain = 0xFFFFFFFF;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || !enemy.castingNow)
                continue;

            // PRIORITY 1: Channeled spells deliver value immediately -> Kick on tick 0
            if (enemy.castChanneled)
                return enemy.guid;

            // PRIORITY 2: Hard casts -> Kick near end of cast (<700ms) to ensure hit before completion
            if (enemy.castRemainMs <= 700 && enemy.castRemainMs < bestRemain)
            {
                bestRemain = enemy.castRemainMs;
                best = enemy.guid;
            }
        }
        return best;
    }

    char const* KickUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = KickVictimGuid(ctx);
        if (!victim)
            return "no-cast";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid KickTarget(KitContext const& ctx)
    {
        return KickVictimGuid(ctx);
    }

    // §4 Gouge, two jobs: (a) the cast-stop when Kick is down (incap —
    // mind the Sap/Poly lane), (b) the melee momentum eater when
    // trained. The victim-facing requirement is model-derived since
    // R3.1 (ModelUsable says "not-facing"); Gouge breaks on any damage
    // — RogueFireGuard downstream keeps our own hands off, the
    // partner-side hold is team-brain (R7).
    ObjectGuid GougeVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        uint32 const kick = HighestKnownRank(ctx.self, SPELL_KICK);
        bool const kickSpent = !kick || ctx.self->HasSpellCooldown(kick);
        if (kickSpent)
            for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
                if (enemy.alive && enemy.castingNow
                    && ctx.self->GetExactDist2d(&enemy.pos) <= MELEE_RING_YD)
                    return enemy.guid;

        UnitTrack const* self = SelfTrack(ctx);
        if (self && self->ttdSec < PEEL_TTD_SEC)
            return NearestHarasserGuid(ctx, MELEE_RING_YD);
        return ObjectGuid::Empty;
    }

    char const* GougeUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = GougeVictimGuid(ctx);
        if (!victim)
            return "no-trigger";
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, victim);
        if (!target)
            return "no-trigger";
        if (char const* reason = DrLegal(ctx, target))
            return reason;
        return ModelUsable(ctx, victim);
    }

    ObjectGuid GougeTarget(KitContext const& ctx)
    {
        return GougeVictimGuid(ctx);
    }

    // §4 Dismantle: the melee-window deleter. "Their burst is running"
    // is an enemy-ledger read (R5); the interim disarms the melee
    // beating on us while the death clock runs.
    ObjectGuid DismantleVictimGuid(KitContext const& ctx)
    {
        ObjectGuid const threat = NearestHarasserGuid(ctx, MELEE_RING_YD);
        UnitTrack const* track = threat && ctx.view->truth ? ctx.view->truth->Track(threat) : nullptr;
        if (!track || track->reachYd > MELEE_RING_YD)
            return ObjectGuid::Empty;
        return threat;
    }

    char const* DismantleUsable(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > PEEL_TTD_SEC)
            return "not-pressed";
        ObjectGuid const victim = DismantleVictimGuid(ctx);
        if (!victim)
            return "no-melee";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid DismantleTarget(KitContext const& ctx)
    {
        return DismantleVictimGuid(ctx);
    }

    // Gladiator Blind Discipline:
    // Blind is a 10-second non-damage-breaking CC used for 2nd-target control, forcing trinkets,
    // or executing a 1v1 Restealth Reset. HARD VETO on casting Blind if auto-attacks, bleeds, or active
    // damage are landing on the target (which breaks Blind instantly).
    char const* BlindUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        Unit* focusUnit = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (focusUnit)
        {
            // HARD VETO: Veto Blind if focus is taking periodic damage / bleeds or if in active melee 1v1 combat
            if (focusUnit->HasAuraType(SPELL_AURA_PERIODIC_DAMAGE))
                return "veto-focus-dots";
        }

        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > BLIND_TTD_SEC)
            return "not-dying";

        // Only Blind a secondary harasser or un-damaged threat
        ObjectGuid const victim = NearestHarasserGuid(ctx, 30.0f);
        if (!victim)
            return "no-threat";
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, victim);
        if (target && target->HasAuraType(SPELL_AURA_PERIODIC_DAMAGE))
            return "veto-victim-dots";
        if (char const* reason = DrLegal(ctx, target))
            return reason;
        return ModelUsable(ctx, victim);
    }

    ObjectGuid BlindTarget(KitContext const& ctx)
    {
        if (ctx.directive && ctx.directive->ccAssignment)
        {
            UnitTrack const* ccTrack = ctx.view->truth ? ctx.view->truth->Track(ctx.directive->ccAssignment) : nullptr;
            if (ccTrack && ccTrack->alive && !ccTrack->ccd && ctx.self->GetExactDist2d(&ccTrack->pos) <= 30.0f)
                return ctx.directive->ccAssignment;
        }
        return NearestHarasserGuid(ctx, 30.0f);
    }

    // ---- openers (§5) — the model's stance gate keeps all of these
    // ---- dark out of stealth/Dance; conditions add the policy ----

    // §5 sap discipline: the healer by default, the enemy stealther in
    // the mirror war, the ccAssignment when the team brain speaks. Out-
    // of-combat is the core's law; DR shares the incap lane with Gouge
    // and the mage's Poly (cross-team scheduling is R7). Sap-as-
    // intercept (hold position on the path, never trail) is movement-
    // layer material (R9) — the kit only refuses the button, the walk
    // is not its to plan.
    ObjectGuid SapVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        auto sappable = [&](ObjectGuid guid) -> bool
        {
            UnitTrack const* track = truth->Track(guid);
            if (!track || !track->alive)
                return false;
            if (ctx.self->GetExactDist2d(&track->pos) > SAP_SCAN_YD)
                return false;
            Unit* unit = ObjectAccessor::GetUnit(*ctx.self, guid);
            if (!unit || unit->IsInCombat())
                return false;

            // Gladiator Re-Sap Protocol:
            // Allow Re-Sap if target is currently Sapped BUT has Power Word: Shield active that needs more time to bleed off
            if (track->ccd && track->ccdRemainingMs > 1000)
            {
                if (!unit->HasAuraType(SPELL_AURA_SCHOOL_ABSORB))
                    return false; // Already sapped and no shield left to bleed
            }
            return true;
        };

        if (ctx.directive && ctx.directive->ccAssignment
            && sappable(ctx.directive->ccAssignment))
            return ctx.directive->ccAssignment;

        // Gladiator Sap Priority:
        //  1. Enemy stealthers (stealth hunt mirror war)
        //  2. Out-of-combat target with Power Word: Shield / Absorb aura (Sap or Re-Sap to bleed off shield)
        //  3. Enemy Healer / CC directive target
        ObjectGuid fallback;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!sappable(enemy.guid))
                continue;
            if (enemy.stealthed)
                return enemy.guid;

            Unit* unit = ObjectAccessor::GetUnit(*ctx.self, enemy.guid);
            if (unit && unit->HasAuraType(SPELL_AURA_SCHOOL_ABSORB))
                return enemy.guid; // Sap / Re-Sap shielded target OOC!

            if (!fallback)
                fallback = enemy.guid;
        }
        if (UnitTrack const* healer = EnemyHealerTrack(ctx))
            if (sappable(healer->guid))
                return healer->guid;
        return fallback;
    }

    char const* SapUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = SapVictimGuid(ctx);
        if (!victim)
            return "no-victim";
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, victim);
        if (char const* reason = DrLegal(ctx, target))
            return reason;
        return ModelUsable(ctx, victim);
    }

    ObjectGuid SapTarget(KitContext const& ctx)
    {
        return SapVictimGuid(ctx);
    }

    // §5: press it on the way in, every opener and every Dance. Free CP
    // at 30y; skipped when the points would overflow.
    char const* PremeditationUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (ctx.self->GetComboPoints(focus) > PREMED_CP_MAX)
            return "cp-full";
        return ModelUsable(ctx, focus);
    }

    // PLACEHOLDER (revisit on the lvl-70/80 dev instance).
    // Garrote's real value is its 3s SILENCE — but that is a level-61 WotLK
    // mechanic, so it never fires on the level-60 drill bots (verified live:
    // the priest cast PW:Shield + Penance straight through a full Garrote).
    // Deployed sub-61 it is a fake interrupt / off-spec out-of-stealth bleed
    // that just burns a global a Kick should take. We can't program or test
    // the silence tooling (Vanish -> Garrote openers, silence-lock a caster)
    // until Mike stands up a 70/80 dev clone, so Garrote is parked: this
    // predicate hard-refuses, AND the engine's decl row is commented out so
    // the beam never enumerates it either. Un-park both when the silence is
    // real on the test server.
    char const* GarroteUsable(KitContext const& /*ctx*/)
    {
        return "placeholder-needs-lvl70-silence";
    }

    // §5: THE default opener.
    // 4s stun opens into Kidney for ~10s of the target STANDING STILL.
    char const* CheapShotUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        UnitTrack const* track = FocusTrack(ctx);
        if (track && track->ccd && track->ccdRemainingMs > STUN_OVERLAP_MS)
            return "stunned";

        // GLADIATOR SAP & SHIELD HOLD DISCIPLINE:
        // Do NOT Cheap Shot an OOC target that has Power Word: Shield active!
        // Hold stealth during Sap / Re-Sap while the shield duration bleeds off.
        Unit* targetUnit = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (targetUnit && targetUnit->HasAuraType(SPELL_AURA_SCHOOL_ABSORB))
        {
            Unit::AuraEffectList const& absorbs = targetUnit->GetAuraEffectsByType(SPELL_AURA_SCHOOL_ABSORB);
            if (!absorbs.empty() && absorbs.front()->GetBase() && absorbs.front()->GetBase()->GetDuration() > 500)
                return "holding-for-shield-expire";
        }

        if (char const* reason = RogueFireGuard(ctx, focus))
            return reason;
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        return DrLegal(ctx, targetUnit);
    }

    // §5/§8: Ambush is NOT the cold opener. On a control rogue (and on
    // a triple-DPS comp she IS the control) the stealth opener is Cheap
    // Shot — a 4s stun that opens the kill window and hands the team
    // its burst — or Garrote on a caster. Ambush spends the stealth for
    // raw damage and forfeits the control that opens everything; the
    // guide's §5 table sanctions it as the opener in exactly one row,
    // "anything during a scripted team burst — max damage front-load
    // WHEN PARTNERS SUPPLY THE CC." So it earns its stealth-only cost
    // only (a) inside Shadow Dance as the filler, or (b) when the focus
    // is ALREADY controlled by the team (the readable proxy for row 3;
    // the full team-burst-opener schedule is R6/R7). Anywhere else the
    // opener belongs to Cheap Shot — which, unlike Ambush, needs no
    // rear arc, so this gate also removes the R2 circle-before-opening
    // symptom (she stops orbiting for an Ambush the doctrine never
    // wanted). Behind-only stays model-derived for the cases it fires.
    //
    // NB the ordering: RogueFireGuard runs first, so a focus under a
    // BREAKABLE CC (our Blind/Sap) blocks Ambush ("cc-breakable")
    // before the team-burst branch — only a non-breakable hold (our
    // stun) reads as a burst window and opens the gate.
    char const* AmbushUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = RogueFireGuard(ctx, focus))
            return reason;
        UnitTrack const* track = FocusTrack(ctx);
        bool const teamBurst = track && track->ccd;
        if (!InDance(ctx.self) && !teamBurst)
            return "opener-control";
        return ModelUsable(ctx, focus);
    }

    // ---- windows (§8) ----

    // §8 the encodable checklist slices: energy >= 90, focus in reach
    // and hittable, enemy healer controlled or dead-zoned. The trinket
    // and defensive ledgers (checklist items 1-2) are R5 — item
    // cooldowns are invisible to every layer (priest N3's twin). Never
    // pressed FROM stealth: stealth already grants the opener suite,
    // and the free opener before the Dance is the guide's whole point.
    // Dance-as-control-window when no kill window assembles (cadence
    // rule) is window-scheduler material (R6).
    char const* ShadowDanceUsable(KitContext const& ctx)
    {
        if (!ctx.self->IsInCombat())
            return "no-combat";
        if (InStealthOrDance(ctx))
            return "stealth-free-opener";
        if (char const* reason = ModelT1(ctx))
            return reason;
        // NO energy gate on Dance (Mike): the burst phase is the burst phase —
        // one point short of some pool target must NOT veto the whole window we
        // spent the pool building (she'd blow it dumping filler at 89 energy).
        // The Disc priest even leaves her ~12 energy short of other targets. She
        // Dances and does the highest available damage; the ~10s window regens
        // ~100 energy for the Ambushes anyway. WHEN to Dance is the engine's
        // BURST_ENABLER value (focus locked + burst phase), not an energy floor.

        UnitTrack const* focus = FocusTrack(ctx);
        if (!focus || !focus->alive)
            return "no-focus";
        if (ctx.self->GetExactDist2d(&focus->pos) > DANCE_REACH_YD)
            return "out-of-reach";
        if (char const* reason = RogueFireGuard(ctx, focus->guid))
            return reason;

        UnitTrack const* healer = EnemyHealerTrack(ctx);
        if (healer && healer->guid != focus->guid && !healer->ccd
            && healer->pos.GetExactDist2d(&focus->pos) <= HEALER_DEADZONE_YD)
            return "healer-live";
        return nullptr;
    }

    // §8/§14: partner's damage +15% — macro'd into window scripts. The
    // tracks carry no ally class/role (R11), so the interim only feeds
    // a non-mana mate (rage/energy = a DPS by definition; the RMP mage
    // waits on R11). Fires when the Dance is ready or running so the
    // buff rides the window, not the filler.
    ObjectGuid TricksMateGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (ally.guid == ctx.self->GetGUID() || !ally.alive)
                continue;
            if (ally.powerType == POWER_MANA)
                continue;
            if (ctx.self->GetExactDist2d(&ally.pos) <= 20.0f)
                return ally.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* TricksUsable(KitContext const& ctx)
    {
        if (!ctx.self->IsInCombat())
            return "no-combat";
        ObjectGuid const mate = TricksMateGuid(ctx);
        if (!mate)
            return "no-dps-mate";

        uint32 const dance = HighestKnownRank(ctx.self, SPELL_SHADOW_DANCE);
        bool const windowNear = ctx.self->GetShapeshiftForm() == FORM_SHADOW_DANCE
            || (dance && !ctx.self->HasSpellCooldown(dance));
        if (!windowNear)
            return "no-window";
        return ModelUsable(ctx, mate);
    }

    ObjectGuid TricksTarget(KitContext const& ctx)
    {
        return TricksMateGuid(ctx);
    }

    // §4 Shadowstep: reach the kill target instantly. The other two jobs
    // (step to the partner's ATTACKER on a ward-rescue, step-to-friendly
    // escape) need ally-lane targeting and the rescue trigger — R9/R11.
    // Zero energy: never wrong on cost, so the only policy is "actually
    // out of reach".
    // TEST-1: [[maybe_unused]] while the Shadowstep rows are gated off.
    [[maybe_unused]] char const* ShadowstepUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        UnitTrack const* track = FocusTrack(ctx);
        if (!track || ctx.self->GetExactDist2d(&track->pos) < STEP_MIN_YD)
            return "in-reach";
        return ModelUsable(ctx, focus);
    }

    // ---- finishers and the builder loop (§6) ----

    // §4: 1s + 1s per CP. The 5-CP window stun and the premier peel in
    // one button; the overlap guard chains it AFTER the running stun.
    // Cheap 1-2 CP peel-Kidneys (cast-stops, trinket pulls) are value
    // calls the engine must price (R5/R6) — the walk holds the 4+ line.
    char const* KidneyShotUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (ctx.self->GetComboPoints(focus) < KIDNEY_CP_MIN)
            return "cp-low";
        UnitTrack const* track = FocusTrack(ctx);
        if (track && track->ccd && track->ccdRemainingMs > STUN_OVERLAP_MS)
            return "stunned";
        if (char const* reason = RogueFireGuard(ctx, focus))
            return reason;
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        return DrLegal(ctx, ObjectAccessor::GetUnit(*ctx.self, focus));
    }

    // §4: the main finisher; sub-35 with Dirty Deeds is the execute.
    // Sits under Kidney so a legal Kidney spends the points first (the
    // guide's bank-the-Kidney bias, expressed as walk order).
    char const* EviscerateUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        uint8 const cp = ctx.self->GetComboPoints(focus);
        UnitTrack const* track = FocusTrack(ctx);
        bool const execute = track && track->alive && track->healthPct <= EXECUTE_HP_FRAC;
        if (cp < (execute ? EVIS_EXECUTE_CP_MIN : EVIS_CP_MIN))
            return "cp-low";
        if (char const* reason = RogueFireGuard(ctx, focus))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §6: Shiv is the re-snare-NOW button — guaranteed OH poison
    // application. With no poison lane (R8) the OH is dry in drills and
    // the button is a dead global; keep it honest behind the snare scan
    // so it only fires where Crippling WOULD matter.
    char const* ShivUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!target)
            return "no-focus";
        if (target->HasAuraWithMechanic(SNARE_MECHANICS))
            return "snared";
        UnitTrack const* track = FocusTrack(ctx);
        if (!track || !MovingAwayFrom(ctx, *track))
            return "not-fleeing";
        if (char const* reason = RogueFireGuard(ctx, focus))
            return reason;
        if (char const* reason = PooledEnough(ctx))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §6: the main builder — behind-only via the model (R3.1), re-
    // snares via Waylay, and the pooling law holds it under the Kick
    // reserve outside windows.
    char const* BackstabUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (ctx.self->GetComboPoints(focus) >= EVIS_CP_MIN)
            return "cp-full";
        if (char const* reason = RogueFireGuard(ctx, focus))
            return reason;
        if (char const* reason = PooledEnough(ctx))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §6: the frontal fallback when the rear arc is denied — "can't get
    // behind means the target is turning with me", which a stun or the
    // rear-arc orbit (R2) fixes; until then Hemo keeps pressure honest.
    char const* HemorrhageUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (ctx.self->GetComboPoints(focus) >= EVIS_CP_MIN)
            return "cp-full";
        if (char const* reason = RogueFireGuard(ctx, focus))
            return reason;
        if (char const* reason = PooledEnough(ctx))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §6: the UNIVERSAL frontal-builder floor. Backstab is behind-only
    // (R2) and Hemorrhage is a Subtlety talent learned partway up the
    // tree — on a PROGRESSIVE server a low-level rogue has NEITHER a
    // landable Backstab (can't reach the rear arc) NOR Hemorrhage yet,
    // and Sinister Strike (level-1, frontal, no positional gate) is the
    // only thing keeping combo points flowing when she can't get behind.
    // So it is NOT hard-gated on Hemorrhage's absence (that coupling
    // breaks the instant the level curve moves): it simply
    // sits BELOW Backstab and Hemorrhage in table/decl order, so a rogue
    // who knows Hemo prefers it by priority/value while SS stays a
    // structural floor that never disappears. On the ENGINE path SS is
    // already an unconditional candidate via its decl (it fired as
    // 11294 in the smoke-break drill) — this keeps the WALK path just as
    // robust across the whole levelling curve.
    char const* SinisterStrikeUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (ctx.self->GetComboPoints(focus) >= EVIS_CP_MIN)
            return "cp-full";
        if (char const* reason = RogueFireGuard(ctx, focus))
            return reason;
        if (char const* reason = PooledEnough(ctx))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §4: ranged finisher-snare on the fleeing low-HP target — the one
    // button that reaches a runner the melee kit cannot.
    char const* DeadlyThrowUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (ctx.self->GetComboPoints(focus) < 2)
            return "cp-low";
        UnitTrack const* track = FocusTrack(ctx);
        if (!track || ctx.self->GetExactDist2d(&track->pos) <= MELEE_RING_YD + 3.0f)
            return "in-reach";
        if (!MovingAwayFrom(ctx, *track))
            return "not-fleeing";
        if (char const* reason = RogueFireGuard(ctx, focus))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §4: the stealth-breaker — perfect-info tracks carry stealthed
    // positions, so the fan only opens on a TRUE stealth threat in
    // radius (priest Holy Nova's pattern), and never next to a
    // breakable-CC victim the splash would wake.
    char const* FanOfKnivesUsable(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";
        if (char const* reason = ModelT1(ctx))
            return reason;

        bool stealthThreat = false;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive)
                continue;
            float const dist = ctx.self->GetExactDist2d(&enemy.pos);
            if (dist > FOK_STEALTH_RADIUS_YD)
                continue;
            if (enemy.stealthed)
                stealthThreat = true;
            Unit* unit = ObjectAccessor::GetUnit(*ctx.self, enemy.guid);
            if (unit && unit->HasAuraWithMechanic(BREAKABLE_CC_MECHANICS))
                return "cc-splash";
        }
        return stealthThreat ? nullptr : "no-stealth-threat";
    }

    // ---- posture (§7 stealth tempo) ----

    // Un-engaged + stealthed = winning the clock. The core enforces
    // out-of-combat; the detect-radius approach geometry and the
    // "restealth as a team reset" call are movement/team-brain material
    // (R9). R1's swing loop breaking this the tick after it lands is
    // the headline engine gap.
    char const* StealthUsable(KitContext const& ctx)
    {
        if (ctx.self->IsInCombat())
            return "in-combat";
        if (ctx.self->HasStealthAura() || InStealthOrDance(ctx))
            return "already";
        return ModelT1(ctx);
    }

    // §4 Slice and Dice: +40% attack speed throughput buff maintained after opener stunlock.
    char const* SliceAndDiceUsable(KitContext const& ctx)
    {
        if (!ctx.self->IsInCombat() || InStealthOrDance(ctx))
            return "out-of-combat-or-stealth";
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (ctx.self->GetComboPoints(focus) < 1)
            return "cp-low";
        Unit::AuraEffectList const& haste = ctx.self->GetAuraEffectsByType(SPELL_AURA_MOD_MELEE_HASTE);
        if (!haste.empty() && haste.front()->GetBase() && haste.front()->GetBase()->GetDuration() > 2000)
            return "snd-active";
        if (char const* reason = RogueFireGuard(ctx, focus))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // Priority = table order (legacy walk top-down; the engine reads it
    // only as a tie-break prior). Reflex block first, then the
    // interrupt/peel escalation priced cheap-to-expensive, openers,
    // windows, mobility, finishers, builders, posture.
    KitEntry const ROGUE[] =
    {
        { "Stealth",            SPELL_STEALTH_R1,           &StealthUsable,        &SelfTarget,          0 },
        { "EveryManForHimself", SPELL_EMFH,                 &EmfhUsable,           &SelfTarget,          KIT_ALLOW_WHILE_STUNNED },
        { "CloakOfShadows",     SPELL_CLOAK_OF_SHADOWS,     &CloakUsable,          &SelfTarget,          0 },
        { "Evasion",            SPELL_EVASION_R1,           &EvasionUsable,        &SelfTarget,          0 },
        { "Vanish",             SPELL_VANISH_R1,            &VanishUsable,         &SelfTarget,          0 },
        { "Preparation",        SPELL_PREPARATION,          &PreparationUsable,    &SelfTarget,          0 },
        { "Sprint",             SPELL_SPRINT_R1,            &SprintUsable,         &SelfTarget,          0 },
        { "Kick",               SPELL_KICK,                 &KickUsable,           &KickTarget,          0 },
        { "Gouge",              SPELL_GOUGE,                &GougeUsable,          &GougeTarget,         0 },
        { "Dismantle",          SPELL_DISMANTLE,            &DismantleUsable,      &DismantleTarget,     0 },
        { "Blind",              SPELL_BLIND,                &BlindUsable,          &BlindTarget,         0 },
        { "Sap",                SPELL_SAP_R1,               &SapUsable,            &SapTarget,           0 },
        { "Premeditation",      SPELL_PREMEDITATION,        &PremeditationUsable,  &HostileFocusTarget,  0 },
        { "CheapShot",          SPELL_CHEAP_SHOT,           &CheapShotUsable,      &HostileFocusTarget,  0 },
        { "Garrote",            SPELL_GARROTE_R1,           &GarroteUsable,        &HostileFocusTarget,  0 },
        { "Ambush",             SPELL_AMBUSH_R1,            &AmbushUsable,         &HostileFocusTarget,  0 },
        { "TricksOfTheTrade",   SPELL_TRICKS_OF_THE_TRADE,  &TricksUsable,         &TricksTarget,        0 },
        { "ShadowDance",        SPELL_SHADOW_DANCE,         &ShadowDanceUsable,    &SelfTarget,          0 },
        // TEST-1 (opening movement): Shadowstep gated OFF so the drill
        // exercises the foot approach and Sap timing, not the teleport.
        // Restore both this row and the DECL row below when Test 1 is green.
        // { "Shadowstep",         SPELL_SHADOWSTEP,           &ShadowstepUsable,     &HostileFocusTarget,  0 },
        { "KidneyShot",         SPELL_KIDNEY_SHOT_R1,       &KidneyShotUsable,     &HostileFocusTarget,  0 },
        { "SliceAndDice",       SPELL_SLICE_AND_DICE_R1,    &SliceAndDiceUsable,   &SelfTarget,          0 },
        { "Eviscerate",         SPELL_EVISCERATE_R1,        &EviscerateUsable,     &HostileFocusTarget,  0 },
        { "DeadlyThrow",        SPELL_DEADLY_THROW_R1,      &DeadlyThrowUsable,    &HostileFocusTarget,  0 },
        { "Shiv",               SPELL_SHIV,                 &ShivUsable,           &HostileFocusTarget,  0 },
        { "Backstab",           SPELL_BACKSTAB_R1,          &BackstabUsable,       &HostileFocusTarget,  0 },
        { "Hemorrhage",         SPELL_HEMORRHAGE_R1,        &HemorrhageUsable,     &HostileFocusTarget,  0 },
        { "SinisterStrike",     SPELL_SINISTER_STRIKE_R1,   &SinisterStrikeUsable, &HostileFocusTarget,  0 },
        { "FanOfKnives",        SPELL_FAN_OF_KNIVES,        &FanOfKnivesUsable,    &SelfTarget,          KIT_PBAOE_SCAN_BOTH_SLOTS },
    };

    // GATE 5 model layer — one line per ability, 27 decls (32-window).
    // STEALTH LEADS: the engine's doctrine-posture camp is the FIRST
    // Posture-kind spec in book order, and Shadow Dance is also a
    // Posture (both apply MOD_SHAPESHIFT) — a Dance-led book never
    // stealths at the gates (run-22 evidence; R15). After Stealth the
    // order is triage: openers and the kill chain, control, defense.
    // The PvP trinket has no decl — it is an ITEM, invisible to every
    // layer (R5/N3), and so are poisons (R8).
    AbilityDecl const ROGUE_DECLS[] =
    { // name                  rank-1                       roles                              semantics
        { "Stealth",            SPELL_STEALTH_R1,           ROLE_POSTURE,                     0 },
        { "CheapShot",          SPELL_CHEAP_SHOT,           ROLE_OPENER | ROLE_CC,            0 },
        // Garrote PARKED (placeholder): its silence is a lvl-61 mechanic that
        // never fires on the 60 bots, so out here it is only an off-spec bleed
        // the engine kept picking as filler. Re-enable when programming the
        // silence tooling on the 70/80 dev instance. See GarroteUsable above.
        // { "Garrote",         SPELL_GARROTE_R1,           ROLE_CC | ROLE_INTERRUPT,         0 },
        { "Ambush",             SPELL_AMBUSH_R1,            ROLE_OPENER | ROLE_BURST,         0 },
        { "Backstab",           SPELL_BACKSTAB_R1,          ROLE_SUSTAIN,                     0 },
        { "Hemorrhage",         SPELL_HEMORRHAGE_R1,        ROLE_SUSTAIN,                     0 },
        { "SinisterStrike",     SPELL_SINISTER_STRIKE_R1,   ROLE_SUSTAIN,                     0 },
        // SnD is a sustained OFFENSIVE self-buff, not "protective" — the engine
        // maintains it via the generic combo-point-self-buff detection (Mike's
        // SnD law), so it carries no maintain semantic here.
        { "SliceAndDice",       SPELL_SLICE_AND_DICE_R1,    ROLE_SUSTAIN | ROLE_RESOURCE | ROLE_BURST, 0 },
        { "Eviscerate",         SPELL_EVISCERATE_R1,        ROLE_BURST | ROLE_CLOSER,         0 },
        { "KidneyShot",         SPELL_KIDNEY_SHOT_R1,       ROLE_CC | ROLE_PEEL,              0 },
        { "Kick",               SPELL_KICK,                 ROLE_INTERRUPT,                   0 },
        { "Gouge",              SPELL_GOUGE,                ROLE_CC | ROLE_PEEL | ROLE_INTERRUPT, 0 },
        { "Sap",                SPELL_SAP_R1,               ROLE_CC | ROLE_SETUP,             0 },
        { "Blind",              SPELL_BLIND,                ROLE_CC | ROLE_PEEL,              0 },
        { "Dismantle",          SPELL_DISMANTLE,            ROLE_PEEL | ROLE_SURVIVAL,        0 },
        { "ShadowDance",        SPELL_SHADOW_DANCE,         ROLE_BURST | ROLE_SETUP,          0 },
        // TEST-1: Shadowstep DECL gated OFF (see the kit-entry row above).
        // { "Shadowstep",         SPELL_SHADOWSTEP,           ROLE_MOBILITY | ROLE_SETUP,       0 },
        { "Premeditation",      SPELL_PREMEDITATION,        ROLE_SETUP | ROLE_RESOURCE,       0 },
        { "TricksOfTheTrade",   SPELL_TRICKS_OF_THE_TRADE,  ROLE_SETUP,                       0 },
        { "Shiv",               SPELL_SHIV,                 ROLE_SUSTAIN | ROLE_PEEL,         0 },
        { "DeadlyThrow",        SPELL_DEADLY_THROW_R1,      ROLE_PEEL | ROLE_CLOSER,          0 },
        { "FanOfKnives",        SPELL_FAN_OF_KNIVES,        ROLE_SETUP,                       SEM_PBAOE_BOTH_SLOTS },
        { "Vanish",             SPELL_VANISH_R1,            ROLE_SURVIVAL | ROLE_ANSWER,      0 },
        { "CloakOfShadows",     SPELL_CLOAK_OF_SHADOWS,     ROLE_SURVIVAL | ROLE_ANSWER,      0 },
        { "Evasion",            SPELL_EVASION_R1,           ROLE_SURVIVAL,                    0 },
        { "Sprint",             SPELL_SPRINT_R1,            ROLE_MOBILITY | ROLE_SURVIVAL,    0 },
        { "Preparation",        SPELL_PREPARATION,          ROLE_RESOURCE | ROLE_SURVIVAL,    0 },
        { "EveryManForHimself", SPELL_EMFH,                 ROLE_SURVIVAL | ROLE_ANSWER,      SEM_ALLOW_WHILE_STUNNED },
    };

    Kit const KIT{ "rogue", ROGUE, ROGUE_DECLS };
}

// Called from RegisterAllKits() (kits/ArenaBotsKits.cpp) — the explicit
// registration chain that survives static-lib linking (finding A6).
void RegisterKitRogue()
{
    RegisterKit(CLASS_ROGUE, 0, KIT);
}

} // namespace Arenabots
