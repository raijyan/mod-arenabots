/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSPERCEPTION_H
#define MOD_ARENABOTS_ARENABOTSPERCEPTION_H

/*
 * GATE 3 — the truth store. Perfect information, refreshed once per brain
 * tick: unit tracks (position/velocity/health), vmap ray sight, cover data
 * access. RAYS ARE THE ONLY OCCUPIABILITY AUTHORITY on legacy maps — the
 * navmesh runs through pillar footprints and ground-z returns the floor
 * beneath models, so neither can reject a point inside stone
 * (docs/arenabrain-design.md §4a, findings 155/157/160).
 *
 * Planners never touch Perception directly: they receive a PerceptionView
 * produced by DifficultyFilter::FilterPerception (identity pass-through
 * until gate 6 — "cheat first, humanise later", §4d).
 */

#include "ArenaBotsDirectives.h"
#include "ObjectGuid.h"
#include "Position.h"
#include "SharedDefines.h"

#include <deque>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

class Map;
class Player;

namespace Arenabots
{

// H2: per-class sustained-damage reach (yards). The class-id default the
// run-16 finding asked for; enemy books refine nothing yet — the table IS
// the model until a validated need says otherwise.
[[nodiscard]] float ClassReachYd(uint8 cls);

// H1: does this bot fight with ranged autos (hunter with a ranged weapon
// equipped)? Gates the gun-specific Auto Shot servo (arm the autorepeat,
// stutter-step).
[[nodiscard]] bool IsRangedAutoFighter(Player* player);

// M1: does this bot want the range band at all — a ranged auto OR a caster
// whose kit reaches out of melee through hard casts? The movement band-hold
// (hold/kite/never-charge) gates on THIS, so a frost mage kites like the
// hunter does instead of driving into the melee it is meant to kite.
[[nodiscard]] bool WantsRangeBand(Player* player);

class CooldownLedger;
class DRTracker;
struct CoverMap;

struct UnitTrack
{
    ObjectGuid guid;
    std::string name;
    TeamId team = TEAM_NEUTRAL;
    Position pos;
    float vx = 0.0f;            // yards/sec, measured across brain ticks
    float vy = 0.0f;
    float runSpeed = 7.0f;
    float healthPct = 1.0f;
    bool alive = true;
    bool ccd = false;           // feared/stunned/confused — cannot pursue or act right now
    uint32 ccdRemainingMs = 0;  // the CC clock: longest fear/stun/confuse aura remaining
    bool ccdBreakable = false;  // R14: that CC breaks on damage (fear/knockout/poly/sap mechanics)
    bool castingNow = false;    // a generic (hard) cast is in progress — the kick target signal
    uint32 castRemainMs = 0;    // B20: its remaining time — the kick's real window
    // W8/P7: cast IDENTITY — what is being cast and at whom. Feeds the
    // reflect play, landed-only dispels, swap detection, and per-school
    // kick pricing (four doctrines asked for these two fields).
    uint32 castSpellId = 0;
    ObjectGuid castTargetGuid;
    bool stealthed = false;
    // H2 (the run-16 ranged finding, both sides now measured): this unit's
    // sustained-damage REACH. Un-kitted and kitted classes alike default by
    // class id — a hunter at 35y is at maximum lethality, not "harmless
    // air", and every contact clock that read melee-only priced him as
    // such. Melee classes stay 5 (MELEE_CONTACT_YD) so all-melee arithmetic
    // is unchanged.
    float reachYd = 5.0f;
    bool closerReady = false;   // a gap closer is armed: inside its window with LoS this
                                // unit moves at flight time, not run time (derived from
                                // closerReadyInSec — kept for the movement scorers)

    // Kit-armed hazard CLOCKS (gate 5.3): seconds until this unit's role-
    // tagged buttons come online, read from its own AbilityBook every
    // refresh — Feral Charge / Shadowstep / Death Grip fall out of the
    // same scan that used to be a warrior-only hack. NEVER_SEC = not
    // within any horizon (unknown, resource-starved, or no such button).
    static constexpr float NEVER_SEC = 3600.0f;
    float closerReadyInSec = NEVER_SEC;
    float kickReadyInSec = NEVER_SEC;
    uint32 kickLockoutMs = 0;   // school lockout a landed kick inflicts
    // P12: the answer economy — seconds until this unit's ROLE_ANSWER
    // buttons (Fear Ward, Berserker Rage, WotF, trinket-class decls)
    // come online. Forcing-vs-landing CC pricing reads this clock; kits
    // tag the roles. NEVER = no tagged button (or none known).
    float answerReadyInSec = NEVER_SEC;
    // N3: this unit's answer set includes a universal ITEM break (the PvP
    // trinket) — distinct from a fear-specific ward. A first slice of the
    // N4 lane split: a CC plan can read "his break is universal" without
    // the full per-category clock.
    bool hasItemBreak = false;

    // P4: the mana war — no layer could see power at all. Regen slope
    // and the enemy healer's burn curve build on these.
    Powers powerType = POWER_MANA;
    float powerPct = 1.0f;
    uint32 maxPower = 0;

    // The death clock (Mike: scream value = seconds bought vs seconds to
    // live): NET health loss rate over a short window — heals count against
    // it, because net is what kills you.
    float dps = 0.0f;
    float ttdSec = 3600.0f;     // health / net dps; effectively-infinite when not dying
};

class Perception
{
public:
    void Refresh(Map* map, Roster const& roster);

    [[nodiscard]] std::span<UnitTrack const> Team(TeamId team) const;
    [[nodiscard]] std::span<UnitTrack const> OpponentsOf(TeamId team) const;
    [[nodiscard]] UnitTrack const* Track(ObjectGuid guid) const;

    // vmap sight ray between two eye-height points.
    [[nodiscard]] bool RayLoS(Position const& a, Position const& b) const;

    // First static-geometry hit along a→b at eye height (the pillar surface
    // probe). Returns false when the ray runs clear.
    bool RayHit(Position const& from, Position const& to, Position& hit) const;

    // A candidate is occupiable only if approach rays reach it AND it is
    // visible to the mover's own eye (findings 155/157/160 — stone interiors
    // read "dark" to naive scoring and become attractors).
    [[nodiscard]] bool RayOccupiable(Position const& eye, Position const& p) const;

    [[nodiscard]] CoverMap const* Cover() const { return _cover; }
    [[nodiscard]] Map* GetMap() const { return _map; }

private:
    struct History
    {
        Position pos;
        uint32 timeMs = 0;
    };

    struct HealthPoint
    {
        uint32 timeMs = 0;
        uint64 health = 0;
    };

    std::vector<UnitTrack> _teams[2];
    std::unordered_map<ObjectGuid, History> _history;
    std::unordered_map<ObjectGuid, std::deque<HealthPoint>> _healthHist;
    CoverMap const* _cover = nullptr;
    Map* _map = nullptr;
};

// What the planners are allowed to see, produced by the difficulty filter.
// Identity pass-through now (truth pointer); gate 6 substitutes delayed /
// degraded copies and the team-capability limits.
struct PerceptionView
{
    Perception const* truth = nullptr;

    // Capability limits owned by the difficulty filter, read by TeamPlay
    // (the one sanctioned way knobs reach decisions):
    uint8 ccChainDepth = 255;
    uint8 stratagemTier = 255;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSPERCEPTION_H
