/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// GATE 5 — first live team behaviour: the momentum / press-the-advantage
// component of the passive↔aggressive axis (docs/positioning-and-aggression-
// design.md Part 2). Focus-calling, the phase machine and the DR calendar stay
// design-only; this pass only computes a per-team momentum from the advantage
// signal and folds it into each bot's effective aggression.

#include "ArenaBotsTeamPlay.h"

#include "Log.h"

#include <algorithm>
#include <set>

namespace Arenabots
{

namespace
{
    // Team snapshot for the advantage signal: how many are alive and their
    // average health, over the units perception tracks on that side.
    struct TeamStat
    {
        uint32 alive = 0;
        uint32 total = 0;
        float hpSum = 0.0f;     // summed health fraction over the LIVING

        [[nodiscard]] float avgHp() const { return alive > 0 ? hpSum / float(alive) : 0.0f; }
    };

    TeamStat StatFor(Perception const& truth, TeamId team)
    {
        TeamStat s;
        for (UnitTrack const& u : truth.Team(team))
        {
            ++s.total;
            if (u.alive)
            {
                ++s.alive;
                s.hpSum += std::clamp(u.healthPct, 0.0f, 1.0f);
            }
        }
        return s;
    }

    // A4: the enemy kill target for `team` — the shared assigned focus if one
    // resolves to a living opponent, else the softest (lowest-health) opponent.
    // The fallback keeps the signal alive before/without focus assignment.
    UnitTrack const* KillTargetOf(Perception const& truth, Roster const& roster, TeamId team)
    {
        for (auto const& [guid, st] : roster)
            if (st.team == team && st.directive.focus)
                if (UnitTrack const* t = truth.Track(st.directive.focus))
                    if (t->alive && t->team != team)
                        return t;

        UnitTrack const* soft = nullptr;
        for (UnitTrack const& e : truth.OpponentsOf(team))
            if (e.alive && (!soft || e.healthPct < soft->healthPct))
                soft = &e;
        return soft;
    }
}

// Advantage (mine − theirs), then momentum via deadband + EMA, then write each
// bot's effective aggression = baseline + momentum. Runs every tick; cheap
// (a few unit reads), and the EMA is what makes it stable rather than jittery.
void TeamPlay::Decide(PerceptionView const& view, Roster& roster)
{
    if (!view.truth)
        return;

    // Which teams are actually in the roster this tick.
    std::set<uint32> teams;
    for (auto const& [guid, state] : roster)
        teams.insert(uint32(state.team));

    for (uint32 teamKey : teams)
    {
        TeamId const team = TeamId(teamKey);
        TeamId const foes = team == TEAM_ALLIANCE ? TEAM_HORDE : TEAM_ALLIANCE;

        TeamStat const mine = StatFor(*view.truth, team);
        TeamStat const theirs = StatFor(*view.truth, foes);

        // No opponents TRACKED yet = no advantage to assess. This is the warmup
        // adoption window: bots are adopted a tick apart, so the first-adopted
        // side would otherwise read a phantom 1v0 (+1.00) against an enemy that
        // simply hasn't been added to the roster/perception yet, and ramp on
        // nothing. (A tracked-but-DEAD enemy — total>0, alive==0 — is a real
        // win and still ramps.) Hold momentum where it is until both sides
        // exist; the match-start Reset zeroes it at gate-open regardless.
        if (theirs.total == 0)
            continue;

        // Advantage: health differential + numbers/kills differential. Numbers
        // is normalised by the larger roster so one kill in 1v1 is decisive and
        // one in 3v3 is a third. Bounded to [-1,+1].
        float const hpEdge = mine.avgHp() - theirs.avgHp();
        float const denom = float(std::max<uint32>({ 1u, mine.total, theirs.total }));
        float const numEdge = (float(mine.alive) - float(theirs.alive)) / denom;
        float rawAdvantage = ADV_HP_WEIGHT * hpEdge + ADV_NUM_WEIGHT * numEdge;

        // A4: fold the kill target's defensive state into the edge — but only
        // for the WALLS you cannot break, never a breakable shield. A broad
        // immunity (Ice Block / Divine Shield) or a heavy transient DR cooldown
        // (Pain Suppression / Shield Wall) is a wait-it-out signal: ease toward
        // control-and-pool. A breakable ABSORB shield is deliberately NOT here
        // — easing a fresh bubble just gifts the priest the Weakened Soul
        // expiry (the free re-buffer); the correct answer is to break it inside
        // the lockout, which the honest kill clock (Stage A) + default pressing
        // already drive, and which B4 will price as positive forcing value. A
        // small passive DR (a 3% talent) is below A4_DR_EASE_FLOOR and ignored.
        // Zero and byte-identical when the target has no wall up.
        float mitig = 0.0f;
        if (UnitTrack const* kt = KillTargetOf(*view.truth, roster, team))
        {
            float const heavyDr = kt->defDrPct >= A4_DR_EASE_FLOOR ? kt->defDrPct : 0.0f;
            mitig = std::clamp((kt->defImmuneSec > 0.0f ? A4_IMMUNE_MITIG : 0.0f) + heavyDr, 0.0f, 1.0f);
            rawAdvantage -= A4_MITIG_WEIGHT * mitig;
        }
        float const advantage = std::clamp(rawAdvantage, -1.0f, 1.0f);

        // Deadband → target momentum. Ahead presses hard; behind turtles mildly
        // (never a full retreat — the liveness discipline, one layer up).
        float target = 0.0f;
        if (std::abs(advantage) >= ADV_DEADBAND)
        {
            float const mag = (std::abs(advantage) - ADV_DEADBAND) / (1.0f - ADV_DEADBAND);
            target = advantage > 0.0f ? mag * MOMENTUM_PRESS_MAX : -mag * MOMENTUM_TURTLE_MAG;
        }

        // EMA toward the target — this is the hysteresis: momentum ramps over
        // ~1s and does not oscillate at the crossover.
        float& mom = _momentum[teamKey];
        mom += (target - mom) * MOMENTUM_SMOOTH;

        // Resolve 2nd Hostile Lane (CC Assignment): Healer or 2nd enemy
        UnitTrack const* kt = KillTargetOf(*view.truth, roster, team);
        UnitTrack const* ccTarget = nullptr;
        if (kt)
        {
            for (UnitTrack const& e : view.truth->OpponentsOf(team))
            {
                if (e.alive && e.guid != kt->guid)
                {
                    if (!ccTarget || e.powerType == POWER_MANA)
                        ccTarget = &e;
                }
            }
        }

        // Fold focus, ccAssignment, and effective aggression into every bot on this team
        for (auto& [guid, state] : roster)
        {
            if (uint32(state.team) == teamKey)
            {
                if (kt && !state.directive.focus)
                    state.directive.focus = kt->guid;
                if (ccTarget && !state.directive.ccAssignment)
                    state.directive.ccAssignment = ccTarget->guid;

                state.directive.aggression =
                    std::clamp(state.directive.baselineAggression + mom, -1.0f, 1.0f);
            }
        }

        // Log only on a meaningful move, so the fight replay can explain a push
        // without per-tick spam.
        float& logged = _loggedMomentum.try_emplace(teamKey, -999.0f).first->second;
        if (std::abs(mom - logged) >= MOMENTUM_LOG_STEP)
        {
            LOG_INFO("arenabots", "teamplay: team={} momentum={:+.2f} (advantage={:+.2f} hp={:+.2f} num={:+.2f} mitig={:+.2f} alive {}v{})",
                teamKey, mom, advantage, hpEdge, numEdge, mitig, mine.alive, theirs.alive);
            logged = mom;
        }
    }
}

} // namespace Arenabots
