/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSABILITYBOOK_H
#define MOD_ARENABOTS_ARENABOTSABILITYBOOK_H

/*
 * GATE 5 — the ability book: AbilityDecl tables resolved against a
 * player's ACTUAL spellbook into cached AbilitySpecs (T0: unknown spells
 * never enter the book — the spellbook is the spec detector), plus the
 * tiered runtime validity checks the engine prunes with:
 *
 *   T1 (per tick, ~ns)      — cooldown/power/stance/alive/lost-control.
 *   T2 (survivors in range) — reach-mirrored range, RayLoS, immunity.
 *   T3 (finalists, ≤2/bot/tick) — the CheckCast(true) oracle: construct
 *       a throwaway Spell, check, delete — NEVER prepare(). A T1/T2 "yes"
 *       the oracle rejects logs MODEL-DIVERGE: the model's own bug report,
 *       what keeps derived checks honest forever.
 *
 * The same book built from an enemy Player* is threat foresight (gate 3):
 * closer/kick/burst hazard clocks all fall out of Enumerate + QueryClocks.
 */

#include "ArenaBotsAbility.h"

#include <span>
#include <vector>

class Player;
class Unit;

namespace Arenabots
{

class Perception;

class AbilityBook
{
public:
    void Build(Player* owner, std::span<AbilityDecl const> decls);

    [[nodiscard]] std::span<AbilitySpec const> Specs() const { return _specs; }
    [[nodiscard]] AbilitySpec const* SpecFor(uint32 spellIdR1) const;   // by the decl's rank-1 id
    [[nodiscard]] ObjectGuid Owner() const { return _owner; }
    [[nodiscard]] uint32 SpellbookSize() const { return _spellbookSize; }

private:
    std::vector<AbilitySpec> _specs;
    ObjectGuid _owner;
    uint32 _spellbookSize = 0;      // rebuild trigger: the spellbook changed (respec)
};

// Lazy per-player book store (single-threaded world tick). Books build
// from the player's CLASS decl table (the kit registry) on first use and
// rebuild automatically when the spellbook size changes.
AbilityBook const* BookFor(Player* owner);
void InvalidateBook(ObjectGuid owner);

// Tier checks. nullptr = pass; else a stable prefix-tagged reason usable
// directly in CAST-PICK/PLAN logs: "dead", "cc", "stance", "in-combat",
// "cd:8.2s", "power", "no-target", "target-dead", "range:min",
// "range:max", "no-los", "immune".
char const* CheckT1(AbilitySpec const& spec, Player* self);
char const* CheckT2(AbilitySpec const& spec, Player* self, Unit* target, Perception const& truth);

// W3/W4: the core's IGNORE_AURASTATE lifts, mirrored (Sudden Death opens
// Execute's HEALTHLESS_20 gate; Juggernaut's miscValue-1 lifts Charge's
// out-of-combat requirement). miscValue < 0 matches any.
bool HasIgnoreAuraState(Player* self, SpellInfo const* info, int32 miscValue);

// W13: the immunity-purge cast lift. Spell::CheckCasterAuras lets a spell
// be cast under a control effect that it PURGES — ATTR1 IMMUNITY_PURGES_EFFECT
// plus a mechanic-immunity effect covering the preventing mechanic (and the
// core's hardcoded trinket/racial id list grants the whole loss-of-control
// mask). Berserker Rage rides exactly this with its ATTR5 bits all zero, so
// the attr-only derivation gave its fear-break NO live path. Computed once
// here and consulted by BOTH the spec derivation (enumeration/CheckT1) and
// the executor's last-mile gate — the "written once" the warrior doc asks
// for. The mechanic→state grouping mirrors CheckCasterAuras: the stun set is
// STUN|FREEZE|HORROR (NOT sap/incap), so BR's sap/incap immunity never
// falsely opens its stun path.
struct ControlLift
{
    bool feared = false;
    bool stunned = false;
    bool confused = false;
};
ControlLift DeriveImmunityPurgeLift(SpellInfo const* info);

// The DBC aura gates (CasterAuraSpell / ExcludeTargetAuraSpell family —
// Weakened Soul blocking PW:Shield is derived DATA, not a hand rule).
// target may be nullptr; self-casts pass self as target.
char const* CheckAuraGates(AbilitySpec const& spec, Player* self, Unit* target);
float AuraGateRemainingSec(AbilitySpec const& spec, Player* self, Unit* target);

// The snapshot-land mirror of core CheckShapeshift (finding B1) — pure
// mask arithmetic for projected forms; live checks go through CheckT1's
// info->CheckShapeshift instead.
bool StanceAllows(AbilitySpec const& spec, uint32 formMask);

// Pure clock arithmetic — safe every tick, no allocation. target may be
// nullptr (self-casts / no DR read); distYd feeds travel time.
Clocks QueryClocks(AbilitySpec const& spec, Player* self, Unit* target, float distYd);

// Computed consequences through the real pipelines. target must be the
// resolved victim (self for self-casts).
// R13: comboPoints scales finisher damage (PointsPerComboPoint) and CC
// duration (min→max by CP/5). 0 for non-finishers and everyone else.
Projection Project(AbilitySpec const& spec, Player* self, Unit* target, uint8 comboPoints = 0);

// T3 — allocates a throwaway Spell; finalists only, never in the search.
SpellCastResult OracleCheckCast(Player* self, uint32 spellId, Unit* target);

// THE combat-reach mirror of core Spell::CheckRange — the one place the
// arithmetic lives (the old kits' hand-tuned 12y closer floor derives
// from this). Distances compare against plain GetExactDist.
float EffectiveMinRange(AbilitySpec const& spec, Player const* self, Unit const* target);
float EffectiveMaxRange(AbilitySpec const& spec, Player const* self, Unit const* target);

// Hostile self-anchored PBAoE victim count: per-victim immunity on every
// unit in the radius; the caster's own immunity never vetoes
// (SEM_PBAOE_BOTH_SLOTS — findings 132/132b). radiusYd 0 = the spec's
// derived radius; callers pass a shrunk radius to price latency margin.
uint32 PBAoEVictims(AbilitySpec const& spec, Player* self, Perception const& truth, TeamId team,
    float radiusYd = 0.0f);

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSABILITYBOOK_H
