/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSABILITY_H
#define MOD_ARENABOTS_ARENABOTSABILITY_H

/*
 * GATE 5 — the ability MODEL layer (plan: peaceful-discovering-river).
 * One ability = three layers with different lifetimes:
 *
 *   AbilityDecl — hand-authored, ONE line per ability, in the class kit
 *                 file. Only two facts are irreducibly human: roles (intent
 *                 — DBC knows Psychic Scream fears, it cannot know we
 *                 use it as a PEEL) and the handful of semantics bits for
 *                 facts implemented as core spell SCRIPTS, not DBC data.
 *
 *   AbilitySpec — derived once per bot at book build from SpellInfo + the
 *                 actual spellbook, cached, immutable. Everything the old
 *                 kits hand-encoded (cooldown, range, stance, resource,
 *                 LoS flags, sibling gates) is DERIVED here — the server
 *                 already knows; we ask instead of re-authoring.
 *
 *   Clocks / Projection — runtime queries, pure arithmetic over the spec
 *                 plus live state. What the decision engine consumes.
 *
 * Roles are search priors (candidate pruning, phase weighting) — NEVER
 * behaviour. Semantics bits are pre-seeded with exactly the four paid-for
 * findings from docs/arenabrain-design.md §7; every further bit is added
 * only when a MODEL-DIVERGE log shows a hot divergence — findings-before-
 * code applied to the model itself.
 */

#include "ObjectGuid.h"
#include "Position.h"
#include "SharedDefines.h"

class SpellInfo;

namespace Arenabots
{

struct AbilityDecl;

enum RoleMask : uint16
{
    ROLE_OPENER    = 0x0001,
    ROLE_CLOSER    = 0x0002,
    ROLE_PEEL      = 0x0004,
    ROLE_SETUP     = 0x0008,
    ROLE_BURST     = 0x0010,
    ROLE_SUSTAIN   = 0x0020,
    ROLE_SURVIVAL  = 0x0040,
    ROLE_CC        = 0x0080,
    ROLE_INTERRUPT = 0x0100,
    ROLE_DISPEL    = 0x0200,
    ROLE_MOBILITY  = 0x0400,
    ROLE_RESOURCE  = 0x0800,
    ROLE_POSTURE   = 0x1000,
    // P12: an ANSWER — the button that cancels an enemy setup (Fear
    // Ward, Berserker Rage, WotF, trinket-class decls). Perception turns
    // these into per-unit clocks; CC pricing forks on answer-up vs
    // answer-down (forcing spend vs landing spend).
    ROLE_ANSWER    = 0x2000
};

// The escape hatch for facts living in core spell SCRIPTS rather than DBC
// data. Pre-seeded with the four paid-for §7 findings only.
enum SemMask : uint32
{
    // Finding 132/132b: hostile self-anchored PBAoE — victims are scanned
    // per-unit on BOTH target slots, and the caster's OWN immunity (her
    // Fear Ward) must never veto the cast.
    SEM_PBAOE_BOTH_SLOTS = 0x01,

    // EMFH-class: usable under loss of control even where the DBC attr
    // does not say so (finding 135's ALLOW_WHILE_* gate, forced open).
    SEM_ALLOW_WHILE_STUNNED = 0x02,

    // Pain Suppression class: fires on PREDICTED time-to-die, never an
    // hp% panic line — consumed by the engine's selfSurvival term.
    SEM_TTD_TRIGGER = 0x04,

    // Offensive filler sharing the heal school (finding 134): a kick
    // caught mid-cast locks the heals too — interruptRisk prices it.
    SEM_HEAL_LOCKOUT_RISK = 0x08,

    // Proactive protective self-maintenance: a self-buff worth KEEPING UP
    // against a present threat as cheap insurance (disc PW:Shield on CD,
    // Renew rolling), not just cast reactively when dying. EvalAction credits
    // it (utility term) only while the buff is DOWN on self and a live foe
    // exists — up once, zero until consumed/expired, so it refreshes on CD
    // rather than every tick.
    SEM_MAINTAIN_PROTECTIVE = 0x10
};

// hand-authored: ONE line per ability in the class kit file.
struct AbilityDecl
{
    char const* name;       // log identity
    uint32 spellIdR1;       // rank-1 id; HighestKnownRank resolves the best known rank
    uint16 roles;           // RoleMask — intent, not physics
    uint32 semantics;       // SemMask overrides, default 0
};

enum class EffectKind : uint8
{
    Damage,
    Heal,
    Absorb,
    CC,
    Dispel,
    Interrupt,
    Posture,
    Resource,
    Movement,
    Buff
};

// Derived once per owner at book build — immutable, everything computed
// from SpellInfo + the spellbook. MAX_ENABLES: enabler edges are ONE-TO-
// MANY (Berserker Stance serves both Intercept and Pummel).
struct AbilitySpec
{
    static constexpr uint8 MAX_KINDS = 3;
    static constexpr uint8 MAX_ENABLES = 6;   // R15 nit: Stealth serves five (CS/Garrote/Ambush/Sap/Premed)

