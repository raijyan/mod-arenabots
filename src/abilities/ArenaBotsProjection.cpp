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

#include "Item.h"
#include "ItemTemplate.h"
#include "Player.h"
#include "SpellAuraDefines.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Util.h"

#include <algorithm>
#include <cmath>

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

// Family-specific weapon-damage multipliers the core applies in
// Spell::EffectWeaponDmg via `totalDamagePercentMod` — invisible to the
// effect list, so mirrored here or the projection misprices them. The one
// that matters for the rogue kit: Hemorrhage does +50% with a dagger, which
// is exactly what makes it out-hit Sinister Strike (SpellEffects.cpp, the
// SPELLFAMILY_ROGUE block). Grows as MODEL-DIVERGE evidence names more.
float FamilyDamagePercentMod(SpellInfo const* info, Player* self)
{
    float mod = 100.0f;
    // Hemorrhage: SPELLFAMILY_ROGUE, SpellFamilyFlags[0] & 0x2000000.
    if (info->SpellFamilyName == SPELLFAMILY_ROGUE && (info->SpellFamilyFlags[0] & 0x2000000))
    {
        if (Item const* weapon = self->GetWeaponForAttack(BASE_ATTACK, true))
            if (weapon->GetTemplate()->SubClass == ITEM_SUBCLASS_WEAPON_DAGGER)
                AddPct(mod, 50.0f);
    }
    return mod;
}

// P(land) for a MELEE special, mirrored from Unit::MeleeSpellHitResult. A
// yellow attack is a single roll — miss / dodge / parry / (block) / hit — so
// the avoided fraction is miss + dodge + parry + mechanic-resist. Dodge and
// parry apply ONLY from the front and NOT while the victim is casting or
// controlled (the core zeroes them there — which is why a Kidney on a casting
// priest can only miss, and one on an already-stunned target always lands).
// Expertise and the weapon-skill diff are folded in exactly as the core does.
// Block is ignored (it mitigates, it doesn't avoid). Non-melee/always-hit
// spells return 1.0 and never reach here.
float MeleeLandProbability(Player* self, Unit* target, SpellInfo const* info)
{
    if (info->HasAttribute(SPELL_ATTR3_ALWAYS_HIT) || info->HasAttribute(SPELL_ATTR0_NO_ACTIVE_DEFENSE))
        return 1.0f;

    WeaponAttackType const attType = info->DmgClass == SPELL_DAMAGE_CLASS_RANGED ? RANGED_ATTACK : BASE_ATTACK;
    int32 const skillDiff = int32(self->GetWeaponSkillValue(attType, target))
        - int32(target->GetMaxSkillValueForLevel(self));

    // miss % (hit rating, skill diff, glancing — the core's own formula).
    float avoidPct = self->MeleeSpellMissChance(target, attType, skillDiff, info->Id);

    // Mechanic resist (CC vs mechanic-immunity/resist auras) — a whole
    // separate avoid slice on the same roll.
    avoidPct += float(target->GetMechanicResistChance(info));

    // Dodge/parry: front only, and not while the victim is mid-cast or under a
    // control effect (the core sets those chances to 0 in exactly those cases).
    bool const behind = !target->HasInArc(float(M_PI), self);
    bool const noActiveDefense = target->IsNonMeleeSpellCast(false, false, true)
        || target->HasUnitState(UNIT_STATE_CONTROLLED);
    if (!behind && !noActiveDefense && attType != RANGED_ATTACK)
    {
        float const expertise = self->GetExpertiseDodgeOrParryReduction(attType);
        if (!info->HasAttribute(SPELL_ATTR7_NO_ATTACK_DODGE))
            avoidPct += std::max(0.0f, target->GetUnitDodgeChance() - float(skillDiff) * 0.04f - expertise);
        if (!info->HasAttribute(SPELL_ATTR7_NO_ATTACK_PARRY))
            avoidPct += std::max(0.0f, target->GetUnitParryChance() - float(skillDiff) * 0.04f - expertise);
    }

    return std::clamp(1.0f - avoidPct / 100.0f, 0.0f, 1.0f);
}
}

