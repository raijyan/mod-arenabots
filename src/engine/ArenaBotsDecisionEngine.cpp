/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsDecisionEngine.h"

#include "ArenaBotsAbilityBook.h"
#include "ArenaBotsFightLog.h"
#include "ArenaBotsKit.h"
#include "ArenaBotsPerception.h"
#include "ArenaBotsScoreUnits.h"
#include "ArenaBotsWorldSnapshot.h"
#include "CharmInfo.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "Spell.h"
#include "SpellAuraDefines.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringFormat.h"
#include "Timer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <unordered_set>
#include <vector>

namespace Arenabots
{

namespace
{
// Snapshot-land range slack standing in for the live combat-reach mirror
// (the true EffectiveMin/MaxRange runs on Units; projected positions get
// the typical player reach sum).
constexpr float SNAP_REACH_YD = 2.5f;

// Engine-side latency margin inside a PBAoE radius (the kit policy's
// "target a little inside it" — chasers move during the order's flight).
constexpr float PBAOE_MARGIN_YD = 1.0f;

// A slot opens "about now" within this much clock.
constexpr float SLOT_SLACK_SEC = 0.25f;

// Full-search triggers (two-speed). The invalidation set doubles as the
// abort-trigger set: a score collapse IS one of these events firing.
constexpr uint32 DECIDE_EDGE_MS = 200;
constexpr float HP_SHOCK_FRAC = 0.15f;
constexpr uint32 STANDING_MAX_AGE_MS = 2000;
// A spell the oracle refused at emission is greyed this long — short
// enough that a real unlock isn't missed, long enough that the next
// searches pick the next-best line instead of re-emitting the refusal.
constexpr uint32 ORACLE_REFUSAL_BACKOFF_MS = 1000;
// W10-lite: a pressed on-next-swing rider is "on cooldown" for roughly a
// swing period in the planner's model (real swing clock = W10 proper).
constexpr float SWING_RIDER_STUB_SEC = 2.0f;

// 3.3.5 school-lockout kicks; per-spell refinement on demand.
constexpr float KICK_LOCKOUT_SEC = 4.0f;

std::unordered_set<ObjectGuid>& ExplainRequests()
{
    static std::unordered_set<ObjectGuid> requests;
    return requests;
}

int64 NowUs()
{
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Directive-as-weights: the term vector is the ONLY thing an objective
// changes — never the search (§B3; the future team layer plugs in here).
struct TermWeights
{
    float surv = 1.0f;
    float kill = 1.0f;
    float cc = 1.0f;
    float res = 1.0f;
    float irisk = 1.0f;
    float pos = 1.0f;
    float inc = 1.0f;
    float hold = 1.0f;
    float mana = 1.0f;      // P4: the mana-war term's directive dial
    float util = 1.0f;      // W5: buff/debuff family dial
};

TermWeights WeightsFor(Objective objective)
{
    TermWeights w;
    switch (objective)
    {
        case Objective::KILL:
            w.kill = 2.0f;
            break;
        case Objective::PEEL:
            w.cc = 2.0f;
            break;
        case Objective::ESCAPE:
            w.surv = 2.5f;
            break;
        case Objective::HIDE:
            w.surv = 2.0f;
            w.cc = 1.5f;
            break;
        default:
            break;
    }
    return w;
}

// The passive↔aggressive re-weight (design note Part 2). `a` in [-1,+1] biases
// the CLOSED registry: aggressive ↑ kill / ccDenial-forcing / utility-pressure,
// ↓ survival and resource-reserve (so cooldowns get spent); passive inverts it.
// BOUNDED ENVELOPE, survival scaled but NEVER zeroed — an aggressive bot commits,
// it does not suicide (P12's liveness discipline: forcing terms are discounted,
// never vetoed). Objective sets the base intent (WeightsFor); aggression
// modulates it, so the two compose multiplicatively.
constexpr float AGGR_KILL_GAIN = 0.5f;   // a=+1 → kill weight ×1.5
constexpr float AGGR_CC_GAIN   = 0.5f;   // a=+1 → ccDenial/forcing weight ×1.5
constexpr float AGGR_UTIL_GAIN = 0.4f;   // a=+1 → utility/pressure weight ×1.4
constexpr float AGGR_SURV_GIVE = 0.5f;   // a=+1 → survival weight ×0.5 (floored by the clamp, never 0)
constexpr float AGGR_RES_GIVE  = 0.5f;   // a=+1 → resource/reserve cost weight ×0.5 → commit

void ApplyAggression(TermWeights& w, float a)
{
    a = std::clamp(a, -1.0f, 1.0f);
    if (a == 0.0f)
        return;                             // exact identity — neutral bots don't drift
    w.kill *= 1.0f + a * AGGR_KILL_GAIN;
    w.cc   *= 1.0f + a * AGGR_CC_GAIN;
    w.util *= 1.0f + a * AGGR_UTIL_GAIN;
    w.surv *= 1.0f - a * AGGR_SURV_GIVE;    // a∈[-1,1] ⇒ ×[0.5, 1.5]; bounded, never zeroed
    w.res  *= 1.0f - a * AGGR_RES_GIVE;     // lower cost weight ⇒ discount spend + reserve breach (line ~1038)
}

float Weighted(TermBreakdown const& t, TermWeights const& w)
{
    return t.selfSurvival * w.surv + t.killProgress * w.kill + t.ccDenial * w.cc
        + t.resourceCost * w.res + t.interruptRisk * w.irisk + t.positionDeficit * w.pos
        + t.incumbency * w.inc + t.holdPayoff * w.hold + t.manaWar * w.mana + t.utility * w.util;
}

// A21/A22 for casting: healing is urgent below the horizon, near-worthless
// when safe — and the hinge keeps a gradient everywhere.
float SurvivalUrgency(float ttdSec)
{
    if (ttdSec <= SURVIVAL_URGENT_TTD_SEC)
        return 1.0f;
    return std::clamp((SURVIVAL_RELAXED_TTD_SEC - ttdSec)
        / (SURVIVAL_RELAXED_TTD_SEC - SURVIVAL_URGENT_TTD_SEC), 0.0f, 1.0f);
}

float ThreatImminence(WorldSnapshot::Foe const& foe)
{
    // H2: a ranged foe with sight starts hurting at his reach, not at 0y —
    // the run-16 finding (a 35y hunter priced as harmless air). Melee foes
    // keep the original arithmetic exactly.
    float dist = foe.distToSelf;
    if (foe.reachYd > MELEE_CONTACT_YD && foe.losToSelf)
        dist = std::max(0.0f, dist - foe.reachYd);
    float const contactSec = dist / std::max(foe.runSpeed, 0.1f) + foe.ccSec;
    return std::clamp(1.0f - contactSec / CC_IMMINENCE_HORIZON_SEC, CC_IMMINENCE_FLOOR, 1.0f);
}

AbilitySpec const* SpecByResolved(AbilityBook const& book, uint32 spellId)
{
    for (AbilitySpec const& spec : book.Specs())
        if (spec.spellId == spellId)
            return &spec;
    return nullptr;
}

// Is the foe mid-cast on a HEAL? Lifts the Kidney CP floor — a stun that stops
// a heal is worth spending at any CP (the interrupt, not the stun length, is
// the value). Reads the perceived cast spell (foe.castSpellId) and checks for
// a heal effect, direct or periodic.
bool FoeCastingHeal(WorldSnapshot::Foe const& foe)
{
    if (!foe.CastingNow() || !foe.castSpellId)
        return false;
    SpellInfo const* info = sSpellMgr->GetSpellInfo(foe.castSpellId);
    if (!info)
        return false;
    for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
    {
        SpellEffectInfo const& e = info->Effects[i];
        if (e.Effect == SPELL_EFFECT_HEAL || e.Effect == SPELL_EFFECT_HEAL_PCT
            || e.Effect == SPELL_EFFECT_HEAL_MAX_HEALTH
            || (e.Effect == SPELL_EFFECT_APPLY_AURA && e.ApplyAuraName == SPELL_AURA_PERIODIC_HEAL))
            return true;
    }
    return false;
}

bool IsStationaryCast(AbilitySpec const& spec, Player* bot, float& castSecOut)
{
    castSecOut = float(spec.info->CalcCastTime(bot)) / 1000.0f;
    return castSecOut > 0.0f && !spec.usableMoving;
}

// Cheap-tick bid upkeep: while a stationary cast order stands, movement
// must keep seeing the bid (it re-plans every tick even when we don't).
void KeepBidAlive(AbilityBook const& book, Player* bot, CastOrder const& order, CastBid& bid,
    float lastValueSec)
{
    if (!order.active)
        return;
    AbilitySpec const* spec = SpecByResolved(book, order.spellId);
    if (!spec)
        return;
    float castSec = 0.0f;
    if (!IsStationaryCast(*spec, bot, castSec))
        return;
    bid.active = true;
    bid.holdSec = castSec + CAST_SAFETY_MARGIN_SEC;
    bid.valueSec = std::max(lastValueSec, 0.05f);
    bid.spellId = order.spellId;
}

struct Cand
{
    ActKind kind = ActKind::MOVE;
    AbilitySpec const* spec = nullptr;
    uint32 specIdx = 0;
    ObjectGuid target;
    int8 foeIdx = -1;           // >= 0: snapshot foe; -1: self/ally
    int8 allyIdx = -1;          // W9/P2: >= 0: snapshot ally target
    float waitSec = 0.0f;       // HOLD
    uint32 holdTag = HOLD_NONE;
};

struct Node
{
    PlanLine line;
    WorldSnapshot snap;         // state AFTER the line so far
    float weighted = 0.0f;
    bool closed = false;        // no worthwhile follow-up found — stop expanding
    TermBreakdown firstTerms;   // B21: slot 1's OWN terms — the emission gate's evidence
};

// B20 (factor 1): search depth counts TIME SLOTS, not presses. An off-GCD
// button (stance swap, Charge — durSec ~0) is a free press inside the
// same action frame; only busy slots (a GCD or a cast) spend depth.
uint8 BusySlots(PlanLine const& line)
{
    uint8 busy = 0;
    for (uint8 i = 0; i < line.len; ++i)
        if (line.acts[i].durSec > 0.05f)
            ++busy;
    return busy;
}

int8 FocusFoeIdx(WorldSnapshot const& snap, ObjectGuid focus)
{
    int8 nearest = -1;
    float nearestDist = 1e9f;
    for (uint8 i = 0; i < snap.foeCount; ++i)
    {
        if (!snap.foes[i].alive)
            continue;
        if (snap.foes[i].guid == focus)
            return int8(i);
        if (snap.foes[i].distToSelf < nearestDist)
        {
            nearestDist = snap.foes[i].distToSelf;
            nearest = int8(i);
        }
    }
    return nearest;
}

uint32 PbaoeVictimCount(WorldSnapshot const& snap, AbilitySpec const& spec)
{
    uint32 victims = 0;
    for (uint8 i = 0; i < snap.foeCount; ++i)
        if (snap.foes[i].alive && snap.foes[i].losToSelf
            && snap.foes[i].distToSelf <= spec.aoeRadiusYd - PBAOE_MARGIN_YD)
            ++victims;
    return victims;
}

// Candidate enumeration ON A SNAPSHOT — slot-2 runs on the advanced state,
// which is how PREP earns its keep (the stance/rage the slot-1 cast set up
// is simply true there).
void EnumerateCands(WorldSnapshot const& snap, AbilityBook const& book, Player* bot,
    BotState const& state, bool firstSlot, std::vector<Cand>& out)
{
    out.clear();
    out.push_back(Cand{});      // MOVE is always on the menu

    std::span<AbilitySpec const> const specs = book.Specs();
    for (uint32 i = 0; i < specs.size() && i < WorldSnapshot::MAX_SPECS; ++i)
    {
        AbilitySpec const& spec = specs[i];

        // Control gate vs the snapshot's own clock (per ALLOW_WHILE_*).
        if (snap.selfCcSec > 0.05f
            && !(spec.allowWhileStunned || spec.allowWhileFeared || spec.allowWhileConfused))
            continue;
        if (!StanceAllows(spec, snap.selfStanceMask))
            continue;
        // W6: the spell needs a weapon/shield class the bot has not
        // equipped (Shield Wall/Block on a 2H arms warrior). The core's
        // own authority — without it these enumerated, W5's SETUP made
        // them win whenever the warrior dropped combat, and they spammed
        // the oracle (run: 482 EQUIPPED_ITEM_CLASS misses, Shield Wall and
        // Shield Block ping-ponging past the single-slot refusal backoff).
        if (!bot->HasItemFitToSpellRequirements(spec.info))
            continue;
        // Don't re-PREP a posture already standing (it burns the GCD for
        // literally nothing — observed live, finding B2).
        if (spec.grantsStanceMask && (spec.grantsStanceMask & snap.selfStanceMask))
            continue;
        // W4: Juggernaut's IGNORE_AURASTATE misc-1 makes Charge a legal
        // in-combat closer — the §9 doctrine the derived attr alone hid.
        if (spec.requiresOutOfCombat && bot->IsInCombat()
            && !HasIgnoreAuraState(bot, spec.info, 1))
            continue;
        // Live cost (talent- and proc-aware), not the cached book value: a
        // free-proc'd cast is affordable at 0 energy, and the real cost gates
        // exactly as the server would refuse it.
        if (snap.specPowerCost[i] > 0 && spec.powerType == Powers(bot->getPowerType())
            && snap.specPowerCost[i] > snap.selfPower)
            continue;

        // W10-lite (run 14: Heroic Strike pressed 418 times in 43s): a
        // swing-rider already sitting on the melee slot is armed — a
        // re-press is a zero-value duplicate, and [HS>HS] lines were
        // crediting two swings of damage for one swing. The real swing
        // clock is W10; the in-line duplicate is stopped by the pseudo-
        // clock EvalAction stamps after a rider press.
        if (spec.onNextSwing && bot->GetCurrentSpell(CURRENT_MELEE_SPELL))
            continue;

        // SnD law: a combo-point self-buff (Slice and Dice) is enumerable ONLY
        // when maintenance is DUE. maintainSustainedDue encodes the WHOLE law —
        // buff DOWN, >=1 CP on the focus, and NOT stealth / burst / pool /
        // near-kill — so this one gate is rules 1-5 at once. Without it the
        // buff's residual selfBuff value dumped the Premed CP in the stealth
        // opener (drill fight-4-...69579 t=141: SnD at score 0.80 while
        // stealthed, wrecking the Cheap Shot open). A hostile CP finisher
        // (Eviscerate/Kidney) is unaffected — its own marched-pool veto is in
        // the hostile block below.
        if (spec.needsComboPoints && spec.selfBuff && !snap.maintainSustainedDue)
            continue;

        // Aura gates (Weakened Soul on PW:Shield, standing Renew) ride the
        // snapshot's HARD clock — set at build from the live auras, run
        // down by Advance. Run 7: as binary filters they
        // erased the candidates entirely, so the planner sat on
        // [MOVE>MOVE] unable to say "renew unlocks in 2.6s". The soft
        // clock (cd/GCD) tolerates emission slack — the server queues a
        // slightly-early cast; the hard clock does not (the core bounces
        // an aura-gated cast outright, so fire only on a confirmed-open
        // tick). Hostile targets' aura gates stay the oracle's job at
        // emission (their Unit isn't resolved here).
        float const readySec = snap.specReadySec[i];
        float const gateSec = snap.specGateSec[i];
        // Gate slack = one tick: the order arms slightly early and the
        // executor's pump (the queue) fires it the millisecond the
        // aura actually drops — the oracle tolerates the early window.
        bool const now = readySec <= SLOT_SLACK_SEC && gateSec <= 0.06f;
        float const waitSec = std::max(readySec, gateSec);
        bool const soon = waitSec + snap.nowSec <= PLAN_HORIZON_SEC;

        Cand cand;
        cand.spec = &spec;
        cand.specIdx = i;

        if (spec.hostile && !spec.selfAnchoredAoE)
        {
            int8 const foeIdx = FocusFoeIdx(snap, state.directive.focus);
            if (foeIdx < 0)
                continue;
            WorldSnapshot::Foe const& foe = snap.foes[foeIdx];

            // SAP-THE-SHIELD (Mike v1): while OOC (the opener phase) and the
            // focus still has absorb up, the ONLY legal hostile action is SAP —
            // a no-damage, stealth-KEEPING stall. Everything else breaks stealth
            // AND feeds ~1.5k of PW:Shield: the ROLE_OPENER pair, the stealth-
            // breaking builders (Backstab/Hemorrhage), and Cheap Shot itself —
            // which is a STUN with no Damage kind, so a HasKind(Damage) veto let
            // it straight through (drill fight-4-...76079 t=174: Cheap Shot into
            // a 1360-absorb / 27s shield). So veto EVERY hostile spec except the
            // Sap (the hostile CC tagged ROLE_SETUP). She holds/approaches until
            // the shield is <=12s (Sap value in EvalAction) or expires, then
            // opens NAKED. Lifts in combat — the in-combat shield-break under
            // Weakened Soul takes over. (Premeditation is self-cast, so it never
            // enters this hostile block and stays available while she waits.)
            bool const isSapStall = spec.HasKind(EffectKind::CC) && spec.HasRole(ROLE_SETUP);
            if (!bot->IsInCombat() && foe.shieldExpirySec > 0.0f && !isSapStall)
                continue;

            float const minR = spec.minRangeYd > 0.0f ? spec.minRangeYd + SNAP_REACH_YD : 0.0f;
            float const maxR = spec.maxRangeYd > 0.0f ? spec.maxRangeYd + SNAP_REACH_YD
                : KICK_REACH_YD;    // melee-range spells
            if (foe.distToSelf < minR || foe.distToSelf > maxR || !foe.losToSelf)
                continue;

            // Finding B7: an interrupt on a target that isn't casting
            // does literally nothing — never spend the kick cooldown on
            // it. B20: the cast is a clock, so a slot planned after the
            // completion correctly finds no cast to kick.
            if (spec.HasKind(EffectKind::Interrupt) && !foe.CastingNow())
                continue;

            // R3.1 — positional arc veto (mirrors CheckT2 / the core's own
            // gate). A behind-required builder (Backstab/Ambush) while the bot
            // is in the foe's front, or a facing-required one (Gouge) while
            // behind it, is bounced by the oracle at emission
            // (SPELL_FAILED_NOT_BEHIND/NOT_INFRONT). Left enumerable, it wins
            // the plan and dies at CheckCast, burning the whole tick (drill
            // fight-4-1784451837: Backstab planned+refused 14x standing
            // frontal, the real builder Sinister Strike runner-up each time).
            // Vetoing it here drops the plan to the castable builder instead.
            // The rear-arc MOVE that would make it legal is R2 (movement).
            if (spec.reqBehindTarget && foe.selfInArc)
                continue;
            if (spec.reqTargetFacing && !foe.selfInArc)
                continue;

            // Run 15 (101 Overpower refusals riding the backoff): the
            // combo requirement is perfect-info readable — a dodge
            // grants combo points on the victim; TfB-class procs lift
            // it through the same IGNORE_AURASTATE path the core uses.
            // R13: read the MARCHED pool (snapshot), not live CP — a
            // follow-up finisher sees the point its slot-1 builder awarded,
            // so [Backstab>Eviscerate] is finally plannable.
            if (spec.needsComboPoints && foe.comboPoints == 0
                && !HasIgnoreAuraState(bot, spec.info, -1))
                continue;

            // R14 — the breakable-CC damage EMBARGO (runs 21/22:
            // [Blind>Backstab] planned as one line — 10s of CC bought
            // and cashed for one builder). Damage never lands on a foe
            // whose running CC breaks on damage while the clock has
            // value left; deliberately calling the break is the R6
            // scheduler's future call, the DEFAULT is the embargo.
            // Mechanics-typed, not ccd-blanket: a Kidney-stunned target
            // is the WINDOW, not an embargo.
            if (spec.hostile && spec.HasKind(EffectKind::Damage)
                && foe.ccBreakable && foe.ccSec > 0.25f)
                continue;

            // POOL-THE-OPEN (Mike): the stun opener (Cheap Shot) is a stun, not
            // Damage, so the embargo above lets it through — and nothing else
            // holds it, so she opened Cheap Shot at 88 energy with ~2s of Sap
            // left and clipped an Ambush out of the Dance burst (fight-5-
            // 1784583192; the regression since shield-stripping began — the
            // double-Sap spends her below 100). While the target sits under OUR
            // breakable CC she is stealthed and safe, so those last regen ticks
            // are free burst fuel: VETO the opener until energy caps OR the Sap
            // nears its end (open before the priest wakes). Either clause frees
            // it, so she always opens by the Sap tail. Scoped to a hostile hard
            // control (not a re-Sap / SETUP) while OOC + stealthed, so a Kidney-
            // stunned (non-breakable) Dance target — the real burst — is never
            // held. Energy is SMOOTH on this core (Player.cpp:1891), so "pool to
            // full" is the whole rule.
            if (spec.hostile && spec.HasKind(EffectKind::CC) && !spec.HasRole(ROLE_SETUP)
                && !bot->IsInCombat() && bot->HasStealthAura()
                && foe.ccBreakable && foe.ccSec > OPENER_POOL_TAIL_SEC
                && float(snap.selfPower) < OPENER_POOL_TARGET_ENERGY)
                continue;

            // Run 14 (Shackle Undead refused x10 by the oracle): DBC
            // target-creature-type restrictions vs the arena's foes,
            // who are players — humanoid — until pet lanes exist. The
            // backoff kept it from wedging; this keeps it out of the
            // argmax entirely.
            if (spec.targetCreatureTypeMask
                && !(spec.targetCreatureTypeMask & (1u << (CREATURE_TYPE_HUMANOID - 1))))
                continue;

            // W3-slice: HEALTHLESS target-aura-states read straight off
            // the snapshot bar (Execute under 20%), lifted while a
            // standing IGNORE_AURASTATE proc affects the spell (Sudden
            // Death — the core's own HasAuraState lift, mirrored). The
            // bar is the ADVANCED one, so a slot-2 Execute behind a big
            // slot-1 hit prices correctly. Non-health aura states stay
            // the oracle's job at emission, caught by the refusal
            // backoff instead of starving the slot.
            if (spec.targetAuraState == AURA_STATE_HEALTHLESS_20_PERCENT
                || spec.targetAuraState == AURA_STATE_HEALTHLESS_35_PERCENT)
            {
                float const gateFrac = spec.targetAuraState == AURA_STATE_HEALTHLESS_20_PERCENT
                    ? 0.20f
                    : 0.35f;
                if (foe.hp > gateFrac * foe.maxHp
                    && !HasIgnoreAuraState(bot, spec.info, -1))
                    continue;
            }

            cand.target = foe.guid;
            cand.foeIdx = foeIdx;
        }
        else if (spec.selfAnchoredAoE)
        {
            // B21 (run 10): per-victim pricing (B20.3) honestly valued a
            // 1-of-3 scream at the gates (+6.5 for the imminent chaser) —
            // but burning the AoE fear CD and its DR on one victim while
            // two more converge is bad doctrine at any price. PBAoE CC
            // wants the pack: 2+ victims, unless that IS every living
            // enemy (the 1v1 endgame scream stays legal).
            uint32 alive = 0;
            for (uint8 f = 0; f < snap.foeCount; ++f)
                if (snap.foes[f].alive)
                    ++alive;
            uint32 const victims = PbaoeVictimCount(snap, spec);
            if (victims < 2 && victims < alive)
                continue;
            cand.target = bot->GetGUID();
        }
        else
        {
            // SnD law targeting: a combo-point self-buff (Slice and Dice)
            // applies its haste to the CASTER (TARGET_UNIT_CASTER effect), but
            // the CAST must carry the hostile combo target or the core bounces
            // it BAD_TARGETS (result 12 in the drills) — a self target has no
            // combo points to spend. Emit at the focus; foeIdx stays <0 so it
            // still VALUES as a self-buff (no killProgress, gets the maintain
            // value), only the emission target changes. The dry-CP veto above
            // guarantees focusFoeIdx >= 0 with a point in hand here.
            cand.target = (spec.needsComboPoints && snap.focusFoeIdx >= 0)
                ? snap.foes[snap.focusFoeIdx].guid
                : bot->GetGUID();

            // W9/P2 — the ally lane: explicit-target heals/absorbs also
            // enumerate against each reachable teammate (for the healer
            // this is the class; empty in solo drills). Triage keeps the
            // fan-out honest: dead, no-LoS, out-of-range or full-health
            // mates aren't candidates. The ally-side aura gate (their
            // Weakened Soul, a standing Renew) is read LIVE, open-now
            // only — v1 has no hold-for-ally-gate lines and slot-2 reads
            // tolerate the un-advanced gate (self keeps the full clock
            // machinery; per-target gate clocks are booked).
            if (!spec.hostile && spec.info->NeedsExplicitUnitTarget()
                && (spec.HasKind(EffectKind::Heal) || spec.HasKind(EffectKind::Absorb))
                && readySec <= SLOT_SLACK_SEC)
                for (uint8 a = 0; a < snap.allyCount; ++a)
                {
                    WorldSnapshot::Ally const& mate = snap.allies[a];
                    if (!mate.alive || !mate.losToSelf)
                        continue;
                    if (spec.maxRangeYd > 0.0f && mate.distToSelf > spec.maxRangeYd + SNAP_REACH_YD)
                        continue;
                    bool const wounded = mate.hp < mate.maxHp * 0.98f || mate.netDps > 1.0f;
                    if (!wounded && !spec.HasKind(EffectKind::Absorb))
                        continue;
                    Unit* mateUnit = ObjectAccessor::FindPlayer(mate.guid);
                    if (!mateUnit || AuraGateRemainingSec(spec, bot, mateUnit) > 0.06f)
                        continue;
                    Cand allyCand = cand;
                    allyCand.kind = ActKind::CAST;
                    allyCand.target = mate.guid;
                    allyCand.allyIdx = int8(a);
                    out.push_back(allyCand);
                }

            // P3 dual-polarity (Penance): the hostile job at the focus
            // enumerates alongside the friendly lanes — Project resolves
            // the damage channel for a foe target.
            if (spec.dualPolarity && readySec <= SLOT_SLACK_SEC)
            {
                int8 const foeIdx = FocusFoeIdx(snap, state.directive.focus);
                if (foeIdx >= 0)
                {
                    WorldSnapshot::Foe const& foe = snap.foes[foeIdx];
                    float const maxR = spec.maxRangeYd > 0.0f
                        ? spec.maxRangeYd + SNAP_REACH_YD
                        : KICK_REACH_YD;
                    if (foe.alive && foe.losToSelf && foe.distToSelf <= maxR)
                    {
                        Cand foeCand = cand;
                        foeCand.kind = ActKind::CAST;
                        foeCand.target = foe.guid;
                        foeCand.foeIdx = foeIdx;
                        out.push_back(foeCand);
                    }
                }
            }
        }

        if (now)
        {
            cand.kind = spec.HasKind(EffectKind::Posture) || spec.HasKind(EffectKind::Resource)
                ? ActKind::PREP
                : ActKind::CAST;
            out.push_back(cand);
        }
        else if (soon && firstSlot)
        {
            // The button unlocks within the horizon: waiting for it is a
            // legitimate first slot (named clock: its own readiness —
            // cooldown, GCD or aura gate, whichever opens last).
            cand.kind = ActKind::HOLD;
            cand.waitSec = waitSec;
            cand.holdTag = HOLD_SPELL_READY;
            out.push_back(cand);
        }
    }

    // HOLD(fear-break): the hold-Charge play — wait out the shortest live
    // enemy CC inside the horizon, then the follow-up slot acts (A18's
    // closer window read from the other side of the table).
    if (firstSlot)
    {
        float bestBreak = 1e9f;
        for (uint8 i = 0; i < snap.foeCount; ++i)
            if (snap.foes[i].alive && snap.foes[i].ccSec > SLOT_SLACK_SEC)
                bestBreak = std::min(bestBreak, snap.foes[i].ccSec);
        if (bestBreak > SLOT_SLACK_SEC && bestBreak <= PLAN_HORIZON_SEC)
        {
            Cand cand;
            cand.kind = ActKind::HOLD;
            cand.waitSec = bestBreak;
            cand.holdTag = HOLD_ENEMY_CC_BREAK;
            out.push_back(cand);
        }
    }
}

// Evaluate ONE action on `snap`, advancing it in place and accumulating
// the action's term contributions. Returns the action's duration.
float EvalAction(Cand const& cand, WorldSnapshot& snap, Player* bot, TermBreakdown& terms)
{
    // Run-7 review: movement is the BACKGROUND, not a slot. In one
    // action frame the bot can be moving AND pressing instants/off-GCD
    // buttons; only a stationary hard cast pauses the mover. So every
    // line that stays free to move — MOVE itself, HOLDs, moving-usable
    // CAST/PREPs — banks the reposition gain; the fictitious "cast OR
    // move" choice was the structural root of the B16 postponement
    // (MOVE-gain repeatedly outbid casts it never actually excluded).
    // Stationary casts alone forfeit the gain, which is their true
    // opportunity cost and what the CastBid handshake prices.
    auto bankMotion = [&]
    {
        terms.positionDeficit += snap.repositionGainSec * MOVE_GAIN_WEIGHT;
        snap.stayWindowSec += snap.repositionGainSec;
        snap.repositionGainSec = 0.0f;
    };

    // B18 bleed ledger (run 8 proved the booked idea necessary): while
    // dying, every second an action spends is a TTD-second lost, charged
    // at the urgency rate. Without it the urgency hinge REWARDS delaying
    // survival casts — a sicker patient prices the same medicine higher,
    // so [MOVE>shield] beat [shield>MOVE] for 21 straight seconds of
    // 57%->27% (the B16 postponement shape through the survival term).
    // Charged on the POST-action state: a cast that stops the bleeding
    // (heal, absorb, CC silencing hitters) reduces its own charge and
    // every later slot's — earliness pays exactly the damage not eaten.
    auto chargeBleed = [&](float dur)
    {
        if (snap.selfNetDps > 1.0f)
            terms.selfSurvival -= SurvivalUrgency(snap.SelfTtdSec()) * dur;
    };

    // Energy-overcap opportunity cost (Mike's rule): regen that spills over a
    // full energy bar during this action is wasted DPS. Charged on the pool
    // AS IT STANDS at call time — a spend (called after the cost is debited)
    // has headroom and soaks the regen; an idle MOVE/HOLD at cap eats it all.
    auto chargeOvercap = [&](float dur)
    {
        if (Powers(bot->getPowerType()) != POWER_ENERGY || snap.selfMaxPower <= 0)
            return;
        float const headroom = float(snap.selfMaxPower - snap.selfPower);
        float const wasted = std::max(0.0f, ENERGY_REGEN_PER_SEC * dur - headroom);
        if (wasted > 0.0f)
            terms.resourceCost -= ENERGY_OVERCAP_VALUE_SEC * wasted;
    };

    if (cand.kind == ActKind::MOVE)
    {
        bankMotion();
        float const dur = 1.5f;
        chargeBleed(dur);
        chargeOvercap(dur);
        snap.Advance(dur);
        return dur;
    }

    if (cand.kind == ActKind::HOLD)
    {
        // Holds run, they don't stand: the mover keeps working while the
        // planner waits on the named clock (kite-until-the-gate-opens).
        bankMotion();
        // POOL-FOR-FINISHER (Mike's doctrine): waiting out the focus's stun at
        // cap CP with the follow-up stun (Kidney) ready is not idling — it is
        // pooling to land a full-length KS at the seam, the top play in the
        // control phase. Credit it positively so it dominates the small crushed
        // alternatives that otherwise beat a zero idle and burn the seam KS's
        // energy. Gated tight: only the enemy-CC-break HOLD (which waits out the
        // stun), only at cap CP on a hard-stun-locked focus, only with the stun
        // finisher off cooldown. Self-ends at the seam (ccSec < CHAIN_SEAM_SEC).
        bool pooling = false;
        if (cand.holdTag == HOLD_ENEMY_CC_BREAK && snap.controlFinisherReady
            && snap.focusFoeIdx >= 0)
        {
            WorldSnapshot::Foe const& ff = snap.foes[snap.focusFoeIdx];
            if (ff.comboPoints >= FINISHER_CP_FLOOR && ff.ccSec > CHAIN_SEAM_SEC
                && !ff.ccBreakable)
            {
                terms.holdPayoff += POOL_FINISHER_VALUE_SEC;
                pooling = true;
            }
        }
        if (!pooling)
            terms.holdPayoff -= HOLD_IDLE_RATE * cand.waitSec;
        chargeBleed(cand.waitSec);
        chargeOvercap(cand.waitSec);
        snap.Advance(cand.waitSec);
        return cand.waitSec;
    }

    AbilitySpec const& spec = *cand.spec;
    if (spec.usableMoving)
        bankMotion();
    float castSec = float(spec.info->CalcCastTime(bot)) / 1000.0f;
    // P3: a channel PLANTS for its duration (Penance is the engine's
    // first channeled button — CalcCastTime reads 0 and the old model
    // priced a 2s stationary channel as an instant).
    if (castSec <= 0.0f && spec.info->IsChanneled())
        castSec = float(spec.info->GetMaxDuration()) / 1000.0f;
    // P10 Borrowed Time: a shield pressed earlier in THIS line hastes the
    // next hard cast — the planner can weave [shield>flash] on purpose.
    // Root-level haste needs no model (CalcCastTime reads the live aura).
    if (castSec > 0.0f && snap.nextCastHasteMult > 1.0f)
    {
        castSec /= snap.nextCastHasteMult;
        snap.nextCastHasteMult = 1.0f;
    }

    // Finding B11: melee pushback makes the REAL plant longer than the
    // tooltip — price the extended window, not the optimistic one.
    // Finding B13: absorbed hits don't push back — scale by the
    // uncovered fraction of expected incoming while the shield holds.
    float pushSec = 0.0f;
    if (castSec > 0.1f)
    {
        uint32 hitters = 0;
        for (uint8 i = 0; i < snap.foeCount; ++i)
            if (snap.foes[i].alive && snap.foes[i].ccSec <= 0.05f
                && snap.foes[i].distToSelf <= PUSHBACK_CONTACT_YD)
                ++hitters;
        pushSec = PUSHBACK_PER_HIT_SEC * float(std::min(hitters, PUSHBACK_MAX_HITS));
        if (pushSec > 0.0f && snap.selfAbsorb > 0.0f)
        {
            float const incoming = float(hitters) * MELEE_HITTER_FRAC_PER_SEC * snap.selfMaxHp
                * (castSec + pushSec);
            float const covered = std::clamp(snap.selfAbsorb / std::max(incoming, 1.0f), 0.0f, 1.0f);
            pushSec *= 1.0f - covered;
        }
    }
    float const plantSec = castSec + pushSec;
    float const busySec = std::max(plantSec, float(spec.gcdMs) / 1000.0f);

    // Consequences through the real pipelines. Values are read against the
    // LIVE world (damage/heal numbers do not drift inside a 3s horizon);
    // the snapshot supplies every clock. Finding B6: a self-anchored
    // hostile AoE projects against its FIRST in-radius victim — projected
    // vs self, every hostile lane was skipped and the scream scored
    // cc:+0.0 (it fired on kit-prior luck, not fear value).
    Unit* targetUnit = cand.foeIdx >= 0 || cand.allyIdx >= 0
        ? ObjectAccessor::FindPlayer(cand.target)
        : bot;
    if (spec.selfAnchoredAoE)
        for (uint8 i = 0; i < snap.foeCount; ++i)
        {
            WorldSnapshot::Foe const& foe = snap.foes[i];
            if (!foe.alive || !foe.losToSelf || foe.distToSelf > spec.aoeRadiusYd - PBAOE_MARGIN_YD)
                continue;
            Unit* victim = ObjectAccessor::FindPlayer(foe.guid);
            if (!victim || victim->IsImmunedToSpell(spec.info, bot))
                continue;   // per-victim immunity never vetoes the cast (132/132b)
            targetUnit = victim;
            break;
        }
    // R13 + SnD law: a finisher prices/consumes at the MARCHED combo pool on
    // whichever foe holds the points. A hostile finisher uses its own target; a
    // self-targeted combo-point finisher (Slice and Dice) spends the points on
    // the FOCUS, so route it through focusFoeIdx — otherwise it reads 0, plans
    // decoupled from her real CP, and the oracle bounces it no-combo-points.
    int8 const cpFoeIdx = cand.foeIdx >= 0 ? cand.foeIdx
        : (cand.spec && cand.spec->needsComboPoints && snap.focusFoeIdx >= 0
            ? snap.focusFoeIdx : int8(-1));
    uint8 const comboPoints = cpFoeIdx >= 0 ? snap.foes[cpFoeIdx].comboPoints : 0;
    Projection const proj = targetUnit ? Project(spec, bot, targetUnit, comboPoints) : Projection{};
    if (proj.veto)
    {
        terms.resourceCost -= 0.5f;     // dead lane: keep it out of the argmax
        chargeBleed(busySec);
        snap.Advance(busySec);
        return busySec;
    }

    float const dmgMid = (proj.dmgLo + proj.dmgHi) * 0.5f * (1.0f + proj.critChance * 0.5f);

    // TEMP diagnostic (Hemo-vs-Sinister): dump every CP-builder's projected
    // damage so we can SEE whether the projection under-values Hemorrhage
    // (168% weapon + ~290 debuff, 30e) against Sinister Strike (100% + 68, 45e).
    // Remove once the projection is confirmed/fixed.
    if (spec.hostile && spec.HasKind(EffectKind::Damage) && cand.foeIdx >= 0)
        LOG_INFO("arenabots", "PROJ-DMG bot={} spell={} cp={} dmgMid={:.0f} lo={:.0f} hi={:.0f} liveCost={} land={:.2f}",
            bot->GetName(), spec.spellId, spec.grantsComboPoints, dmgMid, proj.dmgLo, proj.dmgHi,
            snap.specPowerCost[cand.specIdx], proj.landProb);

    // 1. selfSurvival — delta TTD, urgency-hinged; and (finding B12) an
    // ANTICIPATION credit when the HP bar is quiet but contact is not:
    // shield before the hit, keep the hot rolling — creditable value
    // only (overheal stays worthless), scaled by the stay-window clock.
    //
    // Finding B18 ("it's not a heal"): the absorb is a POOL above
    // the bar, never hp. The old code wrote proj.absorb into selfHp — the
    // model believed the shield topped her up, priced it as a heal (fires
    // at missing hp instead of before damage), and then sat on renew
    // because the modeled deficit was gone while the real bar had a hole.
    // absorbGain is the DELTA over the standing pool: refreshing an
    // unconsumed shield is worth only what it adds.
    float const healOnly = (proj.healLo + proj.healHi) * 0.5f;

    // W9/P2 — ally-target survival: the same urgency/anticipation
    // machinery pointed at the mate's bar. Written into the SURVIVAL
    // term (it is team survival — the directive dial stays meaningful).
    // v1 simplifications, documented: no per-ally absorb pool (a shield
    // credits flat), ally imminence = the B22 safe floor while foes
    // live (their contact clock is not modeled here yet).
    if (cand.allyIdx >= 0 && cand.allyIdx < int8(snap.allyCount)
        && (healOnly > 0.0f || proj.absorb > 0.0f))
    {
        WorldSnapshot::Ally& mate = snap.allies[cand.allyIdx];
        float const missing = std::max(0.0f, mate.maxHp - mate.hp);
        float const creditable = std::min(healOnly, missing) + float(proj.absorb);
        if (mate.netDps > 1.0f)
        {
            float const ttdBefore = mate.TtdSec();
            mate.hp = std::min(mate.maxHp, mate.hp + healOnly);
            float const ttdAfter = (mate.hp + float(proj.absorb)) / std::max(mate.netDps, 1.0f);
            float const gained = std::min(ttdAfter - ttdBefore, 20.0f);
            terms.selfSurvival += SurvivalUrgency(ttdBefore) * std::max(0.0f, gained);
        }
        else if (creditable > 0.0f)
        {
            bool anyFoeAlive = false;
            for (uint8 i = 0; i < snap.foeCount; ++i)
                anyFoeAlive |= snap.foes[i].alive;
            if (anyFoeAlive)
                terms.selfSurvival += creditable / std::max(mate.maxHp, 1.0f)
                    * ANTICIPATION_VALUE_SEC * ANTICIPATION_SAFE_FLOOR;
            mate.hp = std::min(mate.maxHp, mate.hp + healOnly);
        }

        // P3 (Binding Heal): the caster half lands on our own bar too.
        float const selfHeal = (proj.selfHealLo + proj.selfHealHi) * 0.5f;
        if (selfHeal > 0.0f)
        {
            float const selfCred = std::min(selfHeal,
                std::max(0.0f, snap.selfMaxHp - snap.selfHp));
            if (snap.selfNetDps > 1.0f)
            {
                float const before = snap.SelfTtdSec();
                snap.selfHp = std::min(snap.selfMaxHp, snap.selfHp + selfHeal);
                terms.selfSurvival += SurvivalUrgency(before)
                    * std::max(0.0f, std::min(snap.SelfTtdSec() - before, 20.0f));
            }
            else if (selfCred > 0.0f)
            {
                terms.selfSurvival += selfCred / std::max(snap.selfMaxHp, 1.0f)
                    * ANTICIPATION_VALUE_SEC * ANTICIPATION_SAFE_FLOOR;
                snap.selfHp = std::min(snap.selfMaxHp, snap.selfHp + selfHeal);
            }
        }
    }

    float const absorbGain = std::max(0.0f, float(proj.absorb) - snap.selfAbsorb);
    if ((healOnly > 0.0f || absorbGain > 0.0f) && cand.foeIdx < 0 && cand.allyIdx < 0)
    {
        float const missing = std::max(0.0f, snap.selfMaxHp - snap.selfHp);
        float const creditable = std::min(healOnly, missing) + absorbGain;

        if (snap.selfNetDps > 1.0f)
        {
            float const ttdBefore = snap.SelfTtdSec();
            snap.selfHp = std::min(snap.selfMaxHp, snap.selfHp + healOnly);
            snap.selfAbsorb += absorbGain;      // B13: covers later slots' pushback too
            float const gained = std::min(snap.SelfTtdSec() - ttdBefore, 20.0f);
            terms.selfSurvival += SurvivalUrgency(ttdBefore) * std::max(0.0f, gained);
        }
        else if (creditable > 0.0f)
        {
            float imminence = std::clamp(
                1.0f - snap.stayWindowSec / ANTICIPATION_HORIZON_SEC, 0.0f, 1.0f);
            // B22: the fear/LoS window is when a healer TOPS OFF — the
            // costs (kick, pushback, motion) are zero right now and the
            // enemies are still in the arena. Floor the multiplier while
            // any live foe guarantees contact resumes.
            for (uint8 i = 0; i < snap.foeCount; ++i)
                if (snap.foes[i].alive)
                {
                    imminence = std::max(imminence, ANTICIPATION_SAFE_FLOOR);
                    break;
                }
            terms.selfSurvival += creditable / std::max(snap.selfMaxHp, 1.0f)
                * ANTICIPATION_VALUE_SEC * imminence;
            snap.selfHp = std::min(snap.selfMaxHp, snap.selfHp + healOnly);
            snap.selfAbsorb += absorbGain;
        }
    }

    // Proactive protective self-maintenance (SEM_MAINTAIN_PROTECTIVE, drill
    // request): a healer keeps her OWN shield up and Renew ticking against a
    // present threat as cheap insurance — the disc "shield on CD, renew
    // rolling" floor the anticipation branch above under-prices for a safe
    // healer. Scoped by the semantic so it touches only the tagged self-buffs
    // (priest PW:Shield + Renew), never other classes. Fires only while the
    // buff is DOWN on self (already up -> zero, so she refreshes on
    // consumption/expiry, not every tick) and a live foe exists (no idle OOC
    // spam). Credited to `utility` (W5's self-buff family), which the
    // aggression scalar UP-weights, so an aggressive disc still maintains
    // instead of trading it all for Smite filler. A real emergency still wins
    // (SurvivalUrgency at low ttd dwarfs this fixed floor).
    if (cand.spec && cand.spec->decl && (cand.spec->decl->semantics & SEM_MAINTAIN_PROTECTIVE)
        && cand.foeIdx < 0 && cand.allyIdx < 0 && !bot->HasAura(cand.spec->spellId))
    {
        for (uint8 i = 0; i < snap.foeCount; ++i)
            if (snap.foes[i].alive)
            {
                terms.utility += MAINTAIN_PROTECTIVE_VALUE_SEC;
                break;
            }
    }

    // SnD law: a DUE sustained offensive self-buff (combo-point self-buff) earns
    // a strong maintenance value so the point goes to it over a builder/MOVE.
    // The strict "> Eviscerate" order is enforced by crushing the damage
    // finisher (below) while this is due; here we just make the buff wanted.
    // The DEFAULT-state gating (stealth/burst/pool/near-kill/CP) lives in
    // snap.maintainSustainedDue, computed once at build.
    if (cand.spec && cand.spec->needsComboPoints && cand.spec->selfBuff
        && snap.maintainSustainedDue && !bot->HasAura(cand.spec->spellId))
        terms.utility += SUSTAINED_BUFF_VALUE_SEC;

    // 2. killProgress — kill fraction plus the burst-horizon hinge (A20:
    // a gradient, never a binary execute flag).
    if (dmgMid > 0.0f && cand.foeIdx >= 0)
    {
        WorldSnapshot::Foe& foe = snap.foes[cand.foeIdx];
        // Stage A (§0/§A3) — the "stop bursting into bubbles" fix. The line's
        // own projected damage is RAW; mitigate it against the foe's standing
        // defence before crediting progress or the model burns burst into a
        // shield for full value. Immunity discounts (not gates — pressure into
        // it is still worth a sliver, which is what keeps forcing plays live),
        // DR blunts, the absorb pool soaks before the bar. Progress is the
        // fraction of EFFECTIVE health (bar + absorb) removed — grinding the
        // shield IS progress toward the kill.
        float const eHpBefore = foe.hp + foe.absorb;
        float landed = dmgMid;
        if (foe.immuneSec > 0.0f)
            landed *= (1.0f - WorldSnapshot::IMMUNE_DR);
        landed *= (1.0f - foe.drPct);
        // Whiff risk: expected damage is the projected hit x P(land) (a melee
        // special can miss/dodge/parry). 1.0 for always-hit/non-melee.
        landed *= proj.landProb;
        float const soaked = std::min(foe.absorb, landed);
        foe.absorb -= soaked;
        float const barDmg = landed - soaked;

        float const frac = std::min(landed / std::max(eHpBefore, 1.0f), 1.0f);
        // Lock-then-burst: burst on a FREE healer is transient (healed back),
        // so it credits only HEAL_TRANSIENT_STICK of its face value — which is
        // what makes a Cheap Shot open beat an Ambush that would just be healed
        // off. The discount LIFTS to full when the hit is LETHAL (dead men
        // don't heal) or the healer is hard-LOCKED (a stun it can't cast
        // through — a breakable CC does NOT count, our damage would break it).
        // Non-healers are never discounted. The hp march below stays at full
        // barDmg; only the credited VALUE is discounted.
        bool const hardLocked = foe.ccSec > CC_LOCK_MIN_SEC && !foe.ccBreakable;
        bool const lethal = landed >= foe.hp;
        float const stick = (foe.canHeal && !hardLocked && !lethal) ? HEAL_TRANSIENT_STICK : 1.0f;
        // Chain discipline: a non-lethal DAMAGE finisher (Eviscerate) mid-lock,
        // while a stun finisher (Kidney) is ready, is crushed — hold the CP to
        // extend the lock, don't dump it (Mike: CS -> build -> KS -> burst).
        // Gate on the SEAM threshold, not CC_LOCK_MIN_SEC: the Eviscerate must
        // stay held right up to the seam so the KS lands there. At 0.5 the crush
        // lifted with 0.15-0.5s of stun still left — a dead-zone where the
        // Eviscerate sprang back to full (drill fight-2-...34698 t=249 cc=0.2
        // kill=+21.2), dumping the CP the seam KS needed and forcing a 3s
        // rebuild (the Renew window). Now matches poolAtCap / the pool value.
        bool const preSeamLock = foe.ccSec > CHAIN_SEAM_SEC && !foe.ccBreakable;
        bool const dmgFinisher = spec.needsComboPoints
            && spec.HasKind(EffectKind::Damage) && !spec.HasKind(EffectKind::CC);
        // POOL phase (Mike's state boundary): "the pool is everything leading up
        // to that KS being pressed; the swap to burst is that non-DR full KS
        // having been pressed." So while the KS is FRESH (full-length, not yet
        // pressed) the damage finisher is OFF the table — all CP is held for the
        // KS. Once it lands, its DR group is touched, stunFinisherFresh goes
        // false, and burst unlocks the Eviscerate. NOT gated on the target's
        // current CC: the old preSeamLock (cc > seam) let her wait the stun out
        // to cc=0 then dump on the now-free target (drill fight-2-...37073 t=263
        // cc=0.0 [Eviscerate>Backstab]=55.7, KS not even top-2). State, not
        // timing window. (Kidney-lock burst is untouched: there the KS is DR'd.)
        bool const poolPhaseHold = dmgFinisher && snap.controlFinisherFresh && !lethal;
        // SnD law: in the DEFAULT state a due sustained buff outranks the damage
        // finisher — crush Eviscerate so the point maintains the buff first
        // ("as soon as the burst window is done and she has any CP it's >
        // Eviscerate"). Same mechanism as the pool hold; lethal is exempt.
        bool const sustainedHold = dmgFinisher && snap.maintainSustainedDue && !lethal;
        float const chainHold = (poolPhaseHold || sustainedHold) ? FINISHER_HOLD_MULT : 1.0f;
        // Finisher CP floor for the DAMAGE finisher (Eviscerate), the twin of
        // the Kidney floor: a sub-5-CP Eviscerate wastes both the finisher AND
        // the energy Mike needs POOLED for the Dance burst. Crush it so the
        // greedy tick builds to 5 first — the precondition for opening burst
        // ("stop fumbling energy on random 3CP evis"). Lifted when lethal: a
        // small finisher that KILLS is always worth it. (drill fight-...88918:
        // t=445 cp=2 Eviscerate, t=547-drill cp=3 — the energy bleed.)
        float const finisherFloor = (dmgFinisher && !lethal
            && foe.comboPoints < FINISHER_CP_FLOOR) ? FINISHER_BELOW_FLOOR_MULT : 1.0f;
        // Pool-at-cap (the seam-gap fix): a builder that adds NO combo point
        // (already at max) while a hard stun is still running past the seam is a
        // wasted GCD — it burns the energy Mike wants POOLED and its GCD blocks
        // the finisher at the seam (drill fight-...92093: a 5-CP Hemo mid-Cheap-
        // Shot ate the seam, Kidney landed 1.45s late = the big gap). Crush it so
        // HOLD/pool wins through the last GCD and Kidney fires on time. Bounded
        // by CHAIN_SEAM_SEC (not CC_LOCK_MIN_SEC) so it covers the whole pre-seam
        // window, not just >0.5s. Lethal is exempt (a killing hit is never held).
        bool const cappedBuilder = spec.grantsComboPoints > 0
            && foe.comboPoints >= FINISHER_CP_FLOOR;
        // Gate on the POOL PHASE (controlFinisherFresh), not the CC window: a
        // capped-CP builder is wasted overcap for the WHOLE pool phase, free
        // target or not. The old ccSec>seam gate lifted the instant Cheap Shot
        // ended, so she Backstabbed the now-free priest at cc=0.0 (overcap) and
        // delayed the seam KS (drill fight-2-...38612 t=254 [Backstab>Backstab]
        // =41.6, cp=5). Same state-not-timing fix as the damage finisher.
        // Generalised past the stun window (Mike, "still not pooling"): a capped
        // builder against a FREE healer is the same waste even with no Kidney
        // lock running — it makes no combo point, its damage is transient-
        // discounted (healed back), and it burns the Kick energy that should be
        // POOLED to deny the heals holding the target at equilibrium. Drill
        // fight-2-...548113: 5 CP for ~half the match, builders dumped energy to
        // 3-10 the whole time and the priest sat at 43% for 200 ticks. Free
        // healer only — a hard-locked or non-healer target keeps normal
        // overcap behaviour (and lethal is always exempt).
        bool const cappedBuilderPool = cappedBuilder && !lethal
            && (snap.controlFinisherFresh || (foe.canHeal && !hardLocked));
        float const poolAtCap = cappedBuilderPool ? FINISHER_BELOW_FLOOR_MULT : 1.0f;
        terms.killProgress += frac * KILL_VALUE_SEC * stick * chainHold * finisherFloor * poolAtCap;
        // VETO the capped builder outright: at 5 CP it makes no combo point, so
        // the beam only uses it as a GCD to burn time (clock-burner before a
        // post-lock finisher, or overcap on a free target). Sink the line so
        // holding for the KS press is the only play. Off in burst (!fresh),
        // where a capped builder loses to the unlocked Eviscerate naturally.
        if (cappedBuilderPool)
            terms.killProgress -= CAPPED_BUILDER_VETO_SEC;
        // VETO the damage finisher outright through the whole pool phase (not
        // just crush it): crushing left a positive residual that beat standing
        // still, and she dumped the moment the veto window lapsed. Sunk below
        // MOVE so the KS is the only finisher and gets pressed — the pool->burst
        // transition. Off in burst (KS pressed -> !fresh), where Eviscerate wins.
        if (poolPhaseHold)
            terms.killProgress -= CAPPED_BUILDER_VETO_SEC;
        // B4a — break-in-the-lockout forcing: while the target cannot re-bubble
        // (Weakened Soul running), the absorb we soak is progress toward the
        // exposed window, not wasted damage — credit it at a forcing multiple
        // so the rogue burns the shield down inside the lockout rather than
        // idling at energy cap against a "can't hurt it" bar. Stops the instant
        // the shield breaks (soaked -> 0) or the lockout ends (reshield allowed).
        //
        // GATED ON BEING COMMITTED / IN COMBAT (Mike): at the OPENER — stealthed,
        // everyone 100%, all cooldowns up, nobody else on the field — there is
        // no clock forcing an engage, so rushing burst into a fresh shield just
        // spends the opener on the priest's free HP pool and throws away the
        // stealth position. The forcing is for KEEPING pressure once committed
        // (the re-engage on a hurt priest), not for turn 1. Out of combat it
        // stays off, so a Cheap Shot opener out-scores an Ambush-into-shield;
        // the moment she engages (in combat) it re-enables and strips the shield
        // while the priest is LOCKED — the intended lock-then-strip sequence.
        if (foe.reshieldLockSec > 0.0f && soaked > 0.0f && bot->IsInCombat())
            terms.killProgress += (soaked / std::max(eHpBefore, 1.0f))
                * KILL_VALUE_SEC * SHIELD_BREAK_FORCE_MULT * chainHold * finisherFloor;
        foe.hp = std::max(0.0f, foe.hp - barDmg);
        if (foe.hp <= 0.0f)
            foe.alive = false;
        else
        {
            float const foeTtd = snap.FoeTtdSec(foe);
            if (foeTtd < KILL_HINGE_TTD_SEC)
                terms.killProgress += KILL_HINGE_TTD_SEC - foeTtd;
        }
    }

    // 2c. R13.x (Mike) — combo-point GENERATION value: a builder that adds a
    // point on the kill target is worth the stored finisher-progress that
    // point unlocks (a Kidney/Eviscerate is only as big as the CP fuelling
    // it). Without it the engine picked builders by raw damage — Sinister
    // Strike over Sub's Hemorrhage — blind to Hemorrhage building the SAME
    // point for far less energy; crediting the point lets the resourceCost
    // (energy) term break the tie toward the efficient generator. Capped at 5
    // CP (a builder at max pool adds nothing). Rogue/cat only (grantsCombo).
    if (spec.grantsComboPoints > 0 && cand.foeIdx >= 0 && snap.foes[cand.foeIdx].alive)
    {
        int const before = int(snap.foes[cand.foeIdx].comboPoints);
        int const added = std::min(5, before + int(spec.grantsComboPoints)) - before;
        if (added > 0)
            terms.killProgress += float(added) * CP_GEN_VALUE_SEC;
    }

    // 2b. manaWar (P4): a burned fraction of an enemy mana bar is denied
    // heals — the disc priest's stated 2v2 win condition, previously
    // invisible to every layer. Prices itself out vs rage/energy users
    // (powerBurnedFrac stays 0). Birth checklist in ArenaBotsPlanLine.h.
    if (proj.powerBurnedFrac > 0.0f && cand.foeIdx >= 0)
        terms.manaWar += proj.powerBurnedFrac * MANA_WAR_VALUE_SEC;

    // BURST ENABLER (Mike): the pool->burst flip is the enemy locked down by the
    // full KS. Press Shadow Dance (a ROLE_BURST posture) to open the burst — it
    // deals nothing itself, so credit it the burst window it unlocks. Gated on
    // BURST phase (!stunFinisherFresh: the KS has been pressed) AND the focus
    // hard-stun-locked, so she can't Dance in pool or on a free target; the kit
    // gate already requires pooled energy + focus in reach, and Layer C puts her
    // behind the stunned target. Self-cast, so read the FOCUS foe, not cand's.
    if (spec.HasRole(ROLE_BURST) && spec.HasKind(EffectKind::Posture)
        && bot->IsInCombat() && !snap.controlFinisherFresh && snap.focusFoeIdx >= 0)
    {
        WorldSnapshot::Foe const& bf = snap.foes[snap.focusFoeIdx];
        if (bf.ccSec > CC_LOCK_MIN_SEC && !bf.ccBreakable)
            terms.killProgress += BURST_ENABLER_VALUE_SEC;
    }

    // W5 — the buff/debuff value family (the `utility` term). Hostile
    // debuffs land on the kill target; the setup value is self, OOC only.
    // Constants + birth checklist in ArenaBotsPlanLine.h.
    {
        float const durSec = float(spec.info->GetMaxDuration()) / 1000.0f;
        // A spell whose PRIMARY role is CC must not ALSO bank these debuff-
        // rider utilities — its worth is the ccDenial term (which correctly
        // zeroes a breakable-CC-on-focus). Blind carries a movement-speed
        // component for the disorient wander, and the snare path was crediting
        // it as chase value (util:+1.8 = snare 0.6 x 3.0) — so the rogue OPENED
        // with Blind at 17y mid-stealth-approach, breaking stealth AND flagging
        // the priest into combat, which killed BOTH Cheap Shot (needs stealth)
        // and Sap (needs target OOC) for the rest of the fight. Pure snares
        // (Hamstring/Wing Clip) and heal-debuffs (Mortal Strike) are not CC, so
        // they still price normally.
        bool const primarilyCC = spec.HasKind(EffectKind::CC);
        if (cand.foeIdx >= 0 && !primarilyCC)
        {
            // heal-denial (MS/Aimed -50%) — job #1 of the MS bot, and the
            // reason a warrior picks Mortal Strike over a bigger hit.
            if (spec.healReductionPct > 0.0f)
                terms.utility += spec.healReductionPct * std::min(durSec, 10.0f) / 10.0f
                    * HEAL_DENY_VALUE_SEC;
            // snare — chase-seconds (a snared target is reached sooner, a
            // snared chaser escaped); capped so a long weak slow can't
            // outbid a kill.
            if (spec.snarePct > 0.0f)
                terms.utility += spec.snarePct
                    * std::min(durSec, SNARE_DURATION_CAP_SEC) / SNARE_DURATION_CAP_SEC
                    * SNARE_VALUE_SEC;
            // disarm — the victim's WEAPON output removed for the window, so
            // it is worth nothing against a target that doesn't fight with its
            // weapon. A healer lives on casts, not its mace: Dismantle-on-a-
            // priest is a wasted GCD that, valued at face, inflated an early
            // Eviscerate line and broke the stunlock (drill fight-...93858 t=242
            // [Eviscerate>Dismantle]=7.00 beat pooling). Gate on weapon threat;
            // canHeal is the reliable "caster, not a weapon-DPS" signal we have.
            if (spec.disarms && !snap.foes[cand.foeIdx].canHeal)
                terms.utility += std::min(durSec, 10.0f) / 10.0f * DISARM_VALUE_SEC;
        }
        // SETUP: a beneficial self-buff / doctrine posture not yet up,
        // pressed OUT OF COMBAT so it stands before the gates (Fortitude,
        // aspect, stealth). One-shot — zeroes once the aura is up. The
        // exclusive-group guard is the run-14 metronome lesson: an aspect
        // must not flip its sibling off for a fresh +0.6 every tick.
        // Posture setup only from an UNSHIFTED state — a warrior already in
        // Battle Stance must not flip to Berserker for a fresh +0.6 (run-14
        // metronome, OOC edition); a rogue at the gates is in no form, so
        // stealth still qualifies.
        bool const postureSetup = spec.HasKind(EffectKind::Posture)
            && spec.grantsStanceMask && snap.selfStanceMask == 0;
        if ((spec.selfBuff || postureSetup)
            && !bot->IsInCombat() && !bot->HasAura(spec.spellId))
        {
            // Exclusive-group guard for buffs: don't credit a buff that would
            // just replace a sibling already up, or the two oscillate every
            // tick (Hawk<->Viper, run-14 metronome). Two independent core
            // exclusivity mechanisms have to be consulted — the spell_group
            // stack table AND SpellSpecific (aspects, mage/warlock armors,
            // presences, seals). Aspects and their per-caster kin are absent
            // from spell_group, so CheckSpellGroupStackRules alone misses them.
            bool exclusiveConflict = false;
            if (spec.selfBuff)
                for (auto const& pair : bot->GetOwnedAuras())
                {
                    SpellInfo const* other = pair.second->GetSpellInfo();
                    if (sSpellMgr->CheckSpellGroupStackRules(spec.info, other)
                            != SPELL_GROUP_STACK_RULE_DEFAULT
                        || spec.info->IsAuraExclusiveBySpecificWith(other)
                        || spec.info->IsAuraExclusiveBySpecificPerCasterWith(other))
                    {
                        exclusiveConflict = true;
                        break;
                    }
                }
            if (!exclusiveConflict)
                terms.utility += SETUP_VALUE_SEC;
        }
    }

    // SAP-THE-SHIELD (Mike v1): the OOC counterpart to the ROLE_OPENER veto
    // above. A dumb priest pre-shields and won't refresh until it expires, so
    // rather than feed the opener into ~1.5k of absorb, SAP the shielded target:
    // while it is incap-locked the shield rides its own clock down and it cannot
    // refresh, stripping it for free so she opens NAKED. Sap is the pre-engage
    // stall CC — the hostile CC tagged ROLE_SETUP (only Sap in the rogue book);
    // gate OOC (both she and the target are OOC at the opener). Only worth it
    // once the shield is short enough for a Sap (chain) to outlast it. Value
    // clears MOVE/Premed so she Saps instead of idling; while the shield is
    // longer than the strip window she simply holds (opener vetoed, Sap not yet
    // due), waiting for it to bleed under SAP_SHIELD_STRIP_MAX_SEC.
    if (spec.hostile && spec.HasKind(EffectKind::CC) && spec.HasRole(ROLE_SETUP)
        && !bot->IsInCombat() && cand.foeIdx >= 0)
    {
        WorldSnapshot::Foe const& foe = snap.foes[cand.foeIdx];
        if (foe.shieldExpirySec > 0.0f && foe.shieldExpirySec <= SAP_SHIELD_STRIP_MAX_SEC)
            terms.utility += SAP_SHIELD_STRIP_VALUE_SEC;
    }

    // 3a. ccDenial, interrupt flavour (finding B7): kicking the cast in
    // progress denies the lockout's actions plus the victim's wasted cast.
    // Kick poker (Mike): channels kick on sight (they tick from t=0); hard
    // casts hold the kick until the bar is nearly done so an early juke
    // (cancel-bait) can't waste it. The value ramps as the bar drains, so the
    // per-tick re-decide only lets the kick win once it is late enough to be
    // juke-proof yet still land.
    if (spec.HasKind(EffectKind::Interrupt) && cand.foeIdx >= 0
        && snap.foes[cand.foeIdx].CastingNow())
    {
        WorldSnapshot::Foe& vic = snap.foes[cand.foeIdx];
        float kickFactor;
        if (vic.castChanneled || vic.castRemainSec <= KICK_COMMIT_SEC)
            kickFactor = 1.0f;
        else if (vic.castRemainSec >= KICK_POKER_HOLD_SEC)
            kickFactor = KICK_EARLY_FRAC;
        else
        {
            float const ramp = (KICK_POKER_HOLD_SEC - vic.castRemainSec)
                / (KICK_POKER_HOLD_SEC - KICK_COMMIT_SEC);
            kickFactor = KICK_EARLY_FRAC + ramp * (1.0f - KICK_EARLY_FRAC);
        }
        // A kicked HEAL is worth far more than the flat lockout — deny the
        // healer's sustain and burn their mana. Scaled by the same poker factor
        // so it still holds late on a hard-cast heal and fires instantly on a
        // heal channel (Penance).
        float interruptValue = INTERRUPT_DENY_VALUE_SEC;
        if (FoeCastingHeal(vic))
            interruptValue += INTERRUPT_HEAL_VALUE_SEC;
        terms.ccDenial += interruptValue * kickFactor;
        vic.castRemainSec = 0.0f;    // the cast dies here
    }

    // 3. ccDenial — CC-seconds x victim threat imminence (DR-efficiency
    // arrives free via the projection's adjusted duration).
    //
    // Finding B16 (run 7: scream held 32.6s and 43.0s past ready with 2-3
    // warriors inside the radius the WHOLE time): a LANDED CC stops the
    // bleeding — feared contact hitters come out of the modeled incoming
    // rate, so the post-CC snapshot really is safer and everything
    // downstream (TTD, urgency, heal sizing) sees it. The now-or-later
    // half of B16 (deferred CC priced equal to CC-now) is handled by the
    // UNIVERSAL future-slot decay at the beam level (B19) — CC was just
    // the first effect class caught postponing.
    if (proj.ccAppliedMs > 0)
    {
        float stoppedDps = 0.0f;
        auto ccOne = [&](WorldSnapshot::Foe& foe, float ccSec, float landProb)
        {
            if (ccSec <= 0.0f)
                return;
            // R18.1a: the MARGINAL lockdown. Price CC by what it adds BEYOND
            // the CC already on the target — max(0, newEnd - currentEnd) —
            // not its own full duration. R18.1 was blind to existing CC, so
            // Kidney and Blind both scored full on an already-stunned target
            // and fired immediately; the marginal self-sequences the chain
            // (Kidney ~0 during Cheap Shot, full as it expires — the CS->KS
            // chain landing naturally) and re-CCing a held target adds
            // nothing. foe.ccSec is the current remaining (live CC + this
            // plan's earlier slots, marched by the beam), so no R7 read is
            // needed for the lumped clock; per-CC-type granularity (a hard
            // stun over a breakable fear) is R7's refinement. The applied-
            // duration update below still uses the full ccSec.
            float const marginalCc = std::max(0.0f, ccSec - foe.ccSec);
            // P12: forcing-vs-landing. If this foe's break is up AND it
            // covers this mechanic, the CC is forced (baited), not landed —
            // it keeps FORCING_CC_FRAC of the value (burns their cooldown so
            // the next one lands) and does NOT remove them from the incoming
            // rate (they answer on the same tick). A universal item break
            // (trinket) covers anything; a spell answer (Fear Ward / WotF)
            // is treated as fear-family only. N4's per-lane clock is the
            // exact category split; this is the unit-level first slice.
            constexpr uint64 WARD_FORCEABLE = (1ULL << MECHANIC_FEAR)
                | (1ULL << MECHANIC_HORROR) | (1ULL << MECHANIC_CHARM)
                | (1ULL << MECHANIC_SLEEP);
            bool const answerCovers = foe.answerUniversal
                || (spec.mechanicMask & WARD_FORCEABLE);
            bool const forced = foe.answerReadySec <= ANSWER_READY_SEC && answerCovers;
            float const answerFactor = forced ? FORCING_CC_FRAC : 1.0f;

            // R14: which CC breaks on damage — reused by R18 to ask "is this a
            // HARD stun/root" and to devalue a breakable CC on the kill target.
            // The authoritative signal is the core's "removed by any damage"
            // aura interrupt flag (spec.breaksOnDamage); the mechanic set is
            // kept as a belt-and-braces fallback for anything the flag misses.
            // Blind used to slip through here — its confuse aura carries no
            // mechanic, so the mechanic-only test read it HARD and it scored a
            // full 10s lockdown on a 45%-HP focus, then broke in 0.4s.
            constexpr uint64 BREAKABLE_MECHANICS = (1ULL << MECHANIC_FEAR)
                | (1ULL << MECHANIC_KNOCKOUT) | (1ULL << MECHANIC_POLYMORPH)
                | (1ULL << MECHANIC_SAPPED) | (1ULL << MECHANIC_DISORIENTED)
                | (1ULL << MECHANIC_HORROR);
            bool const hardCC = !spec.breaksOnDamage
                && (spec.mechanicMask & BREAKABLE_MECHANICS) == 0;
            bool const isFocus = snap.focusFoeIdx >= 0
                && foe.guid == snap.foes[snap.focusFoeIdx].guid;

            // Existing HARD hold on this foe (a breakable CC doesn't "hold" —
            // it breaks on the next hit, so it never counts as stacking).
            float const existingHardHold = foe.ccBreakable ? 0.0f : foe.ccSec;

            // R18.1b: a BREAKABLE CC on the KILL TARGET is counterproductive —
            // you break it the instant you damage your own focus, and it
            // enables no kill — so it is suppressed on the focus, so a hard
            // stun (Cheap Shot) opens instead of a Blind you would break.
            // EXCEPTION (Mike): a breakable CC on the focus is still worth it
            // as an emergency INTERRUPT — if the focus is casting, the Blind
            // stops the cast — BUT only when no cheaper interrupt is up. The
            // cheapest interrupt is always Kick, so while a dedicated interrupt
            // is off cooldown (snap.interruptReady) the Blind stays waste even
            // on a casting focus (it broke a Greater Heal in fight ...544506
            // that Kick should have taken). Off the focus, breakable CC keeps
            // full peel value (fear the warrior off the healer, sheep off-lane).
            bool const ccInterruptsFocus = isFocus && foe.CastingNow() && !snap.interruptReady;
            bool const breakableFocusWaste = !hardCC && isFocus && !ccInterruptsFocus;

            // R18 Part 2 (the chain): do NOT stack a hard stun on a still-
            // hard-stunned kill target. A second stun landing while the first
            // has more than CHAIN_SEAM_SEC left is suppressed, so the greedy
            // per-tick choice builds combo points until the SEAM and lands a
            // full Kidney as Cheap Shot expires — the seamless CS->KS chain,
            // not the ~1s overlap the reopen kept showing. A stun over a
            // BREAKABLE fear is not stacking (existingHardHold = 0) and fires.
            // Only the CC-VALUE is gated: an ability whose worth is shatter
            // DAMAGE on a held target (mage Deep Freeze) still fires on its
            // kill term, so this does not break the intended shatter overlap.
            bool const chainDefer = hardCC && isFocus && existingHardHold > CHAIN_SEAM_SEC;

            float const ccValueMult = (breakableFocusWaste || chainDefer) ? 0.0f : 1.0f;

            // R13.x: a FINISHER (Kidney) spent at low CP wastes its potential —
            // scale its CC value by combo-point efficiency so the greedy per-
            // tick choice builds CP first (the depth-2 beam can't plan the
            // full build-to-5 sequence itself). Non-finishers (Cheap Shot) are
            // untouched (cpEff = 1); the stun-chain then reads Cheap Shot open,
            // build, Kidney at high CP as the opener expires.
            float cpEff = spec.needsComboPoints
                ? std::min(1.0f, float(foe.comboPoints) / FINISHER_EFFICIENT_CP)
                : 1.0f;
            // Kidney CP floor (Mike's "5 CP before Kidney"): a hard-CC finisher
            // below the floor is near-vetoed so the greedy tick builds up first.
            // The heal-interrupt lift is a TRADE, not a blank cheque — it only
            // applies when the focus is mid-heal AND in a kill window (low HP,
            // so the denied heal preserves an imminent kill). A 1-CP Kidney to
            // stop a heal on a 95%-HP healer with no pressure is a bad trade and
            // stays floored. Non-finishers and damage finishers keep the soft
            // ramp; this bites only the wasted-cooldown stun dump.
            bool const healInterruptWorth = FoeCastingHeal(foe) && foe.maxHp > 0.0f
                && foe.hp / foe.maxHp < HEAL_INTERRUPT_HP_FRAC;
            if (spec.needsComboPoints && hardCC && foe.comboPoints < FINISHER_CP_FLOOR
                && !healInterruptWorth)
                cpEff *= FINISHER_BELOW_FLOOR_MULT;
            // Whiff risk: a stun that misses/dodges applies no CC — expected
            // control value is the full value x P(land) (1.0 off the melee lane
            // or on a casting/stunned target where dodge/parry are disabled).
            terms.ccDenial += marginalCc * ThreatImminence(foe) * answerFactor
                * ccValueMult * cpEff * landProb;

            // R18.1: team-enabling value. A HARD stun/root on the KILL target
            // is worth the free-damage window it opens — the target held
            // still means every ally in reach hits ~100% (the doctrine: a
            // Cheap Shot -> Kidney of the kill target standing still dwarfs a
            // DoT on a free-moving one). A BREAKABLE CC earns none of this:
            // damaging it breaks it, so it enables no free damage. Priced by
            // the contact dealers (self + allies in reach of the held foe)
            // and discounted by the same answerFactor — they trinket out of
            // the window. This is what makes the control rogue open with
            // control instead of a bleed. Gated on !chainDefer so a stun
            // stacked inside an active hard stun earns no team-enable either
            // — it waits for the seam.
            if (hardCC && isFocus && !chainDefer)
            {
                int contactDealers = 1;     // self: a melee stun lands us on the target
                for (uint8 ai = 0; ai < snap.allyCount; ++ai)
                {
                    WorldSnapshot::Ally const& ally = snap.allies[ai];
                    if (!ally.alive || ally.ccSec > CC_ALLY_IDLE_SEC)
                        continue;
                    float const dx = ally.x - foe.x;
                    float const dy = ally.y - foe.y;
                    float const reach = ally.reachYd + CONTACT_MARGIN_YD;
                    if (dx * dx + dy * dy <= reach * reach)
                        ++contactDealers;
                }
                terms.ccDenial += marginalCc * KILL_ENABLE_PER_DEALER_SEC
                    * float(contactDealers) * answerFactor * cpEff * landProb;
            }

            // H2: a shooter with sight inside his reach is dealing, so
            // stopping him counts — same rule the melee-contact check has.
            bool const dealing = foe.distToSelf <= MELEE_CONTACT_YD
                || (foe.reachYd > MELEE_CONTACT_YD && foe.losToSelf && foe.distToSelf <= foe.reachYd);
            if (foe.ccSec <= 0.05f && dealing && !forced)
                stoppedDps += MELEE_HITTER_FRAC_PER_SEC * snap.selfMaxHp;
            foe.ccSec = std::max(foe.ccSec, ccSec);
            // R14: a PLANNED breakable CC stamps the advanced snapshot too,
            // or [Blind>Backstab] embargoes live CC but not its own line —
            // the exact sin runs 21/22 logged.
            if (!hardCC)
                foe.ccBreakable = true;
        };
        if (spec.selfAnchoredAoE)
        {
            // B20 (factor 3): per-VICTIM DR — the first victim's adjusted
            // duration said nothing about the others' DR states (a
            // half-DR'd warrior next to a fresh one was priced fresh).
            for (uint8 i = 0; i < snap.foeCount; ++i)
            {
                WorldSnapshot::Foe& foe = snap.foes[i];
                if (!foe.alive || !foe.losToSelf
                    || foe.distToSelf > spec.aoeRadiusYd - PBAOE_MARGIN_YD)
                    continue;
                Unit* victim = ObjectAccessor::FindPlayer(foe.guid);
                if (!victim || victim->IsImmunedToSpell(spec.info, bot))
                    continue;
                Projection const victimProj = Project(spec, bot, victim);
                if (!victimProj.veto)
                    ccOne(foe, float(victimProj.ccAppliedMs) / 1000.0f, victimProj.landProb);
            }
        }
        else if (cand.foeIdx >= 0)
            ccOne(snap.foes[cand.foeIdx], float(proj.ccAppliedMs) / 1000.0f, proj.landProb);

        snap.selfNetDps = std::max(0.0f, snap.selfNetDps - stoppedDps);
    }

    // 4. resourceCost — spend x scarcity, hinged on the pool left (rage
    // pooling gets its clock through the PREP/enabler machinery instead).
    // Live cost, not the cached book value: talent reductions (Hemo 30 not
    // 35) AND cost procs (Clearcasting/Shadow Trance making the next cast
    // free) only exist at decision time — a static value misprices both.
    int32 const liveCost = snap.specPowerCost[cand.specIdx];
    if (liveCost > 0 && snap.selfMaxPower > 0
        && spec.powerType == Powers(bot->getPowerType()))
    {
        float const costFrac = float(liveCost) / float(snap.selfMaxPower);
        float const afterFrac = std::clamp(float(snap.selfPower - liveCost)
            / float(snap.selfMaxPower), 0.0f, 1.0f);
        terms.resourceCost -= RESOURCE_SCARCITY_WEIGHT * costFrac * (1.0f - afterFrac);
        snap.selfPower = std::max(0, snap.selfPower - liveCost);

        // R16 (§6 pooling law): spending below the Kick/Gouge reserve is
        // the rogue who can't interrupt the heal — penalise the breach
        // fraction. The reactive buttons themselves are exempt (spending
        // ON the Kick is the point). The breach is measured against the
        // RESERVE, not max power: dropping a filler below the 25-energy Kick
        // money must actually cost ~a filler's worth, or it's no deterrent —
        // fight ...545149, a Hemo dumped her to 11 energy and the Penance kick
        // was then 2.6s late waiting on regen (the old max-power denominator
        // priced a full breach at 0.75, a rounding error). A high-value
        // finisher/burst spend still outbids the breach, so the seam and the
        // dump are unaffected — this only bites fillers in the default state.
        if (snap.resourceReserve > 0
            && !spec.HasRole(ROLE_INTERRUPT) && !spec.HasRole(ROLE_PEEL))
        {
            if (snap.selfPower < snap.resourceReserve)
            {
                bool const inBurstWindow = (bot->getClass() == CLASS_ROGUE && (bot->HasAura(51713) || bot->GetShapeshiftForm() == FORM_SHADOW_DANCE));
                bool const focusStunned = (snap.focusFoeIdx >= 0 && snap.foes[snap.focusFoeIdx].ccSec > 0.5f && !snap.foes[snap.focusFoeIdx].ccBreakable);
                bool const kickOnCd = !snap.interruptReady;
                // CONTROL IS THE WIN CONDITION vs a caster (Mike): Kick has no DR
                // and locks a school ~50% of the time on cooldown — a rogue that
                // can always Kick the next heal is hell for a healer. So the 25e
                // is SACRED against a live caster: keep the full breach weight
                // even inside the Dance burst window, where the exemption used to
                // let a filler/SnD dump her below Kick money and eat the next
                // heal (drill fight-4-...71052: SnD -> 11e in Dance, priest's
                // Penance 3 ticks later went un-Kicked). Sacred only while it
                // MATTERS — Kick ready AND the focus can cast (canHeal) AND is
                // NOT already hard-stunned (a stunned caster is casting nothing).
                bool const focusCanCast = snap.focusFoeIdx >= 0
                    && snap.foes[snap.focusFoeIdx].canHeal;
                bool const kickSacred = focusCanCast && snap.interruptReady && !focusStunned;
                float const breachWeight = kickSacred ? 40.0f
                    : (focusStunned || inBurstWindow || kickOnCd) ? 2.0f : 40.0f;
                float const under = float(snap.resourceReserve - snap.selfPower);
                terms.resourceCost -= breachWeight * (under / float(snap.resourceReserve));
            }
        }

        // (A) Energy pooling under a stun-lock (Mike's opportunity-cost point):
        // while the kill target is HELD, energy is not "free damage now" — it
        // is FUEL for the imminent burst (Ambush / 5-CP Eviscerate in the KS
        // window). A builder that reaches the same combo point for MORE energy
        // than the cheapest builder (Backstab 60e vs Hemorrhage 30e) is spending
        // burst fuel for no extra CP; charge the EXCESS at the pooling rate so
        // the cheap builder wins WHILE LOCKED — and only then. Outside a lock
        // the excess is unpriced and Backstab wins on raw damage, as it should.
        // This is the lightweight proxy for the real burst shadow-price (B);
        // one constant (POOL_BUILDER_ENERGY_VALUE) so it reverts cleanly.
        if (spec.grantsComboPoints > 0 && snap.minBuilderResourceCost > 0.0f
            && cand.foeIdx >= 0
            && snap.foes[cand.foeIdx].ccSec > CC_LOCK_MIN_SEC
            && !snap.foes[cand.foeIdx].ccBreakable)
        {
            float const floorCost = snap.minBuilderResourceCost * float(spec.grantsComboPoints);
            float const excess = float(liveCost) - floorCost;
            if (excess > 0.0f)
                terms.resourceCost -= POOL_BUILDER_ENERGY_VALUE * excess;
        }
    }
    if (proj.resourceDelta > 0 && spec.generatesPower == Powers(bot->getPowerType()))
    {
        // Rage is x10 in GetPower units vs effect values.
        int32 const gained = spec.generatesPower == POWER_RAGE
            ? proj.resourceDelta * 10
            : proj.resourceDelta;
        snap.selfPower = std::min(snap.selfMaxPower, snap.selfPower + gained);
    }

    // 5. interruptRisk — armed-and-able kick vs our visible hard cast,
    // priced as-if-fires (perfect info says he CAN; probability discounts
    // belong to the difficulty layer).
    if (plantSec > 0.1f && castSec > 0.1f)
    {
        for (uint8 i = 0; i < snap.foeCount; ++i)
        {
            WorldSnapshot::Foe const& foe = snap.foes[i];
            if (!foe.alive || foe.kickReadySec >= plantSec)
                continue;
            // B23 (run 11, both unpriced eaten kicks): LoS is NOT a kick
            // shield — a melee kicker 6y off behind the pillar walks out
            // and Pummels mid-plant (two kickers at t=7077 and t=10140
            // both read losToSelf=false at cast start and landed anyway).
            // Build-time LoS says where he IS, not where he'll be during
            // the plant; the marched distance gate below already excludes
            // anyone who genuinely cannot reach the cast in time.
            float const freeSec = std::max(0.0f, plantSec - foe.ccSec);
            if (foe.distToSelf > KICK_REACH_YD + foe.runSpeed * freeSec)
                continue;
            terms.interruptRisk -= INTERRUPT_WASTE_WEIGHT * plantSec
                + INTERRUPT_LOCKOUT_WEIGHT * KICK_LOCKOUT_SEC;
            break;      // one landed kick is the catastrophe; don't stack
        }
    }

    // 6. positionDeficit — stationary seconds beyond the exported window,
    // in movement's currency (the handshake). The PUSHED cast is the
    // real plant (B11).
    if (castSec > 0.0f && !spec.usableMoving)
    {
        float const over = std::max(0.0f, plantSec + CAST_SAFETY_MARGIN_SEC - snap.stayWindowSec);
        terms.positionDeficit -= over * POSITION_DEFICIT_RATE;
    }

    // State the projection changes beyond numbers: posture, teleports.
    if (spec.grantsStanceMask)
        snap.selfStanceMask = spec.grantsStanceMask;

    // R13 + SnD law: march the combo pool on whichever foe holds the points
    // (cpFoeIdx routes a self-targeted finisher to the focus). A finisher
    // consumes it (priced above at the pre-consume count); a builder awards its
    // points so a later finisher in the same line sees them.
    if (cpFoeIdx >= 0)
    {
        WorldSnapshot::Foe& foe = snap.foes[cpFoeIdx];
        if (spec.needsComboPoints)
            foe.comboPoints = 0;
        else if (spec.grantsComboPoints > 0)
            foe.comboPoints = uint8(std::min(5, int32(foe.comboPoints) + int32(spec.grantsComboPoints)));
    }
    if (proj.distanceClosedYd > 0.0f && cand.foeIdx >= 0)
    {
        // Finding B3: closing distance IS kill progress for a melee — the
        // yards a teleport erases are chase-seconds the target no longer
        // has, priced in the shared time currency (a landed closer must
        // outbid the incumbent MOVE line, which it structurally could not
        // while only its trivial impact damage counted).
        terms.killProgress += std::min(
            proj.distanceClosedYd / std::max(snap.foes[cand.foeIdx].runSpeed, 0.1f), CLOSER_VALUE_CAP_SEC);

        snap.selfX = proj.selfPosAfter.GetPositionX();
        snap.selfY = proj.selfPosAfter.GetPositionY();
        snap.foes[cand.foeIdx].distToSelf = 0.0f;

        // B20 (factor 4): post-teleport stay-window = the marched-approach
        // clock at the LANDING spot — min time for any OTHER enemy to
        // reach it (travel + their remaining CC). The old hard zero made
        // every closer read as landing in instant danger, taxing Charge
        // lines with a positional emergency that usually isn't there.
        // (The cover-aware MovePlanner score stays the future upgrade.)
        float window = MoveBudget::FREE_SEC;
        for (uint8 i = 0; i < snap.foeCount; ++i)
        {
            if (i == uint8(cand.foeIdx) || !snap.foes[i].alive)
                continue;
            WorldSnapshot::Foe const& other = snap.foes[i];
            float const dist = std::hypot(other.x - snap.selfX, other.y - snap.selfY);
            // H2: a ranged foe's window opens at his reach (with sight).
            float const reach = other.reachYd > MELEE_CONTACT_YD && other.losToSelf
                ? other.reachYd
                : MELEE_CONTACT_YD;
            window = std::min(window,
                std::max(0.0f, dist - reach) / std::max(other.runSpeed, 0.1f) + other.ccSec);
        }
        snap.stayWindowSec = window;
    }

    // The button's own cooldown starts; a projected self-buff also arms
    // its own aura gate (the standing-aura rule the live build reads from
    // real auras — without this, [renew>renew] enumerates).
    uint32 const cdMs = std::max(spec.info->RecoveryTime, spec.info->CategoryRecoveryTime);
    if (cand.specIdx < WorldSnapshot::MAX_SPECS)
    {
        snap.specReadySec[cand.specIdx] = std::max(snap.specReadySec[cand.specIdx], float(cdMs) / 1000.0f);
        // Absorb spells are exempt: their refresh is legal while standing
        // and worth exactly the absorbGain delta (B18). Ally-target casts
        // are exempt too — the gate array models the SELF-target aura
        // (renew on the mate must not block renew on self; the mate-side
        // gate is the live read at enumeration). Run 16: HOSTILE duration
        // spells stamp too — [SW:P>SW:P] credited the full DoT twice (the
        // [HS>HS] bug's spell twin), and the warriors' Rend result=134
        // refusals were the server enforcing the same standing-aura rule
        // the model was missing. Single hostile lane = the focus, so the
        // per-spec stamp is honest until multi-target DoT spreading.
        if (spec.info->GetMaxDuration() > 0 && !spec.HasKind(EffectKind::Absorb)
            && cand.allyIdx < 0)
            snap.specGateSec[cand.specIdx] = std::max(snap.specGateSec[cand.specIdx],
                float(spec.info->GetMaxDuration()) / 1000.0f);
        // W10-lite: a pressed swing-rider occupies the melee slot until
        // the swing lands — stub the period until the real swing clock
        // exists, so [HS>HS] can't credit two swings for one.
        if (spec.onNextSwing)
            snap.specReadySec[cand.specIdx] = std::max(snap.specReadySec[cand.specIdx],
                SWING_RIDER_STUB_SEC);
    }

    chargeBleed(busySec);
    // Overcap charged on the POST-spend pool: a builder that just paid 30
    // energy has 30 headroom and soaks the GCD's regen (no penalty), while a
    // non-energy or free cast that left the bar full still eats the waste.
    chargeOvercap(busySec);
    snap.Advance(busySec);
    return busySec;
}

std::string LineText(PlanLine const& line)
{
    std::string text = "[";
    for (uint8 i = 0; i < line.len; ++i)
    {
        if (i)
            text += ">";
        Action const& act = line.acts[i];
        switch (act.kind)
        {
            case ActKind::CAST:
            case ActKind::PREP:
                text += Acore::StringFormat("{}{}", act.kind == ActKind::PREP ? "prep:" : "", act.spellId);
                break;
            case ActKind::HOLD:
                text += Acore::StringFormat("hold:{}({:.1f}s)", act.holdClockTag, act.durSec);
                break;
            case ActKind::MOVE:
                text += "MOVE";
                break;
        }
    }
    text += "]";
    return text;
}

std::string TermsText(TermBreakdown const& t)
{
    return Acore::StringFormat(
        "terms{{surv:{:+.1f} kill:{:+.1f} cc:{:+.1f} res:{:+.1f} irisk:{:+.1f} pos:{:+.1f} inc:{:+.1f} hold:{:+.1f} mana:{:+.1f} util:{:+.1f}}}",
        t.selfSurvival, t.killProgress, t.ccDenial, t.resourceCost,
        t.interruptRisk, t.positionDeficit, t.incumbency, t.holdPayoff, t.manaWar, t.utility);
}

// The alt's computed why: the term where it loses most to the winner.
char const* WorstDeltaTerm(TermBreakdown const& winner, TermBreakdown const& alt)
{
    struct Pair
    {
        char const* name;
        float delta;
    };
    Pair const pairs[] =
    {
        { "surv", alt.selfSurvival - winner.selfSurvival },
        { "kill", alt.killProgress - winner.killProgress },
        { "cc", alt.ccDenial - winner.ccDenial },
        { "res", alt.resourceCost - winner.resourceCost },
        { "irisk", alt.interruptRisk - winner.interruptRisk },
        { "pos", alt.positionDeficit - winner.positionDeficit },
        { "inc", alt.incumbency - winner.incumbency },
        { "hold", alt.holdPayoff - winner.holdPayoff },
        { "mana", alt.manaWar - winner.manaWar },
        { "util", alt.utility - winner.utility },
    };
    Pair const* worst = &pairs[0];
    for (Pair const& pair : pairs)
        if (pair.delta < worst->delta)
            worst = &pair;
    return worst->name;
}

WorldSnapshot BuildSnapshot(Player* bot, BotState const& state, Perception const& truth,
    AbilityBook const& book)
{
    WorldSnapshot snap;
    snap.selfX = bot->GetPositionX();
    snap.selfY = bot->GetPositionY();
    snap.selfZ = bot->GetPositionZ();
    snap.selfHp = float(bot->GetHealth());
    snap.selfMaxHp = float(bot->GetMaxHealth());
    snap.selfPower = bot->GetPower(Powers(bot->getPowerType()));
    snap.selfMaxPower = std::max(1, int32(bot->GetMaxPower(Powers(bot->getPowerType()))));
    ShapeshiftForm const form = bot->GetShapeshiftForm();
    snap.selfStanceMask = form ? 1u << (form - 1) : 0;
    // Shadow Dance grants the stealth-opener suite (Ambush/Cheap Shot/Garrote/
    // Sap): the core allows them in Dance, but snapshot-land StanceAllows is
    // pure mask arithmetic (the Dance bit != the stealth bit) and filtered
    // Ambush out of enumeration entirely — she Danced then fell to Backstab/Hemo
    // filler, "the weakest Ambushes ever" (drill fight-2-...41292). Mirror the
    // game: while in Dance, set the stealth bit too so those openers enumerate.
    // The live CheckT1 (core CheckShapeshift) stays the authority on the cast.
    if (form == FORM_SHADOW_DANCE)
        snap.selfStanceMask |= 1u << (FORM_STEALTH - 1);

    if (UnitTrack const* self = truth.Track(bot->GetGUID()))
    {
        snap.selfNetDps = self->dps;
        snap.selfCcSec = float(self->ccdRemainingMs) / 1000.0f;
    }

    // B13: standing school-absorb (shield up = pushback coverage).
    for (AuraEffect const* effect : bot->GetAuraEffectsByType(SPELL_AURA_SCHOOL_ABSORB))
        snap.selfAbsorb += float(std::max(0, effect->GetAmount()));

    // Run 18: silence is a GATE CLOCK (B16), never a surprise — a priest
    // bot spent a second proposing shadow/holy casts under a Gag Order silence
    // (four SILENCED oracle-misses riding the backoff). Kick school-
    // lockouts already surface through the cooldown read below (core
    // ProhibitSpellSchool writes real spell cooldowns); only the silence
    // AURA is invisible to clocks, so it folds into the hard gate and the
    // plan may hold/reposition for the unlock like any other countdown.
    float silenceSec = 0.0f;
    for (AuraType type : { SPELL_AURA_MOD_SILENCE, SPELL_AURA_MOD_PACIFY_SILENCE })
        for (AuraEffect const* effect : bot->GetAuraEffectsByType(type))
            if (effect->GetBase()->GetDuration() > 0)
                silenceSec = std::max(silenceSec, float(effect->GetBase()->GetDuration()) / 1000.0f);

    snap.stayWindowSec = state.budget.computedMs ? state.budget.stayWindowSec : MoveBudget::FREE_SEC;
    snap.repositionGainSec = state.budget.repositionGainSec;

    // Own clocks: cooldown + GCD in the soft clock; aura gates (standing
    // Renew, Weakened Soul) in the HARD clock (B16: gates are clocks,
    // not filters — a gated cast is "castable in X seconds", plannable and
    // holdable-for, never invisible). Power gates live against the
    // snapshot pool, which is exactly what lets a slot-1 Bloodrage unlock
    // a slot-2 Intercept.
    std::span<AbilitySpec const> const specs = book.Specs();
    // Run 16: hostile aura gates read the FOCUS (a standing SW:P/Rend is
    // a countdown to refreshability, same clock family as Weakened Soul)
    // — nullptr only when no focus resolves.
    Unit* focusUnit = state.directive.focus
        ? ObjectAccessor::FindPlayer(state.directive.focus)
        : nullptr;
    for (uint32 i = 0; i < specs.size() && i < WorldSnapshot::MAX_SPECS; ++i)
    {
        uint32 const cdMs = bot->HasSpellCooldown(specs[i].spellId)
            ? bot->GetSpellCooldownDelay(specs[i].spellId)
            : 0;
        uint32 const gcdMs = bot->GetGlobalCooldownMgr().GetGlobalCooldown(specs[i].info);
        snap.specReadySec[i] = float(std::max(cdMs, gcdMs)) / 1000.0f;
        snap.specGateSec[i] = AuraGateRemainingSec(specs[i], bot,
            specs[i].hostile ? focusUnit : bot);
        if (silenceSec > 0.0f && specs[i].info->PreventionType == SPELL_PREVENTION_TYPE_SILENCE)
            snap.specGateSec[i] = std::max(snap.specGateSec[i], silenceSec);

        // Live power cost — the number the player actually pays. The cached
        // book cost is unreliable (raw DBC ManaCost ignores the talent
        // SPELLMOD_COST reduction, e.g. Hemo 35->30, and a build-time
        // POWER_COST_MULTIPLIER read can freeze the cost to 0). Recompute
        // against the live bot here, only for our own power type; -1 marks
        // "not a spendable cost" (heals, other-pool, free abilities).
        snap.specPowerCost[i] = (specs[i].powerType == Powers(bot->getPowerType()))
            ? specs[i].info->CalcPowerCost(bot, specs[i].school)
            : -1;

        // (A) Cheapest builder, in energy-per-combo-point: the floor the
        // pooling penalty charges against (a builder that reaches the same CP
        // for MORE energy is burning burst fuel while the target is locked).
        if (specs[i].grantsComboPoints > 0 && snap.specPowerCost[i] > 0)
        {
            float const perCp = float(snap.specPowerCost[i]) / float(specs[i].grantsComboPoints);
            if (snap.minBuilderResourceCost <= 0.0f || perCp < snap.minBuilderResourceCost)
                snap.minBuilderResourceCost = perCp;
        }

        if (specs[i].HasRole(ROLE_INTERRUPT) && snap.specPowerCost[i] > 0 && cdMs == 0)
        {
            int32 const reserveWithMargin = int32(snap.specPowerCost[i]) + 15;
            snap.resourceReserve = snap.resourceReserve == 0
                ? reserveWithMargin
                : std::min(snap.resourceReserve, reserveWithMargin);
        }

        if (specs[i].HasRole(ROLE_INTERRUPT) && cdMs == 0)
            snap.interruptReady = true;

        if (specs[i].needsComboPoints && specs[i].HasKind(EffectKind::CC)
            && cdMs == 0)
        {
            snap.controlFinisherReady = true;
            if (focusUnit && specs[i].drGroup
                && focusUnit->GetDiminishing(DiminishingGroup(specs[i].drGroup))
                    == DIMINISHING_LEVEL_1)
                snap.controlFinisherFresh = true;
        }
    }

    for (UnitTrack const& enemy : truth.OpponentsOf(state.team))
    {
        if (snap.foeCount >= WorldSnapshot::MAX_UNITS)
            break;
        // Stealth honesty (no seeing-through-stealth cheat): a stealthed
        // enemy THIS bot cannot actually detect is invisible to it and must
        // not enter the foe list at all — otherwise the bot reacts (repositions,
        // pre-fears, shields) to a unit it has no vision of. CanSeeOrDetect
        // applies the real detection rules (range, facing, stealth level);
        // the moment the rogue opens, stealth drops and it becomes a normal
        // foe. Detection is per-observer, which is why the gate lives here
        // (bot-specific) and not in the shared PerceptionView. A future
        // top-tier "cheat" difficulty could bypass this deliberately.
        if (enemy.stealthed)
        {
            Player* seen = ObjectAccessor::FindPlayer(enemy.guid);
            if (!seen || !bot->CanSeeOrDetect(seen))
                continue;
        }
        WorldSnapshot::Foe& foe = snap.foes[snap.foeCount++];
        foe.guid = enemy.guid;
        foe.alive = enemy.alive;
        foe.x = enemy.pos.GetPositionX();
        foe.y = enemy.pos.GetPositionY();
        foe.netDps = enemy.dps;
        foe.canHeal = enemy.canHeal;    // lock-then-burst: heal-back discount
        foe.runSpeed = enemy.runSpeed;
        foe.reachYd = enemy.reachYd;
        foe.distToSelf = bot->GetExactDist2d(&enemy.pos);
        foe.ccSec = float(enemy.ccdRemainingMs) / 1000.0f;
        foe.ccBreakable = enemy.ccdBreakable;
        foe.comboPoints = bot->GetComboPoints(enemy.guid);   // R13: live CP on this foe
        foe.answerReadySec = enemy.answerReadyInSec;          // P12: forcing-vs-landing CC clock
        foe.answerUniversal = enemy.hasItemBreak;             // N3: a trinket in the answer set clears any mechanic
        // Stage A: the mitigation model — the eHP/TTK clock now reads the foe's
        // standing shield/DR/immunity and its next-defensive clock (A1/A2/A3).
        foe.absorb = enemy.defAbsorb;
        foe.drPct = enemy.defDrPct;
        foe.immuneSec = enemy.defImmuneSec;
        foe.shieldExpirySec = enemy.shieldExpirySec;
        foe.reshieldLockSec = enemy.reshieldLockSec;
        foe.defenseReadySec = enemy.defenseReadyInSec;
        foe.kickReadySec = enemy.kickReadyInSec;
        foe.closerReadySec = enemy.closerReadyInSec;
        foe.castRemainSec = float(enemy.castRemainMs) / 1000.0f;
        foe.castSpellId = enemy.castSpellId;
        foe.castChanneled = enemy.castChanneled;
        foe.losToSelf = truth.RayLoS(bot->GetPosition(), enemy.pos);
        if (Player* foePlayer = ObjectAccessor::FindPlayer(enemy.guid))
        {
            foe.hp = float(foePlayer->GetHealth());
            foe.maxHp = float(foePlayer->GetMaxHealth());
            // R3.1: the bot is in the foe's frontal arc iff the foe faces it
            // — the same M_PI arc the core's positional gate uses.
            foe.selfInArc = foePlayer->HasInArc(float(M_PI), bot);
        }
        else
        {
            foe.hp = enemy.healthPct * 20000.0f;
            foe.maxHp = 20000.0f;
        }
    }

    // R18: the kill target — a hard stun on it earns the team-enabling
    // value. Focus if set, else the nearest alive foe (FocusFoeIdx's rule).
    snap.focusFoeIdx = FocusFoeIdx(snap, state.directive.focus);

    // SnD law: is a sustained offensive self-buff DUE for maintenance? Detected
    // generically — a combo-point self-buff (needsComboPoints + selfBuff), no
    // spell named — so any class's equivalent qualifies. Due only in the
    // DEFAULT state: it is DOWN, she is NOT stealthed (that is opener posture),
    // the focus is NOT under a hard lock she is bursting into (the stun-dump
    // window), she is NOT pooling a control finisher, the focus is NOT nearly
    // dead, and she holds >=1 combo point to spend. Suppressed everywhere else.
    snap.maintainSustainedDue = false;
    if (snap.focusFoeIdx >= 0 && !bot->HasStealthAura() && !snap.controlFinisherFresh)
    {
        WorldSnapshot::Foe const& ff = snap.foes[snap.focusFoeIdx];
        bool const bursting = ff.ccSec > CC_LOCK_MIN_SEC && !ff.ccBreakable;
        bool const nearKill = ff.maxHp > 0.0f
            && ff.hp <= ff.maxHp * SUSTAINED_BUFF_KILL_SUPPRESS_FRAC;
        if (ff.alive && ff.comboPoints >= 1 && !bursting && !nearKill)
            for (uint32 i = 0; i < specs.size() && i < WorldSnapshot::MAX_SPECS; ++i)
                if (specs[i].needsComboPoints && specs[i].selfBuff
                    && !bot->HasAura(specs[i].spellId))
                {
                    snap.maintainSustainedDue = true;
                    break;
                }
    }

    // W9/P2 — the ally lane: triage state for everyone on the team but
    // self. Empty in the solo drills; live in the pair drill and 2v2.
    for (UnitTrack const& mate : truth.Team(state.team))
    {
        if (mate.guid == bot->GetGUID() || snap.allyCount >= WorldSnapshot::MAX_UNITS)
            continue;
        WorldSnapshot::Ally& ally = snap.allies[snap.allyCount++];
        ally.guid = mate.guid;
        ally.alive = mate.alive;
        ally.netDps = mate.dps;
        ally.distToSelf = bot->GetExactDist2d(&mate.pos);
        ally.ccSec = float(mate.ccdRemainingMs) / 1000.0f;
        ally.losToSelf = truth.RayLoS(bot->GetPosition(), mate.pos);
        ally.x = mate.pos.GetPositionX();       // R18: contact-window compute
        ally.y = mate.pos.GetPositionY();
        ally.reachYd = mate.reachYd;
        if (Player* matePlayer = ObjectAccessor::FindPlayer(mate.guid))
        {
            ally.hp = float(matePlayer->GetHealth());
            ally.maxHp = float(matePlayer->GetMaxHealth());
        }
        else
        {
            ally.hp = mate.healthPct * 20000.0f;
            ally.maxHp = 20000.0f;
        }
    }

    return snap;
}
}

void RequestPlanExplain(ObjectGuid bot)
{
    ExplainRequests().insert(bot);
}

CastOrder DecisionEngine::Decide(Player* bot, BotState& state, PerceptionView const& view,
    uint8 searchDepth, FightLog& log)
{
    Standing& standing = _standing[bot->GetGUID()];
    ++standing.ageTicks;
    state.castBid = CastBid();

    if (!view.truth)
        return {};

    AbilityBook const* book = BookFor(bot);
    Kit const* kit = KitFor(bot->getClass(), 0);
    if (!book || book->Specs().empty())
        return {};

    // ---- mid-cast bookkeeping (remaining time is tracked, not readable).
    Spell* current = bot->GetCurrentSpell(CURRENT_GENERIC_SPELL);
    bool const casting = bot->HasUnitState(UNIT_STATE_CASTING) && current;
    uint32 const nowMs = getMSTime();
    float castRemainSec = 0.0f;
    if (casting)
    {
        if (standing.castSpellId != current->GetSpellInfo()->Id)
        {
            standing.castSpellId = current->GetSpellInfo()->Id;
            standing.castStartMs = nowMs;
        }
        float const totalSec = float(current->GetCastTime()) / 1000.0f;
        castRemainSec = std::max(0.0f,
            totalSec - float(getMSTimeDiff(standing.castStartMs, nowMs)) / 1000.0f);
    }
    else
        standing.castSpellId = 0;

    // ---- two-speed: is this a decision point? ----
    uint32 const gcdRemainMs = bot->GetGlobalCooldownMgr().GetGlobalCooldown(book->Specs()[0].info);

    bool anyCcd = false;
    bool closerArmed = false;
    bool kickArmed = false;
    bool anyCasting = false;
    for (UnitTrack const& enemy : view.truth->OpponentsOf(state.team))
    {
        if (!enemy.alive)
            continue;
        anyCcd |= enemy.ccd;
        closerArmed |= enemy.closerReadyInSec <= 0.0f;
        kickArmed |= enemy.kickReadyInSec <= 0.0f;
        anyCasting |= enemy.castingNow;
    }

    // The GCD edge alone would re-search every tick while idle (no gcd
    // running): MOVE/HOLD emissions stamp busyUntilMs so a yielded slot
    // stays yielded for its duration unless an invalidation fires.
    bool const slotFree = nowMs + DECIDE_EDGE_MS >= standing.busyUntilMs;
    bool const decidePoint = !standing.has
        || (!casting && gcdRemainMs <= DECIDE_EDGE_MS && slotFree)
        || (casting && castRemainSec * 1000.0f <= float(DECIDE_EDGE_MS))
        || std::fabs(float(bot->GetHealth()) - standing.lastHp) > HP_SHOCK_FRAC * float(bot->GetMaxHealth())
        || state.directive.focus != standing.lastFocus
        || anyCcd != standing.lastAnyCcd
        || closerArmed != standing.lastCloserArmed
        || kickArmed != standing.lastKickArmed
        // A foe beginning (or ending) a cast/channel is a decision point: an
        // interrupt is only enumerable while the victim is casting, and a
        // kick bot that waits out its two-speed cadence lets ticks of a
        // Penance through. Reacting on the transition kicks the first tick.
        || anyCasting != standing.lastAnyCasting
        || (standing.neededWindowSec > 0.0f && state.budget.computedMs
            && state.budget.stayWindowSec < standing.neededWindowSec)
        // B16: a button unlocking (cooldown end, Renew expiry,
        // Weakened Soul off) is a decision point — run 7's renews came
        // back 500-900ms late because expiry wasn't an edge and the
        // planner drifted on MOVE pacing until something else woke it.
        // The refresh now fires on the first tick that confirms the gate
        // open.
        || (standing.nextClockEdgeMs && nowMs >= standing.nextClockEdgeMs)
        // The stealth opener window is measured in single ticks: the rogue
        // reaches Cheap Shot range AND line of sight AND stealth for one tick
        // before a stray DoT/AoE strips it (drill fight-4-1784426110: in-range
        // + LoS + stealthed at t=309, the enemy priest's SW:P broke stealth at
        // t=310 — the opener never got a search). The two-speed slot stamp let
        // that decisive tick coast on a standing MOVE. While stealthed, decide
        // EVERY tick: the window is too short to pace, and searching every tick
        // lets Premeditation (30y) fire on the approach and Cheap Shot fire the
        // instant range + LoS align. Stealth is self-limiting — the opener ends
        // it — so the extra searches are bounded to the pre-engage seconds.
        || bot->HasStealthAura()
        || getMSTimeDiff(standing.sinceMs, nowMs) > STANDING_MAX_AGE_MS;

    auto noteState = [&]
    {
        standing.sinceMs = nowMs;
        standing.lastHp = float(bot->GetHealth());
        standing.lastFocus = state.directive.focus;
        standing.lastAnyCcd = anyCcd;
        standing.lastCloserArmed = closerArmed;
        standing.lastKickArmed = kickArmed;
        standing.lastAnyCasting = anyCasting;
    };

    // Cheap path: keep the standing order; the executor re-verifies it.
    if (!decidePoint)
    {
        state.plan.ageTicks = standing.ageTicks;
        KeepBidAlive(*book, bot, state.order.cast, state.castBid, standing.lastBidValue);
        return state.order.cast;
    }

    // ---- full search ----
    int64 const searchStart = NowUs();
    bool const explain = ExplainRequests().erase(bot->GetGUID()) > 0;
    TermWeights weights = WeightsFor(state.directive.objective);
    ApplyAggression(weights, state.directive.aggression);
    WorldSnapshot root = BuildSnapshot(bot, state, *view.truth, *book);

    // B24 (run 12, the back-to-back Flash Heals): inside the pre-queue
    // window the in-flight cast is COMMITTED — it lands before anything
    // planned here can start, so the plan must see its landing. Without
    // this the decide 50ms before completion priced the follow-up on the
    // stale bar (0.65 when the finishing heal made it 0.83) and ordered
    // a second Flash Heal that completed at 100% as pure overheal, mana
    // gone. Same model class as B18: banked survival the bar doesn't
    // show yet. ONLY inside the pre-queue window: at a mid-cast decide
    // the abort is still live, and a challenger that wins the abort-
    // compare cancels this very heal — banking it there would hand every
    // alternative the heal it is about to kill (B10's rigged compare,
    // inverted). Self-target scope for now (ally lanes arrive with W9).
    if (casting && castRemainSec * 1000.0f <= float(DECIDE_EDGE_MS))
        if (AbilitySpec const* inFlight = SpecByResolved(*book, standing.castSpellId))
            if (!inFlight->hostile && current->m_targets.GetUnitTarget() == bot)
            {
                Projection const proj = Project(*inFlight, bot, bot);
                if (!proj.veto)
                    root.selfHp = std::min(root.selfMaxHp,
                        root.selfHp + (proj.healLo + proj.healHi) * 0.5f);
            }

    // B16: arm the next unlock edge — the earliest own-button clock
    // (cooldown or aura gate) still running. The gap between full
    // searches is bounded by this, so an expiring Renew or Weakened Soul
    // meets a fresh search on its opening tick.
    standing.nextClockEdgeMs = 0;
    for (uint32 i = 0; i < book->Specs().size() && i < WorldSnapshot::MAX_SPECS; ++i)
    {
        float const unlockSec = std::max(root.specReadySec[i], root.specGateSec[i]);
        if (unlockSec <= 0.10f)
            continue;
        uint32 const edgeMs = nowMs + uint32(unlockSec * 1000.0f);
        if (!standing.nextClockEdgeMs || edgeMs < standing.nextClockEdgeMs)
            standing.nextClockEdgeMs = edgeMs;
    }

    std::vector<Cand> cands;
    cands.reserve(16);
    EnumerateCands(root, *book, bot, state, true, cands);

    // Oracle-refusal backoff: a button the server just refused is greyed
    // — the search must not re-pick it while the model gap that caused
    // the refusal still stands (the ORACLE-MISS line is the bug report;
    // the backoff is what keeps the report from starving the slot).
    if (!standing.refusedUntilMs.empty())
        std::erase_if(cands, [&](Cand const& c)
        {
            if (!c.spec)
                return false;
            auto const it = standing.refusedUntilMs.find(c.spec->spellId);
            return it != standing.refusedUntilMs.end() && nowMs < it->second;
        });

    uint32 projections = 0;
    float bestMoving = 0.0f;    // best line free to move NOW (bid baseline)

    // Run-11 tracer: a ready PBAoE CC the argmax then passes over is the
    // B16 postponement signature, and its depth-1 evaluation is about to
    // be sorted out of the beam — remember it here so CC-PASS can print
    // the score it lost with (all-zero terms + res:-0.5 = projection
    // veto, small cc = DR/imminence, no entry at all = enumeration gate).
    uint32 ccPassSpellId = 0;
    float ccPassScore = 0.0f;
    TermBreakdown ccPassTerms;

    // Run 16: when the sorted beam's top-4 are ALL unemittable (racial /
    // Inner-Focus lines riding banked motion), the old path stalled 500ms
    // emitting nothing — during HER burst window. The depth-1 MOVE node
    // is kept aside as the always-emittable fallback: a healer under
    // fire kites, she does not freeze.
    Node moveFallback;
    bool hasMoveFallback = false;

    std::vector<Node> beam;
    beam.reserve(cands.size());
    for (Cand const& cand : cands)
    {
        if (projections >= MAX_PROJECTIONS)
            break;
        ++projections;

        Node node;
        node.snap = root;
        float const dur = EvalAction(cand, node.snap, bot, node.line.terms);

        Action& act = node.line.acts[0];
        act.kind = cand.kind;
        act.spellId = cand.spec ? cand.spec->spellId : 0;
        act.target = cand.target;
        act.startSec = 0.0f;
        act.durSec = dur;
        act.holdClockTag = cand.holdTag;
        node.line.len = 1;

        // Incumbency (A19b) + the kit-order tie-break prior.
        if (standing.has && standing.line.len && standing.line.acts[0].kind == act.kind
            && standing.line.acts[0].spellId == act.spellId)
            node.line.terms.incumbency += INCUMBENT_LINE_BONUS_SEC;
        if (cand.spec && kit)
            for (uint32 e = 0; e < kit->entries.size(); ++e)
                if (kit->entries[e].spellId == cand.spec->decl->spellIdR1)
                {
                    node.line.terms.incumbency += float(kit->entries.size() - e) * KIT_ORDER_PRIOR_SEC;
                    break;
                }

        node.weighted = Weighted(node.line.terms, weights);
        node.firstTerms = node.line.terms;

        if (cand.kind == ActKind::CAST && cand.spec && cand.spec->selfAnchoredAoE
            && cand.spec->HasKind(EffectKind::CC))
        {
            ccPassSpellId = cand.spec->spellId;
            ccPassScore = node.weighted;
            ccPassTerms = node.line.terms;
        }

        bool const freeToMove = cand.kind == ActKind::MOVE
            || (cand.spec && cand.spec->usableMoving);
        if (freeToMove)
            bestMoving = std::max(bestMoving, node.weighted);

        if (cand.kind == ActKind::MOVE && !cand.spec)
        {
            moveFallback = node;
            hasMoveFallback = true;
        }

        beam.push_back(std::move(node));
    }

    if (beam.empty())
    {
        noteState();
        standing.has = false;
        return {};
    }

    std::sort(beam.begin(), beam.end(), [](Node const& a, Node const& b) { return a.weighted > b.weighted; });
    if (beam.size() > BEAM_WIDTH)
        beam.resize(BEAM_WIDTH);

    // Depth 2+: expand each survivor with its best follow-up on the
    // ADVANCED snapshot. B20 (factor 1): searchDepth counts BUSY slots
    // (GCDs/casts); off-GCD presses are free and keep the node eligible,
    // so [prep:battle>Charge>MS] is one frame + one GCD and fits at
    // depth 2. Passes are bounded by MAX_DEPTH acts total. MOVE is
    // always a follow-up option, so pure depth-1 value never loses by
    // being expanded.
    if (searchDepth >= 2)
    {
        std::vector<Cand> cands2;
        bool expanded = true;
        while (expanded)
        {
            expanded = false;
            for (Node& node : beam)
            {
                if (node.closed || node.line.len >= PlanLine::MAX_DEPTH
                    || BusySlots(node.line) >= searchDepth
                    || node.snap.nowSec >= PLAN_HORIZON_SEC || projections >= MAX_PROJECTIONS)
                    continue;

                EnumerateCands(node.snap, *book, bot, state, false, cands2);

                // Finding B19 (run 9: [MOVE>renew] stood 13s at 80% hp,
                // renew never fired — the B16 postponement shape, third
                // effect class). Structural rule replacing the per-effect
                // patches: ALL future-slot value decays with its start
                // time. Value deliverable now is worth more now; a
                // deferred promise fades toward the horizon, so parking a
                // live cast behind a rolling MOVE can never beat casting
                // it.
                float const futureMult = std::clamp(
                    1.0f - node.snap.nowSec / PLAN_HORIZON_SEC, 0.0f, 1.0f);

                float bestGain = 0.0f;
                TermBreakdown bestTerms;
                Action bestAct;
                WorldSnapshot bestSnap;
                bool found = false;
                for (Cand const& cand : cands2)
                {
                    if (projections >= MAX_PROJECTIONS)
                        break;
                    ++projections;

                    WorldSnapshot after = node.snap;
                    TermBreakdown terms;
                    float const dur = EvalAction(cand, after, bot, terms);
                    float const gain = Weighted(terms, weights) * futureMult;
                    if (!found || gain > bestGain)
                    {
                        found = true;
                        bestGain = gain;
                        bestTerms = terms;
                        bestSnap = after;
                        bestAct.kind = cand.kind;
                        bestAct.spellId = cand.spec ? cand.spec->spellId : 0;
                        bestAct.target = cand.target;
                        bestAct.startSec = node.snap.nowSec;
                        bestAct.durSec = dur;
                        bestAct.holdClockTag = cand.holdTag;
                    }
                }
                // A follow-up must EARN its slot: zero-gain expansions
                // (typically MOVE-on-MOVE) close the node instead of
                // padding the line.
                if (found && bestGain > 0.0f)
                {
                    node.line.acts[node.line.len++] = bestAct;
                    node.line.terms.Add(bestTerms);
                    node.weighted += bestGain;
                    node.snap = bestSnap;
                    expanded = true;
                }
                else
                    node.closed = true;
            }
        }
        std::sort(beam.begin(), beam.end(), [](Node const& a, Node const& b) { return a.weighted > b.weighted; });
    }

    // Finding B2 (A16 relearned by the engine): a PREP that burns a REAL
    // cooldown is only emittable when its line's next slot is a cast it
    // actually serves — Bloodrage at the gates scored +0.04 of pure
    // kit-order prior and torched 60s of rage economy for nothing.
    // Cooldown-less postures (stance camping) stand on their own.
    //
    // Finding B5 (the gates-open Flash Heal spam): incumbency and the
    // kit-order prior are TIE-BREAKS, never reasons — a cast line must
    // carry real term value or the GCD stays empty. Ten full-health hard
    // casts at the gates rode +0.02 of prior over MOVE's 0.00, planting
    // her mid-sprint ("what's she doing?" — this).
    // Run 15: OOC camping means STAYING in the doctrine posture, not
    // flipping — 33 pre-combat stance swaps rode the out-of-combat
    // carve-out at the gates. Only the kit's FIRST posture (decl order =
    // doctrine: Battle for the warrior) may emit as a bare camp.
    auto isDoctrinePosture = [&](AbilitySpec const* spec)
    {
        if (!spec || !spec->HasKind(EffectKind::Posture))
            return false;
        for (AbilitySpec const& s : book->Specs())
            if (s.HasKind(EffectKind::Posture))
                return &s == spec;
        return false;
    };

    auto emittable = [&](Node const& node)
    {
        PlanLine const& line = node.line;
        Action const& first = line.acts[0];
        if (first.kind == ActKind::CAST || first.kind == ActKind::PREP)
        {
            // B21 (run 10): the gate judges the FIRST ACT on its own
            // terms, not the line's — [flashheal>shield] rode the slot-2
            // shield's value through a line-level gate and she cast two
            // full-health flash heals as time-fillers while Weakened
            // Soul ran out (the correct [hold(gate)>shield] was standing
            // right there). A PREP's worth genuinely lives in its later
            // slots — B2's served-cast rule below carries those.
            TermBreakdown real = first.kind == ActKind::PREP ? line.terms : node.firstTerms;
            real.incumbency = 0.0f;
            // Banked background motion is the MOVER's value, not the
            // cast's — without this, any zero-value instant rides the
            // reposition gain over the gate (B5's spam, moving edition).
            // Genuine cast-side position charges are negative and stay.
            real.positionDeficit = std::min(real.positionDeficit, 0.0f);
            if (Weighted(real, weights) <= REAL_VALUE_EPS_SEC)
            {
                // Cooldown-light postures may still camp OUT of combat
                // (Battle Stance at the gates is deliberate zero-term
                // posture). Run 14: in combat this bypass was the stance
                // metronome — every warrior flipped Battle<->Berserker on
                // the exact 1s recovery all fight, each stance's enabler
                // edges making the other look shiny, emitted on
                // incumbency noise. In combat a posture must serve a
                // cast in its line like any other PREP.
                AbilitySpec const* spec = SpecByResolved(*book, first.spellId);
                // R15.2: the 1500ms bound (stance-metronome guard) locked
                // Stealth (10s CD) out of the gate camp — a posture that
                // is cooldown-READY may camp too; it cannot metronome
                // (re-press needs the form lost, the CD is its governor).
                bool const freePosture = first.kind == ActKind::PREP && spec
                    && (std::max(spec->info->RecoveryTime, spec->info->CategoryRecoveryTime) <= 1500
                        || !bot->HasSpellCooldown(spec->spellId))
                    && !bot->IsInCombat() && isDoctrinePosture(spec);
                if (!freePosture)
                    return false;
            }
        }
        if (first.kind != ActKind::PREP)
            return true;
        AbilitySpec const* spec = SpecByResolved(*book, first.spellId);
        if (!spec)
            return false;
        // GCD-scale "cooldowns" (stances carry a 1s category recovery)
        // are free to camp out of combat — DOCTRINE posture only (run
        // 15); in combat they take the served-cast rule below (run 14's
        // metronome rode this bypass too).
        if ((std::max(spec->info->RecoveryTime, spec->info->CategoryRecoveryTime) <= 1500
                || !bot->HasSpellCooldown(spec->spellId))
            && !bot->IsInCombat() && isDoctrinePosture(spec))
            return true;
        // A PREP that carries substantial value ON ITS OWN SLOT emits standalone
        // — it IS the reason, not a setup for a served follow-up. Shadow Dance's
        // burst-enabler (enemy locked, burst phase) lands on its own firstTerms;
        // without this it's structurally unemittable (grants FORM_SHADOW_DANCE,
        // but the stealth openers it unlocks gate on HasStealthAura not a stance
        // mask, so no Dance->Ambush edge derives). Value-less PREPs (Bloodrage)
        // have ~0 firstTerms and still fall to B2's served-cast rule below.
        if (Weighted(node.firstTerms, weights) > SUBSTANTIAL_PREP_VALUE_SEC)
            return true;
        // B20: chains may interleave free presses — the served cast can
        // sit anywhere later in the line, not only at slot 2.
        for (uint8 i = 1; i < line.len; ++i)
        {
            AbilitySpec const* served = SpecByResolved(*book, line.acts[i].spellId);
            if (!served)
                continue;
            for (uint8 e = 0; e < spec->enableCount; ++e)
                if (&book->Specs()[spec->enables[e]] == served)
                    return true;
        }
        return false;
    };

    uint32 bestIdx = 0;
    while (bestIdx < beam.size() && !emittable(beam[bestIdx]))
        ++bestIdx;
    // Run 16: a beam full of unemittable lines falls back to the kept
    // MOVE node instead of freezing (see moveFallback above). True
    // noneEmittable — no MOVE evaluated at all — should not happen, but
    // keeps the old 500ms pacing as the last resort.
    bool const noneEmittable = bestIdx >= beam.size() && !hasMoveFallback;
    Node const& best = bestIdx < beam.size() ? beam[bestIdx]
        : hasMoveFallback ? moveFallback
        : beam[0];

    // CC-PASS tracer (run 11): scream held ~7s past ready with 2-3
    // warriors inside the radius across ~4 silent full searches, and the
    // transition-filtered PLAN log recorded nothing. Every static theory
    // (radius, LoS, DR reset, weights) checked out — so log the ground
    // truth: whenever a PBAoE CC is ready with the pack in radius and the
    // chosen line does NOT contain it, print what it scored (or that the
    // enumeration gate dropped it), throttled to 1/s.
    if (getMSTimeDiff(standing.lastCcPassMs, nowMs) > 1000)
        for (uint32 i = 0; i < book->Specs().size() && i < WorldSnapshot::MAX_SPECS; ++i)
        {
            AbilitySpec const& spec = book->Specs()[i];
            if (!spec.selfAnchoredAoE || !spec.HasKind(EffectKind::CC))
                continue;
            if (root.specReadySec[i] > SLOT_SLACK_SEC || root.specGateSec[i] > 0.06f)
                continue;
            uint32 const victims = PbaoeVictimCount(root, spec);
            if (victims < 2)
                continue;
            bool inLine = false;
            for (uint8 a = 0; a < best.line.len; ++a)
                inLine |= best.line.acts[a].spellId == spec.spellId;
            if (inLine)
                continue;
            standing.lastCcPassMs = nowMs;
            if (ccPassSpellId == spec.spellId)
                log.Event("CC-PASS", Acore::StringFormat(
                    "bot={} spell={} victims={} score={:.2f} {} best={}={:.2f}",
                    bot->GetName(), spec.spellId, victims, ccPassScore, TermsText(ccPassTerms),
                    LineText(best.line), best.weighted));
            else
            {
                // Run 17 (selfCc=0.0 NOT-ENUMERATED, cause unknowable
                // from the log): name the exact gate that dropped it.
                char const* why = "unknown";
                if (root.selfCcSec > 0.05f)
                    why = "self-cc";
                else if (!StanceAllows(spec, root.selfStanceMask))
                    why = "stance";
                else if (root.specPowerCost[i] > 0 && spec.powerType == Powers(bot->getPowerType())
                    && root.specPowerCost[i] > root.selfPower)
                    why = "power";
                else if (spec.onNextSwing && bot->GetCurrentSpell(CURRENT_MELEE_SPELL))
                    why = "swing-queued";
                else if (auto const it = standing.refusedUntilMs.find(spec.spellId);
                    it != standing.refusedUntilMs.end() && nowMs < it->second)
                    why = "refusal-backoff";
                log.Event("CC-PASS", Acore::StringFormat(
                    "bot={} spell={} victims={} NOT-ENUMERATED why={} power={}/{} best={}={:.2f}",
                    bot->GetName(), spec.spellId, victims, why, root.selfPower, root.specPowerCost[i],
                    LineText(best.line), best.weighted));
            }
        }

    if (explain)
    {
        if (state.directive.aggression != 0.0f || state.directive.baselineAggression != 0.0f)
            log.Event("PLAN-REPLAY", Acore::StringFormat(
                "bot={} aggression={:+.2f} (base {:+.2f} + momentum {:+.2f}; re-weights kill/cc/util up, surv/res down)",
                bot->GetName(), state.directive.aggression, state.directive.baselineAggression,
                state.directive.aggression - state.directive.baselineAggression));
        for (Node const& node : beam)
            log.Event("PLAN-REPLAY", Acore::StringFormat("bot={} line={} score={:.2f} {}",
                bot->GetName(), LineText(node.line), node.weighted, TermsText(node.line.terms)));
    }

    // ---- abort compare: the in-progress cast is the incumbent, scored at
    // REMAINING cost only (spent time is sunk — hysteresis by arithmetic).
    bool abortNow = false;
    if (casting && castRemainSec > 0.2f)
    {
        // Finding B10 — the abort must be a FAIR fight: the incumbent is
        // the completing cast PLUS its own follow-up slot, or every
        // depth-2 challenger carries ~a whole slot of free value and
        // nearly any started cast dies one tick in (run 5: four
        // start/abort loops at 1.3s cadence, each cancel handing the
        // dancing kicker a vanished target).
        float incumbent = 0.0f;
        TermBreakdown incTerms;
        if (AbilitySpec const* spec = SpecByResolved(*book, standing.castSpellId))
        {
            Cand cand;
            cand.kind = ActKind::CAST;
            cand.spec = spec;
            cand.specIdx = uint32(spec - book->Specs().data());
            cand.target = bot->GetGUID();
            WorldSnapshot after = root;
            EvalAction(cand, after, bot, incTerms);
            float const totalSec = std::max(float(current->GetCastTime()) / 1000.0f, 0.1f);
            float const remainFrac = std::clamp(castRemainSec / totalSec, 0.0f, 1.0f);
            incTerms.positionDeficit *= remainFrac;
            incTerms.interruptRisk *= remainFrac;
            incumbent = Weighted(incTerms, weights);

            if (searchDepth >= 2 && after.nowSec < PLAN_HORIZON_SEC)
            {
                std::vector<Cand> followups;
                EnumerateCands(after, *book, bot, state, false, followups);
                // B19: same future-slot decay as the beam — the abort
                // compare stays a fair fight (B10) only if both sides
                // price their follow-up slots identically.
                float const followMult = std::clamp(
                    1.0f - after.nowSec / PLAN_HORIZON_SEC, 0.0f, 1.0f);
                float bestFollow = 0.0f;
                for (Cand const& follow : followups)
                {
                    if (projections >= MAX_PROJECTIONS)
                        break;
                    ++projections;
                    WorldSnapshot followSnap = after;
                    TermBreakdown followTerms;
                    EvalAction(follow, followSnap, bot, followTerms);
                    bestFollow = std::max(bestFollow, Weighted(followTerms, weights) * followMult);
                }
                incumbent += bestFollow;
            }
        }

        // Anti-flap (drill fight-4-1784471343): never abort an in-flight cast
        // to a line whose FIRST cast is the SAME spell — the [hold>X] case,
        // where melee pushback keeps X's interruptRisk high so the delayed
        // recast out-scores finishing X every single tick. Finishing X is
        // always faster than holding then restarting it; without this guard
        // the priest started-and-cancelled the same Smite 20 times and landed
        // nothing. A challenger whose first cast is a DIFFERENT spell — a real
        // switch to shield / renew / interrupt — still aborts normally.
        uint32 challengerFirstCast = 0;
        for (uint8 i = 0; i < best.line.len; ++i)
            if (best.line.acts[i].kind == ActKind::CAST || best.line.acts[i].kind == ActKind::PREP)
            {
                challengerFirstCast = best.line.acts[i].spellId;
                break;
            }
        bool const challengerRecastsSame = challengerFirstCast == standing.castSpellId;

        if (!challengerRecastsSame && best.weighted > incumbent + ABORT_FRICTION_SEC)
        {
            abortNow = true;
            char const* collapsing = WorstDeltaTerm(best.line.terms, incTerms);
            std::string const line = Acore::StringFormat(
                "CAST-ABORT bot={} spell={} remain={:.1f}s alt={} altScore={:.2f} inc={:.2f} term={}",
                bot->GetName(), standing.castSpellId, castRemainSec,
                LineText(best.line), best.weighted, incumbent, collapsing);
            LOG_INFO("arenabots", "{}", line);
            log.Event("CAST-ABORT", line);
        }
        else
        {
            // Let it finish. Keep the standing order and the bid alive so
            // movement keeps holding for the cast it already paid for.
            noteState();
            state.plan.ageTicks = standing.ageTicks;
            KeepBidAlive(*book, bot, state.order.cast, state.castBid, standing.lastBidValue);
            return state.order.cast;
        }
    }

    // ---- emission ----
    Action const& first = best.line.acts[0];
    CastOrder out;
    out.abortCurrent = abortNow;
    standing.busyUntilMs = first.kind == ActKind::MOVE || first.kind == ActKind::HOLD
        ? nowMs + uint32(first.durSec * 1000.0f)
        : 0;
    if (noneEmittable)
        standing.busyUntilMs = nowMs + 500;     // pace re-searches while nothing is emittable
    if (!noneEmittable && (first.kind == ActKind::CAST || first.kind == ActKind::PREP))
    {
        out.active = true;
        out.spellId = first.spellId;
        out.target = first.target;
        if (kit)
            for (uint32 e = 0; e < kit->entries.size(); ++e)
                if (HighestKnownRank(bot, kit->entries[e].spellId) == first.spellId)
                {
                    out.kitEntry = uint16(e + 1);
                    break;
                }

        // The bid: a stationary cast asks movement to hold, priced as its
        // margin over the best line free to move (argmax, not a veto).
        if (AbilitySpec const* spec = SpecByResolved(*book, first.spellId))
        {
            float castSec = 0.0f;
            if (IsStationaryCast(*spec, bot, castSec))
            {
                state.castBid.active = true;
                state.castBid.holdSec = castSec + CAST_SAFETY_MARGIN_SEC;
                state.castBid.valueSec = std::max(0.05f, best.weighted - bestMoving);
                state.castBid.spellId = first.spellId;
                standing.lastBidValue = state.castBid.valueSec;
            }
        }

        // T3 — the CheckCast oracle on the NEWLY EMITTED order (never in
        // the search: it allocates a Spell). A derived "yes" the core
        // rejects is the model's own bug report; NOT_READY is expected
        // (we emit up to one edge before the GCD clears).
        Unit* oracleTarget = out.target == bot->GetGUID() ? bot
            : ObjectAccessor::GetUnit(*bot, out.target);
        SpellCastResult const oracle = OracleCheckCast(bot, out.spellId, oracleTarget);
        // TARGET_AURASTATE joins NOT_READY as an expected early answer —
        // but ONLY for non-hostile specs (W3): the friendly case is the
        // Weakened-Soul gate slack (order arms one tick early, the pump
        // lands it at the aura's exact end). A HOSTILE aura-state refusal
        // (Execute above 20% through a gate the model missed) tolerated
        // here would hand the pump a cast that never lands.
        AbilitySpec const* emittedSpec = SpecByResolved(*book, out.spellId);
        bool const gateSlack = oracle == SPELL_FAILED_TARGET_AURASTATE
            && emittedSpec && !emittedSpec->hostile;
        // Run 17: UNIT_NOT_INFRONT is the executor's solved job (it faces
        // the target before casting — A17's fix); the oracle checks the
        // CURRENT lagging orientation mid-chase, and clearing the order
        // here greyed HS/Rend for 1s every sharp turn (23 misses/fight).
        if (oracle != SPELL_CAST_OK && oracle != SPELL_FAILED_NOT_READY
            && oracle != SPELL_FAILED_UNIT_NOT_INFRONT && !gateSlack)
        {
            std::string const miss = Acore::StringFormat("bot={} spell={} result={}",
                bot->GetName(), out.spellId, uint32(oracle));
            if (miss != standing.lastOracleMiss)
            {
                standing.lastOracleMiss = miss;
                LOG_INFO("arenabots", "ORACLE-MISS {}", miss);
                log.Event("ORACLE-MISS", miss);
            }
            // Refusal backoff: every ORACLE-MISS is a model bug report,
            // and with the class kits landing new gate families the
            // failure mode must be "button greys for a second", never
            // "the argmax re-picks the refused button forever and the
            // slot starves". The next search (50ms away — the cleared
            // order leaves the GCD edge open) picks the next-best line.
            // Prune expired entries here so the set can't grow unbounded,
            // then grey THIS spell — every currently-refused button stays
            // greyed, so two (or more) ping-ponging refusals can no longer
            // overwrite each other and storm the slot (W6 root cause).
            std::erase_if(standing.refusedUntilMs, [&](auto const& kv) { return nowMs >= kv.second; });
            standing.refusedUntilMs[out.spellId] = nowMs + ORACLE_REFUSAL_BACKOFF_MS;
            out = CastOrder();
            out.abortCurrent = abortNow;
            state.castBid = CastBid();
        }
        else
            standing.lastOracleMiss.clear();
    }

    // ---- standing update + PLAN logging (transition-filtered) ----
    bool const changed = !standing.has
        || standing.line.acts[0].spellId != first.spellId
        || standing.line.acts[0].kind != first.kind;
    // "Preempted" = replaced before it could fire. A consumed incumbent is
    // NOT a switch: no-cooldown self-buffs read as fired via their aura
    // (run 3: every Shield->Renew chain step mislogged as PLAN-SWITCH).
    bool const preempted = standing.has && changed && standing.line.len
        && (standing.line.acts[0].kind == ActKind::CAST || standing.line.acts[0].kind == ActKind::PREP)
        && standing.line.acts[0].spellId
        && !bot->HasSpellCooldown(standing.line.acts[0].spellId)
        && !bot->HasAura(standing.line.acts[0].spellId);

    if (changed)
        standing.ageTicks = 0;
    standing.line = best.line;
    standing.has = true;
    standing.neededWindowSec = state.castBid.active ? state.castBid.holdSec : 0.0f;
    noteState();

    // Telemetry: only CAST/PREP slots carry a spell id — a HOLD's awaited
    // button lives in the PLAN text (a hold-for-scream column reading as
    // "[scream>scream]" cost a diagnosis pass, run 3).
    state.plan.firstSpell = first.kind == ActKind::CAST || first.kind == ActKind::PREP ? first.spellId : 0;
    state.plan.secondSpell = best.line.len > 1
        && (best.line.acts[1].kind == ActKind::CAST || best.line.acts[1].kind == ActKind::PREP)
        ? best.line.acts[1].spellId
        : 0;
    state.plan.score = best.weighted;
    state.plan.ageTicks = standing.ageTicks;

    std::string signature = LineText(best.line);
    if (beam.size() > 1)
        signature += LineText(beam[1].line);
    if (signature != standing.lastPlanLog)
    {
        standing.lastPlanLog = signature;
        std::string planText = Acore::StringFormat("bot={} line={} score={:.2f} {} stay={:.1f}",
            bot->GetName(), LineText(best.line), best.weighted, TermsText(best.line.terms),
            state.budget.computedMs ? state.budget.stayWindowSec : -1.0f);
        // B14: PBAoE emissions carry the victim count the engine PRICED —
        // next to the CC ground-truth events, a short-changed scream is a
        // one-glance diagnosis.
        if (out.active)
            if (AbilitySpec const* firstSpec = SpecByResolved(*book, out.spellId))
                if (firstSpec->selfAnchoredAoE)
                    planText += Acore::StringFormat(" victims={}", PbaoeVictimCount(root, *firstSpec));
        if (beam.size() > 1)
            planText += Acore::StringFormat(" alt1={}={:.2f} why={}",
                LineText(beam[1].line), beam[1].weighted, WorstDeltaTerm(best.line.terms, beam[1].line.terms));
        planText += Acore::StringFormat(" proj={} us={}", projections, NowUs() - searchStart);
        // Stage A telemetry: the focus foe's standing mitigation + next-
        // defensive clock, so the eHP model is OBSERVABLE (a burst into a
        // full shield now reads as def{abs=NNNN} beside the amt=0 DMG events,
        // instead of being inferred). Shown only when there is something to
        // report, to keep the signature-gated line clean.
        if (int8 const fi = FocusFoeIdx(root, state.directive.focus); fi >= 0)
        {
            WorldSnapshot::Foe const& ff = root.foes[fi];
            if (ff.absorb > 0.0f || ff.drPct > 0.0f || ff.immuneSec > 0.0f
                || ff.reshieldLockSec > 0.0f || ff.defenseReadySec < 30.0f)
                planText += Acore::StringFormat(
                    " def{{abs={:.0f} exp={:.1f} lock={:.1f} dr={:.2f} imm={:.1f} rdy={:.1f}}}",
                    ff.absorb, ff.shieldExpirySec, ff.reshieldLockSec, ff.drPct, ff.immuneSec, ff.defenseReadySec);
            // TEMP (lock-then-burst verify): does the focus read as a healer,
            // and is it hard-locked? — the two inputs to the burst discount.
            // cp = our live combo points on the focus (CP-floor / sub-5 Kidney
            // check); ksRdy = stunFinisherReady (the chainHold gate — is a
            // hard-CC finisher off-cooldown so Eviscerate should be held?).
            planText += Acore::StringFormat(" heal={} cc={:.1f} ccBrk={} cp={} ksRdy={}",
                ff.canHeal ? 1 : 0, ff.ccSec, ff.ccBreakable ? 1 : 0,
                ff.comboPoints, root.controlFinisherReady ? 1 : 0);
        }

        char const* tag = preempted ? "PLAN-SWITCH" : "PLAN";
        LOG_INFO("arenabots", "{} {}", tag, planText);
        log.Event(tag, planText);
    }

    return out;
}

} // namespace Arenabots
