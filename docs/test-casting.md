# Regression test: the casting bench (gate 5 — ability model + decision engine)

Drafted 2026-07-17 with the gate-5.1→5.5 implementation (plan:
peaceful-discovering-river). **NOT yet frozen** — baselines below are
placeholders until a signed-off run family exists; freeze the numbers (and
this header) once Mike signs off by eye, exactly as the A-series bench froze.

Re-run this bench after ANY change to `src/abilities/`, `src/engine/`,
`src/casting/`, the budget export in the move planner, or perception's
hazard clocks. Run `regression_hide_nearest.py` in the same session — the
gate-4 budget export touches the frozen A1–A24 planner and the movement
bench must stay green (a red movement bench blocks, full stop).

## Protocol

Map: Nagrand Arena (559). Config: `ArenaBots.Brain.TickMs = 50`,
`ArenaBots.Engine.SearchDepth = 2` (the v1 engine; `0` re-runs any drill on
the reactive kit-walk baseline for A/B in the same log format — no rebuild).

The full 1v3 bench (Mike's scoping call: priest survival AND warrior
sequencing scored in the same fight):

1. **vs3**: `.arenabots drill watch Peflydis Benellis Indifosh with Priestie`
2. **Ablation A/B**: same drill with `ArenaBots.Engine.SearchDepth = 0` —
   the depth-2 engine must beat this baseline on the reported metrics, not
   just feel better.
3. **Human feel-check**: `.arenabots drill me with Priestie` (GM MODE OFF).
4. `.arenabots explain <bot>` mid-fight dumps one full PLAN-REPLAY (every
   evaluated line + eight-term breakdown) to the fight log.
5. End with `.arenabots endmatch` (whisper it if spectating).

Checkers:

```
python3 tools/fight_report.py <log>            # core metrics + event counts
python3 tools/regression_casting.py <log>      # the five scenario signatures
python3 tools/regression_hide_nearest.py <log> # movement must stay green
```

## The five acceptance scenarios (machine checks in regression_casting.py)

| Signature | Scenario | FAIL means |
|---|---|---|
| S1 wasted scream | triage | a scream landed with <2 enemies inside 8y at cast time |
| S2/S3 ate the kick/charge | no doomed casts + correct abort | a hard cast got punished (enemy pummel or charge landed mid-cast) with no CAST-ABORT between start and impact AND the emitting PLAN priced irisk at 0.0 — the model was BLIND to an armed kicker (run-11 re-scope: with live Pummels, a priced gamble under kill pressure is a decision — it won 9 of 16 starts — and is counted as `priced-gamble` info instead; finding B23: both unpriced eats were LoS-blocked melee kickers 6y off behind the pillar, so the irisk gate no longer skips no-LoS foes) |
| S4 charged into the scream | hold-for-Intercept | a closer landed and its caster was feared within 1s — depth-2 should have held for the break |
| S5 wasted heal | GCD economy | a hard heal started at >=95% hp (finding B5's gates-open spam — tie-break priors are not reasons to cast) |
| S6 swing wedge | melee fundamentals | a KILL bot sat in melee range of its focus for 3s+ with UNIT_STATE_MELEE_ATTACKING down (finding B15 — fear clears the state, keeps the victim, and nothing core-side re-adds it), or with every swing gate green and the attack timer pinned ready (swings should fire and don't) |
| S7 held fear | CC economy | scream off cooldown with 2+ un-feared enemies inside 8y, continuously for 5s+, without casting (finding B16 — within-horizon planning gave deferred CC full value, so slot-1 MOVE-gain postponed the scream forever; fixed by B19's universal future-slot decay + CC pulling silenced hitters out of the modeled incoming rate + aura-gate CLOCKS with unlock-edge re-search) |

Reported (compare against the baseline once frozen):

- flash-heal starts / contact-within-cast / abort count / back-to-back
  doubles (run 12, finding B24: the pre-queue decide fired 50ms before a
  Flash Heal completed and priced the follow-up on the stale bar —
  top-off doubles landed at 98-100% as pure overheal. The in-flight cast
  is now banked into the planning root inside the pre-queue window ONLY
  — at a mid-cast decide the abort is still live and banking the heal a
  challenger would cancel rigs the abort-compare. Expect ~0 doubles;
  crit variance keeps this reported, not failed)
- closer casts, pummel casts (kick pressure exists BECAUSE the warrior
  decls now include Pummel — without it S2/S3's kick halves are vacuous)
- kiting ticks (stay < 1.2s) and PLAN lines ending in MOVE
- MODEL-DIVERGE count (gate-1 target: 0) and ORACLE-MISS count — the model's
  own bug reports; every persistent entry is a derivation gap to fix, never
  to special-case in a kit
- PLAN / PLAN-SWITCH counts + planAge median (the flap diagnostic — the
  same idiom that caught movement's stutter-in-place)
- CC-PASS events (run-11 tracer): a ready PBAoE CC with 2+ victims in
  radius that the chosen line does not contain, logged 1/s with the score
  it lost with — all-zero terms + res:-0.5 means projection veto
  ("dr:dead"), a small cc term means DR/imminence discount, NOT-ENUMERATED
  means the enumeration gate dropped it. Wired because run 11's 7s scream
  hold survived every static theory (radius, LoS, DR reset, weights all
  checked out); the silent full searches between transition-filtered PLAN
  lines were unexplainable from the log alone
- per-attacker damage totals from DMG events (ground truth from the
  DealDamage hook — B15; "NONE recorded" on a log with swing telemetry is
  itself the red flag). Tick rows carry `sw` (swing-gate bitmask: 0x1
  melee-attacking state, 0x2 victim==focus, 0x4 in melee range, 0x8 in the
  2pi/3 arc, 0x10 attack timer ready) and `swt` (raw base-attack timer, ms —
  large negative = ready long ago, never fired) for KILL bots

## Baseline (PLACEHOLDER — fill from the first signed-off run family)

- movement bench: green, unchanged (the budget export is read-only)
- survival seconds vs the depth-0 ablation: engine ≥ baseline
- (cast started → contact/kick before completion): **0**
- fear-break → closer landed: within 1.5s
- steady-state PLAN rate: ~0.7 lines/sec/bot

## Eye checks (what the metrics cannot see)

- The priest starts Flash Heal only when it visibly fits the window —
  no plant-and-pray casts with a warrior bearing down.
- An abort should read as a FLINCH (cancel, already moving) — not a
  stutter or a completed cast into a landed charge.
- The warrior's stance dance happens FOR something: every Berserker flip
  is followed by an Intercept or Pummel inside ~2s (PLAN shows the line).
- Scream cadence: fired as a peel with victims actually converging, not
  on cooldown into air.
- Kiting texture unchanged from the A-bench: ring arcs, no new pauses at
  cast decision points (the engine yields MOVE slots cleanly).

## Accepted limits (v1, documented not hidden)

- Projection reads live values (one die-roll sample band; absorb skips the
  spell-power coefficient); scoring bands, not sniper numbers.
- Post-Charge destination value is the cheap contact-clock approximation
  (plan open question 2 — `MovePlanner::ScorePoint` is the upgrade).
- DR reads for AoE fear price the first victim's lane per cast.
- P(hit/resist) is not mirrored yet (plan open question 4).
- The engine's snapshot range check uses a flat reach approximation; the
  true reach mirror runs at T2/oracle time (ORACLE-MISS catches drift).
