/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsAbilityBook.h"

#include "ArenaBotsKit.h"
#include "ArenaBotsPerception.h"
#include "CharmInfo.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "SpellAuraDefines.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellDefines.h"
#include "SpellInfo.h"
#include "SpellMgr.h"

#include <algorithm>
#include <cstdio>
#include <unordered_map>

namespace Arenabots
{

namespace
{
// Energy regenerates ~10/s baseline; the one power pool whose refill is a
// readable clock. Rage and mana ETAs are NOT predictable arithmetic (swings
// landing, spirit/mp5 states) — they read as NEVER and the enabler edges /
// PREP actions handle the rage economy instead.
constexpr uint32 ENERGY_MS_PER_POINT = 100;

void AddKind(AbilitySpec& spec, EffectKind kind)
{
    if (spec.kindCount >= AbilitySpec::MAX_KINDS)
        return;
    for (uint8 i = 0; i < spec.kindCount; ++i)
        if (spec.kinds[i] == kind)
            return;
    spec.kinds[spec.kindCount++] = kind;
}

bool IsCcAura(AuraType aura)
{
    switch (aura)
    {
        case SPELL_AURA_MOD_FEAR:
        case SPELL_AURA_MOD_STUN:
        case SPELL_AURA_MOD_CONFUSE:
        case SPELL_AURA_MOD_CHARM:
        case SPELL_AURA_MOD_POSSESS:
        case SPELL_AURA_MOD_ROOT:
        case SPELL_AURA_MOD_PACIFY:
        case SPELL_AURA_MOD_PACIFY_SILENCE:
        case SPELL_AURA_MOD_SILENCE:
            return true;
        default:
            return false;
    }
}

// One effect's contribution to the spec's derived kinds/facts.
void DeriveEffect(AbilitySpec& spec, Player* owner, uint8 effIndex)
{
    SpellEffectInfo const& effect = spec.info->Effects[effIndex];
    switch (effect.Effect)
    {
        case SPELL_EFFECT_SCHOOL_DAMAGE:
        case SPELL_EFFECT_WEAPON_DAMAGE:
        case SPELL_EFFECT_WEAPON_DAMAGE_NOSCHOOL:
        case SPELL_EFFECT_WEAPON_PERCENT_DAMAGE:
        case SPELL_EFFECT_NORMALIZED_WEAPON_DMG:
            AddKind(spec, EffectKind::Damage);
            spec.directHit = true;      // on-cast payload, not a pure DoT/aura
            break;
        case SPELL_EFFECT_HEAL:
        case SPELL_EFFECT_HEAL_PCT:
        case SPELL_EFFECT_HEAL_MAX_HEALTH:
            AddKind(spec, EffectKind::Heal);
            spec.directHit = true;      // direct heal, not a pure HoT
            break;
        case SPELL_EFFECT_INTERRUPT_CAST:
            AddKind(spec, EffectKind::Interrupt);
            break;
        case SPELL_EFFECT_DISPEL:
            AddKind(spec, EffectKind::Dispel);
            break;
        case SPELL_EFFECT_ENERGIZE:
        case SPELL_EFFECT_ENERGIZE_PCT:
            AddKind(spec, EffectKind::Resource);
            spec.generatesPower = Powers(effect.MiscValue);
            spec.generatesAmount = effect.CalcValue(owner);
            break;
        case SPELL_EFFECT_CHARGE:
        case SPELL_EFFECT_CHARGE_DEST:
        case SPELL_EFFECT_LEAP:
        case SPELL_EFFECT_LEAP_BACK:
            AddKind(spec, EffectKind::Movement);
            break;
        case SPELL_EFFECT_ADD_COMBO_POINTS:
            // R13: a builder — the awarded points (Backstab +1, Mutilate
            // +2). Initiative/Ruthlessness procs are talent extras left to
            // the live read; the base is the plannable floor.
            spec.grantsComboPoints = uint8(std::max(0, effect.CalcValue(owner)));
            break;
        case SPELL_EFFECT_APPLY_AURA:
            switch (effect.ApplyAuraName)
            {
                case SPELL_AURA_MOD_SHAPESHIFT:
                    AddKind(spec, EffectKind::Posture);
                    if (effect.MiscValue > 0)
                        spec.grantsStanceMask |= 1u << (effect.MiscValue - 1);
                    break;
                case SPELL_AURA_SCHOOL_ABSORB:
                    AddKind(spec, EffectKind::Absorb);
                    break;
                case SPELL_AURA_PERIODIC_HEAL:
                    AddKind(spec, EffectKind::Heal);
                    break;
                case SPELL_AURA_PERIODIC_DAMAGE:
                case SPELL_AURA_PERIODIC_LEECH:
                    AddKind(spec, EffectKind::Damage);
                    break;
                case SPELL_AURA_MOD_INCREASE_SPEED:
                case SPELL_AURA_MOD_SPEED_ALWAYS:
                    AddKind(spec, EffectKind::Movement);
                    break;
                // W5: the buff/debuff family that used to derive as a
                // zero-value Buff. Recorded as facts on the spec; the
                // `utility` term prices them. Still tagged Buff so the
                // kind-based machinery (emittable, OOC camp) is unchanged.
                case SPELL_AURA_MOD_HEALING_PCT:
                    AddKind(spec, EffectKind::Buff);
                    if (effect.CalcValue(owner) < 0)
                        spec.healReductionPct = std::min(1.0f, -float(effect.CalcValue(owner)) / 100.0f);
                    break;
                case SPELL_AURA_MOD_DECREASE_SPEED:
                    AddKind(spec, EffectKind::Buff);
                    if (effect.CalcValue(owner) < 0)
                        spec.snarePct = std::min(1.0f, -float(effect.CalcValue(owner)) / 100.0f);
                    break;
                case SPELL_AURA_MOD_DISARM:
                    AddKind(spec, EffectKind::Buff);
                    spec.disarms = true;
                    break;
                default:
                    if (IsCcAura(effect.ApplyAuraName))
                        AddKind(spec, EffectKind::CC);
                    else
                        AddKind(spec, EffectKind::Buff);
                    break;
            }
            break;
        default:
            break;
    }
}
}

void AbilityBook::Build(Player* owner, std::span<AbilityDecl const> decls)
{
    _specs.clear();
    _owner = owner->GetGUID();
    _spellbookSize = owner->GetSpellMap().size();
    _specs.reserve(decls.size());

    for (AbilityDecl const& decl : decls)
    {
        // T0: unknown spells never enter the book — the spellbook is the
        // spec detector, at ability granularity.
        uint32 const spellId = HighestKnownRank(owner, decl.spellIdR1);
        if (!spellId)
            continue;

        SpellInfo const* info = sSpellMgr->GetSpellInfo(spellId);
        if (!info)
            continue;

        AbilitySpec spec;
        spec.decl = &decl;
        spec.spellId = spellId;
        spec.info = info;

        for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
            DeriveEffect(spec, owner, i);

        // R13 gap: a handful of builders award their combo point from a
        // hardcoded family-flag branch in Spell::EffectWeaponDmg, NOT a
        // SPELL_EFFECT_ADD_COMBO_POINTS effect — so DeriveEffect above sees
        // nothing and the beam prices them as zero-CP attacks. The one in
        // the rogue kit is Hemorrhage (SPELLFAMILY_ROGUE, flag[0] 0x2000000),
        // which is WHY it lost to Sinister Strike: no CP credit AND it out-
        // hits SS. Mirror the core's authority so Hemo prices as the +1-CP
        // builder it is. (Mutilate's per-hand grant joins when a kit needs it.)
        if (!spec.grantsComboPoints && info->SpellFamilyName == SPELLFAMILY_ROGUE
            && (info->SpellFamilyFlags[0] & 0x2000000))
            spec.grantsComboPoints = 1;

        spec.mechanicMask = info->GetAllEffectsMechanicMask();
        // "Removed by any damage" — the true soft-CC test (Blind/Sap/Gouge/
        // Poly/Fear set it, stuns/roots do not). Keyed off the aura interrupt
        // flag, not the mechanic field, so aura-only CC (Blind = confuse aura,
        // no mechanic) is correctly classed breakable.
        spec.breaksOnDamage = (info->AuraInterruptFlags & AURA_INTERRUPT_FLAG_TAKE_DAMAGE) != 0;
        spec.drGroup = uint8(GetDiminishingReturnsGroupForSpell(info, false));
        spec.school = info->GetSchoolMask();
        spec.powerType = Powers(info->PowerType);
        spec.powerCost = uint32(std::max(0, info->CalcPowerCost(owner, spec.school)));
        spec.minRangeYd = info->GetMinRange(false);
        // PA5: pass the owner so SPELLMOD_RANGE talent/glyph modifiers land —
        // without it Enlightened Judgements (JoJ 10y→40y) and Glyph of Hammer
        // of Justice (10y→15y) read their base range and get gated out at
        // exactly the distances the talent exists to cover. Mirrors core
        // Spell::CheckRange, which passes the caster to GetMaxRange too. (Min
        // range takes no caster on this core — SPELLMOD_RANGE only mods max.)
        spec.maxRangeYd = info->GetMaxRange(false, owner);
        for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
            if (info->Effects[i].RadiusEntry)
                spec.aoeRadiusYd = std::max(spec.aoeRadiusYd, info->Effects[i].CalcRadius(owner));
        spec.hostile = !info->IsPositive();
        spec.selfAnchoredAoE = spec.aoeRadiusYd > 0.0f && spec.hostile && !info->NeedsExplicitUnitTarget();
        // W5: a beneficial buff worth camping OOC (Fortitude, aspects,
        // Trueshot, Battle Shout) — a positive Buff-kind that is not a
        // heal/absorb/posture and isn't aimed at an enemy. The OOC-buff
        // camp and the setup value read this; Hunter's Mark stays hostile
        // (a debuff), so it is excluded here and priced on the debuff side.
        spec.selfBuff = !spec.hostile && spec.HasKind(EffectKind::Buff)
            && !spec.HasKind(EffectKind::Heal) && !spec.HasKind(EffectKind::Absorb)
            && !spec.HasKind(EffectKind::Posture) && !spec.HasKind(EffectKind::Movement);
        spec.requiredStanceMask = info->Stances;
        spec.stancesNotMask = info->StancesNot;
        spec.allowUnshifted = info->HasAttribute(SPELL_ATTR2_ALLOW_WHILE_NOT_SHAPESHIFTED);
        // W13: fold in the immunity-purge lift (Berserker Rage's fear-break
        // rides it with ATTR5 all-zero). Per-mechanic, so BR's stun path
        // stays shut — the coarse SEM bit would have forced all three open.
        ControlLift const lift = DeriveImmunityPurgeLift(info);
        spec.allowWhileStunned = info->HasAttribute(SPELL_ATTR5_ALLOW_WHILE_STUNNED)
            || (decl.semantics & SEM_ALLOW_WHILE_STUNNED) || lift.stunned;
        spec.allowWhileFeared = info->HasAttribute(SPELL_ATTR5_ALLOW_WHILE_FLEEING)
            || (decl.semantics & SEM_ALLOW_WHILE_STUNNED) || lift.feared;
        spec.allowWhileConfused = info->HasAttribute(SPELL_ATTR5_ALLOW_WHILE_CONFUSED)
            || (decl.semantics & SEM_ALLOW_WHILE_STUNNED) || lift.confused;
        spec.baseCastMs = info->CalcCastTime();
        spec.gcdMs = info->StartRecoveryTime;
        spec.requiresOutOfCombat = info->HasAttribute(SPELL_ATTR0_NOT_IN_COMBAT_ONLY_PEACEFUL);
        spec.targetAuraState = uint8(info->TargetAuraState);
        spec.onNextSwing = info->HasAttribute(SPELL_ATTR0_ON_NEXT_SWING)
            || info->HasAttribute(SPELL_ATTR0_ON_NEXT_SWING_NO_DAMAGE);
        spec.targetCreatureTypeMask = info->TargetCreatureType;
        spec.needsComboPoints = info->NeedsComboPoints();
        // R3.1: the core's computed positional bits (SpellMgr seeds them).
        spec.reqBehindTarget = info->HasAttribute(SPELL_ATTR0_CU_REQ_CASTER_BEHIND_TARGET);
        spec.reqTargetFacing = info->HasAttribute(SPELL_ATTR0_CU_REQ_TARGET_FACING_CASTER);
        // P3: script-resolved spells — the base spells are dummies, so
        // DeriveEffect found no kinds and every lane skipped them. Patch
        // the kinds the resolved scripts actually deliver; Project prices
        // through the same resolution.
        auto addKind = [&spec](EffectKind kind)
        {
            if (!spec.HasKind(kind) && spec.kindCount < AbilitySpec::MAX_KINDS)
                spec.kinds[spec.kindCount++] = kind;
        };
        if (decl.spellIdR1 == 47540)    // Penance: heal the mate OR channel the focus
        {
            spec.dualPolarity = true;
            spec.hostile = false;
            spec.selfAnchoredAoE = false;
            addKind(EffectKind::Heal);
            addKind(EffectKind::Damage);
        }
        if (decl.spellIdR1 == 33076)    // Prayer of Mending: the bounce heal
            addKind(EffectKind::Heal);
        spec.usableMoving = (spec.baseCastMs == 0 && !info->IsChanneled())
            || !(info->InterruptFlags & SPELL_INTERRUPT_FLAG_MOVEMENT);

        _specs.push_back(spec);
    }

    // Enabler edges — computed, one-to-many: A serves B when A grants a
    // stance in B's required mask (Berserker Stance → Intercept AND
    // Pummel), or generates B's power type while B has a cost to meet
    // (Bloodrage → Intercept). The warrior kit's hand-rolled sibling
    // gating, as a general derived relation.
    for (uint32 a = 0; a < _specs.size(); ++a)
    {
        for (uint32 b = 0; b < _specs.size(); ++b)
        {
            if (a == b || _specs[a].enableCount >= AbilitySpec::MAX_ENABLES)
                continue;

            bool const servesStance = _specs[a].grantsStanceMask
                && (_specs[a].grantsStanceMask & _specs[b].requiredStanceMask);
            bool const servesPower = _specs[a].generatesPower != MAX_POWERS
                && _specs[a].generatesPower == _specs[b].powerType && _specs[b].powerCost > 0;
            if (servesStance || servesPower)
                _specs[a].enables[_specs[a].enableCount++] = uint8(b);
        }
    }

    LOG_DEBUG("arenabots", "book: built {} specs for {} ({} decls, spellbook {})",
        _specs.size(), owner->GetName(), decls.size(), _spellbookSize);

    // TEMP book dump — one line per spec so we can see exactly what made it
    // into the book (spellId, resolved rank, combo grant, damage kind). Cost
    // breakdown too: cost= is the cached spec value; mc/mcp are the raw DBC
    // fields; live= recomputes CalcPowerCost against the bot RIGHT NOW; maxE
    // is live energy max — together they say WHY an energy cost reads 0.
    for (AbilitySpec const& s : _specs)
        LOG_INFO("arenabots", "BOOK-DUMP {} decl={} spell={} cp={} dmg={} host={} cc={} snare={:.2f} healRed={:.2f} disarm={}",
            owner->GetName(), s.decl ? s.decl->spellIdR1 : 0, s.spellId,
            s.grantsComboPoints, s.HasKind(EffectKind::Damage) ? 1 : 0,
            s.hostile ? 1 : 0, s.HasKind(EffectKind::CC) ? 1 : 0,
            s.snarePct, s.healReductionPct, s.disarms ? 1 : 0);
}

AbilitySpec const* AbilityBook::SpecFor(uint32 spellIdR1) const
{
    for (AbilitySpec const& spec : _specs)
        if (spec.decl && spec.decl->spellIdR1 == spellIdR1)
            return &spec;
    return nullptr;
}

namespace
{
    std::unordered_map<ObjectGuid, AbilityBook>& Books()
    {
        static std::unordered_map<ObjectGuid, AbilityBook> books;
        return books;
    }
}

AbilityBook const* BookFor(Player* owner)
{
    Kit const* kit = KitFor(owner->getClass(), 0);
    if (!kit || kit->decls.empty())
        return nullptr;

    AbilityBook& book = Books()[owner->GetGUID()];
    if (book.Owner() != owner->GetGUID() || book.SpellbookSize() != owner->GetSpellMap().size())
        book.Build(owner, kit->decls);
    return &book;
}

void InvalidateBook(ObjectGuid owner)
{
    Books().erase(owner);
}

// W13: mirror the immunity mask Spell::CheckCasterAuras builds (its loop
// over IMMUNITY_PURGES_EFFECT spells), then map it to the three control
// states. The stun set is the core's own usableInStun mask (STUN|FREEZE|
// HORROR) — NOT sap/incap — so a spell immune to sap/incap (Berserker Rage)
// opens its fear path without falsely opening its stun path.
ControlLift DeriveImmunityPurgeLift(SpellInfo const* info)
{
    ControlLift lift;
    if (!info || !info->HasAttribute(SPELL_ATTR1_IMMUNITY_PURGES_EFFECT))
        return lift;

    uint64 mechImmune = 0;
    for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
        if (info->Effects[i].ApplyAuraName == SPELL_AURA_MECHANIC_IMMUNITY)
            mechImmune |= 1ULL << uint32(info->Effects[i].MiscValue);
    // The core's hardcoded universal-break ids (PvP trinket / EMFH / TOC
    // trinket / Bullheaded / Bestial Wrath / Death Within / Medallion) each
    // grant the whole loss-of-control mask.
    if (info->Id == 42292 || info->Id == 59752 || info->Id == 65547 || info->Id == 53490
        || info->Id == 19574 || info->Id == 34471 || info->Id == 46227)
        mechImmune = IMMUNE_TO_MOVEMENT_IMPAIRMENT_AND_LOSS_CONTROL_MASK;

    constexpr uint64 fearMask = 1ULL << MECHANIC_FEAR;
    constexpr uint64 confuseMask = 1ULL << MECHANIC_DISORIENTED;
    constexpr uint64 stunMask = (1ULL << MECHANIC_STUN) | (1ULL << MECHANIC_FREEZE) | (1ULL << MECHANIC_HORROR);
    lift.feared = (mechImmune & fearMask) != 0;
    lift.confused = (mechImmune & confuseMask) != 0;
    lift.stunned = (mechImmune & stunMask) != 0;
    return lift;
}

// W3/W4: the core's IGNORE_AURASTATE lifts, mirrored. Two consumers in
// Spell.cpp share the aura type: HasAuraState's caster-side lift (ANY
// affecting aura opens a target-aura-state gate — Sudden Death, Taste
// for Blood), and CheckCast's reqCombat path (miscValue 1 lifts the
// out-of-combat requirement — Juggernaut's in-combat Charge, W4).
// miscValue < 0 = any.
bool HasIgnoreAuraState(Player* self, SpellInfo const* info, int32 miscValue)
{
    for (AuraEffect const* aurEff : self->GetAuraEffectsByType(SPELL_AURA_ABILITY_IGNORE_AURASTATE))
        if (aurEff->IsAffectedOnSpell(info)
            && (miscValue < 0 || aurEff->GetMiscValue() == miscValue))
            return true;
    return false;
}

char const* CheckT1(AbilitySpec const& spec, Player* self)
{
    if (!self->IsAlive())
        return "dead";

    // The lost-control gate, per control TYPE — ALLOW_WHILE_* spells pass
    // exactly the states they are flagged for (finding 135: the blanket
    // gate blocked EMFH precisely when CC-chained).
    if (self->HasUnitState(UNIT_STATE_STUNNED) && !spec.allowWhileStunned)
        return "cc";
    if (self->HasUnitState(UNIT_STATE_FLEEING) && !spec.allowWhileFeared)
        return "cc";
    if (self->HasUnitState(UNIT_STATE_CONFUSED) && !spec.allowWhileConfused)
        return "cc";

    // W4: Juggernaut (IGNORE_AURASTATE misc 1) makes Charge an in-combat
    // closer — the model must say yes exactly where the core does.
    if (spec.requiresOutOfCombat && self->IsInCombat()
        && !HasIgnoreAuraState(self, spec.info, 1))
        return "in-combat";

    if (self->HasSpellCooldown(spec.spellId))
    {
        // Single-threaded world tick: static buffer keeps this allocation-free.
        static char reason[24];
        std::snprintf(reason, sizeof(reason), "cd:%.1fs", float(self->GetSpellCooldownDelay(spec.spellId)) / 1000.0f);
        return reason;
    }

    if (spec.powerCost && self->GetPower(spec.powerType) < int32(spec.powerCost))
        return "power";

    // Stance LAST, deliberately: a "stance" verdict guarantees everything
    // else passes, which is exactly what the posture entries' served-
    // sibling checks need ("only the dance stands between us and firing").
    // Ask the server (finding B1): core CheckShapeshift is the authority —
    // DBC Stances means "usable in these forms", NOT "requires a form"
    // (priest heals carry Spirit-of-Redemption/shadow bits and cast fine
    // unshifted; the naive mask check silenced the whole priest book).
    if (spec.info->CheckShapeshift(self->GetShapeshiftForm()) != SPELL_CAST_OK)
        return "stance";

    // No GCD verdict here: the GCD is a CLOCK (Clocks.readyInMs), not a
    // validity fact — the executor idempotently retries through it and
    // the engine prices it, exactly as the hand conditions always did.
    return nullptr;
}

// The snapshot-land mirror of core CheckShapeshift (finding B1) — pure
// mask arithmetic for PROJECTED forms (a PREP stance in slot 1 makes the
// served spell legal in slot 2); live checks use CheckT1 above.
bool StanceAllows(AbilitySpec const& spec, uint32 formMask)
{
    if (formMask & spec.stancesNotMask)
        return false;
    if (!spec.requiredStanceMask)
        return true;
    if (formMask & spec.requiredStanceMask)
        return true;
    // Unshifted casting of a form-listed spell (priest heals): allowed
    // outside shapeshift, never in a DIFFERENT shapeshift.
    return spec.allowUnshifted && formMask == 0;
}

char const* CheckT2(AbilitySpec const& spec, Player* self, Unit* target, Perception const& truth)
{
    // Hostile self-anchored PBAoE: victim count is engine PRICING, not
    // validity (core happily casts a zero-victim scream), and per-victim
    // immunity is scanned in PBAoEVictims — never a cast veto (132/132b).
    if (spec.selfAnchoredAoE)
        return nullptr;

    if (!target)
        return "no-target";
    if (target == self)
        return nullptr;

    if (!target->IsAlive())
        return "target-dead";

    float const dist = self->GetExactDist(target);
    if (dist < EffectiveMinRange(spec, self, target))
        return "range:min";
    if (spec.maxRangeYd > 0.0f && dist > EffectiveMaxRange(spec, self, target))
        return "range:max";

    if (!truth.RayLoS(self->GetPosition(), target->GetPosition()))
        return "no-los";

    if (spec.hostile && target->IsImmunedToSpell(spec.info, self))
        return "immune";

    // Run 14 (Shackle Undead x10 vs warriors): the DBC creature-type
    // restriction — the core's own check is the authority.
    if (spec.targetCreatureTypeMask && !spec.info->CheckTargetCreatureType(target))
        return "bad-target-type";

    // R3.1 (rogue run-21): positional arcs, mirroring the core's own
    // checks exactly — "behind" is the target NOT facing the caster.
    if (spec.reqBehindTarget && target->HasInArc(float(M_PI), self))
        return "not-behind";
    if (spec.reqTargetFacing && !target->HasInArc(float(M_PI), self))
        return "not-facing";

    return nullptr;
}

// The DBC aura gates (Weakened Soul blocking PW:Shield is
// ExcludeTargetAuraSpell = 6788 — data, not even a script). Split from
// positional T2 so self-casts get them too.
// B16: the same gates as CLOCKS — seconds until they open (0 = open
// now). Blocking-aura gates count down with the aura; required-aura gates
// have no ETA and return the NEVER sentinel. The engine folds this into
// the snapshot so a gated cast stays a candidate ("renew unlocks in 2.6s
// — hold for it, fire on the tick it opens") instead of vanishing, which
// is what left her planning [MOVE>MOVE] with fear parked in slot 2.
float AuraGateRemainingSec(AbilitySpec const& spec, Player* self, Unit* target)
{
    constexpr float NEVER_SEC = 3600.0f;
    float gate = 0.0f;

    if (spec.info->CasterAuraSpell && !self->HasAura(spec.info->CasterAuraSpell))
        return NEVER_SEC;
    if (spec.info->ExcludeCasterAuraSpell)
        if (Aura* aura = self->GetAura(spec.info->ExcludeCasterAuraSpell))
            gate = std::max(gate, float(std::max(0, aura->GetDuration())) / 1000.0f);

    if (target)
    {
        if (spec.info->TargetAuraSpell && !target->HasAura(spec.info->TargetAuraSpell))
            return NEVER_SEC;
        if (spec.info->ExcludeTargetAuraSpell)
            if (Aura* aura = target->GetAura(spec.info->ExcludeTargetAuraSpell))
                gate = std::max(gate, float(std::max(0, aura->GetDuration())) / 1000.0f);

        // Standing own aura: the refresh unlocks at expiry (don't clip a
        // running Renew; recast lands the tick it drops). Run 16 extends
        // this to HOSTILE duration spells — a standing SW:P/Rend is the
        // same countdown, and the server enforces it anyway (the
        // warriors' Rend result=134 refusals). By-caster read: another
        // priest's SW:P never gates mine. Absorb spells are EXEMPT
        // (B18): overwriting a part-eaten shield is legal and worth the
        // absorb delta — only Weakened Soul gates it. Direct-hit spells are
        // EXEMPT too: Hemorrhage is a weapon strike carrying a debuff rider,
        // so re-pressing lands full damage + a combo point (the refresh is a
        // bonus, and the core never refuses the recast) — only pure DoT/HoT
        // spells (SW:P/Rend/Renew/Garrote) lose value when clipped early.
        if (spec.info->GetMaxDuration() > 0 && !spec.HasKind(EffectKind::Absorb) && !spec.directHit)
            if (Aura* aura = target->GetAura(spec.spellId, self->GetGUID()))
                gate = std::max(gate, float(std::max(0, aura->GetDuration())) / 1000.0f);
    }

    return gate;
}

char const* CheckAuraGates(AbilitySpec const& spec, Player* self, Unit* target)
{
    if (spec.info->CasterAuraSpell && !self->HasAura(spec.info->CasterAuraSpell))
        return "needs-aura";
    if (spec.info->ExcludeCasterAuraSpell && self->HasAura(spec.info->ExcludeCasterAuraSpell))
        return "excluded-aura";
    if (target)
    {
        if (spec.info->TargetAuraSpell && !target->HasAura(spec.info->TargetAuraSpell))
            return "needs-aura";
        if (spec.info->ExcludeTargetAuraSpell && target->HasAura(spec.info->ExcludeTargetAuraSpell))
            return "excluded-aura";
    }
    return nullptr;
}

Clocks QueryClocks(AbilitySpec const& spec, Player* self, Unit* target, float distYd)
{
    Clocks clocks;

    uint32 const cdMs = self->HasSpellCooldown(spec.spellId) ? self->GetSpellCooldownDelay(spec.spellId) : 0;
    uint32 const gcdMs = self->GetGlobalCooldownMgr().GetGlobalCooldown(spec.info);

    uint32 resourceEtaMs = 0;
    if (spec.powerCost)
    {
        int32 const pool = self->GetPower(spec.powerType);
        if (pool < int32(spec.powerCost))
            resourceEtaMs = spec.powerType == POWER_ENERGY
                ? (spec.powerCost - pool) * ENERGY_MS_PER_POINT
                : Clocks::NEVER_MS;
    }

    clocks.readyInMs = std::max({ cdMs, gcdMs, resourceEtaMs });
    clocks.castMs = spec.info->CalcCastTime(self);
    clocks.travelMs = spec.info->Speed > 0.0f && distYd > 0.0f
        ? uint32(distYd / spec.info->Speed * float(IN_MILLISECONDS))
        : 0;
    clocks.landsInMs = clocks.readyInMs + clocks.castMs + clocks.travelMs;
    clocks.busyMs = std::max(clocks.castMs, spec.gcdMs);

    if (spec.drGroup && target && spec.hostile)
    {
        DiminishingGroup const group = DiminishingGroup(spec.drGroup);
        DiminishingLevels const level = target->GetDiminishing(group);
        int32 duration = spec.info->GetMaxDuration();
        if (duration > 0)
        {
            target->ApplyDiminishingToDuration(group, duration, self, level,
                GetDiminishingReturnsLimitDuration(group, spec.info));
            clocks.effectDurationMs = uint32(std::max(0, duration));
        }
        clocks.drLevelNow = uint8(level);
        // The exact 15s window start is core-private; the rule gives the
        // upper bound, refined by observation in the ledger views.
        clocks.drResetInMs = level > DIMINISHING_LEVEL_1 ? 15000 : 0;
    }
    else if (spec.info->GetMaxDuration() > 0)
        clocks.effectDurationMs = uint32(spec.info->GetMaxDuration());

    return clocks;
}

uint32 PBAoEVictims(AbilitySpec const& spec, Player* self, Perception const& truth, TeamId team,
    float radiusYd)
{
    if (!spec.selfAnchoredAoE)
        return 0;
    if (radiusYd <= 0.0f)
        radiusYd = spec.aoeRadiusYd;

    uint32 victims = 0;
    for (UnitTrack const& enemy : truth.OpponentsOf(team))
    {
        if (!enemy.alive)
            continue;
        if (self->GetExactDist2d(&enemy.pos) > radiusYd)
            continue;
        if (!truth.RayLoS(self->GetPosition(), enemy.pos))
            continue;

        // Per-victim immunity — the Fear Ward lesson: immunity lives on
        // each victim, never on the cast (findings 132/132b).
        if (Player* victim = ObjectAccessor::FindPlayer(enemy.guid))
            if (victim->IsImmunedToSpell(spec.info, self))
                continue;

        ++victims;
    }
    return victims;
}

} // namespace Arenabots