    AbilityDecl const* decl = nullptr;
    uint32 spellId = 0;                 // best known rank
    SpellInfo const* info = nullptr;

    EffectKind kinds[MAX_KINDS] = {};
    uint8 kindCount = 0;

    uint64 mechanicMask = 0;
    // Breaks on any damage (Blind/Sap/Gouge/Poly/Fear carry the core's
    // AURA_INTERRUPT_FLAG_TAKE_DAMAGE; stuns do not). The authoritative
    // "soft CC" signal — the mechanic field alone misses aura-only CC like
    // Blind (confuse aura, mechanic 0), which then read as a HARD lockdown and
    // got spent as freelance control on the kill target, breaking in 0.4s.
    bool breaksOnDamage = false;
    uint8 drGroup = 0;                  // DiminishingGroup
    SpellSchoolMask school = SPELL_SCHOOL_MASK_NORMAL;
    Powers powerType = POWER_MANA;
    uint32 powerCost = 0;
    float minRangeYd = 0.0f;            // raw DBC window; the reach mirror adjusts at check time
    float maxRangeYd = 0.0f;
    float aoeRadiusYd = 0.0f;
    bool selfAnchoredAoE = false;
    bool hostile = false;

    // Stance facts, mirrored from core CheckShapeshift (finding B1: DBC
    // Stances is "usable in these forms", NOT "requires a form" — priest
    // heals carry the Spirit-of-Redemption bit and are castable unshifted
    // via ALLOW_WHILE_NOT_SHAPESHIFTED; treating the mask as a hard
    // requirement silenced the entire priest book for a full match).
    uint32 requiredStanceMask = 0;      // SpellInfo::Stances
    uint32 stancesNotMask = 0;          // SpellInfo::StancesNot (heals in shadowform, etc.)
    bool allowUnshifted = false;        // SPELL_ATTR2_ALLOW_WHILE_NOT_SHAPESHIFTED
    bool allowWhileStunned = false;
    bool allowWhileFeared = false;
    bool allowWhileConfused = false;
    bool usableMoving = false;
    bool requiresOutOfCombat = false;
    // W3-slice: the target-side aura-state requirement (Execute's
    // HEALTHLESS_20). HEALTHLESS states are snapshot-readable from the
    // foe's bar; a standing IGNORE_AURASTATE proc (Sudden Death, Taste
    // for Blood) lifts the gate — HasIgnoreAuraState mirrors the core's
    // own HasAuraState lift.
    uint8 targetAuraState = 0;          // AuraStateType, 0 = none
    // W10-lite (run 14): on-next-swing rider (Heroic Strike) — pressing
    // arms the NEXT swing; re-pressing before it lands is worth zero.
    bool onNextSwing = false;
    // The cast delivers a DIRECT on-hit payload (school/weapon damage or a
    // direct heal), as opposed to a pure periodic/aura spell. Hemorrhage is
    // a weapon strike that merely CARRIES a debuff rider — refreshing it
    // early re-lands full damage + a combo point and the core never refuses
    // it, so the standing-own-aura refresh gate (which rightly protects a
    // pure DoT/HoT like SW:P/Rend/Renew/Garrote from being clipped) must NOT
    // apply. Set for the direct damage/heal effect types in DeriveEffect.
    bool directHit = false;
    // Run 15 (101 Overpower refusals riding the backoff): the combo-
    // point requirement — perfect-info readable (dodge grants points on
    // the victim), lifted by TfB-class IGNORE_AURASTATE procs.
    bool needsComboPoints = false;
    // P3: legal and DIFFERENT on friend vs foe (Penance heals the mate
    // or channels damage at the focus). Enumerates on both lanes;
    // Project resolves per target polarity. hostile stays false so the
    // friendly machinery treats it normally.
    bool dualPolarity = false;
    // Run 14 (Shackle Undead x10 vs warriors): the DBC target-creature-
    // type restriction. Arena foes are players (humanoid) until pet
    // lanes exist.
    uint32 targetCreatureTypeMask = 0;
    // R3.1 (rogue run-21: Backstab/Gouge oracle-refused at backoff
    // cadence): the core's positional AttributesCu, live-arc-checked in
    // T2 — the target's facing is on the unit, free to read.
    bool reqBehindTarget = false;       // Backstab/Ambush/Garrote
    bool reqTargetFacing = false;       // Gouge
    // W5 — the buff/debuff value family (was EffectKind::Buff = zero term).
    // Derived once at book build from the aura effects; EvalAction prices
    // them in the shared seconds currency via the `utility` term.
    float healReductionPct = 0.0f;      // MOD_HEALING_PCT debuff (MS wound, Aimed) — job #1 of the MS bot
    float snarePct = 0.0f;              // MOD_DECREASE_SPEED (Hamstring, Wing Clip, Concussive)
    bool disarms = false;               // MOD_DISARM — the victim's weapon DPS removed
    bool selfBuff = false;              // a beneficial self-buff to camp OOC (Fortitude, aspects, shouts)
    // R13: combo points a builder awards on its target (ADD_COMBO_POINTS).
    // The finisher gate (needsComboPoints) reads the MARCHED pool so a
    // [builder>finisher] line is plannable; Project scales the finisher.
    uint8 grantsComboPoints = 0;
    uint32 baseCastMs = 0;              // unhastened; QueryClocks recomputes live
    uint32 gcdMs = 0;                   // StartRecoveryTime
    uint32 grantsStanceMask = 0;        // posture: stance bits this cast turns on
    Powers generatesPower = MAX_POWERS; // resource: power type this cast generates
    int32 generatesAmount = 0;

