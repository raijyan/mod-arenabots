/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * GATE 5.3 — thin PERFECT-INFO views over live core state (design §4d:
 * cheat first). The surfaces stay exactly as declared, so difficulty's
 * ledgerFidelity can later swap the read source to observed-only
 * inference with nothing downstream moving.
 */

#include "ArenaBotsLedger.h"

#include "ObjectAccessor.h"
#include "Player.h"

namespace Arenabots
{

bool CooldownLedger::IsReady(ObjectGuid enemy, uint32 spellId) const
{
    Player* player = ObjectAccessor::FindPlayer(enemy);
    return player && !player->HasSpellCooldown(spellId);
}

uint32 CooldownLedger::ReadyInMs(ObjectGuid enemy, uint32 spellId) const
{
    Player* player = ObjectAccessor::FindPlayer(enemy);
    if (!player)
        return 0;
    return player->HasSpellCooldown(spellId) ? player->GetSpellCooldownDelay(spellId) : 0;
}

uint8 DRTracker::Level(ObjectGuid victim, uint8 drGroup) const
{
    Player* player = ObjectAccessor::FindPlayer(victim);
    return player ? uint8(player->GetDiminishing(DiminishingGroup(drGroup))) : 0;
}

uint32 DRTracker::ResetInMs(ObjectGuid victim, uint8 drGroup) const
{
    // The exact hit time is core-private; the 15s rule gives the upper
    // bound a CC plan needs ("this lane reopens within N").
    return Level(victim, drGroup) > 0 ? 15000 : 0;
}

} // namespace Arenabots
