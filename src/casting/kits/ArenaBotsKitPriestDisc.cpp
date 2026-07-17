/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * GATE 2 (one entry = the cast test) / GATE 5 (full kit) — discipline priest.
 * Source material: docs/wotlk-disc-priest-gladiator-guide.md (§3 kit buckets,
 * §5.1 escalation ladder, §4 weave/DR/mana rules).
 *
 * Paid-for kit facts that MUST be expressed as conditions here
 * (docs/arenabrain-design.md §7):
 *  - Pain Suppression fires on PREDICTED TIME-TO-DIE, not an hp% panic line.
 *  - Psychic Scream is a self-anchored PBAoE: immunity scan on BOTH target
 *    slots, and the priest's own Fear Ward silently blocks it
 *    (KIT_PBAOE_SCAN_BOTH_SLOTS).
 *  - Offensive filler causes a heal-school lockout (HealSchoolOpen gate on
 *    every filler entry).
 *  - Every Man for Himself-class effects need KIT_ALLOW_WHILE_STUNNED.
 *
 * Example of the intended shape (goes live at gate 2/5):
 *
 *   static KitEntry const DISC[] =
 *   {
 *       { "PainSuppression", 33206,
 *         [](KitContext const& c) -> char const*
 *         {
 *             if (char const* r = OffCooldown(c, 33206)) return r;
 *             return PredictedTimeToDie(c.directive->focus, c) < 4000 ? nullptr : "ttd:ok";
 *         },
 *         FocusAlly, 0 },
 *       ...
 *   };
 */

#include "ArenaBotsKit.h"

#include "SharedDefines.h"

namespace Arenabots
{

namespace
{
    // Empty until gate 2 wires the first entry (the cast test).
    Kit const KIT{"disc-priest", {}};
    KitRegistrar const REGISTRAR{CLASS_PRIEST, 0 /*spec: disc*/, KIT};
}

} // namespace Arenabots
