#!/usr/bin/env python3
"""fight_report.py — summarize an ArenaBrain fight log.

Reads a fight-*.jsonl produced by harness/ArenaBotsFightLog and prints:
  - the read-back header (what was ACTUALLY running)
  - per-bot order/position stats and reassert counts (authority metric)
  - runner metrics for the hide-nearest concept proof: melee uptime %
    (nearest chaser <= 5yd), average/min distance, LoS-broken % overall and
    once settled at cover
  - event counts by tag (A:REASSERT, CAST-PICK, DIFF:*, STRAT:*)

Verdict lines at the bottom check the concept-proof success criteria:
reasserts == 0 for every bot, and runner melee uptime ~0% vs one chaser.
Gold reference (Mike piloting): ~0.85 avg LoS-broken, 5.8yd mean from pillar.
"""

import argparse
import collections
import json
import sys

MELEE_RANGE = 5.0


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", help="path to a fight-*.jsonl file")
    args = parser.parse_args()

    header = None
    ticks = 0
    events = collections.Counter()
    bots = {}

    with open(args.log, encoding="utf-8") as fh:
        for line in fh:
            line = line.strip()
            if not line:
                continue
            rec = json.loads(line)
            kind = rec.get("kind")
            if kind == "header":
                header = rec
            elif kind == "tick":
                ticks += 1
                for bot in rec.get("bots", []):
                    name = bot.get("name", "?")
                    stats = bots.setdefault(name, {
                        "obj": bot.get("obj", "?"),
                        "ticks": 0,
                        "melee_ticks": 0,
                        "los_broken_ticks": 0,
                        "first_broken_tick": None,
                        "settled_ticks": 0,
                        "settled_broken": 0,
                        "partial_ticks": 0,
                        "dists": [],
                        "far_dists": [],
                        "order_moves": 0,
                        "last_dest": None,
                        "orders": 0,
                        "reasserts": 0,
                        "max_enemies": 0,
                    })
                    stats["ticks"] += 1
                    stats["orders"] = bot.get("orders", 0)
                    stats["reasserts"] = max(stats["reasserts"], bot.get("reasserts", 0))

                    dest = (bot.get("dx"), bot.get("dy"))
                    if stats["last_dest"] is not None and dest != stats["last_dest"]:
                        stats["order_moves"] += 1
                    stats["last_dest"] = dest

                    nearest = bot.get("nearest", -1.0)
                    enemies = bot.get("enemies", 0)
                    stats["max_enemies"] = max(stats["max_enemies"], enemies)
                    if nearest is not None and nearest >= 0 and enemies:
                        stats["dists"].append(nearest)
                        farthest = bot.get("farthest", nearest)
                        stats["far_dists"].append(farthest if farthest >= 0 else nearest)
                        if nearest <= MELEE_RANGE:
                            stats["melee_ticks"] += 1
                        los = bot.get("los", 0)
                        if los < enemies:
                            stats["partial_ticks"] += 1
                        broken = los == 0
                        if broken:
                            stats["los_broken_ticks"] += 1
                            if stats["first_broken_tick"] is None:
                                stats["first_broken_tick"] = stats["ticks"]
                        if stats["first_broken_tick"] is not None:
                            stats["settled_ticks"] += 1
                            if broken:
                                stats["settled_broken"] += 1
            elif kind == "event":
                events[rec.get("tag", "?")] += 1

    print(f"header: {json.dumps(header) if header else 'MISSING (read-back rule violated!)'}")
    print(f"ticks:  {ticks}")

    failures = []
    for name, s in sorted(bots.items()):
        line = (f"bot {name} [{s['obj']}]: orders={s['orders']} order-moves={s['order_moves']} "
                f"reasserts={s['reasserts']}")
        if s["dists"]:
            n = len(s["dists"])
            melee_pct = 100.0 * s["melee_ticks"] / n
            broken_pct = 100.0 * s["los_broken_ticks"] / n
            line += (f" | nearest avg={sum(s['dists']) / n:.1f}yd min={min(s['dists']):.1f}yd "
                     f"melee-uptime={melee_pct:.1f}% los-broken={broken_pct:.1f}%")
            if s["settled_ticks"]:
                line += f" (settled: {100.0 * s['settled_broken'] / s['settled_ticks']:.1f}%)"
            if s["max_enemies"] >= 2 and s["far_dists"]:
                # vs 2+: "keep at least one of them away" bounds the FARTHEST
                # chaser; ≥1-blocked counts ticks where some sightline broke.
                line += (f" | farthest avg={sum(s['far_dists']) / len(s['far_dists']):.1f}yd "
                         f"min={min(s['far_dists']):.1f}yd los>=1-blocked={100.0 * s['partial_ticks'] / n:.1f}%")
            # The hard guarantees only bind vs ONE chaser — "cut off vs 3"
            # is expected until gate-4 transit exposure lands.
            if s["obj"] == "H" and s["max_enemies"] == 1:
                if melee_pct > 5.0:
                    failures.append(f"{name}: melee uptime {melee_pct:.1f}% (concept demands ~0% vs 1 chaser)")
                if s["settled_ticks"] and s["settled_broken"] / s["settled_ticks"] < 0.5:
                    failures.append(f"{name}: LoS broken only "
                                    f"{100.0 * s['settled_broken'] / s['settled_ticks']:.1f}% once at cover (<50%)")
        if s["reasserts"] > 0:
            line += "  <-- AUTHORITY VIOLATIONS"
            failures.append(f"{name}: {s['reasserts']} reasserts (authority bug — fix suspension before geometry)")
        print(line)

    for tag, count in events.most_common():
        print(f"event {tag}: {count}")

    if failures:
        print("\nVERDICT: FAIL")
        for f in failures:
            print(f"  - {f}")
        return 1
    print("\nVERDICT: PASS (reasserts=0 everywhere"
          + (", runner metrics within concept bounds" if any(s["obj"] == "H" for s in bots.values()) else "")
          + ")")
    return 0


if __name__ == "__main__":
    sys.exit(main())
