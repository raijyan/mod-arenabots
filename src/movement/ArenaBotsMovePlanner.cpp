/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsMovePlanner.h"

#include "ArenaBotsCoverData.h"
#include "ArenaBotsEqs.h"
#include "ArenaBotsKinematics.h"
#include "ArenaBotsScoreUnits.h"
#include "Log.h"
#include "Map.h"
#include "Player.h"
#include "Timer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace Arenabots
{

namespace
{
// Lead the nearest chaser by its measured velocity: the hide point faces
// where the chaser will be, not where it was (sim spec: "opposite the
// velocity-led nearest chaser").
constexpr float THREAT_LEAD_SEC = 0.5f;

// Tight hug ON the stone: body radius + 0.5 (sitting yards off is the old
// bug — the pillar only shadows a runner pressed against it).
constexpr float HIDE_GAP = 1.0f;

// The probe ray starts this far outside the authored corner extent, so it
// begins in guaranteed-clear air on every bearing.
constexpr float PROBE_START = 3.0f;

// Stay-put bonus in score units (seconds of travel). FINDING A3 raised it
// from the sim's 0.38s equivalent: with destination-only scoring a far
// pillar scores near-neutral (the chaser follows HER, so min-chaser-time ≈
// travel for every candidate) and a small perturbation flips the argmax.
constexpr float HYSTERESIS_SEC = 1.0f;

// A bot within this many yards outside a pillar's corner extent is "hugging"
// it: its hide point is reached by walking the ring, not by a straight dash.
constexpr float HUG_RANGE = 4.0f;

// Bearing offsets (radians) tried in order when the exact opposite point
// fails RayOccupiable — ring samples sliding around the pillar face.
constexpr float RING_FALLBACKS[] = { 0.0f, 0.35f, -0.35f, 0.7f, -0.7f, 1.05f, -1.05f };

// No cover data: plain keep-away runs this far dead away from the threat.
constexpr float KEEP_AWAY_LEG = 15.0f;

// FINDING B9 — the zero-damage jiggle: a chase order aimed at the
// target's EXACT coordinates never lets the chaser stop (98% of glued
// ticks at full run speed), the spline steers his facing through her
// hitbox, and every auto whiffs the arc check — three warriors on her
// head lost a damage race to one Renew. Real melee stops AT REACH and
// faces: inside HOLD the order plants at the chaser's own feet; the
// chase resumes only past RESUME (hysteresis, or the boundary flaps).
// Both well inside the 8y closer minimum, so charge windows are
// untouched. Facing upkeep lives in the brain's swing loop.
constexpr float MELEE_HOLD_RANGE = 2.5f;
constexpr float MELEE_RESUME_RANGE = 4.0f;
// Layer A: below this range the bearing to the focus is unstable (near-coincident
// bodies — a point-blank glue swings the angle wildly), so a held facing would
// spin and spuriously re-emit. Face the heading instead down here (she is in
// reach and swinging anyway; Brain's B9 owns the point-blank re-face).
constexpr float FACING_HOLD_MIN_YD = 1.2f;

// Layer C — the CC-window rear move: while the target CANNOT turn (stunned/feared,
// its facing frozen), route the melee to its back arc so the positional builder
// (Backstab/Ambush) is legal and every strike bypasses dodge/parry/block. Gated
// on real CC — an attentive instant-facing target re-faces, so seeking its back
// is a futile orbit; un-CC'd we hold at reach and take opportunistic backstabs
// (R3.1). This is the canonical Cheap-Shot → behind → Backstab play.
constexpr float REAR_HOLD_YD     = 2.0f;    // stand this far behind the frozen target (within melee)
constexpr float REAR_MIN_CC_MS   = 400.0f;  // only reposition with this much CC left to use it
constexpr float REAR_SEEK_MAX_YD = 8.0f;    // only seek the back once reasonably close (else approach first)

// R19 — the stealth opener timer. A stealthed rogue with no energy to open
// must NOT sit on the target: proximity detection and AoE (a priest's
// Psychic Scream, ~8y) strip stealth and waste the whole opener. Hold at a
// stand-off OUTSIDE that danger until energy is ~one approach away from an
// opener, then close so we ARRIVE as it comes online ("back in just in
// time"). The stand-off clears Psychic Scream + detection; the opener cost
// is Cheap Shot's (the control opener we want to arrive able to cast);
// energy regens ~10/s. Only bites while stealthed and unable to open.
constexpr float STEALTH_STANDOFF_YD = 18.0f;
constexpr float STEALTH_OPENER_ENERGY = 60.0f;
// SAP-THE-SHIELD hold (Mike): make her SAFE at the start. Waiting to Sap a
// shielded focus she holds WELL OUT — 20y clears a human's ~10y stealth-detect
// (playing her live: at 9y the human saw her the whole wait). She does NOT
// approach until the Sap timing is right: only when closing NOW would land her
// at Sap range with the shield at/under SAP_TRIGGER_SEC does she leave the
// stand-off ("any time after 12 remaining is fine; we only Sap once and open at
// full energy"). SAP_CAST_RANGE (~9y, inside Sap's 10y) is the close/arrival
// target the interception primitive times against.
constexpr float SAP_SAFE_STANDOFF_YD = 20.0f;
constexpr float SAP_CAST_RANGE = 9.0f;
constexpr float SAP_TRIGGER_SEC = 12.0f;
constexpr float ENERGY_REGEN_PER_SEC = 10.0f;
constexpr float STEALTH_APPROACH_MARGIN_SEC = 0.3f;
// Hold↔close hysteresis (drill 8): a human target's strafing jitters
// TimeToClose by ~±0.5s tick-to-tick; the flip band must beat that or the
// posture flaps (and every flap re-rolls the EQS sample = visible jitter).
constexpr float STEALTH_HOLD_HYST_SEC = 0.8f;
// Posture dwell (drill 9): a human's jump-turn spikes the velocity read so
// the lead-intercept estimate can jump >1s in ONE tick — past any band. A
// flipped posture locks for this long; a human doesn't un-decide in 100ms.
constexpr uint32 STEALTH_POSTURE_DWELL_MS = 800;

// H2 — the range band. A ranged auto-fighter's loss condition is a RING,
// not a hit: inside ~8y (spell min range + hitbox) every shot fails
// TOO_CLOSE and the class is a melee bot holding a gun. The kill-chase
// holds the band instead of walking to reach: plant at HOLD, resume past
// RESUME (same hysteresis shape as the melee hold), and when the target
// closes through the KITE trigger, leg back out — never backpedal, the
// order is a run destination like any other. HOLD sits comfortably inside
// the 35y shot ceiling so facing/range slack never eats the auto.
constexpr float RANGED_HOLD_RANGE = 25.0f;
constexpr float RANGED_RESUME_RANGE = 28.0f;
constexpr float RANGED_KITE_TRIGGER = 10.0f;
constexpr float RANGED_KITE_LEG = 12.0f;
// The kite re-opens the band against a CLOSING threat. A target's velocity
// toward us above this reads as "actually closing" — below it (stationary or
// receding) kiting is a pointless orbit, and a caster should plant and cast.
constexpr float KITE_CLOSING_YD_SEC = 1.0f;
constexpr float DEAD_RING_YD = 8.0f;

// H2 — ranged contact: an enemy whose reach covers a point he can SEE is
// not travel-time away, he is shooting it now. Mirrors the A18 closer-
// window collapse (release-then-contact: the CC clock still gates it).
// Reach above MELEE_REACH_YD (the perception default) marks a shooter.
constexpr float MELEE_REACH_YD = 5.0f;
constexpr float RANGED_CONTACT_SEC = 0.5f;

// A pillar swap must be the argmax for this many consecutive ticks before
// the order changes (300ms at the 50ms tick).
constexpr uint8 SWAP_COMMIT_TICKS = 6;

// GATE 4, first slice — transit exposure (the sim's documented flaw #1 and
// the demonstrated 3v1 pincer killer: destination-only scoring walked her
// into the camped hide point in 13 seconds). Legs are sampled at this
// spacing; a sample some chaser reaches before her (with margin) is
// exposed, and exposed time is charged again at this weight. Bunched
// approaches make rotations cheap BEFORE the pincer closes.
constexpr float TRANSIT_SAMPLE_STEP = 4.0f;
constexpr float EXPOSURE_MARGIN_SEC = 0.5f;
constexpr float EXPOSURE_WEIGHT = 2.0f;

// GATE 4, second slice — DENIAL, the zoning term (field report: when the
// pack split around the pillar she ran into the open, and after splitting
// one off she abandoned a working wrap — a pure time score never valued the
// stone standing between her and the pack). A candidate earns up to this
// many score-seconds for the fraction of chasers whose sightline it breaks;
// blocking 2 of 3 (+1.7s) beats any small timing edge an open-field point
// can offer. Chasers are velocity-led (capped) so a point about to be
// flanked already reads as flanked. The hugged pillar samples its FULL ring
// — "block the two, face the one" is usually nowhere near opposite-the-
// nearest.
constexpr float DENIAL_WEIGHT_SEC = 2.5f;
constexpr float DENIAL_LEAD_CAP_SEC = 1.0f;

// A23 precision pass: 24 bearings = a 15° (~1.9y) standing grid — 12 gave
// 30°/3.8y steps, a coarse positional vocabulary the 50ms brain could
// never refine below.
constexpr uint32 HUG_RING_SAMPLES = 24;

// A23: long ring rotations execute as a CARROT one step ahead along the
// arc, re-aimed every think — MovePoint to the far endpoint walks the
// straight chord INSIDE the ring, while every term (arc travel, arc
// exposure, onward) prices travel along the ring. The intercept
// blackboard still receives the true endpoint.
constexpr float ARC_CARROT_STEP_RAD = 0.6f;

// THE CC CLOCK: a CC'd chaser is not harmless,
// it is harmless FOR ccdRemainingMs. Pursuit and cut times are release-
// then-travel (remaining + path time from roughly where it stands), so a
// long rotation started during a fear still answers for the units that
// come back online mid-leg — "gathered them all up after the second fear"
// was the boolean model planning as if feared units never return. Denial
// ignores a CC'd unit's sightline only while its clock still has this much
// left; a unit about to break already counts.
constexpr uint32 DENIAL_CC_IGNORE_MS = 1500;

// FINDING A12 — the min mask. minChaserTime is "time until FIRST contact",
// and with one chaser glued to her his small time IS the min at every
// candidate, so the recovering feared pair never surfaced in the score:
// planting 3y from two about-to-release units read the same as 40y away
// (live: she gained the whole arena during the second fear, then walked
// back and stood where both would charge her at release). CROWDING makes
// every chaser beyond the first answer for the DESTINATION: each one whose
// release-then-travel time to the candidate falls inside the horizon
// charges the shortfall. As a clock winds down the charge grows, so she
// moves off BEFORE the break — the first real deadline plan.
constexpr float CROWD_HORIZON_SEC = 5.0f;
constexpr float CROWD_WEIGHT = 0.5f;

// FINDING A13 — "3 is worse than 2: accept the 2 to prevent the 3".
// Boxed on the ring (one glued, two wrapping in from opposite sides) she
// PLANTED: every escape lane paid travel + exposure + the accepted
// wrapper's crowding hinge, while the plant paid nothing until the box had
// already closed — destination scoring cannot see that a candidate is a
// COFFIN (build77's escape-arc lesson relearned). ONWARD MOBILITY prices
// the future at the candidate: how long could she keep travelling the ring
// from there before an enemy genuinely meets her (best of the two
// directions, capped)? A breakout past the cheaper wrapper buys a long
// clear arc behind him — that is what pays for the exposed pass — and when
// both directions are closing only a pillar swap offers onward time, so
// the term funds exactly the two honest exits.
constexpr float ONWARD_HORIZON_SEC = 4.0f;
constexpr float ONWARD_WEIGHT = 1.0f;

// FINDING A14 — the stone wasn't in the clock: every cut/crowd/pursuit
// time measured enemies AS THE CROW FLIES, so at the exact moment cover
// mattered most (the recovered pack converging on her pillar) her own
// stone was priced as if it weren't there — crowding hinges fired seconds
// early, onward arcs read as cut by enemies BEHIND the pillar, and the
// score sent her across the open map off a position she had held for
// minutes. Enemy times to a point on a pillar's ring now pay the detour
// when the straight path clips the stone: walk to the ring, then wrap.
// The blocking disc is flatRadius (the guaranteed-solid inscribed face —
// cornerRadius would over-block diagonal approaches to a square pillar).

// FINDING A15 — the naked corridor: boxed on the ring (a real pincer, both
// directions closing) she took the 30y pillar swap in FULL VIEW of all
// three for 8 seconds instead of breaking out behind the stone past the
// single-enemy side. The swap was free by every term — chasers behind her
// arrive past the cut margin, no crowding at the far ring, full onward —
// because transit only priced being CUT. Being SEEN is a cost too: naked
// seconds are charge lanes, cast windows and slows the moment enemies have
// buttons. Every leg/arc sample now charges the seconds it spends in an
// un-CC'd enemy's sightline, so covered routes genuinely undercut naked
// ones. Destinations already pay/earn sight via denial; onward stays pure
// time (it is a mobility bonus, not a route).
//
// FINDING A17: the THREAT ANCHOR is exempt — a glued chaser sees her no
// matter what she does, so charging his sightline taxed every movement
// while the plant paid nothing, and she micro-danced under the pile while
// the other two walked in (fight-3-1784302101, t=521-761: one glued, two
// converging over 12 seconds, zero extension legs). Sight prices
// AVOIDABLE exposure: enemies beyond the first, exactly crowding's
// exemption logic.
constexpr float SIGHT_WEIGHT = 0.3f;   // score-seconds per enemy-second of open sightline

// FINDING A18 — the charge window enters her world model (log evidence:
// every post-scream split died to a landed closer, an enemy 26y→3y in
// 0.7s while her arithmetic priced him ~3s away). A closer-ready enemy
// within reach of a point WITH Line of Sight to it is FLIGHT time away,
// not run time: destinations inside someone's window eat a collapsed
// min-time and a fat crowding hinge, and transit/arc samples inside a
// window-with-LoS are CUTS, not just sightings. Reach = the true 8-25y
// window plus a step of closing margin; the sub-8y side needs no term (he
// simply walks). Her counter-play falls out of the pricing: break LoS, or
// hold beyond 27y, or stand where the stone eats the flight path.
constexpr float CLOSER_REACH = 27.0f;
constexpr float CLOSER_FLIGHT_SEC = 0.75f;

// FINDING A19a — crowding is a RELEASE-time question: a candidate is a
// place she will be STANDING when the CC breaks, so a CC'd enemy's
// crowding time is travel-only, clock excluded. With release+travel, the
// feared pair's parking side scored identical to the far side until the
// last ~3s of an 8s fear — and the live chaser's merry-go-round swept her
// straight into it, arriving as the clocks ran out (fight-3-1784304281,
// t=360-510). The pursuit MIN keeps release-then-travel: time-until-first-
// contact is a from-now question; where-not-to-stand is an at-release one.

// FINDING A19b — candidate incumbency (build68/A9 relearned, the missing
// half): direction hysteresis only engages while MOVING; planted between
// near-equal candidates the argmax noise re-picked a ±40° different
// bearing every tick, each re-order restarting the spline — six seconds
// of stutter-in-place while ordered 10y away. The standing destination
// gets a small bonus so ties stop flapping; a genuinely better candidate
// still wins.
constexpr float INCUMBENT_BONUS_SEC = 0.3f;
constexpr float INCUMBENT_RADIUS = 2.0f;

// FINDING A24 — the fence phases in when the clock says MOVE. A19a's
// travel-only crowding poisoned her position by ~4.5 the instant a scream
// landed — victims are within 7y by definition, so "they're 0.5s away at
// release" fired at the exact moment her spot was objectively safest (two
// disabled, the third parked dead-opposite behind stone with a useless
// armed Charge — fight-3-1784308768: every scream answered by a bolt off
// the ring and a landed charge within ~1s). She re-plans every 50ms:
// standing here NOW does not commit her to standing here AT RELEASE. A
// CC'd enemy's crowd clock is max(travel-only, clock − reposition lead):
// zero through the early fear, full force when the remaining clock is
// about what a half-ring rotation costs — the original deadline spec,
// "where do I need to be BEFORE it ends", with the BEFORE finally priced.
constexpr float REPOSITION_LEAD_SEC = 2.0f;

// FINDING A22 — the CONTACT HINGE: A12 exempted the min enemy from
// crowding, and nothing else priced imminent contact beyond its linear
// time value — so "contact in 0.05s, no effort" scored EQUAL to "contact
// perpetually deferred at walking cost" (a ring rotation's min equals its
// travel by construction: he wraps as she wraps). The walker who just
// strolled into melee while she stood at a re-planned merry-go-round she
// was refusing to ride (fight-3-1784307913, t=2040-2120: an enemy walks
// 9y→0y, she plants 7 seconds, pair parked 30y away) lost to incumbency's
// +0.3. Being about to be hit is bad BEYOND its seconds: the nearest
// threat's time now pays a hinge below this horizon, which restores the
// orbit gradient everywhere — and cornered states pay it uniformly, so
// A13/A20 exit ordering is unchanged.
constexpr float CONTACT_HORIZON_SEC = 1.5f;
constexpr float CONTACT_WEIGHT = 1.0f;

// FINDING A21 — onward is mobility INSURANCE, priced by imminence. Seen
// twice: she feared two out, then bolted off the pillar into the lone
// far-side warrior's charge. Her hidden spot read as a near-coffin (his
// 27y window paints most of a 7y ring wherever he has sight — A20a) and
// the pair's parked crowding (A19a) nudged, while the EMPTY far pillar
// offered +4 onward and no crowding — the gradient outbid the honestly
// cut-priced transit. But nobody was coming: his pursuit time was ~3s
// and static, denial full — the right play was to sit behind the stone
// and mirror. Onward now scales with urgency = 1 − minChaser/horizon:
// exits are funded exactly when someone is about to arrive (A13's
// closing box, a charge window collapsing the min) and worth ~nothing
// when she is safely dark.

// FINDING A20 — two halves of one concept, "eat one, not two"
// (fight-4-1784306276, t=2140-2245): (a) onward mobility ignored the
// closers, so while A18's transit pricing fenced her escape arc off
// (a closer's window to the west), onward still promised "you can leave
// later" — she held a hidden spot on denial + hysteresis while an enemy
// wrapped 100° to glue range, and when later came every exit cost the
// same charge anyway. Onward now uses the same closer-cut rule as
// transit: a position whose exits are all windowed reads as a coffin
// WHILE there is still time to pick the cheapest one. (b) Cut detection
// was binary per sample, so a lane crossing TWO windows priced the same
// as a lane crossing one — the score could not express the least-bad
// exit. Exposure now scales with cutter count (capped): when every route
// is bad, the one-charge route beats the two-charge route arithmetically.
constexpr uint32 CUTTER_COUNT_CAP = 3;

// Gentle forward pull on the standing rotation direction: near-parity ties
// along the ring otherwise read as "wiggle at the corner" instead of
// banking more distance while a lone chaser wraps.
constexpr float DIRECTION_TIEBREAK_SEC = 0.1f;

// GATE 5.4 — the reposition-gain probe horizon: "what could one GCD of
// movement buy" is measured over candidates reachable in about a global.
constexpr float REPOSITION_LEG_SEC = 1.5f;

// Direction hysteresis on the hugged ring (old paid-for rule, relearned:
// near-equal spatial candidates need direction commitment): reversing the
// current rotation direction costs this much. Kills the back-and-forth
// along adjacent walls that kept gathering the melee back onto her.
constexpr float REVERSAL_PENALTY_SEC = 0.75f;
constexpr float DIRECTION_DEADZONE_RAD = 0.3f;

// Arc exposure: a ring rotation INTO a wrapping chaser was the one leg
// type with no exposure pricing. A trailing conga-follower must NOT read
// as a cut (he arrives just after her at every sample by construction), so
// arcs only count samples an enemy reaches genuinely FIRST.
constexpr float ARC_SAMPLE_RAD = 0.5f;
constexpr float ARC_CUT_LEAD_SEC = 0.15f;

// The hide point a pillar offers at a bearing: vmap-probe the true surface
// (the table radii are hints; pillars are square) and stand HIDE_GAP off it.
Position HidePointAt(Perception const& truth, CoverObject const& pillar, float bearing)
{
    float const dx = std::cos(bearing);
    float const dy = std::sin(bearing);
    Position const& centre = pillar.centre;

    Position const start(centre.GetPositionX() + dx * (pillar.cornerRadius + PROBE_START),
                         centre.GetPositionY() + dy * (pillar.cornerRadius + PROBE_START),
                         centre.GetPositionZ());

    float surfaceDist = pillar.cornerRadius;    // probe miss: the authored hint
    Position hit;
    if (truth.RayHit(start, centre, hit))
        surfaceDist = centre.GetExactDist2d(&hit);

    float const t = surfaceDist + HIDE_GAP;
    return Position(centre.GetPositionX() + dx * t, centre.GetPositionY() + dy * t, centre.GetPositionZ());
}
}

MoveOrder MovePlanner::Plan(Player* bot, BotState& state, PerceptionView const& view)
{
    if (!view.truth)
        return {};

    // GATE 5.4 budget export. Every ACTIVE path gets at least the cheap
    // perception-derived contact clock (nearest enemy's release-then-
    // travel time to the CURRENT position, closer-flight collapsed);
    // PlanHide overwrites with the pillar-detour precise version. HOLD /
    // unset objectives stay DEFAULTED (free-cast until the team layer
    // exists to say otherwise) — computedMs = 0 keeps the log honest
    // about which one the engine priced against.
    state.budget = MoveBudget();
    if (state.directive.objective == Objective::KILL || state.directive.objective == Objective::HIDE)
    {
        // H2/M1 (band pricing): for a band-holder (ranged auto OR caster)
        // the stay-window measures time-to-band-violation — an enemy
        // ENTERING the dead ring / melee zone — not time-to-contact; the
        // losing state is the ring itself.
        float const selfRing = WantsRangeBand(bot) ? DEAD_RING_YD : 0.0f;
        float contact = MoveBudget::FREE_SEC;
        for (UnitTrack const& enemy : view.truth->OpponentsOf(state.team))
        {
            if (!enemy.alive)
                continue;
            float const ccdSec = float(enemy.ccdRemainingMs) / float(IN_MILLISECONDS);
            float const dist = bot->GetExactDist2d(&enemy.pos);
            float enemyTime = std::max(0.0f, dist - selfRing) / std::max(enemy.runSpeed, 0.1f) + ccdSec;
            if (enemy.closerReady && dist <= CLOSER_REACH
                && view.truth->RayLoS(bot->GetPosition(), enemy.pos))
                enemyTime = std::min(enemyTime, CLOSER_FLIGHT_SEC + ccdSec);
            // H2: inside a shooter's reach with sight = under fire now.
            if (enemy.reachYd > MELEE_REACH_YD && dist <= enemy.reachYd
                && view.truth->RayLoS(bot->GetPosition(), enemy.pos))
                enemyTime = std::min(enemyTime, RANGED_CONTACT_SEC + ccdSec);
            contact = std::min(contact, enemyTime);
        }
        state.budget.stayWindowSec = contact;
        state.budget.destWindowSec = contact;
        state.budget.computedMs = getMSTime();
    }

    switch (state.directive.objective)
    {
        case Objective::KILL:
            return PlanChase(bot, state, *view.truth);
        case Objective::HIDE:
            return PlanHide(bot, state, *view.truth);
        default:
            return {};
    }
}

// Test 1 (perception-and-opening-movement-design): the stealth opener's
// hold and approach points come from the EQS — sane-but-random, detection-
// averse, cover-using — with the legacy radial/straight geometry as the
// fallback when no valid candidate exists.
static bool EqsStealthDest(Player* bot, BotState& state, Perception const& truth,
                           UnitTrack const* target, EqsMode mode, float standoffYd,
                           Position& dest)
{
    EqsQuery q;
    q.mode = mode;
    q.objective = target->pos;
    q.objVx = target->vx;
    q.objVy = target->vy;
    q.objFacing = target->facing;
    q.standoffYd = standoffYd;
    q.arriveRadius = SAP_CAST_RANGE;
    return EqsPickDest(bot, truth, truth.ViewFor(bot->GetGUID()), q, dest, state.eqs);
}

// The debounced stealth-posture latch: `want` may only flip the standing
// posture after the dwell; inside it the previous decision stands.
bool MovePlanner::LatchStealthHold(ObjectGuid guid, bool want)
{
    uint32 const nowMs = getMSTime();
    StealthHoldState& hs = _stealthHold[guid];
    if (want != hs.holding && getMSTimeDiff(hs.flipMs, nowMs) < STEALTH_POSTURE_DWELL_MS)
        want = hs.holding;
    if (want != hs.holding)
    {
        hs.holding = want;
        hs.flipMs = nowMs;
    }
    return want;
}

// The chasers — the sim's three hunter brains. DIRECT = yellow (order =
// blue.pos every tick). INTERCEPT = green (camp blue's intended hiding
// spot; the brain knows the runner's planned dest — perfect information).
// LEAD = purple (lead the velocity, the lead shrinking to zero at close
// range so it actually converges).
MoveOrder MovePlanner::PlanChase(Player* bot, BotState& state, Perception const& truth)
{
    UnitTrack const* target = truth.Track(state.directive.focus);
    if (!target || !target->alive)
        return {};

    MoveOrder order;
    order.active = true;
    order.dest = target->pos;

    // Test 2 — HONEST CHASE. The focus's track is the SHARED truth; a focus
    // this bot cannot actually see (stealthed, undetected — absent from its
    // VisibleView) cannot be chased without cheating. This was the priest's
    // runs-to-mid-to-shield mistake: she beelined an invisible rogue's true
    // coordinates and planted in the open. The honest response to an unseen
    // threat is the defensive GUARD posture: exposure-dominant EQS — hug
    // cover so no unseen opener comes from an unwatched arc, hold the ally
    // heal floor. Class-agnostic: ANY bot whose target vanishes guards
    // instead of tracking ghosts. The moment the opener lands, the focus
    // reappears in the view and normal pursuit resumes.
    if (VisibleView const* vv = truth.ViewFor(bot->GetGUID()))
        if (!vv->ByGuid(target->guid))
        {
            EqsQuery q;
            q.mode = EqsMode::GUARD;
            q.objective = bot->GetPosition();
            for (VisibleUnit const& vu : vv->units)
                if (!vu.hostile && vu.track->alive)
                {
                    q.hasAlly = true;
                    q.ally = vu.track->pos;
                    break;
                }
            Position eqsDest;
            if (EqsPickDest(bot, truth, vv, q, eqsDest, state.eqs))
            {
                _meleeHold.erase(bot->GetGUID());
                order.dest = eqsDest;
                return order;
            }
            // No candidate: stand honest rather than chase the unseen.
            order.dest = bot->GetPosition();
            return order;
        }

    float const dist = bot->GetExactDist2d(&target->pos);
    bool const wasHolding = _meleeHold.contains(bot->GetGUID());

    if (!bot->HasStealthAura())
        _stealthHold.erase(bot->GetGUID());

    // R19: stealthed with no energy to open — hold at the stand-off outside
    // detection and Psychic Scream (~8y) radius, timing the approach to energy
    // rather than sitting on the target's toes. (A SAPPED target is no longer
    // held out here — with autos suppressed on breakable CC she closes in to
    // open/re-Sap; the shielded-focus hold below owns the pre-Sap positioning.)
    if (bot->HasStealthAura())
    {
        // SAP-THE-SHIELD hold: stay SAFE at the 20y stand-off (out of a human's
        // ~10y stealth-detect) and do NOT approach until the Sap timing is right.
        // The interception primitive gives the honest time to close to SAP RANGE
        // against a priest that may be walking; she leaves the stand-off only
        // once closing now would put her at Sap range with the shield at/under
        // SAP_TRIGGER_SEC (12s) — "any time after 12 remaining is fine, we only
        // Sap once and open at full energy". Too early -> she WAITS out at 20y,
        // unseen (playing her live at 9y the human saw her the whole wait). At
        // match start the priest is late to shield (no shield -> this block is
        // skipped -> she closes to open naked); the instant he shields fresh
        // (~30s) this backs her straight out to 20y and holds for the window —
        // the "close in for an opener, back off as he shields" behaviour, free.
        // Once inside the window she falls through to the melee approach: Sap
        // fires en route, then she holds melee (autos suppressed while stealthed)
        // waiting out the shield to open at full energy — no re-shield gap.
        float const botSpeed = std::max(bot->GetSpeed(MOVE_RUN), 0.1f);
        bool const latchedHold = [&]
        {
            auto const it = _stealthHold.find(bot->GetGUID());
            return it != _stealthHold.end() && it->second.holding;
        }();
        float const holdMargin = latchedHold
            ? STEALTH_APPROACH_MARGIN_SEC
            : STEALTH_APPROACH_MARGIN_SEC + STEALTH_HOLD_HYST_SEC;

        bool wantHold = false;
        if (target->shieldExpirySec > 0.0f)
        {
            CloseSolution const toSap = TimeToClose(
                bot->GetPositionX(), bot->GetPositionY(), botSpeed,
                target->pos.GetPositionX(), target->pos.GetPositionY(),
                target->vx, target->vy, SAP_CAST_RANGE);
            float const closeNeedSec = toSap.reachable
                ? toSap.seconds
                : std::max(0.0f, dist - SAP_CAST_RANGE) / botSpeed;
            wantHold = target->shieldExpirySec > SAP_TRIGGER_SEC + closeNeedSec + holdMargin;
        }
        float const energy = float(bot->GetPower(POWER_ENERGY));
        if (!wantHold && energy < STEALTH_OPENER_ENERGY)
        {
            // Too early to open: hold OUT until energy is ~one approach away
            // from the opener ("back in just in time").
            float const secToOpener = (STEALTH_OPENER_ENERGY - energy) / ENERGY_REGEN_PER_SEC;
            float const closeSec = std::max(0.0f, dist - MELEE_HOLD_RANGE) / botSpeed;
            wantHold = secToOpener > closeSec + holdMargin;
        }

        // ONE latched posture decision (hysteresis + dwell) for both hold
        // reasons — evaluated per tick, flipped at most once per dwell.
        if (LatchStealthHold(bot->GetGUID(), wantHold))
        {
            float const standoffYd =
                target->shieldExpirySec > 0.0f ? SAP_SAFE_STANDOFF_YD : STEALTH_STANDOFF_YD;
            // EQS hold: wait somewhere sane-but-random on the standoff
            // ring — behind cover / their rear arc — not on the readable
            // radial. Legacy radial below is the no-candidate fallback.
            Position eqsDest;
            if (EqsStealthDest(bot, state, truth, target, EqsMode::HOLD,
                standoffYd, eqsDest))
            {
                order.dest = eqsDest;
                _meleeHold.erase(bot->GetGUID());
                return order;
            }
            float dx = bot->GetPositionX() - target->pos.GetPositionX();
            float dy = bot->GetPositionY() - target->pos.GetPositionY();
            float const len = std::sqrt(dx * dx + dy * dy);
            if (len < 0.01f)
            {
                dx = 1.0f;
                dy = 0.0f;
            }
            else
            {
                dx /= len;
                dy /= len;
            }
            order.dest.Relocate(target->pos.GetPositionX() + dx * standoffYd,
                                target->pos.GetPositionY() + dy * standoffYd,
                                target->pos.GetPositionZ());
            _meleeHold.erase(bot->GetGUID());
            return order;
        }
        // Posture says close: the shield is about to expire (arrive as it
        // drops, Cheap Shot ready) or energy is one approach from full.

        // Test 1 CLOSE: the window is open — approach on an EQS curve
        // (detection-averse, cover-using, novel across matches) instead of
        // the straight lane. Inside REAR_SEEK_MAX_YD the rear-arc seek
        // below owns the final yards; with no valid candidate the legacy
        // straight chase stands.
        if (dist > REAR_SEEK_MAX_YD)
        {
            Position eqsDest;
            if (EqsStealthDest(bot, state, truth, target, EqsMode::CLOSE,
                STEALTH_STANDOFF_YD, eqsDest))
            {
                _meleeHold.erase(bot->GetGUID());
                order.dest = eqsDest;
                order.holdFacing = dist > FACING_HOLD_MIN_YD;
                if (order.holdFacing)
                    order.facing = bot->GetAngle(target->pos.GetPositionX(), target->pos.GetPositionY());
                return order;
            }
        }
    }

    // H2/M1: a band-holder's kill-chase holds the BAND, not reach — the
    // melee planner drove the hunter into its own 0-8y dead ring, and a
    // frost mage clean into the melee it exists to kite (the losing state
    // by definition for both). Kite leg out when the target closes through
    // the trigger; approach only to HOLD, and keep approaching while sight
    // is broken (a band without LoS is no band). A caster's instants land
    // on the move; its hard casts bid the stay-window. Layer B: the kite leg
    // now holds facing on the focus (M1), so those instants fire on the move
    // instead of the caster turning its back and blind-fleeing.
    if (WantsRangeBand(bot))
    {
        bool const sight = truth.RayLoS(bot->GetPosition(), target->pos);

        // The kite re-opens the band against a threat that is CLOSING. A
        // target standing still (or moving away) is not kiting us — arcing
        // around it is a pointless orbit that forfeits every cast (drill
        // fight-4-1784469423: a disc priest walked a 3y circle around a
        // motionless rogue for the whole match, never planting to heal or
        // shield). Kite only when the target is genuinely closing — its
        // velocity has a real component toward us. Otherwise fall through to
        // hold-and-cast below — the caster's real weapon is the cast, not an
        // equal-speed footrace it cannot win. The validated hunter/mage kite
        // vs a chasing melee is unchanged (a chaser IS closing). Deliberately
        // NOT gated on closerReady: a gap-closer merely off cooldown (a rogue's
        // idle Shadowstep at 3y) is not the target closing, and no amount of
        // circling counters an instant gap-close — reading it as "closing"
        // pinned the kite ON for a whole match and orbited a motionless rogue
        // (drill fight-4-1784470704, the first closing-gate's blind spot).
        float const toBotX = bot->GetPositionX() - target->pos.GetPositionX();
        float const toBotY = bot->GetPositionY() - target->pos.GetPositionY();
        float const toBotLen = std::max(0.1f, std::sqrt(toBotX * toBotX + toBotY * toBotY));
        bool const closing =
            (target->vx * toBotX + target->vy * toBotY) / toBotLen > KITE_CLOSING_YD_SEC;

        // Kite only with the target IN SIGHT. Legging away to hold a band we
        // cannot shoot across is pointless, and it deadlocks LoS reacquisition:
        // a pillar sitting at the kite radius means every LoS-seeking step in
        // crosses the trigger and bounces straight back out, so sight is never
        // regained (drill: the hunter jiggled 12s at ~10y from a stunned healer
        // he could not see). Sightless => seek LoS below (approach/tangent).
        if (sight && dist < RANGED_KITE_TRIGGER && closing)
        {
            _meleeHold.erase(bot->GetGUID());
            float rx = bot->GetPositionX() - target->pos.GetPositionX();
            float ry = bot->GetPositionY() - target->pos.GetPositionY();
            float const rlen = std::sqrt(rx * rx + ry * ry);
            if (rlen < 0.01f)
            {
                rx = 1.0f;
                ry = 0.0f;
            }
            else
            {
                rx /= rlen;
                ry /= rlen;
            }

            // Hunter (ranged-auto): Auto Shot cannot fire on the move regardless
            // of facing — it stutter-steps to shoot (run-20) — so a fast RADIAL
            // flee to re-open the band beats a slow facing arc. Validated kite;
            // keep it verbatim (no holdFacing).
            if (IsRangedAutoFighter(bot))
            {
                order.dest.Relocate(bot->GetPositionX() + rx * RANGED_KITE_LEG,
                                    bot->GetPositionY() + ry * RANGED_KITE_LEG,
                                    bot->GetPositionZ());
                return order;
            }

            // Caster (Layer B, facing-and-positioning-design.md): kite FACING the
            // target, not with its back turned. Radial flee forfeits every cast
            // and reads as a rout; instead arc-retreat while holding facing on the
            // focus, so instants land on the move (M1) and the kit's CC — not
            // out-running an equal-speed melee — buys the real distance. The
            // primitive prices the outward component honestly as a backpedal
            // (4.5). Side is stable per bot so the arc commits.
            float const side = (bot->GetGUID().GetCounter() & 1) ? 1.0f : -1.0f;
            float mx = -ry * side + rx * 0.5f;      // tangent + outward: arc away while facing the target
            float my = rx * side + ry * 0.5f;
            float const mlen = std::max(0.01f, std::sqrt(mx * mx + my * my));
            order.dest.Relocate(bot->GetPositionX() + (mx / mlen) * RANGED_KITE_LEG,
                                bot->GetPositionY() + (my / mlen) * RANGED_KITE_LEG,
                                bot->GetPositionZ());
            order.holdFacing = true;
            order.facing = bot->GetAngle(target->pos.GetPositionX(), target->pos.GetPositionY());
            return order;
        }

        if (sight && dist <= (wasHolding ? RANGED_RESUME_RANGE : RANGED_HOLD_RANGE))
        {
            _meleeHold.insert(bot->GetGUID());
            order.dest = bot->GetPosition();
            return order;
        }
        _meleeHold.erase(bot->GetGUID());

        // Run 19: sight-broken pursuit of an orbiting runner is a 10y
        // merry-go-round — 74 seconds chasing her COORDINATES around the
        // stone, LoS never reacquired, every timer tick refused (the
        // pursuit curve tracks the orbit instead of cutting it). Lead
        // the velocity so the path aims where she is GOING; sight comes
        // back, the band plants, the gun speaks.
        if (!sight)
        {
            float const lead = std::clamp((dist - 5.0f) / 20.0f, 0.0f, 1.0f);
            order.dest.Relocate(target->pos.GetPositionX() + target->vx * lead,
                                target->pos.GetPositionY() + target->vy * lead,
                                target->pos.GetPositionZ());

            // Run 22 — the CORNER DEADLOCK: a target parked EXACTLY past
            // a corner gives the lead nothing (v=0), the path terminates
            // at the corner edge, and he stands one arc-step from sight
            // forever. Sightless and close = step the tangent instead of
            // her coordinates; the side is stable per bot so the arc
            // commits instead of flip-flopping.
            float const speed2 = target->vx * target->vx + target->vy * target->vy;
            if (dist <= RANGED_HOLD_RANGE && speed2 < 1.0f)
            {
                float dx = target->pos.GetPositionX() - bot->GetPositionX();
                float dy = target->pos.GetPositionY() - bot->GetPositionY();
                float const len = std::max(0.1f, std::sqrt(dx * dx + dy * dy));
                float const side = (bot->GetGUID().GetCounter() & 1) ? 1.0f : -1.0f;
                order.dest.Relocate(target->pos.GetPositionX() + side * (-dy / len) * 4.0f,
                                    target->pos.GetPositionY() + side * (dx / len) * 4.0f,
                                    target->pos.GetPositionZ());
            }
        }
        return order;    // approach to the band; chase styles are a melee vocabulary
    }

    // Layer A (facing-and-positioning-design.md): a melee chaser FACES its focus
    // while it moves — the decoupled-facing primitive. When the chase leg heads
    // straight at the target this is an ordinary forward run; when the leg goes
    // lateral (LEAD/INTERCEPT) or away it becomes a strafe (7.0) / backpedal
    // (4.5) with the target held in view, instead of facing its own path. Ranged
    // band-hold returned above untouched (its kite becomes a proper strafe in
    // Layer B). Brain's B9 face-at-reach still governs the planted case (the
    // core no-ops SetFacingToObject while moving, so they compose).
    order.holdFacing = dist > FACING_HOLD_MIN_YD;   // point-blank: bearing unstable → plain forward
    if (order.holdFacing)
        order.facing = bot->GetAngle(target->pos.GetPositionX(), target->pos.GetPositionY());

    // Layer C — CC-window & Pre-Finisher rear move. The target's BACK arc is opposite
    // its orientation at melee reach: route there and hold, facing the target the
    // whole way (Layer A strafe). Position behind lifts positional builder vetoes (Backstab/Ambush)
    // and eliminates target DODGE and PARRY on Kidney Shot and finishers.
    // Trigger condition:
    //  1. Target is currently CC'd (stunned/feared)
    //  2. OR Rogue is preparing to land a Kidney Shot / Finisher (comboPoints >= 4)
    bool const seekingPreFinisherRear = (bot->getClass() == CLASS_ROGUE && bot->GetComboPoints(target->guid) >= 4);
    bool const stealthedSapSeek = (bot->getClass() == CLASS_ROGUE && bot->HasStealthAura() && !bot->IsInCombat());
    bool const inDanceRear = (bot->getClass() == CLASS_ROGUE && bot->GetShapeshiftForm() == FORM_SHADOW_DANCE);
    bool const activeCcRear = target->ccd && float(target->ccdRemainingMs) > REAR_MIN_CC_MS;

    if ((activeCcRear || seekingPreFinisherRear || stealthedSapSeek || inDanceRear) && dist < REAR_SEEK_MAX_YD)
    {
        // "Behind" is the whole rear HALF-ARC, not one point — the
        // positional gates (Backstab/Ambush, no dodge/parry) pass anywhere
        // in it, and rear access is the rogue's damage kernel: no behind =
        // no ambushes = loss. A pillar-hugged target blocks the dead-astern
        // point long before it blocks the arc (drill 7 geometry: one bad
        // point, ~most of the arc open). Fan the arc: dead-astern first
        // (max margin against target rotation), then offsets on the bot's
        // own side (shortest walk, no crossing the front), then the far
        // side; first occupiable spot wins. Only a fully-walled rear —
        // a genuine corner — falls back to fighting from the current spot.
        float const backDir = target->pos.GetOrientation() + float(M_PI);
        float diff = bot->GetAngle(target->pos.GetPositionX(), target->pos.GetPositionY())
            + float(M_PI) - backDir;
        while (diff > float(M_PI))
            diff -= 2.0f * float(M_PI);
        while (diff < -float(M_PI))
            diff += 2.0f * float(M_PI);
        float const botSide = diff >= 0.0f ? 1.0f : -1.0f;

        bool found = false;
        Position rear;
        for (float off : { 0.0f, 0.35f, 0.7f, 1.05f, 1.31f })    // 0..75°: inside the rear half with rotation margin
        {
            for (float side : { botSide, -botSide })
            {
                if (off == 0.0f && side != botSide)
                    continue;
                float const a = backDir + off * side;
                Position const cand(target->pos.GetPositionX() + std::cos(a) * REAR_HOLD_YD,
                                    target->pos.GetPositionY() + std::sin(a) * REAR_HOLD_YD,
                                    target->pos.GetPositionZ());
                if (truth.RayOccupiable(bot->GetPosition(), cand))
                {
                    rear = cand;
                    found = true;
                    break;
                }
            }
            if (found)
                break;
        }

        _meleeHold.erase(bot->GetGUID());
        order.dest = found ? rear : bot->GetPosition();
        order.holdFacing = true;
        order.facing = bot->GetAngle(target->pos.GetPositionX(), target->pos.GetPositionY());
        return order;
    }

    // B9: stand at reach and swing instead of dancing through the target.
    // Run 22 — the CORNER DEADLOCK: 2D distance alone latched the hold
    // 0.5y from a target parked exactly past a pillar corner, stone
    // between every swing, forever (dist never exceeded RESUME). A hold
    // without sight is not a hold — keep the chase order live so the
    // path wraps the corner.
    if (dist <= (wasHolding ? MELEE_RESUME_RANGE : MELEE_HOLD_RANGE)
        && truth.RayLoS(bot->GetPosition(), target->pos))
    {
        _meleeHold.insert(bot->GetGUID());
        order.dest = bot->GetPosition();
        return order;
    }
    _meleeHold.erase(bot->GetGUID());

    switch (state.directive.chaseStyle)
    {
        case ChaseStyle::DIRECT:
            break;
        case ChaseStyle::INTERCEPT:
        {
            auto itr = _plannedDest.find(state.directive.focus);
            if (itr != _plannedDest.end())
                order.dest = itr->second;
            break;
        }
        case ChaseStyle::LEAD:
        {
            // Sim purple: lead = clamp((d - 100px) / 200px, 0, 1) of one
            // second's velocity — in yards: dead zone 10y, full lead at 30y.
            float const d = bot->GetExactDist2d(&target->pos);
            float const lead = std::clamp((d - 10.0f) / 20.0f, 0.0f, 1.0f);
            order.dest.Relocate(target->pos.GetPositionX() + target->vx * lead,
                                target->pos.GetPositionY() + target->vy * lead,
                                target->pos.GetPositionZ());
            break;
        }
    }
    return order;
}

// The runner (sim: computeBlueTarget) — one hide point per pillar, scored.
MoveOrder MovePlanner::PlanHide(Player* bot, BotState& state, Perception const& truth)
{
    // The threat anchor is the nearest chaser that can actually act — a
    // feared unit sprinting past her must not steer the opposite-bearing.
    UnitTrack const* nearest = nullptr;
    float nearestDist = std::numeric_limits<float>::max();
    bool nearestCcd = true;
    for (UnitTrack const& enemy : truth.OpponentsOf(state.team))
    {
        if (!enemy.alive)
            continue;
        float const d = bot->GetExactDist2d(&enemy.pos);
        if ((nearestCcd && !enemy.ccd) || (d < nearestDist && enemy.ccd == nearestCcd))
        {
            nearestDist = d;
            nearest = &enemy;
            nearestCcd = enemy.ccd;
        }
    }
    if (!nearest)
        return {};

    Position const threat(nearest->pos.GetPositionX() + nearest->vx * THREAT_LEAD_SEC,
                          nearest->pos.GetPositionY() + nearest->vy * THREAT_LEAD_SEC,
                          nearest->pos.GetPositionZ());

    CoverMap const* cover = truth.Cover();
    if (!cover)
    {
        if (_warnedNoCover.insert(bot->GetGUID()).second)
            LOG_ERROR("arenabots", "planner: NO COVER DATA for map {} — {} falls back to plain keep-away",
                truth.GetMap() ? truth.GetMap()->GetId() : 0, bot->GetName());
        return PlanKeepAway(bot, threat);
    }

    float const botSpeed = std::max(bot->GetSpeed(MOVE_RUN), 0.1f);

    // FINDING A3: which pillar is she physically hugging? Its hide point is
    // reached by walking the ring around the stone — a cheap arc — never by
    // the straight line, so it must not eat the open-field detour penalty
    // (that penalty is what launched the 58yd suicide run off a working
    // pillar in the first live match). The hugged pillar also anchors the
    // hysteresis: with a glued chaser every candidate scores near-equal and
    // a last-winner anchor flaps.
    uint32 huggedIndex = std::numeric_limits<uint32>::max();
    float huggedDist = std::numeric_limits<float>::max();
    for (uint32 i = 0; i < cover->objects.size(); ++i)
    {
        float const d = bot->GetExactDist2d(&cover->objects[i].centre);
        if (d <= cover->objects[i].cornerRadius + HIDE_GAP + HUG_RANGE && d < huggedDist)
        {
            huggedDist = d;
            huggedIndex = i;
        }
    }

    CoverState& coverState = _cover[bot->GetGUID()];
    uint32 const anchorIndex = huggedIndex != std::numeric_limits<uint32>::max()
        ? huggedIndex
        : coverState.committed;

    auto const plannedItr = _plannedDest.find(bot->GetGUID());
    Position const* lastPlanned = plannedItr != _plannedDest.end() ? &plannedItr->second : nullptr;

    struct Candidate
    {
        bool found = false;
        Position hide;
        float score = -std::numeric_limits<float>::max();
        float dThetaSigned = 0.0f;      // hugged pillar only: signed ring arc to this candidate
        float minChaser = 0.0f;         // gate 5.4: the candidate's threat window, exported as destWindowSec
    };
    std::vector<Candidate> candidates(cover->objects.size());

    float bestScore = -std::numeric_limits<float>::max();
    uint32 bestIndex = std::numeric_limits<uint32>::max();

    // Gate 5.4: best stay-window reachable within ~1 GCD of movement —
    // what a MOVE action would buy the engine (repositionGainSec).
    float bestNearWindowSec = 0.0f;

    // DENIAL (the zoning term — old scorer lesson relearned live: a pure
    // time score is radial flight in disguise): reward candidates for every
    // chaser whose sightline the stone breaks, evaluated at their slightly
    // led positions so a point about to be flanked reads as flanked. This
    // is what makes "block the two, face the one" beat running into the
    // open when the pack splits around the sides.
    auto denialFor = [&](Position const& hide, float travelTime) -> float
    {
        float const lead = std::min(travelTime, DENIAL_LEAD_CAP_SEC);
        uint32 total = 0;
        uint32 blocked = 0;
        for (UnitTrack const& enemy : truth.OpponentsOf(state.team))
        {
            if (!enemy.alive || enemy.ccdRemainingMs > DENIAL_CC_IGNORE_MS)
                continue;                       // sightline worthless while its CC clock still runs
            ++total;
            Position const led(enemy.pos.GetPositionX() + enemy.vx * lead,
                               enemy.pos.GetPositionY() + enemy.vy * lead,
                               enemy.pos.GetPositionZ());
            if (!truth.RayLoS(hide, led))
                ++blocked;
        }
        return total ? DENIAL_WEIGHT_SEC * float(blocked) / float(total) : 0.0f;
    };

    // A14: enemy travel time (seconds, no CC clock) to a point on this
    // pillar's ring, paying the around-the-stone detour when the straight
    // path clips the solid disc.
    auto enemyTravelTo = [&](UnitTrack const& enemy, CoverObject const& pillar, float px, float py) -> float
    {
        float const v = std::max(enemy.runSpeed, 0.1f);
        float const ex = enemy.pos.GetPositionX();
        float const ey = enemy.pos.GetPositionY();
        float const dx = px - ex;
        float const dy = py - ey;
        float const straightLen = std::sqrt(dx * dx + dy * dy);
        float time = straightLen / v;

        float const cx = pillar.centre.GetPositionX();
        float const cy = pillar.centre.GetPositionY();
        float t = 0.0f;
        if (straightLen > 0.01f)
            t = std::clamp(((cx - ex) * dx + (cy - ey) * dy) / (straightLen * straightLen), 0.0f, 1.0f);
        float const qx = ex + dx * t - cx;
        float const qy = ey + dy * t - cy;

        if (qx * qx + qy * qy < pillar.flatRadius * pillar.flatRadius)
        {
            float const ringR = pillar.cornerRadius + HIDE_GAP;
            float const dTheta = std::fabs(std::remainder(
                std::atan2(py - cy, px - cx) - std::atan2(ey - cy, ex - cx), 2.0f * float(M_PI)));
            float const eCentreDist = std::sqrt((ex - cx) * (ex - cx) + (ey - cy) * (ey - cy));
            float const around = (std::max(0.0f, eCentreDist - ringR) + dTheta * ringR) / v;
            time = std::max(time, around);
        }

        return time;
    };

    // ONWARD MOBILITY (A13): seconds of ring travel available FROM the
    // candidate before an enemy genuinely meets her, best of the two
    // directions. Same cut semantics as arc exposure — release-then-travel,
    // and the conga-follower (who arrives just after her everywhere by
    // construction) counts nowhere. Pure distance arithmetic, no rays.
    auto onwardFor = [&](CoverObject const& pillar, float bearing, float ringRadius, float herArrival) -> float
    {
        uint32 const maxSteps = uint32(float(M_PI) / ARC_SAMPLE_RAD);
        float best = 0.0f;
        for (int dir : { 1, -1 })
        {
            float open = ONWARD_HORIZON_SEC;
            for (uint32 s = 1; s <= maxSteps; ++s)
            {
                float const ang = bearing + float(dir) * float(s) * ARC_SAMPLE_RAD;
                float const sx = pillar.centre.GetPositionX() + std::cos(ang) * ringRadius;
                float const sy = pillar.centre.GetPositionY() + std::sin(ang) * ringRadius;
                float const herTime = herArrival + float(s) * ARC_SAMPLE_RAD * ringRadius / botSpeed;

                bool cut = false;
                for (UnitTrack const& enemy : truth.OpponentsOf(state.team))
                {
                    if (!enemy.alive)
                        continue;
                    float const ccdSec = float(enemy.ccdRemainingMs) / float(IN_MILLISECONDS);
                    if (enemyTravelTo(enemy, pillar, sx, sy) + ccdSec < herTime - ARC_CUT_LEAD_SEC)
                    {
                        cut = true;
                        break;
                    }

                    // A20a: onward uses the same closer rule as transit —
                    // "you can leave later" must not promise a lane the
                    // charge pricing has already fenced off.
                    if (enemy.closerReady && ccdSec + CLOSER_FLIGHT_SEC < herTime - ARC_CUT_LEAD_SEC)
                    {
                        float const wdx = sx - enemy.pos.GetPositionX();
                        float const wdy = sy - enemy.pos.GetPositionY();
                        if (wdx * wdx + wdy * wdy <= CLOSER_REACH * CLOSER_REACH
                            && truth.RayLoS(Position(sx, sy, pillar.centre.GetPositionZ()), enemy.pos))
                        {
                            cut = true;
                            break;
                        }
                    }
                }
                if (cut)
                {
                    open = float(s - 1) * ARC_SAMPLE_RAD * ringRadius / botSpeed;
                    break;
                }
            }
            best = std::max(best, std::min(open, ONWARD_HORIZON_SEC));
        }
        return best;
    };

    for (uint32 i = 0; i < cover->objects.size(); ++i)
    {
        CoverObject const& pillar = cover->objects[i];
        float const baseBearing = std::atan2(pillar.centre.GetPositionY() - threat.GetPositionY(),
                                             pillar.centre.GetPositionX() - threat.GetPositionX());

        // Bearing pool: the hugged pillar samples its WHOLE ring — when
        // chasers split around the sides the best point is nowhere near
        // "opposite the nearest" and must still be a candidate. Distant
        // pillars keep the opposite point + fallbacks (from far away, the
        // opposite side is the pillar's one honest offer). Rays remain the
        // only occupiability authority; each pillar runs on its best
        // occupiable bearing.
        float bearings[HUG_RING_SAMPLES];
        uint32 bearingCount = 0;
        if (i == huggedIndex)
        {
            for (; bearingCount < HUG_RING_SAMPLES; ++bearingCount)
                bearings[bearingCount] = baseBearing + float(bearingCount) * (2.0f * float(M_PI) / float(HUG_RING_SAMPLES));
        }
        else
        {
            for (float delta : RING_FALLBACKS)
                bearings[bearingCount++] = baseBearing + delta;
        }

        for (uint32 b = 0; b < bearingCount; ++b)
        {
            // Probe-built points are exterior BY CONSTRUCTION (the ray hit
            // the stone from outside and stepped back off it), so no
            // occupiability test — in particular NOT the own-eye rule: the
            // whole point of the far ring is that she can't see it yet, and
            // demanding visibility rejected exactly the "block the two"
            // candidates and left her planted while the pack walked up
            // (log fight-3-1784293427). RayOccupiable remains the gate for
            // any future candidate that is not built from a surface probe.
            Position const hide = HidePointAt(truth, pillar, bearings[b]);

            // The sim's terms plus denial, all in seconds.
            float travel;
            float rawArrival;       // un-penalised arrival time, feeds onward mobility
            float dThetaSigned = 0.0f;
            if (i == huggedIndex)
            {
                // Ring arc around her own stone: |Δbearing| × ring radius —
                // a few yards of wrap, never an open-field detour.
                float const ringRadius = std::max(pillar.centre.GetExactDist2d(&hide), huggedDist);
                float const botBearing = std::atan2(bot->GetPositionY() - pillar.centre.GetPositionY(),
                                                    bot->GetPositionX() - pillar.centre.GetPositionX());
                dThetaSigned = std::remainder(bearings[b] - botBearing, 2.0f * float(M_PI));
                float const dTheta = std::fabs(dThetaSigned);
                travel = dTheta * ringRadius / botSpeed;
                rawArrival = travel;

                // Reversing the standing rotation direction must pay for
                // itself — near-ties otherwise shuttle her back and forth
                // along the wall while the pack regroups on top of her.
                // Continuing it earns a gentle pull, so parity ties extend
                // the gap instead of wiggling at a corner.
                if (coverState.ringDir != 0 && dTheta > DIRECTION_DEADZONE_RAD
                    && (dThetaSigned > 0.0f ? 1 : -1) != coverState.ringDir)
                    travel += REVERSAL_PENALTY_SEC;
                else if (coverState.ringDir != 0 && dTheta > 0.05f
                    && (dThetaSigned > 0.0f ? 1 : -1) == coverState.ringDir)
                    travel -= DIRECTION_TIEBREAK_SEC;

                // Arc exposure: samples along the wrap that a live chaser
                // reaches genuinely FIRST are cuts — rotating into an
                // oncoming wrapper is no longer free. The conga-follower
                // behind her arrives just AFTER her everywhere and counts
                // nowhere.
                uint32 const arcSamples = std::max(1u, uint32(dTheta / ARC_SAMPLE_RAD));
                for (uint32 a = 1; a <= arcSamples; ++a)
                {
                    float const ang = botBearing + dThetaSigned * float(a) / float(arcSamples);
                    float const sx = pillar.centre.GetPositionX() + std::cos(ang) * ringRadius;
                    float const sy = pillar.centre.GetPositionY() + std::sin(ang) * ringRadius;
                    float const herTime = dTheta * float(a) / float(arcSamples) * ringRadius / botSpeed;
                    float const stepSec = dTheta / float(arcSamples) * ringRadius / botSpeed;
                    Position const sample(sx, sy, pillar.centre.GetPositionZ());

                    uint32 cutters = 0;
                    uint32 seen = 0;
                    for (UnitTrack const& enemy : truth.OpponentsOf(state.team))
                    {
                        if (!enemy.alive)
                            continue;
                        float const ccdSec = float(enemy.ccdRemainingMs) / float(IN_MILLISECONDS);
                        bool cutter = enemyTravelTo(enemy, pillar, sx, sy) + ccdSec < herTime - ARC_CUT_LEAD_SEC;

                        // A18: a sample inside an armed closer's window that
                        // he can SEE is a cut — no anchor exemption here,
                        // flight reach is avoidable exposure by definition.
                        // A20b: cutters COUNT — eat-one beats eat-two.
                        bool const inWindow = !cutter && enemy.closerReady
                            && sample.GetExactDist2d(&enemy.pos) <= CLOSER_REACH
                            && ccdSec + CLOSER_FLIGHT_SEC < herTime - ARC_CUT_LEAD_SEC;
                        bool const wantSight = enemy.guid != nearest->guid && ccdSec <= herTime;
                        if (inWindow || wantSight)
                        {
                            bool const sees = truth.RayLoS(sample, enemy.pos);
                            if (inWindow && sees)
                                cutter = true;
                            if (wantSight && sees)
                                ++seen;
                        }
                        if (cutter)
                            ++cutters;
                    }
                    travel += stepSec * float(std::min(cutters, CUTTER_COUNT_CAP)) * EXPOSURE_WEIGHT;
                    travel += stepSec * float(seen) * SIGHT_WEIGHT;
                }
            }
            else
            {
                float const legLen = bot->GetExactDist2d(&hide);
                travel = legLen / botSpeed;
                rawArrival = travel;
                if (!truth.RayLoS(bot->GetPosition(), hide))
                    travel += (pillar.flatRadius * 2.0f) * 1.5f / botSpeed;  // sim: +BLOCK*1.5 detour when the straight run is blocked

                // Transit exposure: charge every stretch of the leg a
                // chaser can cut. A fully covered dash ~triples; a leg away
                // from a bunched pack stays cheap.
                int const samples = std::max(1, int(legLen / TRANSIT_SAMPLE_STEP));
                float exposedSeconds = 0.0f;
                float seenSeconds = 0.0f;
                for (int step = 1; step <= samples; ++step)
                {
                    float const f = float(step) / float(samples);
                    float const sx = bot->GetPositionX() + (hide.GetPositionX() - bot->GetPositionX()) * f;
                    float const sy = bot->GetPositionY() + (hide.GetPositionY() - bot->GetPositionY()) * f;
                    float const herTime = legLen * f / botSpeed;
                    float const stepSec = legLen / float(samples) / botSpeed;
                    Position const sample(sx, sy, bot->GetPositionZ());

                    uint32 cutters = 0;
                    for (UnitTrack const& enemy : truth.OpponentsOf(state.team))
                    {
                        if (!enemy.alive)
                            continue;
                        float const ccdSec = float(enemy.ccdRemainingMs) / float(IN_MILLISECONDS);
                        float const dx2 = sx - enemy.pos.GetPositionX();
                        float const dy2 = sy - enemy.pos.GetPositionY();
                        float const enemyDist = std::sqrt(dx2 * dx2 + dy2 * dy2);
                        bool cutter = enemyDist / std::max(enemy.runSpeed, 0.1f) + ccdSec
                            < herTime + EXPOSURE_MARGIN_SEC;

                        // A18: window + LoS = the closer cuts this sample.
                        // A20b: cutters COUNT — eat-one beats eat-two.
                        bool const inWindow = !cutter && enemy.closerReady && enemyDist <= CLOSER_REACH
                            && ccdSec + CLOSER_FLIGHT_SEC < herTime + EXPOSURE_MARGIN_SEC;
                        bool const wantSight = enemy.guid != nearest->guid && ccdSec <= herTime;
                        if (inWindow || wantSight)
                        {
                            bool const sees = truth.RayLoS(sample, enemy.pos);
                            if (inWindow && sees)
                                cutter = true;
                            if (wantSight && sees)
                                seenSeconds += stepSec;
                        }
                        if (cutter)
                            ++cutters;
                    }
                    exposedSeconds += stepSec * float(std::min(cutters, CUTTER_COUNT_CAP));
                }
                travel += exposedSeconds * EXPOSURE_WEIGHT + seenSeconds * SIGHT_WEIGHT;
            }

            float minChaserTime = std::numeric_limits<float>::max();
            float crowdSum = 0.0f;
            float minCrowdContribution = 0.0f;
            for (UnitTrack const& enemy : truth.OpponentsOf(state.team))
            {
                if (!enemy.alive)
                    continue;

                float const ccdSec = float(enemy.ccdRemainingMs) / float(IN_MILLISECONDS);
                float enemyTime = enemyTravelTo(enemy, pillar, hide.GetPositionX(), hide.GetPositionY())
                    + ccdSec;                                                    // release, THEN travel

                // A18: armed closer + candidate in his window + LoS = flight.
                if (enemy.closerReady && enemy.pos.GetExactDist2d(&hide) <= CLOSER_REACH
                    && truth.RayLoS(hide, enemy.pos))
                    enemyTime = std::min(enemyTime, CLOSER_FLIGHT_SEC + ccdSec);

                // H2: a candidate a shooter can see inside his reach is
                // under fire on arrival — the run-16 finding's hide-side
                // half (she treated the 35y hunter as harmless distance
                // and stood in his sightline; A22/A24 flags, runs 16-18).
                if (enemy.reachYd > MELEE_REACH_YD && enemy.pos.GetExactDist2d(&hide) <= enemy.reachYd
                    && truth.RayLoS(hide, enemy.pos))
                    enemyTime = std::min(enemyTime, RANGED_CONTACT_SEC + ccdSec);

                // A chaser on this pillar's ring must WRAP to the candidate
                // like she does — straight-line time through the stone
                // understated them by ~1s and biased the score against
                // rotating away (the merry-go-round never won on paper).
                float const enemyCentreDist = enemy.pos.GetExactDist2d(&pillar.centre);
                if (enemyCentreDist <= pillar.cornerRadius + HIDE_GAP + HUG_RANGE)
                {
                    float const enemyBearing = std::atan2(enemy.pos.GetPositionY() - pillar.centre.GetPositionY(),
                                                          enemy.pos.GetPositionX() - pillar.centre.GetPositionX());
                    float eTheta = std::fabs(bearings[b] - enemyBearing);
                    while (eTheta > float(M_PI))
                        eTheta = std::fabs(eTheta - 2.0f * float(M_PI));
                    float const enemyRing = std::max(enemyCentreDist, pillar.centre.GetExactDist2d(&hide));
                    enemyTime = std::max(enemyTime, eTheta * enemyRing / std::max(enemy.runSpeed, 0.1f));
                }

                // A19a as amended by A24: where-not-to-stand is an
                // at-release question, but the fence phases in only when
                // the remaining clock leaves just enough time to leave.
                float const crowdTime = std::max(enemyTime - ccdSec, ccdSec - REPOSITION_LEAD_SEC);
                float const crowdContribution = std::max(0.0f, CROWD_HORIZON_SEC - crowdTime);
                crowdSum += crowdContribution;

                if (enemyTime < minChaserTime)
                {
                    minChaserTime = enemyTime;
                    minCrowdContribution = crowdContribution;
                }
            }

            // The nearest threat is already the min itself — crowding
            // charges only the OTHERS, so a lone chaser costs nothing extra.
            crowdSum -= minCrowdContribution;

            float const onward = onwardFor(pillar, bearings[b], pillar.centre.GetExactDist2d(&hide), rawArrival);

            // A19b: the standing destination holds ties.
            float const incumbency = lastPlanned && lastPlanned->GetExactDist2d(&hide) <= INCUMBENT_RADIUS
                ? INCUMBENT_BONUS_SEC
                : 0.0f;

            // Gate 5.4: the cast-anchored incumbency (A19b mechanism, cast
            // flavour) — while LAST tick's CastBid stands, staying put
            // earns up to its value, capped so a collapsing threat window
            // always outbids a heal-in-progress. Movement's argmax — not
            // a veto — decides whether holding for the cast wins.
            float const castHold = state.castBid.active
                && bot->GetExactDist2d(&hide) <= INCUMBENT_RADIUS
                ? std::min(state.castBid.valueSec, CAST_BID_HOLD_CAP_SEC)
                : 0.0f;

            // A21: exits are insurance — pay for them in proportion to how
            // soon this candidate would actually need one.
            float const urgency = std::clamp(1.0f - minChaserTime / ONWARD_HORIZON_SEC, 0.0f, 1.0f);

            float const score = minChaserTime - travel + denialFor(hide, travel) - CROWD_WEIGHT * crowdSum
                + ONWARD_WEIGHT * onward * urgency + incumbency + castHold
                - CONTACT_WEIGHT * std::max(0.0f, CONTACT_HORIZON_SEC - minChaserTime);

            if (rawArrival <= REPOSITION_LEG_SEC)
                bestNearWindowSec = std::max(bestNearWindowSec, minChaserTime);

            if (!candidates[i].found || score > candidates[i].score)
            {
                candidates[i].found = true;
                candidates[i].hide = hide;
                candidates[i].score = score;
                candidates[i].dThetaSigned = dThetaSigned;
                candidates[i].minChaser = minChaserTime;
            }
        }

        if (!candidates[i].found)
            continue;

        if (i == anchorIndex)
            candidates[i].score += HYSTERESIS_SEC;

        if (candidates[i].score > bestScore)
        {
            bestScore = candidates[i].score;
            bestIndex = i;
        }
    }

    if (bestIndex == std::numeric_limits<uint32>::max())
    {
        // Every pillar rejected (should not happen on an authored map): at
        // least stay mobile rather than parking.
        LOG_ERROR("arenabots", "planner: every hide candidate failed occupiability for {} — keep-away leg", bot->GetName());
        return PlanKeepAway(bot, threat);
    }

    // Commitment: the winner is emitted immediately only while it matches
    // the committed pillar; a swap must hold the argmax for a sustained run
    // first. The hide point WITHIN the committed pillar always tracks live.
    uint32 chosen = bestIndex;
    if (coverState.committed == std::numeric_limits<uint32>::max() || !candidates[coverState.committed].found)
    {
        coverState.committed = bestIndex;
        coverState.pendingTicks = 0;
    }
    else if (bestIndex != coverState.committed)
    {
        if (bestIndex == coverState.pending)
            ++coverState.pendingTicks;
        else
        {
            coverState.pending = bestIndex;
            coverState.pendingTicks = 1;
        }

        if (coverState.pendingTicks >= SWAP_COMMIT_TICKS)
        {
            coverState.committed = bestIndex;
            coverState.pendingTicks = 0;
        }
        else
            chosen = coverState.committed;
    }
    else
        coverState.pendingTicks = 0;

    // Standing rotation direction: set while genuinely wrapping, kept
    // through micro-adjustments inside the dead zone.
    if (chosen == huggedIndex && std::fabs(candidates[chosen].dThetaSigned) > DIRECTION_DEADZONE_RAD)
        coverState.ringDir = candidates[chosen].dThetaSigned > 0.0f ? 1 : -1;
    else if (chosen != huggedIndex)
        coverState.ringDir = 0;

    // GATE 5.4 — the precise budget export: the candidate min-chaser
    // arithmetic (release-then-travel, stone detour, ring wrap, closer
    // flight) evaluated READ-ONLY at the current position. Not an argmax
    // candidate — surfacing the number cannot shift a single order, which
    // is what keeps the movement bench green by construction.
    {
        CoverObject const& anchor = cover->objects[huggedIndex != std::numeric_limits<uint32>::max()
            ? huggedIndex : chosen];
        float const px = bot->GetPositionX();
        float const py = bot->GetPositionY();
        float stayWindow = MoveBudget::FREE_SEC;
        for (UnitTrack const& enemy : truth.OpponentsOf(state.team))
        {
            if (!enemy.alive)
                continue;

            float const ccdSec = float(enemy.ccdRemainingMs) / float(IN_MILLISECONDS);
            float enemyTime = enemyTravelTo(enemy, anchor, px, py) + ccdSec;

            if (enemy.closerReady && enemy.pos.GetExactDist2d(px, py) <= CLOSER_REACH
                && truth.RayLoS(bot->GetPosition(), enemy.pos))
                enemyTime = std::min(enemyTime, CLOSER_FLIGHT_SEC + ccdSec);

            // H2: standing in a shooter's sight inside his reach — the
            // stay-window is already spent.
            if (enemy.reachYd > MELEE_REACH_YD && enemy.pos.GetExactDist2d(px, py) <= enemy.reachYd
                && truth.RayLoS(bot->GetPosition(), enemy.pos))
                enemyTime = std::min(enemyTime, RANGED_CONTACT_SEC + ccdSec);

            float const enemyCentreDist = enemy.pos.GetExactDist2d(&anchor.centre);
            if (enemyCentreDist <= anchor.cornerRadius + HIDE_GAP + HUG_RANGE)
            {
                float const cx = anchor.centre.GetPositionX();
                float const cy = anchor.centre.GetPositionY();
                float const eTheta = std::fabs(std::remainder(
                    std::atan2(py - cy, px - cx) - std::atan2(enemy.pos.GetPositionY() - cy,
                        enemy.pos.GetPositionX() - cx), 2.0f * float(M_PI)));
                float const enemyRing = std::max(enemyCentreDist, anchor.centre.GetExactDist2d(px, py));
                enemyTime = std::max(enemyTime, eTheta * enemyRing / std::max(enemy.runSpeed, 0.1f));
            }

            stayWindow = std::min(stayWindow, enemyTime);
        }

        state.budget.stayWindowSec = stayWindow;
        state.budget.destWindowSec = candidates[chosen].minChaser;
        state.budget.repositionGainSec = std::max(0.0f, bestNearWindowSec - stayWindow);
        state.budget.computedMs = getMSTime();
    }

    MoveOrder best;
    best.active = true;
    best.dest = candidates[chosen].hide;
    best.reasonTag = chosen + 1;

    // A23: the intercept blackboard and incumbency keep the TRUE endpoint;
    // the executor gets the arc carrot so she walks the ring the score
    // priced, re-aimed every think.
    _plannedDest[bot->GetGUID()] = candidates[chosen].hide;
    if (chosen == huggedIndex && std::fabs(candidates[chosen].dThetaSigned) > ARC_CARROT_STEP_RAD)
    {
        CoverObject const& pillar = cover->objects[chosen];
        float const botBearing = std::atan2(bot->GetPositionY() - pillar.centre.GetPositionY(),
                                            bot->GetPositionX() - pillar.centre.GetPositionX());
        float const step = candidates[chosen].dThetaSigned > 0.0f ? ARC_CARROT_STEP_RAD : -ARC_CARROT_STEP_RAD;
        best.dest = HidePointAt(truth, pillar, botBearing + step);
    }
    return best;
}

MoveOrder MovePlanner::PlanKeepAway(Player* bot, Position const& threat)
{
    float dx = bot->GetPositionX() - threat.GetPositionX();
    float dy = bot->GetPositionY() - threat.GetPositionY();
    float const len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.01f)
    {
        dx = 1.0f;
        dy = 0.0f;
    }
    else
    {
        dx /= len;
        dy /= len;
    }

    MoveOrder order;
    order.active = true;
    order.dest.Relocate(bot->GetPositionX() + dx * KEEP_AWAY_LEG,
                        bot->GetPositionY() + dy * KEEP_AWAY_LEG,
                        bot->GetPositionZ());
    _plannedDest[bot->GetGUID()] = order.dest;
    return order;
}

} // namespace Arenabots
