/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

// From SC
void AddSC_arenabots();

namespace Arenabots
{
void RegisterAllKits();
}

// Add all
void Addmod_arenabotsScripts()
{
    Arenabots::RegisterAllKits();
    AddSC_arenabots();
}
