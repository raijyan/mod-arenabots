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

// Proactive protective self-maintenance (SEM_MAINTAIN_PROTECTIVE): the value,
// in score-seconds, of KEEPING a self-buff up against a present threat (disc
// shield on CD, Renew rolling) — insurance the anticipation branch above
// under-prices for a safe healer, so idle offensive filler out-competed it and
// she never re-shielded. Credited to the `utility` term (W5's self-buff family)
// so it survives an aggressive objective's survival down-weighting — an
// aggressive disc still keeps her shield up. Only while the buff is DOWN, so it
// refreshes on CD, never spams. Tune against the drill.
constexpr float MAINTAIN_PROTECTIVE_VALUE_SEC = 9.0f;

// Sustained OFFENSIVE self-buff maintenance (Mike's SnD law). A combo-point
// self-buff that boosts attack speed (rogue Slice and Dice) is the DEFAULT
// state's top combo-point spend: ~full-fight uptime of +40% white damage
// dwarfs one Eviscerate a healer just heals off, so the instant the burst
// window closes and she holds any point, maintaining it must outrank the
// damage finisher. Detected generically (a combo-point self-buff), never by
// spell id. This value clears builders/MOVE; the strict "> Eviscerate" order
// is enforced by crushing the damage finisher while the buff is due. Only
// while DOWN + in the DEFAULT state (not stealth/burst/pool, target not near
// dead, >=1 CP) — suppressed in every special window per the law.
constexpr float SUSTAINED_BUFF_VALUE_SEC = 11.0f;
// Rule 5 of the law: don't spend the point on the buff when the enemy is
// nearly dead — just kill. Fraction of max hp below which maintenance is off.
// Tuned down from 0.20 (Mike): at 20% a healer is still many globals + heals
// away, and the sustained white damage is exactly what grinds it down there —
// reserve "just kill" for genuinely lethal range.
constexpr float SUSTAINED_BUFF_KILL_SUPPRESS_FRAC = 0.15f;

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

// B4a — break-in-the-lockout forcing (docs/ttk-mitigation-and-control §B4a).
// A shield the target CANNOT refresh (Weakened Soul running) is not a wall to
// idle against: burning it down inside the lockout opens the exposed window
// where real HP falls with no re-bubble. Credit the shield-chip (absorb soaked)
// at this multiple ON TOP of its base eHP progress while the lockout runs, so a
// rogue commits to the break instead of parking at energy cap reading the
// mitigated killProgress as ~0 (drill fight-4-1784473043: 188 ticks at 100
// energy, 13.9s of lockout unused, the bubble never broken).
constexpr float SHIELD_BREAK_FORCE_MULT = 8.0f;
constexpr float KILL_HINGE_TTD_SEC = 3.0f;

// Lock-then-burst (Mike): damage on a HEALER who can still heal is transient —
// it gets topped back up. So burst on a FREE healer is worth only this
// fraction of its face value, which is what lets a Cheap Shot open over an
// Ambush that would just be healed off. The discount LIFTS (full value) when
// the hit is LETHAL (dead men don't heal) or the healer is hard-LOCKED
// (stunned, can't cast) — so a killing Ambush, or any burst landing during the
// stun, still counts full. Non-healers are never discounted. It emergently
// gives the "Cheap Shot > Ambush unless it kills or the stun is DR'd" rule:
// DR shrinks the stun's ccDenial on its own, and lethal/locked lift the
// discount. Tune by drill. A stun shorter than this reads as "not a lock".
constexpr float HEAL_TRANSIENT_STICK = 0.35f;
constexpr float CC_LOCK_MIN_SEC = 0.5f;

// Chain discipline (Mike: CS -> build -> KS -> burst): while the focus is hard-
// stun-LOCKED and a stun finisher (Kidney) is off cooldown, CP must be HELD to
// extend the lock, not dumped on a DAMAGE finisher (Eviscerate) into a still-
// defended target. So a non-lethal damage finisher mid-chain has its value
// crushed to this — builders win, CP climbs to 5, Kidney lands full at the
// seam; once Kidney is spent (stun finisher no longer ready) the burst phase
// opens and Eviscerate is free again. Lethal finishers are never held (kill).
constexpr float FINISHER_HOLD_MULT = 0.1f;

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

// Generic CC seam timing & control finisher evaluation
constexpr float CHAIN_SEAM_SEC = 0.05f;
constexpr float SECONDARY_RESOURCE_MAX_EFFICIENCY = 5.0f;
constexpr float FINISHER_EFFICIENT_CP = SECONDARY_RESOURCE_MAX_EFFICIENCY;
constexpr uint8 SECONDARY_RESOURCE_FLOOR = 5;
constexpr uint8 FINISHER_CP_FLOOR = SECONDARY_RESOURCE_FLOOR;
constexpr float SECONDARY_RESOURCE_BELOW_FLOOR_MULT = 0.1f;
constexpr float FINISHER_BELOW_FLOOR_MULT = SECONDARY_RESOURCE_BELOW_FLOOR_MULT;
constexpr float HEAL_INTERRUPT_HP_FRAC = 0.35f;
constexpr float RESOURCE_GEN_VALUE_SEC = 3.0f;
constexpr float CP_GEN_VALUE_SEC = RESOURCE_GEN_VALUE_SEC;

