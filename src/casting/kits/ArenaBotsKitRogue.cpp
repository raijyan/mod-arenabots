/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Rogue kit — per CLASS: entries gate on the bot's spellbook, so
 * talent-granted tools (Shadow Dance, Shadowstep) switch off on builds
 * that lack them. GATE 5 fills the table; flagship build = subtlety, and
 * the priority order will be tuned for it. Source material:
 * docs/wotlk-sub-rogue-gladiator-guide.md and the rogue play tables in
 * docs/arena-stratagem-catalogue.md (Dance-sap, Step-kick CC denial, …).
 * Kit facts to express: stealth-only openers are castable in Shadow Dance;
 * poison application breaks stealth; sap/blind/scream share DR lanes with
 * the priest's control (coordinate via Directive.ccDrSchool).
 */

#include "ArenaBotsKit.h"

#include "SharedDefines.h"

namespace Arenabots
{

namespace
{
    // Empty registered stub until gate 5.
    Kit const KIT{"rogue", {}};
}

// Called from RegisterAllKits() (kits/ArenaBotsKits.cpp) — the explicit
// registration chain that survives static-lib linking (finding A6).
void RegisterKitRogue()
{
    RegisterKit(CLASS_ROGUE, 0, KIT);
}

} // namespace Arenabots