    // Enabler edges (computed, one-to-many): indices into the book of
    // specs THIS spec serves — a stance granting their required form, or
    // a generator feeding their unmet power cost.
    uint8 enables[MAX_ENABLES] = {};
    uint8 enableCount = 0;

    [[nodiscard]] bool HasKind(EffectKind kind) const
    {
        for (uint8 i = 0; i < kindCount; ++i)
            if (kinds[i] == kind)
                return true;
        return false;
    }

    [[nodiscard]] bool HasRole(uint16 role) const { return decl && (decl->roles & role); }
    [[nodiscard]] bool HasSem(uint32 sem) const { return decl && (decl->semantics & sem); }
};

// QueryClocks — pure arithmetic, no allocation, safe every tick.
struct Clocks
{
    static constexpr uint32 NEVER_MS = 3600000;     // resource/CD sentinel: not within any horizon

    uint32 readyInMs = 0;           // max(cooldown, gcd, resourceEta) — 0 = now
    uint32 castMs = 0;
    uint32 travelMs = 0;
    uint32 landsInMs = 0;           // readyIn + cast + travel
    uint32 busyMs = 0;              // GCD-slot occupancy: the "I only have time for ?" number
    uint32 effectDurationMs = 0;    // DR-adjusted PREDICTED duration at the read level
    uint8 drLevelNow = 0;
    uint32 drResetInMs = 0;         // 15s rule (upper bound; exact hit time is core-private)
};

// Project — computed consequences through the REAL pipelines (damage /
// heal bonuses, armor, DR). veto != nullptr means the lane is dead for
// this target right now ("immune", "dr:dead").
struct Projection
{
    float dmgLo = 0.0f;
    float dmgHi = 0.0f;
    float critChance = 0.0f;
    // P(land) for a melee special — 1 minus miss+dodge+parry+mechanic-resist,
    // mirrored from the core's MeleeSpellHitResult (front/behind, can't-avoid-
    // while-casting/stunned). 1.0 for always-hit / non-melee spells. The
    // ENGINE scales killProgress and CC value by it so a finisher accounts for
    // its whiff risk (a 5-CP Kidney that dodges is a wasted ~20s cooldown).
    float landProb = 1.0f;
    float healLo = 0.0f;
    float healHi = 0.0f;
    float absorb = 0.0f;
    uint32 ccAppliedMs = 0;
    uint8 drLevelAfter = 0;
    uint32 auraGrantedMs = 0;
    // P4: fraction of the victim's MAX mana this cast burns/drains —
    // the mana war's currency (a burned healer-fraction = denied heals).
    float powerBurnedFrac = 0.0f;
    // P3: the caster-side half of a two-unit heal (Binding Heal) —
    // derived from HEAL effects that also implicit-target the caster.
    float selfHealLo = 0.0f;
    float selfHealHi = 0.0f;
    SpellSchoolMask lockoutExposure = SPELL_SCHOOL_MASK_NONE;   // model reports exposure; ENGINE prices it
    uint32 lockoutWindowMs = 0;
    Position selfPosAfter;
    float distanceClosedYd = 0.0f;
    int32 resourceDelta = 0;
    char const* veto = nullptr;
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSABILITY_H
