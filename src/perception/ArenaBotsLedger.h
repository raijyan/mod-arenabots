/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSLEDGER_H
#define MOD_ARENABOTS_ARENABOTSLEDGER_H

/*
 * GATE 4 (exposure weighting) / GATE 5 (DR) — the enemy cooldown ledger and
 * diminishing-returns tracker. Baseline reads are PERFECT INFORMATION
 * (exact core cooldown state — design doc §4d); downgrading to observed-only
 * inference is a gate-6 difficulty knob (ledgerFidelity), not a different
 * ledger. docs/arenabrain-design.md §4c.
 */

#include "ObjectGuid.h"

namespace Arenabots
{

class CooldownLedger
{
public:
    // GATE 4: is this enemy's gap-closer / kill-button live? Weighted into
    // transit exposure so a dead charge means open ground is cheap.
    [[nodiscard]] bool IsReady(ObjectGuid enemy, uint32 spellId) const;
    [[nodiscard]] uint32 ReadyInMs(ObjectGuid enemy, uint32 spellId) const;
};

class DRTracker
{
public:
    // GATE 5: DR state per victim per category — a CC assignment is only
    // planned into an open or half lane.
    [[nodiscard]] uint8 Level(ObjectGuid victim, uint8 drGroup) const;
    [[nodiscard]] uint32 ResetInMs(ObjectGuid victim, uint8 drGroup) const;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSLEDGER_H
