/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSPLANLINE_H
#define MOD_ARENABOTS_ARENABOTSPLANLINE_H

/*
 * GATE 5.5 — the plan-line: a short action sequence the decision engine
 * searches over (depth 2 in v1: act-now + one follow-up over ~3s; depth 3
 * compiled in for the rogue upgrade — the beam just stops at the config's
 * searchDepth). Every action kind is first-class and scored; none is a
 * fallback:
 *
 *   CAST — instant or cast-time.
 *   PREP — a cast whose value is entirely what it unlocks in a LATER slot
 *          (stance dance, Bloodrage). Worthless at depth 1 — this is WHY
 *          depth >= 2 is mandatory.
 *   HOLD — a deliberately empty GCD waiting on a NAMED clock. Per A21/A22
 *          the clock is REQUIRED — a HOLD with no clock is a magnet.
 *   MOVE — yield the slot to movement ("I only have time for X then I
 *          need to move" is the line [X, MOVE]).
 *
 * The terminal score is a CLOSED registry of eight terms in the shared
 * score-seconds currency, every future-facing one clock-scaled — the
 * A20/A21/A22 movement lessons applied to casting.
 */

#include "ObjectGuid.h"

#include <array>

namespace Arenabots
{

enum class ActKind : uint8
{
    CAST,
    PREP,
    HOLD,
    MOVE
};

// Named clocks a HOLD can wait on (the required field).
enum HoldClock : uint32
{
    HOLD_NONE = 0,
    HOLD_SPELL_READY,       // own button's cooldown/resource clock
    HOLD_ENEMY_CC_BREAK,    // fear-break window (the hold-Charge play)
    HOLD_DR_RESET
};

struct Action
{
    ActKind kind = ActKind::MOVE;
    uint32 spellId = 0;
    ObjectGuid target;
    float startSec = 0.0f;
    float durSec = 0.0f;
    uint32 holdClockTag = HOLD_NONE;
};

// The closed registry of terms (§B3 of the plan) — logged individually
// so every decision explains itself in PLAN lines.
//
// TERM BIRTH CHECKLIST (P4 opened the registry — every new term answers
// these at birth, or its ghost gets three drill cycles like B16's did):
//   1. B19 — future-slot decay applies (automatic at the beam level, but
//      confirm the term is inside the decayed gain, not bolted on after);
//   2. B21 — the term rides firstTerms, so a filler cast can't borrow it
//      from slot 2 (automatic for terms written in EvalAction);
//   3. B16 — if the term's value is deliverable now-or-later, the later
//      copy must be worth less (B19 usually covers it; anything with its
//      own clock needs the clock in the invalidation set);
//   4. A21 — if it rewards a future OPTION, scale by the imminence of
//      needing it, or empty corners become magnets.
struct TermBreakdown
{
    float selfSurvival = 0.0f;
    float killProgress = 0.0f;
    float ccDenial = 0.0f;
    float resourceCost = 0.0f;
    float interruptRisk = 0.0f;
    float positionDeficit = 0.0f;
    float incumbency = 0.0f;
    float holdPayoff = 0.0f;
    float manaWar = 0.0f;       // P4: burned enemy-healer mana (fraction x value)
    float utility = 0.0f;       // W5: buff/debuff family (heal-denial, snare, disarm, OOC setup)

    [[nodiscard]] float Total() const
    {
        return selfSurvival + killProgress + ccDenial + resourceCost
            + interruptRisk + positionDeficit + incumbency + holdPayoff + manaWar + utility;
    }

    void Add(TermBreakdown const& other)
    {
        selfSurvival += other.selfSurvival;
        killProgress += other.killProgress;
        ccDenial += other.ccDenial;
        resourceCost += other.resourceCost;
        interruptRisk += other.interruptRisk;
        positionDeficit += other.positionDeficit;
        incumbency += other.incumbency;
        holdPayoff += other.holdPayoff;
        manaWar += other.manaWar;
        utility += other.utility;
    }
};

struct PlanLine
{
    // B20: acts cap ≥ searchDepth busy slots + free off-GCD presses in
    // between — 4 covers the warrior's dance+rage+closer+strike frame.
    static constexpr uint8 MAX_DEPTH = 4;

