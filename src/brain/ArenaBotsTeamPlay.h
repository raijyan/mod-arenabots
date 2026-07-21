/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSTEAMPLAY_H
#define MOD_ARENABOTS_ARENABOTSTEAMPLAY_H

/*
 * GATE 5 — the team layer (docs/arenabrain-design.md §4c): phase machine
 * (GATES→OPENER→NEUTRAL→KILL_WINDOW→TURTLE→RESET), focus selection with
 * immunity vetoes, DR-aware CC assignment, interrupt-token rotation, and the
 * named-stratagem table (docs/arena-stratagem-catalogue.md — each play =
 * trigger conditions + ordered sequence + unlock tier). Writes one Directive
 * per bot per tick; never touches MotionMaster or casts directly.
 *
 * Capability limits (ccChainDepth, stratagemTier) are read from the
 * PerceptionView — owned by the difficulty filter, never from config here.
 * The stratagem table splits into its own file only when it outgrows this
 * one.
 */

#include "ArenaBotsDirectives.h"
#include "ArenaBotsPerception.h"

#include <unordered_map>

namespace Arenabots
{

class TeamPlay
{
public:
    // Rewrites every roster entry's Directive in place. First live behaviour
    // (design note Part 2): computes a per-team MOMENTUM from the advantage
    // signal and writes each bot's effective aggression = baseline + momentum.
    // Objective/focus still come from AssignRole (full focus-calling / phase
    // machine remain design-only).
    void Decide(PerceptionView const& view, Roster& roster);

    // Match-start reset: clear per-team momentum so a fresh match opens neutral.
    // ArenaBrain instances are reused across drills on the same bg instance, so
    // without this the previous match's momentum bleeds into the opening seconds
    // (drill: a fresh 1v1 opened at momentum +0.27 with advantage 0.00).
    void Reset()
    {
        _momentum.clear();
        _loggedMomentum.clear();
        _phase = MatchPhase::GATES;
    }

    [[nodiscard]] MatchPhase Phase() const { return _phase; }

private:
    // Advantage → momentum tuning (design note: "stable advantage metric +
    // hysteresis"; exact values are the open tuning question — drill these).
    static constexpr float ADV_HP_WEIGHT      = 0.6f;   // team avg-health differential
    static constexpr float ADV_NUM_WEIGHT     = 1.0f;   // numbers/kills differential (decisive)
    static constexpr float ADV_DEADBAND       = 0.12f;  // |advantage| below this = even fight, no ramp
    static constexpr float MOMENTUM_PRESS_MAX = 0.7f;   // ahead → press the advantage
    static constexpr float MOMENTUM_TURTLE_MAG = 0.3f;  // behind → mild caution (never full retreat)
    static constexpr float MOMENTUM_SMOOTH    = 0.05f;  // EMA per tick — ~1s time constant (the hysteresis)
    static constexpr float MOMENTUM_LOG_STEP  = 0.1f;   // only log when momentum moves this much

    // A4 (ttk-mitigation-and-control-design.md) — the kill target's defensive
    // WALLS ease the press (a wait-it-out signal), so momentum stops treating an
    // immune/heavily-mitigated target like a naked one. ONLY walls you cannot
    // break count: a broad immunity or a heavy transient DR cooldown. A
    // breakable absorb shield is deliberately NOT eased — easing a fresh bubble
    // gifts the priest the Weakened Soul re-buffer; the correct break-in-the-
    // lockout play is Stage A's honest kill clock + B4's forcing value. The
    // opposite "press as their defensives deplete" boost is also B4's. One-
    // directional damping; zero and byte-identical when no wall is up.
    static constexpr float A4_MITIG_WEIGHT    = 0.5f;   // full wall subtracts up to this from advantage
    static constexpr float A4_IMMUNE_MITIG    = 0.8f;   // a broad immunity reads as near-total mitigation
    static constexpr float A4_DR_EASE_FLOOR   = 0.15f;  // only DR at/above this (Pain Sup/Shield Wall) eases; a 3% passive does not

    // Per-team momentum, persisted across ticks for the EMA (keyed by team id;
    // one ArenaBrain per match, so it resets naturally on a fresh brain).
    std::unordered_map<uint32, float> _momentum;
    std::unordered_map<uint32, float> _loggedMomentum;

    MatchPhase _phase = MatchPhase::GATES;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSTEAMPLAY_H
