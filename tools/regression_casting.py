#!/usr/bin/env python3
"""Gate-5 casting bench checker (docs/test-casting.md).

Scans a fight-*.jsonl for the five acceptance-scenario failure signatures of
the ability-model + decision-engine work (plan: peaceful-discovering-river).
Hard FAILs are behaviours the engine exists to make impossible; everything
without a crisp threshold is reported for comparison against the doc's
baseline section once Mike freezes it.

Usage: python3 regression_casting.py <fight-log.jsonl>
"""

import json
import math
import re
import sys

SCREAM_IDS = {8122, 8124, 10888, 10890}
FLASH_HEAL_IDS = {2061, 9472, 9473, 9474, 10915, 10916, 10917, 25233, 25235, 48070, 48071}
CHARGE_IDS = {100, 6178, 11578}
INTERCEPT_IDS = {20252, 20616, 20617, 25272, 25275}
PUMMEL_IDS = {6552, 6554}

CAST_OK = 255
MM_FLEEING = 9
TICKS_PER_SEC = 20
FLASH_CAST_SEC = 1.5
CHARGE_JUMP = 0.8


def load(path):
    ticks, events, runner = [], [], None
    for line in open(path):
        rec = json.loads(line)
        kind = rec.get("kind")
        if kind == "tick":
            ticks.append(rec)
        elif kind == "event":
            events.append(rec)
    for rec in ticks:
        for bot in rec["bots"]:
            if bot.get("obj") == "H":
                runner = bot["name"]
                break
        if runner:
            break
    return ticks, events, runner


