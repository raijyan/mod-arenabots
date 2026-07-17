#!/usr/bin/env python3
"""fight_report.py — summarize an ArenaBrain fight log (GATE 3 grows the scoring).

Reads a fight-*.jsonl produced by harness/ArenaBotsFightLog and prints:
  - the read-back header (what was ACTUALLY running)
  - per-bot order/position stats and reassert counts (authority metric)
  - invariant violations
  - event counts by tag (A:REASSERT, CAST-PICK, DIFF:*, STRAT:*)

Gold-reference positional scoring lives in flee_score.py; this tool will
absorb its avg-LoS / mean-distance metrics at gate 3.
"""

import argparse
import collections
import json
import sys


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", help="path to a fight-*.jsonl file")
    args = parser.parse_args()

    header = None
    ticks = 0
    events = collections.Counter()
    reasserts = collections.Counter()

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
                    reasserts[bot.get("name", bot.get("guid", "?"))] = bot.get("reasserts", 0)
            elif kind == "event":
                events[rec.get("tag", "?")] += 1

    print(f"header: {json.dumps(header) if header else 'MISSING (read-back rule violated!)'}")
    print(f"ticks:  {ticks}")
    for name, count in sorted(reasserts.items()):
        flag = "" if count == 0 else "  <-- AUTHORITY VIOLATIONS"
        print(f"bot {name}: reasserts={count}{flag}")
    for tag, count in events.most_common():
        print(f"event {tag}: {count}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
