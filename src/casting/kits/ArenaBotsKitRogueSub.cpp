/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * GATE 5 — subtlety rogue kit. Source material:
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
    Kit const KIT{"sub-rogue", {}};
}

// Called from RegisterAllKits() (kits/ArenaBotsKits.cpp) — the explicit
// registration chain that survives static-lib linking (finding A6).
void RegisterKitRogueSub()
{
    RegisterKit(CLASS_ROGUE, 0 /*spec: sub*/, KIT);
}

} // namespace Arenabots
