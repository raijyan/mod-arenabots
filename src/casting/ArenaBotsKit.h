/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSKIT_H
#define MOD_ARENABOTS_ARENABOTSKIT_H

/*
 * GATE 2 — the casting kit declaration format (PQR/Honorbuddy structure,
 * docs/arenabrain-design.md §4b). A kit is ONE static table per class/spec;
 * priority = table order; every ability is exactly one entry, so nothing can
 * be silently unwired. A Condition returns nullptr when usable, else the
 * why-not reason string ("cd:8.2s", "dr:fear", "locked:holy") — the
 * CAST-PICK log line (what fired + why everything above it didn't) falls
 * out of the data for free.
 *
 * Kits live in casting/kits/, ONE PER CLASS, registered explicitly via
 * RegisterAllKits (see below); one flat table per kit is the whole format
 * — the old attempt's trigger/action sprawl is explicitly rejected.
 * Talent trees are NOT a kit dimension: entries gate themselves on the
 * bot's actual spellbook (HighestKnownRank resolves an unlearned ability
 * to "unknown" and the entry is skipped), which detects the build at
 * ability granularity without assuming trees don't blend. A class table's
 * PRIORITY ORDER is tuned for the flagship arena build of that class;
 * the registry's (class, spec) key exists solely for the day a second
 * build genuinely needs a different ordering — until then every lookup
 * passes spec 0. The source material is docs/wotlk-*-gladiator-guide.md:
 * §3 kit buckets are the entry pool, §5 escalation ladders and §4
 * weave/DR/mana rules are the conditions.
 */

#include "ArenaBotsAbility.h"
#include "ArenaBotsDirectives.h"
#include "ArenaBotsPerception.h"

#include <span>

class Player;

namespace Arenabots
{

class AbilityBook;

struct KitContext
{
    Player* self = nullptr;
    PerceptionView const* view = nullptr;
    Directive const* directive = nullptr;
    MoveBudget const* budget = nullptr;     // gate 5.4: movement's exported stay-window (same tick)
    TeamId team = TEAM_NEUTRAL;
    uint32 spellId = 0;         // entry's spellId resolved to the bot's highest known rank

    // GATE 5 model layer, filled by the planner per entry: the bot's book
    // and this entry's derived spec (nullptr when the ability has no decl
    // line or the spell is unknown). Conditions query THESE for physics —
    // hand-encoding a fact the spec already derives is the old bug class.
    AbilityBook const* book = nullptr;
    AbilitySpec const* spec = nullptr;
};

// nullptr => usable; else the blocking reason for the CAST-PICK log.
using Condition = char const* (*)(KitContext const&);
using TargetSel = ObjectGuid (*)(KitContext const&);

enum KitFlags : uint8
{
    KIT_ALLOW_WHILE_STUNNED = 0x01,     // EMFH-class: must pass the lost-control gate (design doc §7)
    KIT_PBAOE_SCAN_BOTH_SLOTS = 0x02,   // self-anchored hostile AoE: immunity scan on BOTH target slots
    KIT_ALLOW_MOVING = 0x04
};

struct KitEntry
{
    char const* name;
    uint32 spellId;
    Condition usable;
    TargetSel target;
    uint8 flags;
};

struct Kit
{
    char const* name = "";
    std::span<KitEntry const> entries;

    // GATE 5 model layer: the hand-authored ability lines (one per
    // ability — roles + semantics; everything else derived). The book
    // builder resolves these against the bot's actual spellbook; during
    // the shadow migration the planner cross-checks entry conditions
    // against the model and logs MODEL-DIVERGE on disagreement.
    std::span<AbilityDecl const> decls;
};

// Registry — lookup by core class/spec ids. Registration is EXPLICIT:
// every kit file exports RegisterKitXxx(), and kits/ArenaBotsKits.cpp calls
// them all from RegisterAllKits() (invoked by the module loader at startup).
// No self-registering statics: a static-lib TU nothing references is
// dropped by the linker (finding A6), so the one honest mechanism is the
// call chain the program actually makes — adding a kit = one file + one
// line in ONE list.
void RegisterKit(uint8 cls, uint8 spec, Kit kit);
Kit const* KitFor(uint8 cls, uint8 spec);
void RegisterAllKits();

// The shared condition-helper library (defined in ArenaBotsCastPlanner.cpp,
// grows as kits need them). Live:
char const* OffCooldown(KitContext const& ctx);     // checks ctx.spellId; returns "cd:8.2s"
uint32 HighestKnownRank(Player* bot, uint32 spellId);   // rank-1 id -> bot's best known rank (0 = unknown)

// GATE 5 model queries — the physics half of every condition. ModelT1 =
// clock/state facts on ctx.spec; ModelUsable = T1 + aura gates + T2
// (reach-mirrored range, LoS, immunity) against a resolved target guid.
// Both return the model's prefix-tagged reason, nullptr = castable.
char const* ModelT1(KitContext const& ctx);
char const* ModelUsable(KitContext const& ctx, ObjectGuid target);

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSKIT_H