Projection Project(AbilitySpec const& spec, Player* self, Unit* target, uint8 comboPoints)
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

    // W2 accumulator: weapon-damage effects combine across the effect list
    // exactly like core EffectWeaponDmg (one fixed bonus, one percent mod,
    // computed once at the last weapon effect) — accumulate here, price
    // after the loop.
    float weaponPctMod = 100.0f;
    int32 weaponFixed = 0;
    bool weaponNormalized = false;
    bool hasWeaponEffect = false;

    for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
    {
        SpellEffectInfo const& effect = spec.info->Effects[i];
        switch (effect.Effect)
        {
            case SPELL_EFFECT_SCHOOL_DAMAGE:
            {
                // R13: a finisher's per-CP damage lives in the core's
                // effect handler, not CalcValue — add it here so a 5-CP
                // Eviscerate prices as a 5-CP one, not a ~1-CP one.
                int32 const base = effect.CalcValue(self, nullptr, target)
                    + int32(effect.PointsPerComboPoint * float(comboPoints));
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
                // P3 (Binding Heal): a HEAL effect that also implicit-
                // targets the CASTER heals two units per cast — derived
                // from the effect's target entries, no hand table.
                if (target != self
                    && (effect.TargetA.GetTarget() == TARGET_UNIT_CASTER
                        || effect.TargetB.GetTarget() == TARGET_UNIT_CASTER))
                {
                    proj.selfHealLo += std::max(0.0f, float(done) - spread);
                    proj.selfHealHi += float(done) + spread;
                }
                break;
            }
            case SPELL_EFFECT_HEAL_PCT:
                proj.healLo += float(target->GetMaxHealth()) * float(effect.CalcValue(self)) / 100.0f;
                proj.healHi = std::max(proj.healHi, proj.healLo);
                break;
            // W2 (warrior pass): the yellow-damage engine — mirrored from
            // core Spell::EffectWeaponDmg's accumulate-then-compute shape.
            case SPELL_EFFECT_WEAPON_DAMAGE:
            case SPELL_EFFECT_WEAPON_DAMAGE_NOSCHOOL:
                weaponFixed += effect.CalcValue(self, nullptr, target);
                hasWeaponEffect = true;
                break;
            case SPELL_EFFECT_NORMALIZED_WEAPON_DMG:
                weaponFixed += effect.CalcValue(self, nullptr, target);
                weaponNormalized = true;
                hasWeaponEffect = true;
                break;
            case SPELL_EFFECT_WEAPON_PERCENT_DAMAGE:
                ApplyPct(weaponPctMod, effect.CalcValue(self, nullptr, target));
                hasWeaponEffect = true;
                break;
            // P4: the mana war — Mana Burn / drain effects. Burn also
            // deals damage per burned point (core EffectPowerBurn's
            // multiplier).
            case SPELL_EFFECT_POWER_BURN:
            case SPELL_EFFECT_POWER_DRAIN:
                if (target != self && Powers(effect.MiscValue) == POWER_MANA
                    && target->getPowerType() == POWER_MANA && target->GetMaxPower(POWER_MANA) > 0)
                {
                    int32 const burn = std::min(effect.CalcValue(self, nullptr, target),
                        int32(target->GetPower(POWER_MANA)));
                    proj.powerBurnedFrac += float(std::max(0, burn))
                        / float(target->GetMaxPower(POWER_MANA));
                    if (effect.Effect == SPELL_EFFECT_POWER_BURN)
                    {
                        float const dmg = float(std::max(0, burn)) * effect.CalcValueMultiplier(self);
                        proj.dmgLo += dmg;
                        proj.dmgHi += dmg;
                    }
                }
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

    // W2: price the accumulated weapon damage through the REAL melee
    // pipelines — CalculateMinMaxDamage gives the exact lo/hi band the
    // core's CalculateDamage rolls from (no die jitter), then fixed bonus
    // × weapon TOTAL_PCT, percent mod, MeleeDamageBonusDone/Taken, armor.
    // Family-specific extras (Devastate's sunder bonus, glyphs) are
    // accepted drift inside the band — revisit on MODEL-DIVERGE evidence.
    if (hasWeaponEffect && target != self)
    {
        bool const physical = (spec.school & SPELL_SCHOOL_MASK_NORMAL) != 0;
        if (physical && weaponFixed)
            weaponFixed = int32(float(weaponFixed)
                * self->GetPctModifierValue(UNIT_MOD_DAMAGE_MAINHAND, TOTAL_PCT));

        float lo = 0.0f;
        float hi = 0.0f;
        self->CalculateMinMaxDamage(BASE_ATTACK, weaponNormalized, physical, lo, hi, 0);
        lo += float(weaponFixed);
        hi += float(weaponFixed);
        ApplyPct(lo, weaponPctMod);
        ApplyPct(hi, weaponPctMod);
        // Family multipliers the core folds into totalDamagePercentMod
        // (Hemorrhage's +50% dagger) — applied on the assembled weapon
        // damage exactly as core does, before the melee-bonus pipelines.
        float const familyPct = FamilyDamagePercentMod(spec.info, self);
        ApplyPct(lo, familyPct);
        ApplyPct(hi, familyPct);

        uint32 doneLo = self->MeleeDamageBonusDone(target, uint32(std::max(0.0f, lo)), BASE_ATTACK, spec.info, spec.school);
        uint32 doneHi = self->MeleeDamageBonusDone(target, uint32(std::max(0.0f, hi)), BASE_ATTACK, spec.info, spec.school);
        doneLo = target->MeleeDamageBonusTaken(self, doneLo, BASE_ATTACK, spec.info, spec.school);
        doneHi = target->MeleeDamageBonusTaken(self, doneHi, BASE_ATTACK, spec.info, spec.school);
        if (physical)
        {
            doneLo = Unit::CalcArmorReducedDamage(self, target, doneLo, spec.info);
            doneHi = Unit::CalcArmorReducedDamage(self, target, doneHi, spec.info);
        }
        proj.dmgLo += float(doneLo);
        proj.dmgHi += float(doneHi);
    }

    // P3 — script-computed spells resolve at projection (the class's two
    // best buttons priced ZERO until now, so the B5/B21 gate rightly
    // refused them on the engine path):
    //
    // Penance (decl 47540): the base is a dummy; the core script forks
    // per polarity to the rank-matched channel (47757 heal / 47758
    // damage), whose periodic effect triggers the real per-tick spell.
    // Follow the same chain, price the tick spell x the channel's ticks.
    if (spec.decl && spec.decl->spellIdR1 == 47540 && target)
    {
        uint8 const rank = spec.info->GetRank();
        bool const friendly = target == self || !self->IsHostileTo(target);
        if (uint32 const channelId = sSpellMgr->GetSpellWithRank(friendly ? 47757 : 47758, rank, true))
            if (SpellInfo const* channel = sSpellMgr->GetSpellInfo(channelId))
                for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
                {
                    SpellEffectInfo const& chEff = channel->Effects[i];
                    if (chEff.ApplyAuraName != SPELL_AURA_PERIODIC_TRIGGER_SPELL || !chEff.TriggerSpell)
                        continue;
                    SpellInfo const* tick = sSpellMgr->GetSpellInfo(chEff.TriggerSpell);
                    if (!tick)
                        continue;
                    float const ticks = float(std::max(1u, PeriodicTicks(channel, chEff) + 1));
                    for (uint8 e = 0; e < MAX_SPELL_EFFECTS; ++e)
                    {
                        SpellEffectInfo const& te = tick->Effects[e];
                        if (te.Effect == SPELL_EFFECT_HEAL)
                        {
                            int32 const base = te.CalcValue(self, nullptr, target);
                            uint32 done = self->SpellHealingBonusDone(target, tick, uint32(std::max(0, base)), HEAL, e);
                            done = target->SpellHealingBonusTaken(self, tick, done, HEAL);
                            proj.healLo += float(done) * ticks;
                            proj.healHi += float(done) * ticks;
                        }
                        else if (te.Effect == SPELL_EFFECT_SCHOOL_DAMAGE)
                        {
                            int32 const base = te.CalcValue(self, nullptr, target);
                            uint32 done = self->SpellDamageBonusDone(target, tick, uint32(std::max(0, base)), SPELL_DIRECT_DAMAGE, e);
                            done = target->SpellDamageBonusTaken(self, tick, done, SPELL_DIRECT_DAMAGE);
                            proj.dmgLo += float(done) * ticks;
                            proj.dmgHi += float(done) * ticks;
                        }
                    }
                }
    }

    // Prayer of Mending (decl 33076): a dummy that plants the bounce
    // buff; the heal only exists as a proc. Price ONE bounce through the
    // healing pipelines (bounce economics — 5 charges hopping the team —
    // are team-layer future work, and one honest bounce beats zero).
    if (spec.decl && spec.decl->spellIdR1 == 33076 && target)
    {
        int32 const base = spec.info->Effects[EFFECT_0].CalcValue(self, nullptr, target);
        uint32 done = self->SpellHealingBonusDone(target, spec.info, uint32(std::max(0, base)), HEAL, EFFECT_0);
        done = target->SpellHealingBonusTaken(self, spec.info, done, HEAL);
        proj.healLo += float(done);
        proj.healHi += float(done);
    }

    // W2: Execute is a script-computed dummy (spell_warr_execute) — the
    // one that matters for the arms kit. Mirrored: effect value + rage
    // spent x the effect's damage multiplier + 20% AP, through the school
    // damage pipelines. Sudden Death's rage save and the glyph are
    // accepted drift. (Bloodthirst's AP% twin joins with a Fury kit.)
    if (spec.decl && spec.decl->spellIdR1 == 5308 && spec.hostile && target != self)
    {
        int32 const rage = self->GetPower(POWER_RAGE);
        int32 const rageUsed = std::min<int32>(300 - int32(spec.powerCost), rage);
        float const bp = float(spec.info->Effects[EFFECT_0].CalcValue(self, nullptr, target))
            + float(std::max(0, rageUsed)) * spec.info->Effects[EFFECT_0].DamageMultiplier
            + self->GetTotalAttackPowerValue(BASE_ATTACK) * 0.2f;
        uint32 done = self->SpellDamageBonusDone(target, spec.info, uint32(std::max(0.0f, bp)),
            SPELL_DIRECT_DAMAGE, EFFECT_0);
        done = target->SpellDamageBonusTaken(self, spec.info, done, SPELL_DIRECT_DAMAGE);
        done = Unit::CalcArmorReducedDamage(self, target, done, spec.info);
        proj.dmgLo += float(done);
        proj.dmgHi += float(done);
    }

    // The CC lane: DR-adjusted PREDICTED duration at the level a cast NOW
    // would land at, and the level it leaves behind. A DR'd-to-zero lane
    // is a veto — the engine never wastes a global discovering it.
    if (spec.HasKind(EffectKind::CC) && spec.hostile && target != self)
    {
        // R13: a finisher's CC duration scales min->max by CP/5 (core
        // CalcSpellDuration) — Kidney is 1s + 1s/CP. GetMaxDuration alone
        // is the 5-CP value, over-pricing a low-CP stun.
        int32 const minDur = spec.info->GetDuration();
        int32 const maxDur = spec.info->GetMaxDuration();
        int32 duration = (comboPoints > 0 && minDur != maxDur)
            ? minDur + int32(int64(maxDur - minDur) * comboPoints / 5)
            : maxDur;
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

    // Whiff risk for a melee special (rogue/feral yellows) — the engine scales
    // killProgress and CC value by it so a finisher prices its ~15-25% avoid
    // chance (and lands for free on a casting/stunned target, where dodge/parry
    // are off). Melee damage-class only; magic hit is a separate resist model.
    if (spec.hostile && target != self && spec.info->DmgClass == SPELL_DAMAGE_CLASS_MELEE)
        proj.landProb = MeleeLandProbability(self, target, spec.info);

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