// resourceCost: spend x scarcity (hinged on the pool fraction left).
constexpr float RESOURCE_SCARCITY_WEIGHT = 2.0f;

// R16 (§6 pooling law): a builder/finisher that spends below the reserve
// needed for a ready Kick/Gouge is penalised by the reserve-breach
// fraction x this — a soft push (a high-value finisher still fires), not a
// veto. Default-pool doctrine: the reserve holds whenever the reactive
// button is off cooldown; the burst-window exception is R6's to model.
constexpr float RESERVE_BREACH_WEIGHT = 6.0f;   // per full-reserve breach (soft push, never paralyze energy flow)

// Energy-overcap opportunity cost (Mike's rule): a regenerating energy pool
// sitting at cap wastes every regen tick — that is DPS the bot will never get
// back, so idling at 100 energy is an opportunity LOSS the algo must punish,
// not a free "pool". Any action of duration `dur` regens ENERGY_REGEN_PER_SEC
// x dur; whatever exceeds the headroom (max - current) is wasted and priced
// at ENERGY_OVERCAP_VALUE_SEC per point (~a builder's kill value per energy:
// Hemo ~10 kill-sec / 30 energy ≈ 0.33). A spend opens headroom so it soaks
// the regen (implicitly rewarded); MOVE/HOLD at cap eats the full penalty,
// which only changes the argmax when a spend is actually available (out of
// range, Hemo isn't enumerated, so a necessary chase still wins). Legit
// pooling for a timed follow-up is the finisher-efficiency / reserve terms'
// job — this only bites the pure wasted-regen case. ENERGY only (rage decays
// by its own rules, mana pooling is normal); haste-scaled regen is accepted
// drift inside the horizon.
constexpr float ENERGY_REGEN_PER_SEC = 10.0f;
constexpr float ENERGY_OVERCAP_VALUE_SEC = 0.33f;

// (A) POOLING-UNDER-LOCK proxy (Mike's energy opportunity-cost point): while
// the kill target is stun-locked, energy spent on a builder ABOVE the cheapest-
// per-CP builder is burst fuel thrown away (Backstab 60e vs Hemorrhage 30e — the
// extra 30 is most of an Ambush you're a couple globals from wanting). Charge
// the excess energy at this rate. Sized to clear Backstab's raw-damage edge in
// the stunlock (drill: [Backstab>KS]=37.95 vs [Hemo>KS]=26.15, a ~12 gap over
// 30 excess energy → >0.4/pt to flip; 0.6 flips it with margin). Only fires
// WHILE LOCKED, so it never touches the normal-situation Backstab preference.
// This is the throwaway proxy for the real burst shadow-price (option B).
// Retuned: at 0.6 the drill still picked Backstab ([Backstab>KS]=30.87 vs
// [Hemo>KS]=22.67) — the res penalty is weighted down in the final argmax, so
// the raw excess needs a bigger multiplier to actually clear Backstab's raw-
// damage edge. 1.5 puts Backstab well under Hemo in the lock.
constexpr float POOL_BUILDER_ENERGY_VALUE = 1.5f;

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

// SAP-THE-SHIELD (Mike v1). The OOC opener anti-shield play against a priest
// that pre-shields and won't refresh until it expires. Feeding the opener into
// a full ~1.5k PW:Shield throws the burst away; instead Sap the shielded target
// so the absorb rides its OWN clock down while it is incap-locked, then open
// NAKED the instant it is gone. Only worth Sapping once the shield is short
// enough for a Sap (chain) to outlast it: SAP_SHIELD_STRIP_MAX_SEC remaining.
// (v1 is duration-strip only; the Weakened-Soul / brute-force branches come
// later.) Twin half = the ROLE_OPENER "don't open into a shield" veto.
constexpr float SAP_SHIELD_STRIP_MAX_SEC   = 12.0f;
constexpr float SAP_SHIELD_STRIP_VALUE_SEC = 14.0f;

// POOL-THE-OPEN (Mike): the stun opener (Cheap Shot) is a pure stun, NOT
// Damage-classed, so the R14 breakable-CC embargo does not gate it — it fires
// the instant it is valued. But while the target sits under OUR breakable CC
// (Sap) she is stealthed and SAFE: the energy she has not yet regenerated is
// free burst fuel for the Dance window. Drills fight-4-1784581058 / fight-5-
// 1784583192: she opened Cheap Shot at 88 energy with ~2s of Sap still on the
// clock and CLIPPED an Ambush out of the Dance burst — the regression since
// shield-stripping began (the double-Sap spends her below 100 and she used to
// open before regenerating back). So VETO the opener (a hard gate, like the
// embargo — a soft resourceCost penalty is weighted down too far to flip Cheap
// Shot's control value) while (a) the Sap has more than the safety tail left AND
// (b) energy is below the target; either clause releasing makes her open — at
// full energy, or at the Sap tail before the priest wakes. Energy on THIS core
// is SMOOTH (Player.cpp:1891 regens ~10/s every cycle; the 2s counter gates only
// rage/health, never energy — the client only DISPLAYS ticks), so "pool to cap"
// is the whole story: no discrete +20 chunk to preempt server-side.
constexpr float OPENER_POOL_TAIL_SEC       = 1.0f;    // open with >= this much Sap left (Cheap Shot is instant)
constexpr float OPENER_POOL_TARGET_ENERGY  = 100.0f;  // pool to full before opening under our own Sap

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

