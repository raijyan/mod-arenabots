/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Project — consequences computed through the REAL server pipelines
 * (SpellDamageBonusDone/Taken, armor, SpellHealingBonusDone/Taken, DR),
 * not re-authored formulas. Known accepted limits (documented, revisit on
 * MODEL-DIVERGE evidence):
 *  - CalcValue rolls the die-sides internally; the lo/hi band is spread
 *    around one sample, so repeated calls jitter within the die range.
 *  - Absorb values skip the spell-power benefit coefficient (core applies
 *    it inside the aura effect) — a consistent underestimate.
 *  - P(hit/resist) is not yet mirrored (plan open question 4).
 */

#include "ArenaBotsAbilityBook.h"

#include "Player.h"
#include "SpellAuraDefines.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

#include <algorithm>

namespace Arenabots
{

namespace
{
// Ticks of a periodic effect over the spell's full (un-DR'd) duration.
uint32 PeriodicTicks(SpellInfo const* info, SpellEffectInfo const& effect)
{
    if (!effect.Amplitude)
        return 0;
    int32 const duration = info->GetMaxDuration();
    return duration > 0 ? uint32(duration) / effect.Amplitude : 0;
}
}

Projection Project(AbilitySpec const& spec, Player* self, Unit* target)
{
    Projection proj;
    proj.selfPosAfter = self->GetPosition();
    proj.resourceDelta = spec.generatesPower != MAX_POWERS ? spec.generatesAmount : -int32(spec.powerCost);

    if (!target)
        target = self;

    if (spec.hostile && target != self && target->IsImmunedToSpell(spec.info, self))
    {
        proj.veto = "immune";
        return proj;
    }

    for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
    {
        SpellEffectInfo const& effect = spec.info->Effects[i];
        switch (effect.Effect)
        {
            case SPELL_EFFECT_SCHOOL_DAMAGE:
            {
                int32 const base = effect.CalcValue(self, nullptr, target);
                uint32 done = self->SpellDamageBonusDone(target, spec.info, uint32(std::max(0, base)),
                    SPELL_DIRECT_DAMAGE, i);
                done = target->SpellDamageBonusTaken(self, spec.info, done, SPELL_DIRECT_DAMAGE);
                if (spec.school & SPELL_SCHOOL_MASK_NORMAL)
                    done = Unit::CalcArmorReducedDamage(self, target, done, spec.info);
                float const spread = float(effect.DieSides) * 0.5f;
                proj.dmgLo += std::max(0.0f, float(done) - spread);
                proj.dmgHi += float(done) + spread;
                break;
            }
            case SPELL_EFFECT_HEAL:
            {
                int32 const base = effect.CalcValue(self, nullptr, target);
                uint32 done = self->SpellHealingBonusDone(target, spec.info, uint32(std::max(0, base)), HEAL, i);
                done = target->SpellHealingBonusTaken(self, spec.info, done, HEAL);
                float const spread = float(effect.DieSides) * 0.5f;
                proj.healLo += std::max(0.0f, float(done) - spread);
                proj.healHi += float(done) + spread;
                break;
            }
            case SPELL_EFFECT_HEAL_PCT:
                proj.healLo += float(target->GetMaxHealth()) * float(effect.CalcValue(self)) / 100.0f;
                proj.healHi = std::max(proj.healHi, proj.healLo);
                break;
            case SPELL_EFFECT_CHARGE:
            case SPELL_EFFECT_CHARGE_DEST:
            case SPELL_EFFECT_LEAP:
                if (target != self)
                {
                    proj.selfPosAfter = target->GetPosition();
                    proj.distanceClosedYd = self->GetExactDist2d(target);
                }
                break;
            case SPELL_EFFECT_APPLY_AURA:
                switch (effect.ApplyAuraName)
                {
                    case SPELL_AURA_SCHOOL_ABSORB:
                        proj.absorb += float(std::max(0, effect.CalcValue(self, nullptr, target)));
                        break;
                    case SPELL_AURA_PERIODIC_HEAL:
                    {
                        int32 const perTick = effect.CalcValue(self, nullptr, target);
                        uint32 done = self->SpellHealingBonusDone(target, spec.info,
                            uint32(std::max(0, perTick)), HEAL, i);
                        done = target->SpellHealingBonusTaken(self, spec.info, done, HEAL);
                        float const total = float(done) * float(PeriodicTicks(spec.info, effect));
                        proj.healLo += total;
                        proj.healHi += total;
                        break;
                    }
                    case SPELL_AURA_PERIODIC_DAMAGE:
                    {
                        int32 const perTick = effect.CalcValue(self, nullptr, target);
                        uint32 done = self->SpellDamageBonusDone(target, spec.info,
                            uint32(std::max(0, perTick)), DOT, i);
                        done = target->SpellDamageBonusTaken(self, spec.info, done, DOT);
                        float const total = float(done) * float(PeriodicTicks(spec.info, effect));
                        proj.dmgLo += total;
                        proj.dmgHi += total;
                        break;
                    }
                    default:
                        break;
                }
                break;
            default:
                break;
        }
    }

    // The CC lane: DR-adjusted PREDICTED duration at the level a cast NOW
    // would land at, and the level it leaves behind. A DR'd-to-zero lane
    // is a veto — the engine never wastes a global discovering it.
    if (spec.HasKind(EffectKind::CC) && spec.hostile && target != self)
    {
        int32 duration = spec.info->GetMaxDuration();
        if (spec.drGroup && duration > 0)
        {
            DiminishingGroup const group = DiminishingGroup(spec.drGroup);
            DiminishingLevels const level = target->GetDiminishing(group);
            target->ApplyDiminishingToDuration(group, duration, self, level,
                GetDiminishingReturnsLimitDuration(group, spec.info));
            proj.drLevelAfter = uint8(std::min<uint32>(uint32(level) + 1, DIMINISHING_LEVEL_IMMUNE));
        }
        proj.ccAppliedMs = uint32(std::max(0, duration));
        if (!proj.ccAppliedMs)
            proj.veto = "dr:dead";
    }
    else if (!spec.hostile && spec.info->GetMaxDuration() > 0)
        proj.auraGrantedMs = uint32(spec.info->GetMaxDuration());

    if (proj.dmgHi > 0.0f)
        proj.critChance = std::clamp(
            self->SpellDoneCritChance(target, spec.info, spec.school, BASE_ATTACK, false) / 100.0f, 0.0f, 1.0f);

    // The model REPORTS lockout exposure; the engine prices it (§7 heal-
    // school-lockout: a kick caught mid-cast locks every school it shares).
    uint32 const castMs = spec.info->CalcCastTime(self);
    if (castMs > 0)
    {
        proj.lockoutExposure = spec.school;
        proj.lockoutWindowMs = castMs;
    }

    return proj;
}

} // namespace Arenabots
