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
 * Kits live in casting/kits/, one file per kit, registered explicitly via
 * RegisterAllKits (see below); one flat table per kit is the whole format
 * — the old attempt's trigger/action sprawl is explicitly rejected. The
 * registry key is (class, spec), but no spec resolver exists yet: lookups
 * pass spec 0, so in practice each class has ONE kit and the spec slot is
 * reserved (WotLK is 10 classes x 3 trees; the flagship arena specs get
 * real kits first, a talent-tree resolver arrives with gate 5). The
 * source material is docs/wotlk-*-gladiator-guide.md: §3 kit buckets are
 * the entry pool, §5 escalation ladders and §4 weave/DR/mana rules are
 * the conditions.
 */

#include "ArenaBotsDirectives.h"
#include "ArenaBotsPerception.h"

#include <span>

class Player;

namespace Arenabots
{

struct KitContext
{
    Player* self = nullptr;
    PerceptionView const* view = nullptr;
    Directive const* directive = nullptr;
    TeamId team = TEAM_NEUTRAL;
    uint32 spellId = 0;         // entry's spellId resolved to the bot's highest known rank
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
// GATE 5:
//   char const* DROpen(KitContext const&, uint8 drGroup);
//   char const* HealSchoolOpen(KitContext const&);            // offensive filler causes a heal-school lockout
//   char const* PBAoEImmunityScan(KitContext const&);         // both target slots + Fear Ward (finding 132/132b)
//   uint32      PredictedTimeToDie(ObjectGuid, KitContext const&);   // defensives fire on TTD, not hp% panic

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSKIT_H
