/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsEqs.h"

#include "ArenaBotsCoverData.h"
#include "ArenaBotsKinematics.h"
#include "ArenaBotsPerception.h"
#include "Player.h"
#include "Random.h"
#include "Timer.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <vector>

namespace Arenabots
{

namespace
{
// The commit horizon: one committed leg covers this many seconds of travel.
// Sets the candidate ring radius (speed-scaled — a stealth-slowed bot draws
// a tighter ring than a sprinting one).
constexpr float HORIZON_SEC = 2.5f;
constexpr float RING_MIN_YD = 6.0f;
constexpr float RING_MAX_YD = 14.0f;

// Commit-event triggers.
constexpr float ARRIVE_YD = 2.0f;           // waypoint reached → next leg (CLOSE)
// Drill 1: at 6yd a target RUNNING to mid re-triggered a commit every
// ~0.85s — churn, not information. 10yd re-decides on a real repositioning.
constexpr float OBJ_DISPLACE_YD = 10.0f;
constexpr uint32 REVALIDATE_MS = 600;       // between events: confirm, don't re-sample

// Detection hard filter: candidates are never generated inside an enemy's
// stealth-detect boundary plus this margin — randomness only ever chooses
// among GOOD options.
constexpr float DETECT_MARGIN_YD = 2.0f;
// The exposure gradient reaches this far beyond the hard boundary: "3 yards
// from seen" prices far worse than "15 yards from seen".
constexpr float DETECT_GRADIENT_YD = 15.0f;

// Score weights (v2 — drills 1784655906/1784656011). Position units are
// ~seconds (CLOSE) / ~yards-scaled (HOLD). Exposure is MODE-scaled: while
// HOLDING it dominates (waiting unseen is the whole job), but on the CLOSE
// offense tolerates exposure to make the window — drill 1: weight 6 made
// the gradient outweigh progress and she meandered 10.5s over 15 yards
// while the shield clock ran. The hard detect filter still applies in both
// modes; the CLOSE weight only stops the SOFT gradient out-arguing arrival.
constexpr float W_POS_HOLD = 0.3f;          // per yard off the standoff ring
constexpr float W_EXPOSURE_HOLD = 6.0f;
constexpr float W_EXPOSURE_CLOSE = 2.0f;

// GUARD (Test 2): openness = yards of open ground to the nearest cover
// surface, normalised by this — the proxy for how many unseen arcs reach
// the spot. The ally floor keeps the healer healable: soft range penalty
// per yard past heal range, flat penalty for a broken ally sightline.
constexpr float GUARD_OPEN_NORM_YD = 20.0f;
constexpr float GUARD_ALLY_RANGE_YD = 36.0f;
constexpr float GUARD_ALLY_RANGE_W = 0.3f;
constexpr float GUARD_ALLY_LOS_PEN = 3.0f;
constexpr float W_COVER = 1.5f;
constexpr float W_NOVELTY = 1.5f;
constexpr float NOVELTY_ARC_RAD = 0.52f;    // ±30°: "the same arc again"
constexpr float SCORE_JITTER = 0.1f;        // tiebreak noise, frand only

constexpr uint32 TOP_K = 4;

struct EqsState
{
    bool committed = false;
    EqsMode mode = EqsMode::HOLD;
    Position dest;
    Position objAtCommit;
    uint32 sightSig = 0;        // visible-hostile count at commit
    uint32 lastValidateMs = 0;

    // Sequence = one approach/hold episode. Arc memory takes the bearing
    // only at sequence START (the human picks THE arc once per approach);
    // mid-sequence waypoint re-commits keep momentum via the continuation
    // candidate instead of churning the memory.
    bool sequenceLive = false;

    // Novelty memory (Mike's redline: last 2 committed arcs, per bot,
    // surviving across matches — same bot, different opening each game).
    float arcs[2] = { 0.0f, 0.0f };
    uint8 arcCount = 0;
};

// World-update thread only (BrainMgr runs from WorldScript::OnUpdate), so a
// translation-unit map is race-free. Survives match teardown by design —
// that is what makes the arc memory cross-match.
std::unordered_map<ObjectGuid, EqsState> s_eqs;

float AngDiff(float a, float b)
{
    float d = std::fmod(a - b, 2.0f * float(M_PI));
    if (d > float(M_PI))
        d -= 2.0f * float(M_PI);
    if (d < -float(M_PI))
        d += 2.0f * float(M_PI);
    return std::fabs(d);
}

// Is `p` inside `unit`'s frontal half-plane (the core's HasInArc(M_PI)
// detection arc), judged from the unit's tracked facing?
bool InFrontHalf(Position const& unitPos, float unitFacing, float px, float py)
{
    float const dx = px - unitPos.GetPositionX();
    float const dy = py - unitPos.GetPositionY();
    return std::cos(unitFacing) * dx + std::sin(unitFacing) * dy > 0.0f;
}

// Closest point of the 2d segment a→b to point p (the transit-exposure
// probe: where does this leg pass nearest the observer?).
void SegClosest(float ax, float ay, float bx, float by, float px, float py,
                float& cx, float& cy)
{
    float const dx = bx - ax;
    float const dy = by - ay;
    float const len2 = dx * dx + dy * dy;
    float t = len2 > 0.0001f ? ((px - ax) * dx + (py - ay) * dy) / len2 : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    cx = ax + dx * t;
    cy = ay + dy * t;
}

struct Candidate
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float score = 0.0f;
    float exposure = 0.0f;
};
}

