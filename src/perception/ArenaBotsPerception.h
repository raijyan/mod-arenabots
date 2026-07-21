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
#include "ArenaBotsVisibleView.h"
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
    float facing = 0.0f;        // orientation (radians) — the rear-arc game reads it
    float vx = 0.0f;            // yards/sec, measured across brain ticks
    float vy = 0.0f;
    float runSpeed = 7.0f;
    float healthPct = 1.0f;
    float maxHealth = 1.0f;     // Stage A: absolute max HP, so the absorb pool normalises to a fraction of eHP
    bool alive = true;
    bool ccd = false;           // feared/stunned/confused — cannot pursue or act right now
    uint32 ccdRemainingMs = 0;  // the CC clock: longest fear/stun/confuse aura remaining
    uint32 ccdMaxMs = 0;        // TEMP (overlap probe): applied max duration of that aura
    uint32 ccdSpellId = 0;      // TEMP (overlap probe): its spell id
    uint32 ccdBaseMs = 0;       // TEMP (overlap probe): SpellInfo DBC base duration
    uint32 ccdDrLevel = 0;      // TEMP (overlap probe): DR level on target for its group
    bool ccdBreakable = false;  // R14: that CC breaks on damage (fear/knockout/poly/sap mechanics)
    bool castingNow = false;    // a generic (hard) cast is in progress — the kick target signal
    uint32 castRemainMs = 0;    // B20: its remaining time — the kick's real window
    bool castChanneled = false; // kick poker: a channel ticks from t=0 (kick on
                                // sight) vs a hard cast that pays off at the end
                                // (hold the kick late so a juke can't bait it)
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

    // Stage A (ttk-mitigation-and-control-design.md) — the enemy mitigation
    // model that feeds the eHP/TTK clock. A1: seconds until this unit's next
    // ROLE_SURVIVAL defensive comes online (Pain Suppression / Shield Wall /
    // Deterrence / Ice Block), the survival-side twin of answerReadyInSec —
    // "when can he blunt my kill" beside "when can he break my CC". A2: the
    // STANDING mitigation live on this unit right now, read off its auras:
    // a flat absorb pool, a combined damage-reduction fraction, and the
    // remaining duration of a broad (all-school) damage immunity. eHP =
    // hp + defAbsorb; a fresh shield/DR/immunity is what flips the engine
    // from "commit for the kill" to "control / force the trade" (A4/B4).
    float defenseReadyInSec = NEVER_SEC;
    float defAbsorb = 0.0f;         // summed SCHOOL_ABSORB pool (flat eHP above the bar)
    float shieldExpirySec = 0.0f;   // longest remaining duration of the absorb (up to ~30s) — the "let it fall off" clock
    float defDrPct = 0.0f;          // combined MOD_DAMAGE_PERCENT_TAKEN reduction, [0,1]
    float defImmuneSec = 0.0f;      // remaining duration of a broad damage immunity (Ice Block / Divine Shield)
    // The re-shield lockout (Weakened Soul): while it runs the target CANNOT
    // refresh its absorb. This is what makes a shield BURNABLE vs STICKY — a
    // shield broken inside this window leaves the target exposed AND locked
    // out; a shield that outlives it gets a free, unkickable re-buffer. Read
    // as a specific debuff clock (priest PW:Shield's twin); the general "recast
    // gated by a lockout debuff" concept generalises later. Used by B4's
    // break-in-the-lockout forcing value, not the A4 momentum ease.
    float reshieldLockSec = 0.0f;

    // P4: the mana war — no layer could see power at all. Regen slope
    // and the enemy healer's burn curve build on these.
    Powers powerType = POWER_MANA;
    float powerPct = 1.0f;
    uint32 maxPower = 0;

    // The death clock (scream value = seconds bought vs seconds to
    // live): NET health loss rate over a short window — heals count against
    // it, because net is what kills you.
    float dps = 0.0f;
    float ttdSec = 3600.0f;     // health / net dps; effectively-infinite when not dying
    // Lock-then-burst: this unit has a heal in its book, so unmitigated burst
    // on it is transient (healed back) unless it is stunned/silenced. Drives
    // the kill-value heal-back discount.
    bool canHeal = false;
};

class Perception
{
public:
    void Refresh(Map* map, Roster const& roster);

    [[nodiscard]] std::span<UnitTrack const> Team(TeamId team) const;
    [[nodiscard]] std::span<UnitTrack const> OpponentsOf(TeamId team) const;
    [[nodiscard]] UnitTrack const* Track(ObjectGuid guid) const;

    // L0: this bot's per-observer view — what it can actually see, with
    // LoS/distance/detection resolved once at refresh. Null for a guid
    // outside the roster (only roster bots get views built).
    [[nodiscard]] VisibleView const* ViewFor(ObjectGuid bot) const;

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
        // Smoothed velocity carried across ticks (the EMA state).
        float vx = 0.0f;
        float vy = 0.0f;
    };

    struct HealthPoint
    {
        uint32 timeMs = 0;
        uint64 health = 0;
    };

    // L0 view build (defined in ArenaBotsVisibleView.cpp): runs after the
    // track table is complete, one view per roster bot. `players` is the
    // within-tick Player* set matching the tracks — never stored.
    void BuildViews(Roster const& roster, std::vector<Player*> const& players);

    std::vector<UnitTrack> _teams[2];
    std::unordered_map<ObjectGuid, VisibleView> _views;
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