// Denying a HEAL is not the same as denying a Mind Blast: against a healer a
// kicked heal denies sustain and burns mana — the heart of the matchup. A flat
// 2.5 lost to a filler Hemo every time, so heals went un-kicked (she Hemo'd
// into Greater Heals instead of stopping them). This lifts a heal-cast
// interrupt above raw pressure so Kick wins the slot and its cooldown starts
// rolling — Mike's "the cheapest interrupt is always kick, get the cooldown
// going straight away".
constexpr float INTERRUPT_HEAL_VALUE_SEC = 12.0f;

// Kick poker (Mike's doctrine). A hard cast is a bluff game: kicking EARLY lets
// the caster JUKE — cancel the cast to bait the kick, then free-cast into the
// wasted lockout. So the kick is held until the bar is nearly done; a late
// commit can't be baited (no bar left to fake into) and an instant kick still
// lands. A CHANNEL has no bluff — it deals its effect in ticks from t=0, so
// every held tick is value already lost — kick it on sight. The offensive
// interrupt value ramps in remaining-seconds: ~KICK_EARLY_FRAC with a full bar
// (hold, juke-safe) up to full at/under KICK_COMMIT_SEC (commit — the latest
// moment an instant kick still connects). The per-tick re-decide walks the bar
// down and fires the kick when its rising value finally wins.
constexpr float KICK_POKER_HOLD_SEC = 0.7f;   // >= this remaining: early, hold
constexpr float KICK_COMMIT_SEC     = 0.35f;  // <= this remaining: commit, full value
constexpr float KICK_EARLY_FRAC     = 0.2f;   // held-early value fraction

// holdPayoff: idling a GCD is not free — the clock's unlock must beat it.
constexpr float HOLD_IDLE_RATE = 0.1f;

// POOL-FOR-FINISHER (Mike's doctrine: "during the stun, the follow-up stun is
// super important to pool for and maximise length"). At cap CP with the stun-
// finisher off cooldown and the focus hard-stun-locked, waiting to land a full
// KS at the seam is the TOP play — not an idle to penalise. This positive HOLD
// value makes pooling dominate the small crushed alternatives (a capped
// Backstab/Hemo, an early Eviscerate) that kept beating a zero idle and burned
// the energy the seam KS needs. Sized above those residuals (~6-7 in drills) so
// pooling wins cleanly; self-terminates at the seam (focus ccSec drops below
// CHAIN_SEAM_SEC, the pool state ends, the KS fires). Tunable.
constexpr float POOL_FINISHER_VALUE_SEC = 12.0f;

// VETO a capped-CP builder during a stun-lock. At 5 CP a builder makes no combo
// point — its only use to the beam is a GCD to burn out the last of the stun so
// a follow-up Eviscerate evaluates post-lock at full (un-crushed) value: a
// wasted 5-CP Backstab at cc=0.2 that delayed the seam KS 0.65s (drill
// fight-2-...35471, [Backstab>Eviscerate]=41.2 beat the +12 pool). Sized to
// sink any such line well below the pool value so holding for the seam KS wins.
constexpr float CAPPED_BUILDER_VETO_SEC = 60.0f;

// BURST ENABLER (Mike): the flip to burst is the enemy locked down by the full
// KS -> press Shadow Dance to open the burst (Ambush from behind the stunned
// target). A ROLE_BURST posture does no damage itself; its worth is the burst
// window it unlocks, so it needs an explicit value or the greedy tick never
// presses a zero-damage form. Sized to win the first GCD of the burst (above a
// single Ambush/Eviscerate) so Dance goes down FIRST, then the dump follows.
// Only credited while the focus is hard-locked AND we are in burst phase, so
// she can't Dance in the pool phase or on a free target. Tunable.
constexpr float BURST_ENABLER_VALUE_SEC = 30.0f;

// A PREP whose OWN first-slot value clears this emits STANDALONE — no served
// follow-up required (B2/B20). Shadow Dance grants FORM_SHADOW_DANCE while the
// stealth openers it unlocks (Ambush/CS/Garrote) gate on HasStealthAura, not a
// matching stance mask, so no derived Dance->Ambush enable edge exists and every
// [Dance>filler] line is unemittable — she scored Dance at 86+ and structurally
// could not press it. When the burst-enabler value is live (enemy locked, burst
// phase) Dance is worth pressing on its own; next tick she's in Dance and Ambush
// enumerates organically. Set well above incumbency/kit-order noise (~2) and
// below the 30 burst-enabler, so a value-less PREP (Bloodrage) still needs B2's
// served cast and can't burn a cooldown for a prior.
constexpr float SUBSTANTIAL_PREP_VALUE_SEC = 8.0f;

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
