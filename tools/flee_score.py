#!/usr/bin/env python3
"""Score a flee-drill replay (segmented test #1).

Usage: python3 flee_score.py <ArenaReplay-*.jsonl> [healer-name]

Metrics (Mike's objective function for the FLEE state):
  - melee uptime:   seconds with >=1 living enemy inside 8y of the healer
  - LoS exposure:   time-weighted average number of living enemies with an
                    unbroken line to the healer (Nagrand pillar cylinders)
  - hp floor, death time, healer cast counts

Scoring starts at first proximity (any enemy within 50y) so gate time and
the walk-out don't dilute the numbers.
"""

import json
import math
import sys
from collections import Counter

# Nagrand (map 559) pillar cylinders from ArenaCoverData.cpp: (x, y, radius).
# INSCRIBED radius (flat faces), not the corner radius - a healer hugging the
# flat face sits inside the corner circle and everything would read
# "occluded" (live: 0.05 avg LoS in a game she was beaten on for 27s).
# Slightly optimistic on diagonals; never wrong at the faces.
PILLARS = [
    (4058.218, 2952.335, 4.50),  # p1 N
    (4082.773, 2905.135, 4.52),  # p2 SE
    (4055.768, 2889.818, 4.52),  # p3 S
    (4029.068, 2936.340, 4.46),  # p4 NW
]

MELEE_REACH = 8.0
ENGAGE_RANGE = 50.0


def seg_blocked(ax, ay, bx, by):
    """True if segment a->b passes through any pillar cylinder (2D)."""
    for (cx, cy, r) in PILLARS:
        dx, dy = bx - ax, by - ay
        seg_len2 = dx * dx + dy * dy
        if seg_len2 < 1e-6:
            continue
        t = max(0.0, min(1.0, ((cx - ax) * dx + (cy - ay) * dy) / seg_len2))
        px, py = ax + t * dx, ay + t * dy
        if math.hypot(px - cx, py - cy) < r:
            return True
    return False


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    path = sys.argv[1]
    healer_name = sys.argv[2] if len(sys.argv) > 2 else "Priestie"

    snaps = []
    casts = []
    with open(path) as f:
        for line in f:
            e = json.loads(line)
            if "p" in e and "t" in e:
                snaps.append(e)
            elif e.get("ev") == "cast" and e.get("n") == healer_name:
                casts.append(e)

    engaged_from = None
    total_t = melee_t = 0.0
    los_weighted = 0.0
    hp_floor = 100
    death_t = None
    prev_t = None

    for snap in snaps:
        t = snap["t"] / 1000.0
        healer = next((u for u in snap["p"] if u["n"] == healer_name), None)
        if not healer:
            continue
        enemies = [u for u in snap["p"] if u.get("tm") != healer.get("tm") and u.get("alive")]

        if engaged_from is None:
            if any(math.hypot(u["x"] - healer["x"], u["y"] - healer["y"]) < ENGAGE_RANGE for u in enemies):
                engaged_from = t
                prev_t = t
            continue

        dt = t - prev_t
        prev_t = t
        if dt <= 0:
            continue

        if not healer.get("alive") or healer.get("hp", 0) <= 0:
            if death_t is None:
                death_t = t
            break

        hp_floor = min(hp_floor, healer.get("hp", 100))
        total_t += dt

        in_reach = sum(
            1 for u in enemies if math.hypot(u["x"] - healer["x"], u["y"] - healer["y"]) <= MELEE_REACH
        )
        if in_reach:
            melee_t += dt

        los = sum(1 for u in enemies if not seg_blocked(healer["x"], healer["y"], u["x"], u["y"]))
        los_weighted += los * dt

    if engaged_from is None:
        sys.exit("no engagement found (no enemy ever within 50y of %s)" % healer_name)

    cast_counts = Counter(c.get("id", 0) for c in casts if c["t"] / 1000.0 >= engaged_from)

    print(f"flee scorecard: {healer_name} @ {path}")
    print(f"  engaged at            t={engaged_from:.1f}s")
    print(f"  scored window         {total_t:.1f}s" + (f" (DIED at t={death_t:.1f}s)" if death_t else " (survived)"))
    if total_t > 0:
        print(f"  melee uptime          {melee_t:.1f}s  ({100.0 * melee_t / total_t:.1f}% of window)")
        print(f"  avg enemies with LoS  {los_weighted / total_t:.2f}")
    print(f"  hp floor              {hp_floor}%")
    print(f"  casts while engaged   {sum(cast_counts.values())}")
    for spell_id, n in cast_counts.most_common():
        print(f"    spell {spell_id}: {n}")


if __name__ == "__main__":
    main()
