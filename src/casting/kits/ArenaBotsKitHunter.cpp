/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Hunter kit — the full MM flagship pass from
 * docs/class-guides/wotlk-mm-hunter-gladiator-guide.md (third proper
 * class fill, 2026-07-18, following warrior and priest). One decl line
 * per ability; conditions are POLICY over model queries (gate 5.2) —
 * the physics (cooldown, range windows, LoS, DR, power) stays derived.
 *
 * THE CLASS IS GEOMETRY (guide §1/§5): the kit's buttons only mean
 * anything inside the 6-41y band, and the two systems that HOLD that
 * band do not exist yet — there is no Auto Shot servo (the brain swing
 * loop arms melee autos only) and no range-band movement objective
 * (PlanChase plants at 2.5y: a KILL-directive hunter walks itself into
 * its own dead ring). Full list with evidence in
 * docs/hunter-kit-engine-gaps.md (H1-H14) — the pass-back to the
 * engine session. This kit is written honestly AGAINST those gaps: the
 * pressure core (Mark → Serpent → Aimed → Chimera → Kill Shot →
 * Arcane) works wherever the movement layer happens to leave us in
 * band; the geometry buttons gate themselves to the situations the
 * current executor can actually deliver.
 *
 * Doctrine encoded from the guide:
 *  - §10.1 shot priority: Mark first, Kill Shot the tick HP < 20%,
 *    Aimed on cooldown (the healing-debuff metronome), Serpent before
 *    Chimera, Arcane/Multi as moving filler, Steady only inside a
 *    computed safe window.
 *  - §5 band rules: never plant in the danger band — hard casts price
 *    against movement's exported stay-window (gate 5.4).
 *  - §7.2 trap discipline: no trap onto a dotted victim, no trap on
 *    deep DR (hold >= 5s), one trap armed at a time (crude CD-proxy
 *    arbitration — H4).
 *  - §8 CC economy: every CC entry reads its own DR clock; the cross-
 *    track chain calendar (scatter→trap→silencing scripts, §11
 *    Readiness doubling) is team-brain material (H9).
 *  - §10.2 mana war: Viper on the fattest enemy mana pool when no kill
 *    window is open; aspects flip Viper<->Dragonhawk on the §10.2
 *    hysteresis, never inside a kill window.
 *  - §12 defense: eat the closer THEN Disengage (A20's rule), FD
 *    cast-cancel at completion − ε (perfect-info P7 cast identity),
 *    Deterrence spent on the death clock, Scatter as the emergency
 *    melee peel, Wing Clip only as the dead-ring exit tax.
 *
 * Deliberate absences (all guide-sourced): Volley and Flare are
 * ground-targeted casts the order model cannot express (H11); Snake
 * Trap waits on trap-slot arbitration (H4); Mongoose Bite and
 * Distracting Shot are off-doctrine (§7.1/§7.4: every dead-ring GCD
 * traded is a failure amortized); Aspect of the Cheetah needs the
 * no-incoming-damage projection (H13); Raptor Strike stays (on-next-
 * swing = free press, no GCD traded).
 */

#include "ArenaBotsKit.h"

#include "ArenaBotsAbilityBook.h"
#include "ArenaBotsScoreUnits.h"
#include "ObjectAccessor.h"
#include "Pet.h"
#include "Player.h"
#include "SharedDefines.h"
#include "SpellAuraDefines.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "Unit.h"

namespace Arenabots
{

namespace
{
    // Shots (§7.1). NB Steady Shot's rank-1 id is 56641 (spell_ranks:
    // 56641 -> 34120 -> 49051 -> 49052) — 34120, the id every wiki
    // quotes, is RANK 2 on our core; HighestKnownRank walks from the
    // chain head or resolves nothing.
    constexpr uint32 SPELL_AIMED_SHOT_R1 = 19434;
    constexpr uint32 SPELL_CHIMERA_SHOT = 53209;
    constexpr uint32 SPELL_ARCANE_SHOT_R1 = 3044;
    constexpr uint32 SPELL_STEADY_SHOT_R1 = 56641;
    constexpr uint32 SPELL_KILL_SHOT_R1 = 53351;
    constexpr uint32 SPELL_MULTI_SHOT_R1 = 2643;
    constexpr uint32 SPELL_CONCUSSIVE_SHOT = 5116;
    constexpr uint32 SPELL_TRANQ_SHOT = 19801;
    constexpr uint32 SPELL_SILENCING_SHOT = 34490;
    constexpr uint32 SPELL_SCATTER_SHOT = 19503;

    // Stings & mark (§7.1/§10.2) — one sting per target, core-enforced.
    constexpr uint32 SPELL_SERPENT_STING_R1 = 1978;
    constexpr uint32 SPELL_VIPER_STING = 3034;
    constexpr uint32 SPELL_SCORPID_STING = 3043;
    constexpr uint32 SPELL_HUNTERS_MARK_R1 = 1130;

    // Traps (§7.2).
    constexpr uint32 SPELL_FREEZING_TRAP_R1 = 1499;
    constexpr uint32 SPELL_FROST_TRAP = 13809;

    // Mobility & dropout (§7.3).
    constexpr uint32 SPELL_DISENGAGE = 781;
    constexpr uint32 SPELL_FEIGN_DEATH = 5384;
    constexpr uint32 SPELL_MASTERS_CALL = 53271;

    // Defense (§7.4).
    constexpr uint32 SPELL_DETERRENCE = 19263;
    constexpr uint32 SPELL_EMFH = 59752;

    // Windows (§11).
    constexpr uint32 SPELL_READINESS = 23989;
    constexpr uint32 SPELL_RAPID_FIRE = 3045;

    // Aspects (§10.2).
    constexpr uint32 SPELL_ASPECT_DRAGONHAWK_R1 = 61846;
    constexpr uint32 SPELL_ASPECT_HAWK_R1 = 13165;
    constexpr uint32 SPELL_ASPECT_VIPER = 34074;

    // The dead-ring kit (§7.4).
    constexpr uint32 SPELL_WING_CLIP = 2974;
    constexpr uint32 SPELL_RAPTOR_STRIKE_R1 = 2973;

    // Pet-side player buttons & upkeep (§7.5/§9). The pet itself —
    // Web, Roar of Sacrifice, Bullheaded, positioning — is a second
    // actor no layer can drive yet (H3).
    constexpr uint32 SPELL_CALL_PET = 883;
    constexpr uint32 SPELL_MEND_PET_R1 = 136;
    constexpr uint32 SPELL_SCARE_BEAST_R1 = 1513;
    constexpr uint32 SPELL_TRUESHOT_AURA = 19506;

    // Policy numbers (all guide-sourced, none physics).
    constexpr float DEAD_RING_YD = 5.0f;                // §5: the cliff — no ranged ability fires inside
    constexpr float DANGER_BAND_YD = 8.0f;              // §5: one enemy step from the cliff
    constexpr float CONC_THREAT_YD = 30.0f;             // §7.1: daze the movement threat, not the focus
    constexpr float TRAP_SET_YD = 3.5f;                 // §7.2: a CC'd victim this close stands in the armed radius
    constexpr float KITE_TRAP_YD = 12.0f;               // §7.2: a chaser this close runs through our feet
    constexpr uint32 FD_REACT_MS = 400;                 // §7.3: fire at cast completion − ε (order latency + tick)
    constexpr float SAVE_TTD_SEC = 5.0f;                // §7.4 interim: predictive-burst read is engine material
    constexpr float KILL_SHOT_HP_FRAC = 0.20f;
    constexpr float STING_WASTE_HP_FRAC = 0.20f;        // §10.1: sting on a dying target is a wasted global
    constexpr float VIPER_TARGET_MANA_PCT = 20.0f;      // §10.2: below this, damage beats drain
    constexpr float VIPER_KILL_WINDOW_HP_FRAC = 0.35f;  // §10.2: no drain job while a kill is closing
    constexpr float ASPECT_VIPER_MANA_PCT = 15.0f;      // §10.2: forced-passive flip only
    constexpr float ASPECT_RECOVER_MANA_PCT = 35.0f;    // §10.2: back to Dragonhawk before any burst
    constexpr uint32 READINESS_MIN_SPENT = 3;           // §11 interim: the mapped-charges calendar is H9
    constexpr float MULTI_CC_GUARD_YD = 10.0f;          // §7.1: cleave next to a trapped victim breaks it
    constexpr float SCORPID_MELEE_YD = 10.0f;           // §10.2: -hit on the melee during turtle phases
    constexpr float PET_MEND_HP_PCT = 50.0f;
    constexpr float SCARE_SCAN_YD = 25.0f;
    constexpr float DISENGAGE_CLOSER_SLACK_SEC = 3.0f;  // §7.3: never leap while a closer is banked
    constexpr uint8 CC_DR_MAX_LEVEL = 1;                // §8: >= 50% duration or the track is wasted
    constexpr uint64 SNARE_MECHANICS = (1ull << MECHANIC_SNARE) | (1ull << MECHANIC_ROOT)
        | (1ull << MECHANIC_DAZE);
    constexpr uint64 ROOT_SNARE_MECHANICS = (1ull << MECHANIC_SNARE) | (1ull << MECHANIC_ROOT);

    UnitTrack const* SelfTrack(KitContext const& ctx)
    {
        return ctx.view->truth ? ctx.view->truth->Track(ctx.self->GetGUID()) : nullptr;
    }

    // The brain's focus is the kill target for a DPS seat; anything else
    // falls back to the nearest live opponent (the human-runner rule:
    // offense never idles for want of a target — priest-kit pattern).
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

    // §7.2/§12 CC-break discipline shared by every focus-damage entry:
    // shots hold on a controlled focus (our trap, the partner's fear)
    // and on the team's planned-CC victim. This is the kit-local half
    // of the trap embargo; the partner-side channel is team-brain (H4).
    char const* FocusFireGuard(KitContext const& ctx, ObjectGuid focus)
    {
        UnitTrack const* track = ctx.view->truth ? ctx.view->truth->Track(focus) : nullptr;
        if (track && track->ccd)
            return "cc-hold";
        if (ctx.directive && ctx.directive->ccAssignment == focus)
            return "cc-planned";
        return nullptr;
    }

    // The movement threat (§7.1 Concussive rule: daze whoever is the
    // problem, not the kill target by default): nearest live,
    // uncontrolled, unsnared enemy inside radius.
    ObjectGuid NearestHarasserGuid(KitContext const& ctx, float radiusYd, bool requireUnsnared)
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
            if (dist > radiusYd || dist >= bestDist)
                continue;
            if (requireUnsnared)
            {
                Unit* victim = ObjectAccessor::FindPlayer(enemy.guid);
                if (victim && victim->HasAuraWithMechanic(SNARE_MECHANICS))
                    continue;
            }
            bestDist = dist;
            best = enemy.guid;
        }
        return best;
    }

    // One sting per target (core spell group): any sting of OURS
    // standing claims the slot — never overwrite the drain with damage
    // or vice versa; the swap is a deliberate GCD the scheduler owns.
    bool OwnStingOn(KitContext const& ctx, Unit* target)
    {
        for (uint32 sting : { SPELL_SERPENT_STING_R1, SPELL_VIPER_STING, SPELL_SCORPID_STING })
        {
            uint32 const known = HighestKnownRank(ctx.self, sting);
            if (known && target->GetAura(known, ctx.self->GetGUID()))
                return true;
        }
        return false;
    }

    // §8 DR-ledger legality, per-entry interim (the shared cross-track
    // calendar is H9): refuse the button when the projected hold drops
    // under the usefulness threshold. QueryClocks reads the DR level
    // the model tracks for this spec's group.
    char const* DrLegal(KitContext const& ctx, Unit* target)
    {
        if (!ctx.spec || !target)
            return nullptr;
        Clocks const clocks = QueryClocks(*ctx.spec, ctx.self, target, ctx.self->GetExactDist(target));
        if (clocks.drLevelNow > CC_DR_MAX_LEVEL)
            return "dr:deep";
        return nullptr;
    }

    // Gate 5.4: hard casts price against movement's exported stay-window
    // (same contract as the priest kit).
    char const* CastFitsWindow(KitContext const& ctx)
    {
        if (!ctx.budget || !ctx.spec)
            return nullptr;
        float const castSec = float(ctx.spec->info->CalcCastTime(ctx.self)) / 1000.0f;
        if (castSec <= 0.0f)
            return nullptr;
        return ctx.budget->stayWindowSec >= castSec + CAST_SAFETY_MARGIN_SEC ? nullptr : "no-window";
    }

    // ---- the reflex block (§12) — each guards itself to its trigger,
    // ---- so the stack no-ops down to the shot ladder when calm ----

    // §7.4 trinket doctrine: the LAST rung — dying inside CC only
    // (priest-kit pattern; never the opener stun).
    char const* EmfhUsable(KitContext const& ctx)
    {
        if (!ctx.self->HasUnitState(UNIT_STATE_LOST_CONTROL))
            return "not-ccd";
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > SAVE_TTD_SEC)
            return "not-dying";
        return ModelT1(ctx);
    }

    // §7.4: spend PREDICTIVELY at the start of a detected enemy burst
    // window — the ledger read is engine material (H6/H9); the interim
    // trigger is the death clock. The 5s no-attack state and the
    // face-the-threat servo are H12.
    char const* DeterrenceUsable(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > SAVE_TTD_SEC)
            return "not-dying";
        return ModelT1(ctx);
    }

    // §7.3: the anti-nova/anti-hamstring button — pet removes our
    // roots/snares. Requires the pet alive and in service range; the
    // pet-position planner that KEEPS that line open is H3.
    char const* MastersCallUsable(KitContext const& ctx)
    {
        if (!ctx.self->HasAuraWithMechanic(ROOT_SNARE_MECHANICS))
            return "not-rooted";
        Pet* pet = ctx.self->GetPet();
        if (!pet || !pet->IsAlive())
            return "no-pet";
        return ModelT1(ctx);
    }

    // §7.3: a precision positional tool, not a panic button. The leap
    // fires BACKWARDS along our facing — mid-kite the chaser is behind
    // us and the leap would land us in his arms, so the entry demands
    // the threat in our frontal arc (the executor cannot aim the leap
    // yet — H5). And never leap while his closer is banked (§12: eat
    // one, not two — A20's rule in button form).
    char const* DisengageUsable(KitContext const& ctx)
    {
        if (!ctx.self->IsInCombat())
            return "no-combat";
        if (char const* reason = ModelT1(ctx))
            return reason;

        ObjectGuid const threat = NearestHarasserGuid(ctx, DANGER_BAND_YD, false);
        if (!threat)
            return "no-threat";
        UnitTrack const* track = ctx.view->truth->Track(threat);
        if (track && track->closerReadyInSec < DISENGAGE_CLOSER_SLACK_SEC)
            return "closer-armed";
        Unit* unit = ObjectAccessor::GetUnit(*ctx.self, threat);
        if (!unit || !ctx.self->HasInArc(float(M_PI), unit))
            return "threat-behind";
        return nullptr;
    }

    // §7.3, two of the three jobs: (1) cast-cancel — an enemy hard cast
    // aimed at US fizzles if FD lands before completion; fire at
    // completion − ε off the P7 cast identity; (2) dead-ring escape
    // when Disengage is spent. The trap-setup follow (FD → untargeted →
    // place trap calmly) is a sequence the engine cannot plan (H12);
    // the resist-read replan is the executor's idempotent order loop.
    char const* FeignDeathUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;

        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
            if (enemy.alive && enemy.castingNow && enemy.castTargetGuid == ctx.self->GetGUID()
                && enemy.castRemainMs <= FD_REACT_MS)
                return nullptr;

        uint32 const disengage = HighestKnownRank(ctx.self, SPELL_DISENGAGE);
        bool const disengageSpent = !disengage || ctx.self->HasSpellCooldown(disengage);
        if (disengageSpent && NearestHarasserGuid(ctx, DEAD_RING_YD, false))
            return nullptr;
        return "no-trigger";
    }

    // §9: off the GCD, instant, 41y — the best interrupt in the game in
    // bot hands. The legacy walk fires on castingNow immediately; the
    // completion − ε hold that makes early-cancels free is engine
    // timing (H10). Target: the casting enemy closest to completion.
    ObjectGuid SilencingVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        ObjectGuid best;
        uint32 bestRemain = 0xFFFFFFFF;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || !enemy.castingNow || enemy.castRemainMs >= bestRemain)
                continue;
            bestRemain = enemy.castRemainMs;
            best = enemy.guid;
        }
        return best;
    }

    char const* SilencingShotUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = SilencingVictimGuid(ctx);
        if (!victim)
            return "no-cast";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid SilencingShotTarget(KitContext const& ctx)
    {
        return SilencingVictimGuid(ctx);
    }

    // §7.1 two jobs, one 30s budget: (a) emergency melee peel, (b)
    // trap-setter on the healer. The walk-to-the-healer delivery needs
    // trap geometry the movement layer lacks (H4), so both jobs
    // collapse to "an uncontrolled enemy in the danger band" — which
    // the peel covers and the setup inherits whenever the victim is
    // already close (the trap entry below picks up the disorient).
    char const* ScatterShotUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = NearestHarasserGuid(ctx, DANGER_BAND_YD, false);
        if (!victim)
            return "no-threat";
        if (char const* reason = ModelUsable(ctx, victim))
            return reason;
        return DrLegal(ctx, ObjectAccessor::GetUnit(*ctx.self, victim));
    }

    ObjectGuid ScatterShotTarget(KitContext const& ctx)
    {
        return NearestHarasserGuid(ctx, DANGER_BAND_YD, false);
    }

    // §7.2: the most important cooldown after Readiness. Two deliveries
    // the current executor can express: scatter-trap (a CC'd victim
    // inside the armed radius — drop and walk away) and kite-trap (a
    // chaser who will run our feet position). Guards: never onto a
    // dotted victim (broken at 0.5s = the classic human error), never
    // on deep DR. Trap objects are invisible to perception (H4), so
    // slot arbitration with Frost Trap is a cooldown proxy.
    ObjectGuid TrapVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        // Scatter-trap follow: the disoriented/feared enemy at our feet.
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
            if (enemy.alive && enemy.ccd && ctx.self->GetExactDist2d(&enemy.pos) <= TRAP_SET_YD)
                return enemy.guid;

        // Kite-trap: the chasing melee about to cross our position.
        return NearestHarasserGuid(ctx, KITE_TRAP_YD, false);
    }

    char const* FreezingTrapUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        ObjectGuid const victim = TrapVictimGuid(ctx);
        if (!victim)
            return "no-victim";

        Unit* unit = ObjectAccessor::GetUnit(*ctx.self, victim);
        if (!unit)
            return "no-victim";
        if (unit->HasAuraType(SPELL_AURA_PERIODIC_DAMAGE))
            return "dot-break";
        return DrLegal(ctx, unit);
    }

    // §7.4: the dead-ring exit tax — snare the melee AS WE LEAVE, never
    // trade further globals inside the ring.
    char const* WingClipUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = NearestHarasserGuid(ctx, DEAD_RING_YD, true);
        if (!victim)
            return "no-victim";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid WingClipTarget(KitContext const& ctx)
    {
        return NearestHarasserGuid(ctx, DEAD_RING_YD, true);
    }

    // §7.1: the kite metronome — fire on cooldown at the movement
    // threat. 4s daze, no DR: the one button with no ledger to consult.
    char const* ConcussiveShotUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = NearestHarasserGuid(ctx, CONC_THREAT_YD, true);
        if (!victim)
            return "no-threat";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid ConcussiveShotTarget(KitContext const& ctx)
    {
        return NearestHarasserGuid(ctx, CONC_THREAT_YD, true);
    }

    // §7.1: the offensive purge — this button wins games and average
    // humans forget it exists. The priority list (HoP > PW:S > Freedom
    // > enrages) is value-term material (H6); the interim fires on any
    // purgeable Magic/Enrage aura on the kill target.
    char const* TranqShotUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;

        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!target)
            return "no-target";
        for (auto const& itr : target->GetAppliedAuras())
        {
            AuraApplication const* aurApp = itr.second;
            if (!aurApp->IsPositive())
                continue;
            uint32 const dispel = aurApp->GetBase()->GetSpellInfo()->Dispel;
            if (dispel == DISPEL_MAGIC || dispel == DISPEL_ENRAGE)
                return nullptr;
        }
        return "no-purge";
    }

    // ---- the shot priority (§10.1), top to bottom ----

    // §10.1.1: on the kill target before the gates' first shot; re-mark
    // on swap. Any hunter's mark serves (ranked chain scan).
    char const* HuntersMarkUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!target)
            return "no-target";
        if (target->GetAuraOfRankedSpell(SPELL_HUNTERS_MARK_R1))
            return "marked";
        return ModelUsable(ctx, focus);
    }

    // §10.1.3: fire the exact tick HP crosses 20% — the model's W3-slice
    // HEALTHLESS gate prices it; the hand gate mirrors it for the walk.
    char const* KillShotUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = FocusFireGuard(ctx, focus))
            return reason;
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        UnitTrack const* track = FocusTrack(ctx);
        if (!track || track->healthPct > KILL_SHOT_HP_FRAC)
            return "hp>20";
        return nullptr;
    }

    // §10.1.2: the healing-debuff metronome — on cooldown, on the kill
    // target, always. Scheduling the reapplication to cover an incoming
    // heal COMPLETION (and the Improved Steady proc hold) is engine
    // material (H6/H8); the 8s-CD default keeps uptime near the target.
    char const* AimedShotUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = FocusFireGuard(ctx, focus))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §10.1.4: Serpent feeds Chimera; skip on a dying target and never
    // claim a slot another of our stings holds (the Viper drain slot
    // outranks damage — §10.2's call, encoded as first-come).
    char const* SerpentStingUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = FocusFireGuard(ctx, focus))
            return reason;
        UnitTrack const* track = FocusTrack(ctx);
        if (track && track->healthPct <= STING_WASTE_HP_FRAC)
            return "dying";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!target)
            return "no-target";
        if (OwnStingOn(ctx, target))
            return "sting-slot";
        return nullptr;
    }

    // §10.1.5: on cooldown — 125% weapon damage plus the sting rider.
    // The rider (refresh / Viper 60% refund / Scorpid DISARM) is a core
    // script the model cannot see (H7); table order puts Serpent above
    // so the refresh usually has a sting to serve.
    char const* ChimeraShotUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = FocusFireGuard(ctx, focus))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §11: rides INSIDE the CC coverage — window alignment is team-brain
    // (H9); the interim demands a live pressured target and never burns
    // it in Viper (−50% damage would waste the window).
    char const* RapidFireUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (ctx.self->HasAura(SPELL_ASPECT_VIPER))
            return "viper";
        UnitTrack const* track = FocusTrack(ctx);
        if (!track || !track->alive)
            return "no-focus";
        if (char const* reason = FocusFireGuard(ctx, track->guid))
            return reason;
        return nullptr;
    }

    // §11: "every 3 minutes the kit is 2x deep for 15 seconds" — press
    // only after the window's charges are genuinely spent. The mapped-
    // onto-legal-DR pre-check is the CC calendar (H9); the interim
    // counts the signature buttons already on cooldown.
    char const* ReadinessUsable(KitContext const& ctx)
    {
        if (!ctx.self->IsInCombat())
            return "no-combat";
        if (char const* reason = ModelT1(ctx))
            return reason;

        uint32 spent = 0;
        for (uint32 spell : { SPELL_SILENCING_SHOT, SPELL_SCATTER_SHOT, SPELL_FREEZING_TRAP_R1,
            SPELL_DETERRENCE, SPELL_DISENGAGE, SPELL_RAPID_FIRE })
        {
            uint32 const known = HighestKnownRank(ctx.self, spell);
            if (known && ctx.self->HasSpellCooldown(known))
                ++spent;
        }
        return spent >= READINESS_MIN_SPENT ? nullptr : "charges-live";
    }

    // §10.2 the mana war: Viper the fattest enemy mana pool when no
    // kill window is open and the pool is still worth draining. The
    // drain-race projection (WIN_BY_MANA) is the manaWar term's job on
    // the engine path; the Chimera refund economics are H7.
    ObjectGuid ViperVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        ObjectGuid best;
        float bestPool = 0.0f;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || enemy.ccd || enemy.powerType != POWER_MANA)
                continue;
            if (enemy.powerPct * 100.0f < VIPER_TARGET_MANA_PCT)
                continue;
            float const pool = enemy.powerPct * float(enemy.maxPower);
            if (pool <= bestPool)
                continue;
            Unit* unit = ObjectAccessor::FindPlayer(enemy.guid);
            if (!unit || OwnStingOn(ctx, unit))
                continue;
            bestPool = pool;
            best = enemy.guid;
        }
        return best;
    }

    char const* ViperStingUsable(KitContext const& ctx)
    {
        UnitTrack const* focus = FocusTrack(ctx);
        if (focus && focus->alive && focus->healthPct <= VIPER_KILL_WINDOW_HP_FRAC)
            return "kill-window";
        ObjectGuid const victim = ViperVictimGuid(ctx);
        if (!victim)
            return "no-pool";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid ViperStingTarget(KitContext const& ctx)
    {
        return ViperVictimGuid(ctx);
    }

    // §10.1.7: the moving filler.
    char const* ArcaneShotUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = FocusFireGuard(ctx, focus))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §7.1: burst filler behind Arcane — and never next to a controlled
    // enemy: the cone breaks our own trap (§7.2's most common failure).
    char const* MultiShotUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = FocusFireGuard(ctx, focus))
            return reason;

        Perception const* truth = ctx.view->truth;
        UnitTrack const* focusTrack = truth ? truth->Track(focus) : nullptr;
        if (truth && focusTrack)
            for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
                if (enemy.alive && enemy.ccd && enemy.guid != focus
                    && focusTrack->pos.GetExactDist2d(&enemy.pos) <= MULTI_CC_GUARD_YD)
                    return "cc-splash";
        return ModelUsable(ctx, focus);
    }

    // §10.1.8: only inside a computed safe window — a Steady interrupted
    // by movement is a lost global. The band question ("am I safe for
    // 2s") IS the stay-window export.
    char const* SteadyShotUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = FocusFireGuard(ctx, focus))
            return reason;
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        return CastFitsWindow(ctx);
    }

    // §10.2: −hit on the melee during turtle phases. Reached only when
    // the ladder above is quiet; the slot guard keeps it off targets a
    // sting already serves (including the focus Serpent claimed).
    ObjectGuid ScorpidVictimGuid(KitContext const& ctx)
    {
        ObjectGuid const victim = NearestHarasserGuid(ctx, SCORPID_MELEE_YD, false);
        if (!victim)
            return ObjectGuid::Empty;
        Unit* unit = ObjectAccessor::GetUnit(*ctx.self, victim);
        if (!unit || OwnStingOn(ctx, unit))
            return ObjectGuid::Empty;
        return victim;
    }

    char const* ScorpidStingUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = ScorpidVictimGuid(ctx);
        if (!victim)
            return "no-victim";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid ScorpidStingTarget(KitContext const& ctx)
    {
        return ScorpidVictimGuid(ctx);
    }

    // §7.2: the kite carpet — drop when a chaser is closing and the
    // freezing slot is spent (one trap armed at a time; the armed-trap
    // read is H4, so the arbitration is a cooldown proxy: freezing
    // ready means the control trap owns the next placement).
    char const* FrostTrapUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        uint32 const freezing = HighestKnownRank(ctx.self, SPELL_FREEZING_TRAP_R1);
        if (freezing && !ctx.self->HasSpellCooldown(freezing))
            return "freezing-first";
        return NearestHarasserGuid(ctx, KITE_TRAP_YD, false) ? nullptr : "no-threat";
    }

    // §7.4: the on-next-swing dump — free press, no GCD traded, so the
    // dead ring at least costs the melee something. A queued rider
    // re-picks as "queued" (run-14 W10-lite gate).
    char const* RaptorStrikeUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = NearestHarasserGuid(ctx, DEAD_RING_YD, false);
        if (!victim)
            return "no-victim";
        if (ctx.self->GetCurrentSpell(CURRENT_MELEE_SPELL))
            return "queued";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid RaptorStrikeTarget(KitContext const& ctx)
    {
        return NearestHarasserGuid(ctx, DEAD_RING_YD, false);
    }

    // ---- aspects (§10.2) — posture doctrine: Dragonhawk is the camp,
    // ---- Viper a place you VISIT during forced-passive segments ----

    char const* AspectViperUsable(KitContext const& ctx)
    {
        if (ctx.self->HasAura(SPELL_ASPECT_VIPER))
            return "already";
        if (ctx.self->GetPowerPct(POWER_MANA) > ASPECT_VIPER_MANA_PCT)
            return "mana-ok";
        UnitTrack const* focus = FocusTrack(ctx);
        if (focus && focus->alive && focus->healthPct <= VIPER_KILL_WINDOW_HP_FRAC)
            return "kill-window";
        return ModelT1(ctx);
    }

    bool HuntingAspectUp(KitContext const& ctx)
    {
        return ctx.self->GetAuraOfRankedSpell(SPELL_ASPECT_DRAGONHAWK_R1)
            || ctx.self->GetAuraOfRankedSpell(SPELL_ASPECT_HAWK_R1);
    }

    char const* DragonhawkUsable(KitContext const& ctx)
    {
        if (ctx.self->GetAuraOfRankedSpell(SPELL_ASPECT_DRAGONHAWK_R1))
            return "already";
        if (ctx.self->HasAura(SPELL_ASPECT_VIPER)
            && ctx.self->GetPowerPct(POWER_MANA) < ASPECT_RECOVER_MANA_PCT)
            return "recovering";
        if (HuntingAspectUp(ctx))
            return "aspect-up";
        return ModelT1(ctx);
    }

    // Fallback camp for builds/levels without Dragonhawk.
    char const* HawkUsable(KitContext const& ctx)
    {
        if (HighestKnownRank(ctx.self, SPELL_ASPECT_DRAGONHAWK_R1))
            return "dragonhawk-known";
        if (ctx.self->GetAuraOfRankedSpell(SPELL_ASPECT_HAWK_R1))
            return "already";
        if (ctx.self->HasAura(SPELL_ASPECT_VIPER)
            && ctx.self->GetPowerPct(POWER_MANA) < ASPECT_RECOVER_MANA_PCT)
            return "recovering";
        return ModelT1(ctx);
    }

    // ---- pet-side buttons & upkeep (§7.5/§9) ----

    // §9: the 1.5s cast that owns a form-locked feral or an enemy pet —
    // both read as beasts to the core's creature-type check (feral
    // forms flip Unit::GetCreatureType). Perception tracks players
    // only, so the scan is live (H3).
    ObjectGuid ScareVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive)
                continue;
            Player* player = ObjectAccessor::FindPlayer(enemy.guid);
            if (!player)
                continue;
            if (player->GetCreatureType() == CREATURE_TYPE_BEAST
                && ctx.self->GetExactDist2d(player) <= SCARE_SCAN_YD)
                return enemy.guid;
            if (Pet* pet = player->GetPet())
                if (pet->IsAlive() && !pet->HasUnitState(UNIT_STATE_LOST_CONTROL)
                    && ctx.self->GetExactDist2d(pet) <= SCARE_SCAN_YD)
                    return pet->GetGUID();
        }
        return ObjectGuid::Empty;
    }

    char const* ScareBeastUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = ScareVictimGuid(ctx);
        if (!victim)
            return "no-beast";
        if (char const* reason = ModelUsable(ctx, victim))
            return reason;
        return CastFitsWindow(ctx);
    }

    ObjectGuid ScareBeastTarget(KitContext const& ctx)
    {
        return ScareVictimGuid(ctx);
    }

    // §7.5: pet HP is a tracked resource — a dead pet deletes Web, RoS
    // and Master's Call for the match (Revive is a 10s hardcast).
    char const* MendPetUsable(KitContext const& ctx)
    {
        Pet* pet = ctx.self->GetPet();
        if (!pet || !pet->IsAlive())
            return "no-pet";
        if (pet->GetHealthPct() > PET_MEND_HP_PCT)
            return "pet-fine";
        if (pet->GetAura(ctx.spellId, ctx.self->GetGUID()))
            return "mending";
        return ModelT1(ctx);
    }

    ObjectGuid MendPetTarget(KitContext const& ctx)
    {
        Pet* pet = ctx.self->GetPet();
        return pet ? pet->GetGUID() : ObjectGuid::Empty;
    }

    char const* CallPetUsable(KitContext const& ctx)
    {
        if (ctx.self->IsInCombat())
            return "in-combat";
        if (ctx.self->GetPet())
            return "has-pet";
        return ModelT1(ctx);
    }

    char const* TrueshotUsable(KitContext const& ctx)
    {
        if (ctx.self->IsInCombat())
            return "in-combat";     // pre-match upkeep; combat GCDs belong to the ladder
        if (ctx.self->HasAura(ctx.spellId))
            return "active";
        return ModelT1(ctx);
    }

    // Priority = table order (legacy walk top-down; the engine reads it
    // only as a tie-break prior). The reflex block first — each guards
    // itself to its trigger — then the peel/CC geometry, then the §10.1
    // shot ladder, then windows, the mana war, postures and upkeep.
    KitEntry const HUNTER[] =
    {
        { "EveryManForHimself", SPELL_EMFH,                &EmfhUsable,           &SelfTarget,          KIT_ALLOW_WHILE_STUNNED },
        { "Deterrence",         SPELL_DETERRENCE,          &DeterrenceUsable,     &SelfTarget,          0 },
        { "MastersCall",        SPELL_MASTERS_CALL,        &MastersCallUsable,    &SelfTarget,          0 },
        { "Disengage",          SPELL_DISENGAGE,           &DisengageUsable,      &SelfTarget,          0 },
        { "FeignDeath",         SPELL_FEIGN_DEATH,         &FeignDeathUsable,     &SelfTarget,          0 },
        { "SilencingShot",      SPELL_SILENCING_SHOT,      &SilencingShotUsable,  &SilencingShotTarget, 0 },
        { "ScatterShot",        SPELL_SCATTER_SHOT,        &ScatterShotUsable,    &ScatterShotTarget,   0 },
        { "FreezingTrap",       SPELL_FREEZING_TRAP_R1,    &FreezingTrapUsable,   &SelfTarget,          0 },
        { "WingClip",           SPELL_WING_CLIP,           &WingClipUsable,       &WingClipTarget,      0 },
        { "ConcussiveShot",     SPELL_CONCUSSIVE_SHOT,     &ConcussiveShotUsable, &ConcussiveShotTarget, 0 },
        { "TranqShot",          SPELL_TRANQ_SHOT,          &TranqShotUsable,      &HostileFocusTarget,  0 },
        { "HuntersMark",        SPELL_HUNTERS_MARK_R1,     &HuntersMarkUsable,    &HostileFocusTarget,  0 },
        { "KillShot",           SPELL_KILL_SHOT_R1,        &KillShotUsable,       &HostileFocusTarget,  0 },
        { "AimedShot",          SPELL_AIMED_SHOT_R1,       &AimedShotUsable,      &HostileFocusTarget,  0 },
        { "SerpentSting",       SPELL_SERPENT_STING_R1,    &SerpentStingUsable,   &HostileFocusTarget,  0 },
        { "ChimeraShot",        SPELL_CHIMERA_SHOT,        &ChimeraShotUsable,    &HostileFocusTarget,  0 },
        { "RapidFire",          SPELL_RAPID_FIRE,          &RapidFireUsable,      &SelfTarget,          0 },
        { "Readiness",          SPELL_READINESS,           &ReadinessUsable,      &SelfTarget,          0 },
        { "ViperSting",         SPELL_VIPER_STING,         &ViperStingUsable,     &ViperStingTarget,    0 },
        { "ArcaneShot",         SPELL_ARCANE_SHOT_R1,      &ArcaneShotUsable,     &HostileFocusTarget,  0 },
        { "MultiShot",          SPELL_MULTI_SHOT_R1,       &MultiShotUsable,      &HostileFocusTarget,  0 },
        { "SteadyShot",         SPELL_STEADY_SHOT_R1,      &SteadyShotUsable,     &HostileFocusTarget,  0 },
        { "ScorpidSting",       SPELL_SCORPID_STING,       &ScorpidStingUsable,   &ScorpidStingTarget,  0 },
        { "FrostTrap",          SPELL_FROST_TRAP,          &FrostTrapUsable,      &SelfTarget,          0 },
        { "RaptorStrike",       SPELL_RAPTOR_STRIKE_R1,    &RaptorStrikeUsable,   &RaptorStrikeTarget,  0 },
        { "AspectViper",        SPELL_ASPECT_VIPER,        &AspectViperUsable,    &SelfTarget,          0 },
        { "AspectDragonhawk",   SPELL_ASPECT_DRAGONHAWK_R1, &DragonhawkUsable,    &SelfTarget,          0 },
        { "AspectHawk",         SPELL_ASPECT_HAWK_R1,      &HawkUsable,           &SelfTarget,          0 },
        { "ScareBeast",         SPELL_SCARE_BEAST_R1,      &ScareBeastUsable,     &ScareBeastTarget,    0 },
        { "MendPet",            SPELL_MEND_PET_R1,         &MendPetUsable,        &MendPetTarget,       0 },
        { "CallPet",            SPELL_CALL_PET,            &CallPetUsable,        &SelfTarget,          0 },
        { "TrueshotAura",       SPELL_TRUESHOT_AURA,       &TrueshotUsable,       &SelfTarget,          0 },
    };

    // GATE 5 model layer — one line per ability, 32 decls = exactly the
    // engine window (MAX_SPECS 32 since engine slice 1). Order is
    // triage: the pressure core and the kite/CC geometry lead, defense
    // and windows follow, pet/upkeep close. Auto Shot has no decl — it
    // is not a pressed spell but a servo the engine lacks entirely
    // (H1), and it is ~40% of the class's damage.
    AbilityDecl const HUNTER_DECLS[] =
    { // name                  rank-1                       roles                              semantics
        { "AspectDragonhawk",   SPELL_ASPECT_DRAGONHAWK_R1, ROLE_POSTURE,                     0 },
        { "HuntersMark",        SPELL_HUNTERS_MARK_R1,      ROLE_SETUP,                       0 },
        { "SerpentSting",       SPELL_SERPENT_STING_R1,     ROLE_SUSTAIN | ROLE_SETUP,        0 },
        { "AimedShot",          SPELL_AIMED_SHOT_R1,        ROLE_SUSTAIN | ROLE_BURST,        0 },
        { "ChimeraShot",        SPELL_CHIMERA_SHOT,         ROLE_SUSTAIN | ROLE_BURST,        0 },
        { "KillShot",           SPELL_KILL_SHOT_R1,         ROLE_BURST,                       0 },
        { "ArcaneShot",         SPELL_ARCANE_SHOT_R1,       ROLE_SUSTAIN,                     0 },
        { "SilencingShot",      SPELL_SILENCING_SHOT,       ROLE_INTERRUPT,                   0 },
        { "ConcussiveShot",     SPELL_CONCUSSIVE_SHOT,      ROLE_PEEL | ROLE_SETUP,           0 },
        { "ScatterShot",        SPELL_SCATTER_SHOT,         ROLE_CC | ROLE_PEEL,              0 },
        { "FreezingTrap",       SPELL_FREEZING_TRAP_R1,     ROLE_CC,                          0 },
        { "FrostTrap",          SPELL_FROST_TRAP,           ROLE_PEEL | ROLE_SETUP,           0 },
        { "SteadyShot",         SPELL_STEADY_SHOT_R1,       ROLE_SUSTAIN,                     0 },
        { "MultiShot",          SPELL_MULTI_SHOT_R1,        ROLE_SUSTAIN,                     0 },
        { "ViperSting",         SPELL_VIPER_STING,          ROLE_RESOURCE,                    0 },
        { "TranqShot",          SPELL_TRANQ_SHOT,           ROLE_DISPEL,                      0 },
        { "Disengage",          SPELL_DISENGAGE,            ROLE_MOBILITY | ROLE_SURVIVAL,    0 },
        { "Deterrence",         SPELL_DETERRENCE,           ROLE_SURVIVAL,                    0 },
        { "FeignDeath",         SPELL_FEIGN_DEATH,          ROLE_SURVIVAL,                    0 },
        { "MastersCall",        SPELL_MASTERS_CALL,         ROLE_ANSWER | ROLE_MOBILITY,      0 },
        { "EveryManForHimself", SPELL_EMFH,                 ROLE_SURVIVAL | ROLE_ANSWER,      SEM_ALLOW_WHILE_STUNNED },
        { "Readiness",          SPELL_READINESS,            ROLE_BURST | ROLE_RESOURCE,       0 },
        { "RapidFire",          SPELL_RAPID_FIRE,           ROLE_BURST,                       0 },
        { "WingClip",           SPELL_WING_CLIP,            ROLE_PEEL,                        0 },
        { "RaptorStrike",       SPELL_RAPTOR_STRIKE_R1,     ROLE_SUSTAIN,                     0 },
        { "ScorpidSting",       SPELL_SCORPID_STING,        ROLE_SETUP | ROLE_PEEL,           0 },
        { "AspectViper",        SPELL_ASPECT_VIPER,         ROLE_POSTURE | ROLE_RESOURCE,     0 },
        { "AspectHawk",         SPELL_ASPECT_HAWK_R1,       ROLE_POSTURE,                     0 },
        { "TrueshotAura",       SPELL_TRUESHOT_AURA,        ROLE_SETUP,                       0 },
        { "MendPet",            SPELL_MEND_PET_R1,          ROLE_SUSTAIN,                     0 },
        { "CallPet",            SPELL_CALL_PET,             ROLE_SETUP,                       0 },
        { "ScareBeast",         SPELL_SCARE_BEAST_R1,       ROLE_CC,                          0 },
    };

    Kit const KIT{ "hunter", HUNTER, HUNTER_DECLS };
}

// Called from RegisterAllKits() (kits/ArenaBotsKits.cpp) — the explicit
// registration chain that survives static-lib linking (finding A6).
void RegisterKitHunter()
{
    RegisterKit(CLASS_HUNTER, 0, KIT);
}

} // namespace Arenabots
