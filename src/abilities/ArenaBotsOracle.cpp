/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * T3 — the CheckCast oracle, and THE combat-reach range mirror (the one
 * place core Spell::CheckRange arithmetic is reproduced — the old kits'
 * hand-tuned "12y closer floor" bug class dies here).
 *
 * We run inside the authoritative server: Spell::CheckCast(true) on a
 * throwaway Spell is a free one-call validity oracle (mod-playerbots
 * proves the pattern live). Construct, set targets, check, delete —
 * NEVER prepare(). Costs a Spell allocation, so: newly-emitted orders
 * only, never inside the search loop.
 */

#include "ArenaBotsAbilityBook.h"

#include "Player.h"
#include "Spell.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

namespace Arenabots
{

SpellCastResult OracleCheckCast(Player* self, uint32 spellId, Unit* target)
{
    SpellInfo const* info = sSpellMgr->GetSpellInfo(spellId);
    if (!info)
        return SPELL_FAILED_SPELL_UNAVAILABLE;

    // TRIGGERED_IGNORE_POWER_AND_REAGENT_COST: CheckPower can burn buff
    // charges through ApplySpellMod (the mod-playerbots note) — power is
    // already an honest T1 fact, so the oracle skips it.
    Spell* spell = new Spell(self, info, TRIGGERED_IGNORE_POWER_AND_REAGENT_COST);
    spell->m_targets.SetUnitTarget(target ? target : self);
    SpellCastResult const result = spell->CheckCast(true);
    delete spell;
    return result;
}

// Core range facts (Spell::CheckRange, verified against 3.3.5 source):
//  - max: IsWithinCombatRange — the DBC max range is EXTENDED by the
//    combined combat reach of both units.
//  - min, ranged-flagged spells: plain distance against min + melee range
//    (combined reach + 4/3, floored at NOMINAL_MELEE_RANGE).
//  - min, everything else: combat-range semantics again — min + reach.
// The old warrior kit's empirical 12y floor was this arithmetic observed
// from the outside (8y DBC min + ~3y reach + margin).

float EffectiveMinRange(AbilitySpec const& spec, Player const* self, Unit const* target)
{
    if (spec.minRangeYd <= 0.0f || !target || target == self)
        return 0.0f;

    uint32 const rangeType = spec.info->RangeEntry ? spec.info->RangeEntry->Flags : 0;
    if (rangeType & SPELL_RANGE_RANGED)
        return spec.minRangeYd + self->GetMeleeRange(target);
    return spec.minRangeYd + self->GetCombatReach() + target->GetCombatReach();
}

float EffectiveMaxRange(AbilitySpec const& spec, Player const* self, Unit const* target)
{
    uint32 const rangeType = spec.info->RangeEntry ? spec.info->RangeEntry->Flags : 0;
    if (rangeType & SPELL_RANGE_MELEE)
        return self->GetMeleeRange(target);
    if (!target || target == self)
        return spec.maxRangeYd;
    return spec.maxRangeYd + self->GetCombatReach() + target->GetCombatReach();
}

} // namespace Arenabots