bool EqsPickDest(Player* bot, Perception const& truth, VisibleView const* view,
                 EqsQuery const& q, Position& dest, EqsNote& note)
{
    if (!bot || !view)
        return false;

    std::vector<VisibleUnit const*> foes;
    for (VisibleUnit const& vu : view->units)
        if (vu.hostile && vu.track->alive)
            foes.push_back(&vu);
    uint32 const sightSig = uint32(foes.size());

    EqsState& st = s_eqs[bot->GetGUID()];
    uint32 const nowMs = getMSTime();
    bool const stealthed = bot->HasStealthAura();

    // --- Commit events ---------------------------------------------------
    bool resample = !st.committed;
    if (st.committed && st.mode != q.mode)
    {
        // Mode flip (hold→close) = a new approach: sequence breaks, the
        // novelty memory arms for the next pick.
        resample = true;
        st.sequenceLive = false;
    }
    if (st.committed && sightSig != st.sightSig)
    {
        // Sight gained or lost — new information, re-decide (human trigger).
        resample = true;
        st.sequenceLive = false;
    }
    // GUARD anchors on the bot's own opening position — walking toward the
    // committed spot moves the "objective" with her, so displacement would
    // self-trigger every leg. Guard re-decides on sight change only.
    if (!resample && q.mode != EqsMode::GUARD
        && st.objAtCommit.GetExactDist2d(&q.objective) > OBJ_DISPLACE_YD)
        resample = true;    // target walked; same approach, new geometry
    if (!resample && q.mode == EqsMode::CLOSE
        && bot->GetExactDist2d(st.dest.GetPositionX(), st.dest.GetPositionY()) < ARRIVE_YD)
        resample = true;    // waypoint reached — next leg of the curve

    // GUARD chains legs on the revalidate cadence while PLANTED: the ring
    // only reaches ~14y, so cover beyond one leg needs a re-decide on
    // arrival (drill 5: one commit at the gate, then statue). Cadence-gated
    // so the stay-put winner re-confirms at 600ms, never per-tick; argmax
    // mid-sequence keeps the chain deterministic.
    if (!resample && q.mode == EqsMode::GUARD
        && bot->GetExactDist2d(st.dest.GetPositionX(), st.dest.GetPositionY()) < ARRIVE_YD
        && getMSTimeDiff(st.lastValidateMs, nowMs) >= REVALIDATE_MS)
        resample = true;

    // Between events: cheap cadence-gated revalidation of the standing
    // commitment. Failure is a commit event; success returns the same point
    // (steer, don't re-roll — the arc stays smooth).
    if (!resample && getMSTimeDiff(st.lastValidateMs, nowMs) >= REVALIDATE_MS)
    {
        st.lastValidateMs = nowMs;
        bool valid = truth.RayOccupiable(bot->GetPosition(), st.dest);
        if (valid && stealthed)
            for (VisibleUnit const* foe : foes)
            {
                if (foe->detectRangeVsMe <= 0.0f)
                    continue;
                float const d = st.dest.GetExactDist2d(&foe->track->pos);
                if (d < foe->detectRangeVsMe + DETECT_MARGIN_YD
                    && InFrontHalf(foe->track->pos, foe->track->facing,
                                   st.dest.GetPositionX(), st.dest.GetPositionY()))
                {
                    valid = false;      // their facing swung — the spot went hot
                    break;
                }
            }
        if (!valid)
            resample = true;
    }

    if (!resample)
    {
        dest = st.dest;
        return true;
    }

    // --- Candidate generation (12: 8-ring + 4 biased) --------------------
    float const speed = std::max(bot->GetSpeed(MOVE_RUN), 0.1f);
    float const ringYd = std::clamp(speed * HORIZON_SEC, RING_MIN_YD, RING_MAX_YD);
    float const bx = bot->GetPositionX();
    float const by = bot->GetPositionY();
    float const bz = bot->GetPositionZ();
    float const objDistNow = bot->GetExactDist2d(&q.objective);

    struct RawPoint
    {
        float x, y, z;
    };
    std::vector<RawPoint> raw;
    raw.reserve(12);

    float const jitter = frand(0.0f, float(M_PI) / 4.0f);
    for (int i = 0; i < 8; ++i)
    {
        float const a = jitter + float(i) * float(M_PI) / 4.0f;
        raw.push_back({ bx + std::cos(a) * ringYd, by + std::sin(a) * ringYd, bz });
    }

    // Bias 1 — the objective bearing (progress is always on the menu).
    // GUARD's objective is its own anchor, so the bearing is meaningless
    // there — its biases are the stay-put point and the ally ward instead.
    if (q.mode != EqsMode::GUARD)
    {
        float const a = std::atan2(q.objective.GetPositionY() - by, q.objective.GetPositionX() - bx);
        raw.push_back({ bx + std::cos(a) * ringYd, by + std::sin(a) * ringYd, bz });
    }
    else
    {
        // Standing still is a first-class GUARD outcome (she may already be
        // hugging the right stone) — safe from commit storms because GUARD
        // has no arrival re-sample.
        raw.push_back({ bx, by, bz });
        if (q.hasAlly)
        {
            float const a = std::atan2(q.ally.GetPositionY() - by, q.ally.GetPositionX() - bx);
            raw.push_back({ bx + std::cos(a) * ringYd, by + std::sin(a) * ringYd, bz });
        }
    }
    // Bias 2 — continuation of the committed leg (momentum beats churn
    // mid-sequence; harmless duplicate when nothing is committed).
    if (st.committed)
    {
        float const a = std::atan2(st.dest.GetPositionY() - by, st.dest.GetPositionX() - bx);
        raw.push_back({ bx + std::cos(a) * ringYd, by + std::sin(a) * ringYd, bz });
    }
    // Bias 3 — the objective's REAR arc: the spot dead behind their facing
    // at the mode's working radius (undetectable at any range back there).
    if (q.mode != EqsMode::GUARD)
    {
        float const back = q.objFacing + float(M_PI);
        float const r = q.mode == EqsMode::HOLD ? q.standoffYd : std::max(q.arriveRadius, 4.0f);
        raw.push_back({ q.objective.GetPositionX() + std::cos(back) * r,
                        q.objective.GetPositionY() + std::sin(back) * r,
                        q.objective.GetPositionZ() });
    }
    // Bias 4 — toward the nearest authored cover (pillar tech: the approach
    // that keeps stone on the sightline).
    if (CoverMap const* cover = truth.Cover())
    {
        CoverObject const* best = nullptr;
        float bestD = 1e9f;
        for (CoverObject const& c : cover->objects)
        {
            float const d = bot->GetExactDist2d(&c.centre);
            if (d < bestD)
            {
                bestD = d;
                best = &c;
            }
        }
        if (best && bestD > best->cornerRadius + 1.0f)
        {
            float const a = std::atan2(best->centre.GetPositionY() - by, best->centre.GetPositionX() - bx);
            float const step = std::min(ringYd, bestD - best->cornerRadius - 1.0f);
            raw.push_back({ bx + std::cos(a) * step, by + std::sin(a) * step, bz });
        }
    }

    // --- Filter + score --------------------------------------------------
    std::vector<Candidate> cands;
    cands.reserve(raw.size());
    bool const noveltyLive = !st.sequenceLive && st.arcCount > 0;

    for (RawPoint const& r : raw)
    {
        Position const p(r.x, r.y, r.z);
        float const pObjDist = p.GetExactDist2d(&q.objective);

        // A candidate under the bot's feet re-arrives instantly and storms
        // the commit loop (drill 1: the rear-arc point == her position →
        // an every-tick resample). Arrived is arrived — offer progress only.
        // GUARD is exempt: staying put is its legitimate best case and it
        // has no arrival re-sample to storm.
        if (q.mode != EqsMode::GUARD && bot->GetExactDist2d(r.x, r.y) < ARRIVE_YD + 0.5f)
            continue;

        // Never away from the objective (CLOSE), never onto its toes (HOLD).
        if (q.mode == EqsMode::CLOSE && pObjDist > objDistNow + 2.0f)
            continue;
        if (q.mode == EqsMode::HOLD && pObjDist < q.arriveRadius)
            continue;

        // Never into a detection boundary (hard filter, margin included) —
        // and never THROUGH one either. Drill 6: the far-side hold spot was
        // endpoint-safe but the straight leg to it passed 2.7y from the
        // priest — she strolled through her own target and was opened on.
        // The endpoint check is facing-aware (a rear spot is honestly
        // dark, and the 600ms revalidate flees it if their facing swings).
        // The TRANSIT check is facing-blind for repositioning (the observer
        // rotates freely over the seconds a leg takes) but facing-aware on
        // the CLOSE — its final rear-arc leg legitimately ENTERS the radius
        // from behind, and killing that kills the Sap.
        bool hot = false;
        if (stealthed)
            for (VisibleUnit const* foe : foes)
            {
                if (foe->detectRangeVsMe <= 0.0f)
                    continue;
                float const hotYd = foe->detectRangeVsMe + DETECT_MARGIN_YD;
                if (p.GetExactDist2d(&foe->track->pos) < hotYd
                    && InFrontHalf(foe->track->pos, foe->track->facing, r.x, r.y))
                {
                    hot = true;
                    break;
                }
                float const fx = foe->track->pos.GetPositionX();
                float const fy = foe->track->pos.GetPositionY();
                float cx, cy;
                SegClosest(bx, by, r.x, r.y, fx, fy, cx, cy);
                if (std::sqrt((cx - fx) * (cx - fx) + (cy - fy) * (cy - fy)) < hotYd
                    && (q.mode != EqsMode::CLOSE
                        || InFrontHalf(foe->track->pos, foe->track->facing, cx, cy)))
                {
                    hot = true;
                    break;
                }
            }
        if (hot)
            continue;

        // Rays are authority: unreachable / in-stone candidates die here.
        if (!truth.RayOccupiable(bot->GetPosition(), p))
            continue;

        Candidate c;
        c.x = r.x;
        c.y = r.y;
        c.z = r.z;

        // One sight ray per candidate-foe pair feeds BOTH exposure (seen
        // spots price up) and cover (broken sightlines price down).
        uint32 blocked = 0;
        float exposure = 0.0f;
        for (VisibleUnit const* foe : foes)
        {
            bool const sight = truth.RayLoS(p, foe->track->pos);
            if (!sight)
            {
                ++blocked;
                continue;
            }
            if (stealthed && foe->detectRangeVsMe > 0.0f
                && InFrontHalf(foe->track->pos, foe->track->facing, r.x, r.y))
            {
                float const d = p.GetExactDist2d(&foe->track->pos);
                float const g = std::clamp(
                    (foe->detectRangeVsMe + DETECT_GRADIENT_YD - d) / DETECT_GRADIENT_YD,
                    0.0f, 1.0f);
                exposure = std::max(exposure, g);
            }
        }
        c.exposure = exposure;
        float const coverFrac = foes.empty() ? 0.0f : float(blocked) / float(foes.size());

        float pos = 0.0f;
        if (q.mode == EqsMode::GUARD)
        {
            // Defense: exposure IS the openness of the ground — yards to
            // the nearest cover surface (the mid-of-the-arena mistake made
            // scoreable) plus the ordinary sightline fraction of any foes
            // actually visible. Written into `exposure` (the SCORE input) —
            // drill 5: writing it only into the c.exposure log field left
            // every candidate scoring ~jitter and she guarded her own gate.
            float openYd = GUARD_OPEN_NORM_YD;
            if (CoverMap const* cover = truth.Cover())
                for (CoverObject const& cobj : cover->objects)
                    openYd = std::min(openYd,
                        std::max(0.0f, p.GetExactDist2d(&cobj.centre) - cobj.cornerRadius));
            float const seenFrac = foes.empty() ? 0.0f : 1.0f - coverFrac;
            exposure = std::max(exposure,
                0.6f * (openYd / GUARD_OPEN_NORM_YD) + 0.4f * seenFrac);
            c.exposure = exposure;

            // The ally floor: healable means in range AND in sight.
            if (q.hasAlly)
            {
                float const allyDist = p.GetExactDist2d(&q.ally);
                if (allyDist > GUARD_ALLY_RANGE_YD)
                    pos -= (allyDist - GUARD_ALLY_RANGE_YD) * GUARD_ALLY_RANGE_W;
                if (!truth.RayLoS(p, q.ally))
                    pos -= GUARD_ALLY_LOS_PEN;
            }
        }
        else if (q.mode == EqsMode::HOLD)
            pos = -std::fabs(pObjDist - q.standoffYd) * W_POS_HOLD;
        else
        {
            // Arrival clock via this waypoint: travel there, then the
            // lead-intercept close from it (the target may be walking).
            float const travelSec = bot->GetExactDist2d(r.x, r.y) / speed;
            CloseSolution const close = TimeToClose(
                r.x, r.y, speed,
                q.objective.GetPositionX(), q.objective.GetPositionY(),
                q.objVx, q.objVy, q.arriveRadius);
            float const remainSec = close.reachable
                ? close.seconds
                : std::max(0.0f, pObjDist - q.arriveRadius) / speed;
            pos = -(travelSec + remainSec);
        }

        // Novelty compares OBJECTIVE-relative bearings — which side of the
        // target this spot sits on is what the opponent reads and remembers
        // (drill 3: bot-relative bearings called the SAME west hold spot
        // "different arcs" two matches running because she stood somewhere
        // else each time she picked it).
        float novelty = 0.0f;
        if (noveltyLive)
        {
            float const bearing = std::atan2(r.y - q.objective.GetPositionY(),
                                             r.x - q.objective.GetPositionX());
            for (uint8 i = 0; i < st.arcCount; ++i)
                if (AngDiff(bearing, st.arcs[i]) < NOVELTY_ARC_RAD)
                {
                    novelty = 1.0f;
                    break;
                }
        }

        // Exposure dominates on defense (GUARD) and the unseen wait (HOLD);
        // only the committed CLOSE subordinates it to the arrival clock.
        float const wExposure = q.mode == EqsMode::CLOSE ? W_EXPOSURE_CLOSE : W_EXPOSURE_HOLD;
        c.score = pos - wExposure * exposure + W_COVER * coverFrac
            - W_NOVELTY * novelty + frand(-SCORE_JITTER, SCORE_JITTER);
        cands.push_back(c);
    }

    if (cands.empty())
        return false;

    // --- Selection (L2: sane AND unpredictable — at the right altitude) --
    // The random top-K sample runs ONLY at sequence start: the human picks
    // THE arc once per approach. Mid-sequence re-commits (waypoint arrival,
    // target displacement) take the argmax — drill 1 sampled at every
    // displacement re-commit and the opening run became a direction lottery
    // (bearings 119°→−151°→116°→156° against a priest jogging to mid).
    std::sort(cands.begin(), cands.end(),
        [](Candidate const& a, Candidate const& b) { return a.score > b.score; });
    uint32 pick = 0;
    if (!st.sequenceLive)
    {
        uint32 const k = std::min<uint32>(TOP_K, uint32(cands.size()));
        float total = 0.0f;
        float const floorScore = cands[k - 1].score;
        for (uint32 i = 0; i < k; ++i)
            total += cands[i].score - floorScore + 0.25f;
        float roll = frand(0.0f, total);
        for (uint32 i = 0; i < k; ++i)
        {
            roll -= cands[i].score - floorScore + 0.25f;
            if (roll <= 0.0f)
            {
                pick = i;
                break;
            }
        }
    }
    Candidate const& won = cands[pick];

    // --- Commit ----------------------------------------------------------
    // Arc memory in the objective-relative basis (matching the novelty
    // comparison); the note keeps the movement bearing for path reading.
    // A re-confirm that lands on the standing dest (GUARD's planted
    // cadence) is not news — the note stamps only when the dest moves.
    bool const destMoved = !st.committed || st.mode != q.mode
        || st.dest.GetExactDist2d(won.x, won.y) > 1.0f;
    float const arcBearing = std::atan2(won.y - q.objective.GetPositionY(),
                                        won.x - q.objective.GetPositionX());
    float const bearing = std::atan2(won.y - by, won.x - bx);
    st.committed = true;
    st.mode = q.mode;
    st.dest.Relocate(won.x, won.y, won.z);
    st.objAtCommit = q.objective;
    st.sightSig = sightSig;
    st.lastValidateMs = nowMs;
    if (!st.sequenceLive)
    {
        // Sequence start: THIS is the arc the approach is remembered by.
        st.arcs[1] = st.arcs[0];
        st.arcs[0] = arcBearing;
        st.arcCount = std::min<uint8>(2, st.arcCount + 1);
        st.sequenceLive = true;
    }

    note.fresh = destMoved;
    note.mode = q.mode == EqsMode::HOLD ? 'H' : q.mode == EqsMode::CLOSE ? 'C' : 'G';
    note.x = won.x;
    note.y = won.y;
    note.bearingDeg = bearing * 180.0f / float(M_PI);
    note.score = won.score;
    note.exposure = won.exposure;
    note.novelPath = noveltyLive;
    note.candidates = uint8(cands.size());

    dest = st.dest;
    return true;
}

} // namespace Arenabots
