#ifndef ARENABOTS_KINEMATICS_H
#define ARENABOTS_KINEMATICS_H

#include <cmath>

namespace Arenabots
{
    // The pursuit / interception primitive (Mike): how long for a pursuer to
    // close within `range` of a target when BOTH are moving, and whether it is
    // even possible. The engine's old close-time — (dist - range) / selfSpeed —
    // silently assumes a STATIONARY target and never asks "can I get there at
    // all", which is wrong the instant the target kites. This is the substrate
    // for the higher decisions: "do I have time to reach this window or must I
    // Sprint/Shadowstep?", "am I just circling a pillar I can never catch — stop
    // and mount?", the Sap opener's close-to-arrive timing, every melee chase.
    struct CloseSolution
    {
        bool  reachable = false;   // can we ever get within `range` on this geometry?
        float seconds   = 0.0f;    // time to first reach within `range` (0 if already inside)
    };

    // LEAD-INTERCEPT (head to where the target WILL be, not tail-chase — the
    // correct "can I close" test and what a good player does). Pursuer at
    // (fromX, fromY) moving at `selfSpeed` in ANY direction; target at (tgtX,
    // tgtY) moving at constant velocity (tgtVx, tgtVy) yd/s. We reach within `R`
    // when |(Q + v t) - P| = selfSpeed*t + R, which squares to a single
    // quadratic a t^2 + b t + c = 0:
    //   a = |v|^2 - selfSpeed^2
    //   b = 2 (D . v - selfSpeed * R)      D = Q - P
    //   c = |D|^2 - R^2
    // The smallest non-negative root is the close time; NO positive root means
    // the target outruns the geometry (unreachable on foot). Degrades exactly to
    // (dist - R)/selfSpeed for a stationary target (v = 0), so nothing regresses.
    inline CloseSolution TimeToClose(float fromX, float fromY, float selfSpeed,
        float tgtX, float tgtY, float tgtVx, float tgtVy, float range)
    {
        float const dx = tgtX - fromX;
        float const dy = tgtY - fromY;
        float const dist2 = dx * dx + dy * dy;
        float const r = range > 0.0f ? range : 0.0f;
        if (dist2 <= r * r)
            return { true, 0.0f };                  // already inside `range`

        float const s = selfSpeed > 0.01f ? selfSpeed : 0.01f;
        float const a = tgtVx * tgtVx + tgtVy * tgtVy - s * s;
        float const b = 2.0f * (dx * tgtVx + dy * tgtVy - s * r);
        float const c = dist2 - r * r;              // > 0 here

        // a ~ 0: target speed ~= our speed -> the t^2 term vanishes, solve linear.
        if (std::fabs(a) < 1e-4f)
        {
            if (b >= 0.0f)                           // distance not shrinking -> never
                return { false, 0.0f };
            return { true, -c / b };
        }

        float const disc = b * b - 4.0f * a * c;
        if (disc < 0.0f)
            return { false, 0.0f };                  // no intercept exists on this geometry
        float const sq = std::sqrt(disc);
        float const inv2a = 0.5f / a;
        float const t1 = (-b - sq) * inv2a;
        float const t2 = (-b + sq) * inv2a;

        float best = -1.0f;                          // smallest non-negative root
        if (t1 >= 0.0f)
            best = t1;
        if (t2 >= 0.0f && (best < 0.0f || t2 < best))
            best = t2;
        if (best < 0.0f)
            return { false, 0.0f };
        return { true, best };
    }
}

#endif // ARENABOTS_KINEMATICS_H
