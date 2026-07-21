/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * THE kit list. Static-lib linking drops any TU the program never
 * references (finding A6 — the scream that never fired), so kits register
 * through an explicit call chain instead of self-registering statics: the
 * module loader calls RegisterAllKits() at startup, which calls each kit
 * file's RegisterKitXxx(). Adding a kit = its file + one line here.
 */

#include "ArenaBotsKit.h"

namespace Arenabots
{

void RegisterKitHunter();
void RegisterKitMage();
void RegisterKitPaladin();
void RegisterKitPriest();
void RegisterKitRogue();
void RegisterKitWarrior();

void RegisterAllKits()
{
    RegisterKitHunter();
    RegisterKitMage();
    RegisterKitPaladin();
    RegisterKitPriest();
    RegisterKitRogue();
    RegisterKitWarrior();
}

} // namespace Arenabots
