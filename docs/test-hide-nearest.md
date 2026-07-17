# Regression test: hide-nearest / pillar LoS movement (the A-series bench)

Frozen 2026-07-17 at module commit `c2da9cd` (findings A1–A24), the state Mike
signed off as "where I wanted us to be on understanding of LoS and usage of a
pillar to flee". Re-run this whole bench after any change to the move planner,
move executor, perception, or the harness (including the playerbots-core
replacement work) — every signature below was a real failure once.

## Protocol

Map: Nagrand Arena (559) only — the checker hardcodes its pillar table.
Config: `ArenaBots.Brain.TickMs = 50`.

1. **vs1**: `.arenabots drill watch Peflydis with Priestie`
2. **vs3 (the main bench)**: `.arenabots drill watch Peflydis Benellis Indifosh with Priestie`
   — chase styles assign direct/intercept/lead in listed order.
3. **Human feel-check (optional)**: `.arenabots drill me with Priestie` (you
   chase) or `.arenabots drill Peflydis Benellis Indifosh` while playing the
   runner side yourself. **GM MODE OFF** — perception skips GMs.
4. End a no-kill match: `.arenabots endmatch` — **whisper it if spectating**
   (`/w anyone .arenabots endmatch`); say-chat from spectators is swallowed.
5. Fight logs land in the worldserver logs dir as `fight-<match>-<epoch>.jsonl`.

Run the checkers:

```
python3 tools/fight_report.py <log>              # core metrics + verdict
python3 tools/regression_hide_nearest.py <log>   # A-series failure signatures
```

## Machine checks (regression_hide_nearest.py)

| Signature | Finding | FAIL means |
|---|---|---|
| reasserts > 0 | A1 | brain lost movement authority (fix suspension before geometry) |
| stutter-in-place | A19b/A22/A23 | ordered legs >4y while standing still ≥2s — argmax flap or frozen equilibrium is back |
| walk-into-melee | A22 | an enemy strolled from >8y to melee at run speed while she stood and ≥1 other enemy was far (avoidable) |
| post-scream bolt-into-charge | A21/A24 | within 4s of her scream she left the pillar ring and a charge-speed jump landed on her |
| fear-window wander | A24/A19a | ≥2 chasers feared but NOT all three, and she strayed >14y from every pillar (all-three-feared map crossing is allowed and good) |

Reported (not pass/fail — compare against baseline):

- melee-uptime %, LoS-broken % (settled), nearest/farthest averages
- split retention: seconds after each scream until ≥2 enemies are back within 6y
- charges landed on the runner (flight-speed jumps ending ≤5y from her)

## Baseline (2026-07-17, vs3, the signed-off run family)

- reasserts: **0** (hard invariant since gate 1)
- vs1: ~0% melee uptime, LoS-broken >95%, never caught — this one is binary
- vs3 with charge-armed warriors: splits held 7.5–9.5s per scream; scream
  cadence ≈ once per cooldown was the *failing* state — longer is better;
  one arguably-unavoidable charge per match ≈ acceptable, charges landed
  during her own off-ring bolts are not
- movement texture: continuous ring arcs (A23 carrot), no chord-cutting
  through the pillar's inside, no back-and-forth swinging

## Eye checks (what the metrics cannot see — Mike's list)

- Post-scream: she holds the ring and MIRRORS the live watcher through the
  stone, rotating out only in the last ~2s of the fear (A24) — not bolting.
- Boxed on the ring: breakout through the cheaper side or a covered swap —
  "accept the 2 to prevent the 3" (A13/A20) — never a naked 30y corridor
  in full view (A15).
- A lone walker can never reach melee on open ring — perpetual merry-go-round
  (A22).
- Precision doctrine (A23): steps are small and continuous; "looks" are a
  later, intentional pass. Skill presets tune DOWN from this. We cheat first.

## Known accepted limits (not regressions)

- Equal-speed glue: once a chaser is ON her with no CC available, nothing
  shakes him — the counter is the scream, and its cooldown can lose.
- Scream radius is 7y by design; a straggler at 9y stays unfeared.
- Warriors self-counter fear via Berserker Rage in real play — the drill
  warriors deliberately lack it; this bench is not a fear-value test.
- Melee-only chasers cannot punish some errors (naked transit) that ranged
  enemies will — the ranged-class bench supersedes parts of this one when it
  exists.