def cast_events(events, ids, bot=None, ok_only=True):
    out = []
    for ev in events:
        if ev.get("tag") != "CAST":
            continue
        d = ev.get("detail", "")
        if bot and f"bot={bot}" not in d:
            continue
        if ok_only and f"result={CAST_OK}" not in d:
            continue
        try:
            spell = int(d.split("spell=")[1].split(" ")[0])
        except (IndexError, ValueError):
            continue
        if spell in ids:
            name = d.split("bot=")[1].split(" ")[0]
            out.append((ev.get("t", 0), name, spell))
    return out


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)

    ticks, events, runner = load(sys.argv[1])
    if not runner:
        sys.exit("no HIDE-objective bot found in log")

    fails, reports = [], []

    frames = []
    for rec in ticks:
        her = next((b for b in rec["bots"] if b["name"] == runner), None)
        if her:
            frames.append((rec["t"], her, [b for b in rec["bots"] if b["name"] != runner]))
    frame_by_t = {t: (her, en) for t, her, en in frames}

    def frame_at(t):
        while t >= 0:
            if t in frame_by_t:
                return frame_by_t[t]
            t -= 1
        return None, None

    # Charge-speed landings on the runner (same detector as the A-bench).
    charges = []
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

    aborts = [ev.get("t", 0) for ev in events if ev.get("tag") == "CAST-ABORT"]
    oracle_misses = [ev for ev in events if ev.get("tag") == "ORACLE-MISS"]
    diverges = [ev for ev in events if ev.get("tag") == "MODEL-DIVERGE"]
    plans = [ev for ev in events if ev.get("tag") == "PLAN"]
    switches = [ev for ev in events if ev.get("tag") == "PLAN-SWITCH"]

    # --- scenario 1: scream triage — every landed scream had 2+ enemies
    # inside the radius at cast time (the 1-victim waste is the old bug;
    # deliberate single-target screams arrive as their own future entry).
    screams = cast_events(events, SCREAM_IDS, bot=runner)
    for t, _, _ in screams:
        her, enemies = frame_at(t)
        if not her:
            continue
        victims = sum(1 for e in enemies
                      if math.hypot(e["x"] - her["x"], e["y"] - her["y"]) <= 8.0)
        if victims < 2:
            fails.append(f"S1 WASTED SCREAM: t={t}, {victims} enemy within 8y at cast")

    # --- scenario 2: no doomed hard casts. A tight-window start is only a
    # CRIME when it gets punished uncancelled (the plan's metric: cast
    # started -> contact/kick before completion = 0) — a desperation heal
    # that is her last live button prices the risk and may rightly commit.
    flashes = cast_events(events, FLASH_HEAL_IDS, bot=runner)
    kicks = cast_events(events, PUMMEL_IDS)
    plan_rows = sorted(plans + switches, key=lambda ev: ev.get("t", 0))
    doomed = 0
    eaten_priced = 0
    tight = 0
    for t, _, _ in flashes:
        her, _ = frame_at(t)
        if her is None:
            continue
        stay = her.get("stay", -1.0)
        if 0.0 <= stay < 1.0:
            tight += 1
        # Finding B5 (the gates-open spam, caught by eye first): a hard
        # heal at effectively full health is a wasted plant, whatever the
        # window says.
        if her.get("hp", 0.0) >= 0.95:
            fails.append(f"S5 WASTED HEAL: t={t}, Flash Heal started at {100 * her.get('hp', 0):.0f}% hp")
        window = int(FLASH_CAST_SEC * TICKS_PER_SEC)
        contact = next((ct for ct, _ in charges if t < ct <= t + window), None)
        kicked = next((kt for kt, _, _ in kicks if t < kt <= t + window), None)
        hit = min(x for x in (contact, kicked) if x is not None) if (contact or kicked) else None
        if hit is not None:
            doomed += 1
            # --- scenario 2/3 (re-scoped run 11, first live Pummels): a
            # punished start is only a FAIL when the model was BLIND to it
            # — the emitting PLAN priced irisk at 0.0 with the kick armed.
            # A priced gamble (irisk charged, survival bigger, she's
            # dying) is a decision, and vs slow drill kickers it won 9 of
            # 16 starts this run; punishing it would just re-teach B16
            # (never hard-cast = starve). Unpriced eats stay hard fails.
            if not any(t <= at <= hit for at in aborts):
                what = "kick" if hit == kicked else "charge"
                plan = next((ev for ev in reversed(plan_rows)
                             if ev.get("t", 0) <= t and runner in ev.get("detail", "")
                             and any(f"[{fid}" in ev.get("detail", "") for fid in FLASH_HEAL_IDS)), None)
                m = re.search(r"irisk:([+-][\d.]+)", plan.get("detail", "")) if plan else None
                priced = m is not None and float(m.group(1)) < -0.05
                if priced:
                    eaten_priced += 1
                else:
                    fails.append(f"S2/S3 ATE THE {what.upper()} UNPRICED: Flash Heal at t={t}, {what} landed t={hit}, no abort, irisk 0.0 in plan")
    # B24 telemetry (run 12): back-to-back flash starts — the pre-queue
    # decide planning on the stale bar ordered top-off doubles that landed
    # at 98-100% as overheal. Reported, not failed (crit variance makes
    # some overheal unavoidable); expect ~0 after the in-flight bank.
    ok_flash = sorted(t for t, _, _ in flashes)
    doubles = sum(1 for a, b in zip(ok_flash, ok_flash[1:]) if b - a <= 25)
    reports.append(f"flash-heal starts {len(flashes)} (tight-window {tight}), punished-within-cast {doomed} (priced-gamble {eaten_priced}), aborts {len(aborts)}, back-to-back doubles {doubles}")

    # --- scenario 4: closers vs the scream — a charge that lands and is
    # answered by the caster being feared within 1s means the engine charged
    # INTO the scream instead of holding for the break.
    closer_casts = cast_events(events, CHARGE_IDS | INTERCEPT_IDS)
    into_scream = 0
    for t, name, _ in closer_casts:
        for dt in range(0, TICKS_PER_SEC + 1):
            _, enemies = frame_at(t + dt)
            if enemies is None:
                continue
            me = next((e for e in enemies if e["name"] == name), None)
            if me is not None and me.get("mm") == MM_FLEEING:
                into_scream += 1
                break
    if into_scream:
        fails.append(f"S4 CHARGED INTO THE SCREAM: {into_scream} closer(s) feared within 1s of landing")
    reports.append(f"closer casts {len(closer_casts)}, pummels {len(cast_events(events, PUMMEL_IDS))}")

    # --- scenario 5: GCD economy while kiting — reported, and the doomed-
    # start half is already S2's hard fail.
    kiting = sum(1 for _, her, _ in frames if 0.0 <= her.get("stay", -1.0) < 1.2)
    move_lines = sum(1 for ev in plans if ">MOVE" in ev.get("detail", ""))
    reports.append(f"kiting ticks (stay<1.2s) {kiting}, PLAN lines ending in MOVE {move_lines}/{len(plans)}")

    # --- scenario 6: the swing wedge (finding B15, run 6) — a KILL bot in
    # melee range of its focus whose UNIT_STATE_MELEE_ATTACKING gate (sw bit
    # 0x1) stays down for 3s+ is a warrior who cannot white-swing at all.
    # Run 6 shipped 80s of that after one Psychic Scream. Companion check:
    # every gate green with the attack timer pinned ready (sw == 0x1F) for
    # 3s+ means swings should be firing and are not — impossible, so name it.
    # Older logs have no "sw" field and skip both signatures.
    WEDGE_TICKS = 3 * TICKS_PER_SEC
    wedge_run, pinned_run = {}, {}
    wedge_worst, pinned_worst = {}, {}
    has_sw = False
    for _, _, enemies in frames:
        for e in enemies:
            sw = e.get("sw")
            if sw is None:
                continue
            has_sw = True
            name = e["name"]
            in_range = bool(sw & 0x4)
            wedge_run[name] = wedge_run.get(name, 0) + 1 if in_range and not (sw & 0x1) else 0
            pinned_run[name] = pinned_run.get(name, 0) + 1 if sw == 0x1F else 0
            wedge_worst[name] = max(wedge_worst.get(name, 0), wedge_run[name])
            pinned_worst[name] = max(pinned_worst.get(name, 0), pinned_run[name])
    if has_sw:
        for name, worst in wedge_worst.items():
            if worst >= WEDGE_TICKS:
                fails.append(f"S6 SWING WEDGE: {name} in melee range but not melee-attacking for {worst / TICKS_PER_SEC:.1f}s straight")
        for name, worst in pinned_worst.items():
            if worst >= WEDGE_TICKS:
                fails.append(f"S6 SWINGS NOT FIRING: {name} all gates green, timer pinned ready {worst / TICKS_PER_SEC:.1f}s straight")

    # --- scenario 7: the held fear (finding B16, run 7) — scream off
    # cooldown with 2+ un-feared enemies inside the radius, continuously,
    # for 5s+ without casting it. Within-horizon planning gave deferred CC
    # full value, so slot-1 MOVE-gain postponed the scream forever (32.6s
    # and 43.0s observed). CD is modeled from the last scream cast, so the
    # check runs from her first scream onward.
    SCREAM_CD_TICKS = 30 * TICKS_PER_SEC
    HELD_FEAR_TICKS = 5 * TICKS_PER_SEC
    scream_ts = sorted(t for t, _, _ in screams)
    if scream_ts:
        held_run = held_worst = 0
        for t, her, enemies in frames:
            last = max((s for s in scream_ts if s <= t), default=None)
            ready = last is not None and t >= last + SCREAM_CD_TICKS
            victims = sum(1 for e in enemies
                          if e.get("mm") != MM_FLEEING
                          and math.hypot(e["x"] - her["x"], e["y"] - her["y"]) <= 8.0)
            held_run = held_run + 1 if ready and victims >= 2 else 0
            held_worst = max(held_worst, held_run)
        if held_worst >= HELD_FEAR_TICKS:
            fails.append(f"S7 HELD FEAR: scream ready with 2+ enemies in radius for {held_worst / TICKS_PER_SEC:.1f}s straight without casting")

    # --- ground-truth damage attribution (DMG events, B15) ---
    dmg_by_attacker = {}
    for ev in events:
        if ev.get("tag") != "DMG":
            continue
        d = ev.get("detail", "")
        try:
            frm = d.split("from=")[1].split(" ")[0]
            amt = int(d.split("amt=")[1].split(" ")[0])
        except (IndexError, ValueError):
            continue
        dmg_by_attacker[frm] = dmg_by_attacker.get(frm, 0) + amt
    if dmg_by_attacker:
        summary = "  ".join(f"{n}:{amt}" for n, amt in sorted(dmg_by_attacker.items()))
        reports.append(f"damage dealt (DMG events): {summary}")
    elif has_sw:
        reports.append("damage dealt (DMG events): NONE recorded")

    # --- model honesty + flap telemetry ---
    reports.append(f"MODEL-DIVERGE {len(diverges)} (gate-1 target: 0), ORACLE-MISS {len(oracle_misses)}")
    if frames:
        ages = [her.get("planAge", 0) for _, her, _ in frames]
        reports.append(f"PLAN {len(plans)}, PLAN-SWITCH {len(switches)}, "
                       f"planAge median {sorted(ages)[len(ages) // 2]} ticks")
    for ev in oracle_misses[:5]:
        reports.append(f"  oracle-miss: {ev.get('detail', '')}")
    for ev in diverges[:5]:
        reports.append(f"  diverge: {ev.get('detail', '')}")
    # Run-11 tracer: ready PBAoE CC passed over with the pack in radius —
    # each line prints the score it lost with (or NOT-ENUMERATED).
    cc_passes = [ev for ev in events if ev.get("tag") == "CC-PASS"]
    if cc_passes:
        reports.append(f"CC-PASS {len(cc_passes)} (held-scream tracer)")
        for ev in cc_passes[:5]:
            reports.append(f"  cc-pass: t={ev.get('t', 0)} {ev.get('detail', '')}")

    for line in reports:
        print("  " + line)
    if fails:
        print("\nREGRESSIONS:")
        for f in fails:
            print("  FAIL " + f)
        sys.exit(1)
    print("\nPASS — no casting-bench failure signatures")


if __name__ == "__main__":
    main()
