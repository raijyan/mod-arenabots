#!/usr/bin/env python3
"""A-series regression checker for hide-nearest fight logs (map 559 only).

Scans a fight-*.jsonl for the specific failure signatures fixed in findings
A1-A24 (see docs/test-hide-nearest.md). Hard FAILs are behaviours that were
real, diagnosed bugs; metrics without a crisp threshold are reported for
comparison against the baseline section of the doc.

Usage: python3 regression_hide_nearest.py <fight-log.jsonl>
"""

import json
import math
import sys

PILLARS = [
    (4058.218, 2952.335),
    (4082.773, 2905.135),
    (4055.768, 2889.818),
    (4029.068, 2936.340),
]

SCREAM_IDS = {8122, 8124, 10888, 10890}
MM_FLEEING = 9

RING_DIST = 12.0       # within this of a pillar centre = "on a pillar"
CHARGE_JUMP = 0.8      # yards per 50ms tick: charge ~1.25, run ~0.35
TICKS_PER_SEC = 20


def pillar_dist(x, y):
    return min(math.hypot(x - px, y - py) for px, py in PILLARS)


def load(path):
    ticks, events, runner = [], [], None
    for line in open(path):
        rec = json.loads(line)
        kind = rec.get("kind")
        if kind == "tick":
            ticks.append(rec)
        elif kind == "event":
            events.append(rec)
        elif kind == "header":
            pass
    for rec in ticks:
        for bot in rec["bots"]:
            if bot.get("obj") == "H":
                runner = bot["name"]
                break
        if runner:
            break
    return ticks, events, runner


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)

    ticks, events, runner = load(sys.argv[1])
    if not runner:
        sys.exit("no HIDE-objective bot found in log")

    fails, reports = [], []

    # Index runner + enemy rows per tick.
    frames = []
    for rec in ticks:
        her = next((b for b in rec["bots"] if b["name"] == runner), None)
        if not her:
            continue
        enemies = [b for b in rec["bots"] if b["name"] != runner]
        frames.append((rec["t"], her, enemies))

    # --- A1: authority. Runner must be clean; chasers get 2 grace for the
    # known post-charge tick-boundary forgiveness gap (a charge that starts
    # and ends between two 50ms brain ticks is re-issued as a "reassert").
    runner_peak = max((her["reasserts"] for _, her, _ in frames), default=0)
    chaser_peak = max((b["reasserts"] for _, _, en in frames for b in en), default=0)
    if runner_peak > 0:
        fails.append(f"A1 REASSERTS: runner peak {runner_peak} — brain lost movement authority")
    if chaser_peak > 2:
        fails.append(f"A1 REASSERTS: chaser peak {chaser_peak} — beyond post-charge grace")
    elif chaser_peak > 0:
        reports.append(f"chaser reasserts peak {chaser_peak} (<=2 post-charge grace, not a fail)")

    # --- charge landings (flight-speed jumps ending near the runner) ---
    charges = []  # (t, enemy)
    prev = {}
    for t, her, enemies in frames:
        for e in enemies:
            if e["name"] in prev:
                px, py = prev[e["name"]]
                jump = math.hypot(e["x"] - px, e["y"] - py)
                if jump > CHARGE_JUMP and math.hypot(e["x"] - her["x"], e["y"] - her["y"]) <= 5.0:
                    if not charges or charges[-1][0] < t - 10 or charges[-1][1] != e["name"]:
                        charges.append((t, e["name"]))
            prev[e["name"]] = (e["x"], e["y"])
    reports.append(f"charges landed on runner: {len(charges)}"
                   + (f" at t={[t for t, _ in charges]}" if charges else ""))

    # --- scream ticks ---
    screams = []
    for ev in events:
        d = ev.get("detail", "")
        if ev.get("tag") == "CAST" and "result=255" in d and f"bot={runner}" in d:
            try:
                spell = int(d.split("spell=")[1].split(" ")[0])
            except (IndexError, ValueError):
                continue
            if spell in SCREAM_IDS:
                screams.append(ev.get("t", 0))

    # --- A21/A24: post-scream bolt-into-charge ---
    for st in screams:
        window = [f for f in frames if st <= f[0] <= st + 4 * TICKS_PER_SEC]
        left_ring = any(pillar_dist(her["x"], her["y"]) > RING_DIST - 3.0 for _, her, _ in window)
        charged = any(st <= ct <= st + 4 * TICKS_PER_SEC for ct, _ in charges)
        if left_ring and charged:
            fails.append(f"A21/A24 BOLT-INTO-CHARGE: scream at t={st}, left the ring and a charge landed within 4s")

    # --- A24/A19a: fear-window wander (some feared, not all) ---
    for t, her, enemies in frames:
        fleeing = sum(1 for e in enemies if e.get("mm") == MM_FLEEING)
        if 2 <= fleeing < len(enemies) and pillar_dist(her["x"], her["y"]) > 14.0:
            fails.append(f"A24 FEAR-WINDOW WANDER: t={t}, {fleeing}/{len(enemies)} feared and she is "
                         f"{pillar_dist(her['x'], her['y']):.0f}y from every pillar")
            break

    # --- A19b/A22/A23: stutter-in-place ---
    run = []
    for t, her, _ in frames:
        leg = math.hypot(her["dx"] - her["x"], her["dy"] - her["y"])
        run.append((t, her["x"], her["y"], leg))
    n = 2 * TICKS_PER_SEC
    for i in range(len(run) - n):
        window = run[i:i + n]
        if all(w[3] > 4.0 for w in window):
            moved = math.hypot(window[-1][1] - window[0][1], window[-1][2] - window[0][2])
            if moved < 1.0:
                fails.append(f"A19b/A22 STUTTER-IN-PLACE: t={window[0][0]}, ordered ~{window[0][3]:.0f}y legs "
                             f"for 2s while moving {moved:.1f}y")
                break

    # --- A22: avoidable standing glue. The crime is the STATE, not the
    # approach (the historic walker glued her only after she stopped
    # rotating): 3s+ where exactly one enemy is in melee, every other enemy
    # is far, she barely moves, the glued enemy is not feared — and his
    # arrival was a WALK, not a landed charge (glue after eating a charge
    # is the accepted equal-speed limit).
    n3 = 3 * TICKS_PER_SEC
    for i in range(0, len(frames) - n3, TICKS_PER_SEC):
        window = frames[i:i + n3]
        t0, her0, _ = window[0]
        if math.hypot(window[-1][1]["x"] - her0["x"], window[-1][1]["y"] - her0["y"]) > 2.0:
            continue

        glued_names = set()
        ok = True
        for _, h, en in window:
            near = [e for e in en
                    if math.hypot(e["x"] - h["x"], e["y"] - h["y"]) < 1.5]
            far = [e for e in en
                   if math.hypot(e["x"] - h["x"], e["y"] - h["y"]) > 14.0]
            if len(near) != 1 or len(far) != len(en) - 1 or near[0].get("mm") == MM_FLEEING:
                ok = False
                break
            glued_names.add(near[0]["name"])
        if not ok or len(glued_names) != 1:
            continue

        name = glued_names.pop()
        if any(en_name == name and t0 - 5 * TICKS_PER_SEC <= ct <= t0 + n3 for ct, en_name in charges):
            continue    # he charged in: accepted limit
        fails.append(f"A22 AVOIDABLE GLUE: t={t0}, {name} held melee 3s+ while she stood "
                     f"and every other enemy was far")
        break

    # --- reported metrics ---
    melee = sum(1 for _, her, _ in frames if her.get("nearest", 99) < 5.0)
    blocked = sum(1 for _, her, en in frames if her.get("los", 99) < len(en))
    reports.append(f"melee-uptime {100.0 * melee / len(frames):.1f}%  "
                   f"los>=1-blocked {100.0 * blocked / len(frames):.1f}%  ticks {len(frames)}")
    for st in screams:
        regather = next((t for t, her, en in frames if t > st + TICKS_PER_SEC
                         and sum(1 for e in en
                                 if math.hypot(e["x"] - her["x"], e["y"] - her["y"]) < 6.0) >= 2), None)
        reports.append(f"scream t={st}: split held "
                       + (f"{(regather - st) / TICKS_PER_SEC:.1f}s" if regather else "to end of log"))

    for line in reports:
        print("  " + line)
    if fails:
        print("\nREGRESSIONS:")
        for f in fails:
            print("  FAIL " + f)
        sys.exit(1)
    print("\nPASS — no A-series regression signatures")


if __name__ == "__main__":
    main()