    std::array<Action, MAX_DEPTH> acts{};
    uint8 len = 0;
    float score = 0.0f;
    TermBreakdown terms;
};

// ---- engine tuning: horizons, hinges and weights (score-seconds) ----

constexpr float PLAN_HORIZON_SEC = 3.0f;

// selfSurvival urgency hinge (A21: flat "healing good" is a magnet;
// A22: linear-everywhere freezes the gradient): full weight while
// TTD < URGENT, decaying to zero at RELAXED.
constexpr float SURVIVAL_URGENT_TTD_SEC = 10.0f;
constexpr float SURVIVAL_RELAXED_TTD_SEC = 30.0f;

// Finding B12: the survival term was purely REACTIVE (needed netDps > 0
// — already bleeding), so she never pre-shielded into three converging
// warriors and let Renew lapse until hurt. Sustain cast on a quiet HP
// bar earns creditable-fraction x this, scaled by contact imminence
// (the stay-window clock) — anticipation, hinged like everything else.
// B18 (run 8): 6.0 under-priced quiet-mode sustain — renew at 72% hp
// scored ~1.2 and lost to a standing MOVE line's incumbency tie-break for
// 7.3s. Creditable value is capped by the REAL deficit (plus absorb
// delta), so raising the weight cannot resurrect B5's full-health spam.
constexpr float ANTICIPATION_VALUE_SEC = 12.0f;
constexpr float ANTICIPATION_HORIZON_SEC = 5.0f;

// Finding B22 (run 11, pre-hot doctrine): safety empties a heal's
// COSTS, never its value. Hinging anticipation purely on contact
// imminence priced a 65% deficit at ZERO the moment her own scream
// bought 8s of quiet — renew starved for the last 29s of the fight, in
// exactly the free window a human healer uses to top off (kick risk,
// pushback and forfeited motion all gone). While a live enemy
// guarantees contact resumes, a real deficit is a standing liability:
// the imminence multiplier gets a floor. (Rare for a priest; a resto
// druid not pre-hotting for future damage is a death sentence.)
constexpr float ANTICIPATION_SAFE_FLOOR = 0.5f;

// Finding B11: melee pushback on hard casts — each contact hit adds
// ~0.5s (two count). A 1.5s heal under two warriors is a 2.5s plant;
// the deficit/interrupt windows must price the REAL plant.
constexpr float PUSHBACK_PER_HIT_SEC = 0.5f;
constexpr uint32 PUSHBACK_MAX_HITS = 2;
constexpr float PUSHBACK_CONTACT_YD = 3.0f;

// Finding B13: absorbed hits don't push back — while the shield
// soaks the incoming, the plant is the tooltip cast. Pushback scales by
// the UNCOVERED fraction of expected melee incoming during the plant;
// the incoming estimate is per-hitter, as a fraction of her max HP per
// second (level-agnostic; refine from observed damage if it diverges).
constexpr float MELEE_HITTER_FRAC_PER_SEC = 0.03f;

// B16: player melee reach is ~5y (core GetMeleeRange floor) — a foe inside
// this is a live hitter, and a CC that silences him pulls his modeled
// swings out of the incoming rate. (PUSHBACK_CONTACT_YD stays tighter on
// purpose: pushback needs him ON you, hitting needs him in reach.)
constexpr float MELEE_CONTACT_YD = 5.0f;

// killProgress: a whole kill is worth this many score-seconds, plus a
// gradient hinge as the focus' projected TTD crosses the burst horizon
// (A20: gradient, never a binary execute flag).
constexpr float KILL_VALUE_SEC = 10.0f;
constexpr float KILL_HINGE_TTD_SEC = 3.0f;

// Finding B3: a hostile teleport's closing value = chase-seconds erased
// (distance / victim run speed), capped — closers are how a melee makes
// kill progress, not their impact damage.
constexpr float CLOSER_VALUE_CAP_SEC = 4.0f;

// ccDenial: CC-seconds are priced by the victim's threat-imminence clock
// (fear the warrior 2s from contact >> one parked 40y off).
constexpr float CC_IMMINENCE_HORIZON_SEC = 5.0f;
constexpr float CC_IMMINENCE_FLOOR = 0.2f;

// P12: forcing-vs-landing. A CC landed while the victim's break (trinket /
// Fear Ward / WotF) is UP does not disable for its full duration — a bot
// presses the answer on the same tick. It is a FORCING cast: it baits a
// ~2-min cooldown so the NEXT CC lands, so it keeps a fraction of the
// landed value (never zero — a hard veto would deadlock, since the answer
// is forever "ready" if nothing ever spends it — the liveness rule). Once
// the answer is on cooldown the same CC prices at full LANDING value.
constexpr float ANSWER_READY_SEC = 1.0f;    // answer counts as up if it comes online within this
constexpr float FORCING_CC_FRAC = 0.35f;    // fraction of landed value a forced (baited) CC keeps

// R18.1: team-enabling value of a HARD stun/root on the KILL target. A held
// target = a free-damage window for the whole team (the contact clock goes
// to ~100% for every ally in reach). Priced per contact dealer (self +
// allies within reach of the held foe), per stun-second. THE primary tuning
// knob — set so a 4s Cheap Shot with a 2-3 dealer cleave out-values a bleed
// opener, i.e. the control rogue opens with control. Only HARD CC earns it:
// a breakable CC (Blind/fear/sap) enables no free damage (hitting it breaks
// it), which R14's mechanic set already distinguishes.
constexpr float KILL_ENABLE_PER_DEALER_SEC = 2.0f;
constexpr float CONTACT_MARGIN_YD = 1.0f;   // slack on an ally's reach to the held target
constexpr float CC_ALLY_IDLE_SEC = 0.5f;    // an ally CC'd longer than this can't capitalize

// R18 Part 2: the CHAIN SEAM. A hard stun landing while the kill target still
// has more than this much hard stun left is "stacking" — suppressed, so the
// stun chain (Cheap Shot -> Kidney) fires seamlessly at the seam instead of
// overlapping. ~1 GCD, so the follow-up queues just as the first stun ends.
constexpr float CHAIN_SEAM_SEC = 1.0f;

// R13.x: combo-point EFFICIENCY. The beam is depth-2/3, so it can only plan
// [one-builder > finisher] and never "build to 5 CP then finish" — a 1-CP
// Kidney's immediate value then beats a bare builder and she wastes a ~20s-
// cooldown stun on a ~1s duration. Scale a finisher's CC value by
// cp / FINISHER_EFFICIENT_CP so the greedy per-tick choice BUILDS combo
// points until high CP, then finishes at (near) full value. Non-finishers
// (Cheap Shot generates CP, it doesn't need them) are untouched.
constexpr float FINISHER_EFFICIENT_CP = 5.0f;

// R13.x (generation side): the STORED value of one combo point built on the
// kill target — the finisher-progress it unlocks. Without it the engine
// chose builders by raw damage (Sinister Strike over Sub's Hemorrhage),
// blind to Hemorrhage generating the SAME point for far less energy; now the
// point is credited and the resourceCost (energy) term breaks the tie toward
// the efficient generator. Tuning knob — kept below the per-CP finisher
// value so a built point is worth less than the finisher that cashes it in.
constexpr float CP_GEN_VALUE_SEC = 3.0f;

// resourceCost: spend x scarcity (hinged on the pool fraction left).
constexpr float RESOURCE_SCARCITY_WEIGHT = 2.0f;

// R16 (§6 pooling law): a builder/finisher that spends below the reserve
// needed for a ready Kick/Gouge is penalised by the reserve-breach
// fraction x this — a soft push (a high-value finisher still fires), not a
// veto. Default-pool doctrine: the reserve holds whenever the reactive
// button is off cooldown; the burst-window exception is R6's to model.
constexpr float RESERVE_BREACH_WEIGHT = 3.0f;

// P4 manaWar: a whole enemy mana bar burned is worth most of a kill —
// it IS the disc priest's 2v2 win condition (§4.5). Value only accrues
// against mana-users with pool left (powerBurnedFrac is 0 otherwise),
// so the term prices itself out vs warriors. Checklist: B19 ✓ (in the
// decayed gain), B21 ✓ (written in EvalAction → firstTerms), B16 ✓ (no
// own clock beyond the button's cooldown, already an unlock edge), A21
// n/a (no future-option component).
constexpr float MANA_WAR_VALUE_SEC = 8.0f;

// W5 — the buff/debuff value family (one term, `utility`, in shared
// score-seconds). Six effect classes had NO term and the B5 gate refused
// them; on the engine path MS priced its weapon damage but never its
// actual job (§1 "the MS bot"). Birth checklist: B19 ✓ (in the decayed
// gain), B21 ✓ (written in EvalAction → firstTerms), B16 ✓ (debuffs carry
// GetMaxDuration so the hostile-duration gate at line ~929 already stops
// [Hamstring>Hamstring]; self-buffs guard on HasAura), A21 n/a (present
// value, not a future option — except SETUP, which is OOC-only and one-
// shot per buff so it cannot become a standing magnet).
//   healDenial: reductionFrac x durationSec x this (heals denied on the
//     kill target — the -50% is the whole point of Mortal Strike/Aimed).
constexpr float HEAL_DENY_VALUE_SEC = 6.0f;
//   snare: snareFrac x min(durationSec, cap) x this, in chase-seconds
//     (the currency closers use — a snared target is reached sooner / a
//     snared chaser is escaped). Uncapped duration would overvalue a 15s
//     Frost Trap slow vs a kill.
constexpr float SNARE_VALUE_SEC = 3.0f;
constexpr float SNARE_DURATION_CAP_SEC = 6.0f;
//   disarm: durationSec x this — a melee's weapon is most of its output,
//     removed for the window (a partial CC on foe damage).
constexpr float DISARM_VALUE_SEC = 1.5f;
//   SETUP: a beneficial buff/posture not yet up, pressed OOC — beats a
//     bare MOVE (incumbency 0.3) so stealth/aspect/Fortitude actually get
//     cast in the holding area, then goes to zero once the aura stands
//     (HasAura guard) so it never spams or camps as a magnet.
constexpr float SETUP_VALUE_SEC = 0.6f;

// interruptRisk: armed-and-able kick vs our visible hard cast is priced
// as-if-fires (perfect info says he CAN; probability discounts belong to
// the difficulty layer). Wasted-cast + lockout-window fractions.
constexpr float INTERRUPT_WASTE_WEIGHT = 0.5f;
constexpr float INTERRUPT_LOCKOUT_WEIGHT = 0.5f;
constexpr float KICK_REACH_YD = 8.0f;

// positionDeficit / MOVE: what movement's currency pays and earns.
constexpr float MOVE_GAIN_WEIGHT = 0.5f;

// incumbency: previous tick's first action holds ties (A19b).
constexpr float INCUMBENT_LINE_BONUS_SEC = 0.3f;

// Finding B5: a CAST/PREP line must clear this much REAL term value
// (incumbency and kit prior zeroed) to be emitted — tie-breaks are not
// reasons, and a full-health heal's -0.005 of mana noise is not a plan.
constexpr float REAL_VALUE_EPS_SEC = 0.02f;

// Finding B7: kicking a cast in progress is control denial — priced as
// the lockout's action-denial plus the victim's wasted cast fraction.
// B20: the victim's cast is a snapshot CLOCK (castRemainSec) — a kick
// planned after the completion finds no cast and earns nothing.
constexpr float INTERRUPT_DENY_VALUE_SEC = 2.5f;

// holdPayoff: idling a GCD is not free — the clock's unlock must beat it.
constexpr float HOLD_IDLE_RATE = 0.1f;

// Mid-cast abort friction: the alternative must beat the incumbent
// completion by this much (score-seconds) before we eat the cancel.
constexpr float ABORT_FRICTION_SEC = 0.75f;

// Beam shape: exhaustive at depth 1, expand top B, keep best successor
// per parent, hard projection cap per search.
//
// W1 companion: raising MAX_SPECS to 32 without raising this budget
// would silently exhaust it inside the exhaustive depth-1 pass (32+
// cands) and the beam degrades to depth-1-only — un-fixing B2/B10/B16
// at a stroke. 160 covers depth 1 (~35) + 4 beam nodes x ~30 follow-up
// cands; measured cost was 30-130us/search at 15 projections, so the
// worst case stays well under a millisecond at the 50ms tick.
constexpr uint8 BEAM_WIDTH = 4;
constexpr uint8 MAX_PROJECTIONS = 160;

// Kit-order tie-break prior: earlier entries in the class priority table
// win exact ties (the migrated list's residual authority).
constexpr float KIT_ORDER_PRIOR_SEC = 0.01f;

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSPLANLINE_H
