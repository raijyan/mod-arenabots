/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Mage kit — the frost gladiator flagship pass from
 * docs/class-guides/wotlk-frost-mage-gladiator-guide.md (20/0/51),
 * authored 2026-07-18 with a full inventory audit
 * (docs/kit-audit-instruction.md). One decl line per ability; the hand
 * conditions are POLICY over the derived model queries (gate 5.2) — the
 * physics (cooldown, resource, the reach-mirrored range window, LoS, DR,
 * usable-while-stunned) stays derived. Same authoring contract as the
 * warrior/rogue/priest/hunter kits.
 *
 * The mage is a control-and-shatter platform, not a rotation: it banks
 * FoF/Deep/roots and spends the bank inside a provable window (guide §4).
 * That doctrine leans HARD on machinery the engine does not have yet, and
 * this kit is written honestly against those holes — every gap is in
 * docs/mage-kit-engine-gaps.md with an M/shared-number and, where the kit
 * still has to gate on it, a hand condition that references the finding.
 *
 * The FIVE structural holes this kit is written around (see gaps doc):
 *  - M1 — no caster range-band kite. The band-hold in the movement layer
 *    is gated on IsRangedAutoFighter (hunter gun only); a frost mage
 *    falls into melee-chase or pillar-hide. The whole §7 state machine
 *    (hold B3=25-36yd, strafe, kite-on-contact) is unexpressible. THE
 *    headline — a mage that cannot kite is not a mage.
 *  - shared ground-target (R10/H11): Blizzard and the pet Freeze CIRCLE
 *    have no dest-target order path. Blizzard sits dark; pet Freeze can't
 *    be reached at all (pet lane, H3).
 *  - M2 — the shatter co-timing (ghost charge, guide §6.2): firing Ice
 *    Lance in the same tick a Frostbolt releases has no queued-instant
 *    primitive. The planner sequences across GCD slots only.
 *  - M3 — Cold Snap resets frost cooldowns; the enabler/clock model has
 *    no cooldown-reset edge, so Snap derives value-less and never fires
 *    on the engine path.
 *  - shared item lane (N3): trinkets / mana gem are items, undeclarable.
 *
 * Doctrine encoded from the guide (what the hand walk CAN express):
 *  - §10 defense ladder: geometry → Ice Barrier (maintained) → roots →
 *    Blink (stun/root break) → wards/Mana Shield → Ice Block → Cold Snap
 *    → trinket. Table order is the ladder; each reflex guards to its
 *    trigger so they no-op when calm.
 *  - §9 interrupts: Counterspell fires on a REAL cast at the last react
 *    window (the juke game is deleted by perfect info); Poly baits kicks
 *    with the arcane school (§9.4 — the bait economy is P8/P11).
 *  - §8 offense: Frostbolt is the bank (chill → FoF/Brain Freeze income);
 *    Deep Freeze is uncastable off a Frozen target (PHYSICS, §1.1) —
 *    gated on the frozen-mechanic read + the FoF proc; Ice Lance/FFB are
 *    the shatter finishers.
 *  - §1 breakable-CC: never land damage on a Polymorphed/Sapped/Feared
 *    target (it breaks) — MageFireGuard. UNLIKE the rogue's guard, ROOT
 *    and FREEZE are NOT held: a rooted/frozen target is exactly the
 *    shatter kill, and holding fire on it would embargo our own window
 *    (R14, mage flavour).
 *  - §5.4 armor family: Ice Armor default vs melee (first decl = the
 *    self-selected camp); Mage Armor is a comp swap the team brain makes
 *    at gates, so it reads "armored" behind Ice Armor here.
 */

#include "ArenaBotsKit.h"

#include "ArenaBotsAbilityBook.h"
#include "ArenaBotsScoreUnits.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "SharedDefines.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Unit.h"

#include <cstring>

namespace Arenabots
{

namespace
{
    // ---- damage / chill core (§5.1-§5.6) ----
    constexpr uint32 SPELL_FROSTBOLT_R1 = 116;
    constexpr uint32 SPELL_ICE_LANCE_R1 = 30455;
    constexpr uint32 SPELL_FROSTFIRE_BOLT_R1 = 44614;
    constexpr uint32 SPELL_FIRE_BLAST_R1 = 2136;
    constexpr uint32 SPELL_CONE_OF_COLD_R1 = 120;
    constexpr uint32 SPELL_BLIZZARD_R1 = 10;            // ground-target: sits dark (R10/H11)
    constexpr uint32 SPELL_FROST_NOVA_R1 = 122;

    // ---- control / interrupts (§5.9-§5.13) ----
    constexpr uint32 SPELL_COUNTERSPELL = 2139;
    constexpr uint32 SPELL_POLYMORPH_R1 = 118;
    constexpr uint32 SPELL_DEEP_FREEZE = 44572;
    constexpr uint32 SPELL_SPELLSTEAL = 30449;
    constexpr uint32 SPELL_REMOVE_CURSE = 475;

    // ---- mobility / windows (§5.11, §5.19-§5.22) ----
    constexpr uint32 SPELL_BLINK = 1953;
    constexpr uint32 SPELL_ICY_VEINS = 12472;
    constexpr uint32 SPELL_COLD_SNAP = 11958;           // cooldown-reset: unpriced (M3)
    constexpr uint32 SPELL_MIRROR_IMAGE = 55342;
    constexpr uint32 SPELL_INVISIBILITY = 66;
    constexpr uint32 SPELL_EVOCATION = 12051;
    constexpr uint32 SPELL_WATER_ELEMENTAL = 31687;     // summon works; Freeze command blocked (H3)

    // ---- defensive absorbs / immunity (§5.14-§5.17) ----
    constexpr uint32 SPELL_ICE_BARRIER_R1 = 11426;
    constexpr uint32 SPELL_FIRE_WARD_R1 = 543;
    constexpr uint32 SPELL_FROST_WARD_R1 = 6143;
    constexpr uint32 SPELL_MANA_SHIELD_R1 = 1463;
    constexpr uint32 SPELL_ICE_BLOCK = 45438;

    // ---- upkeep self-buffs (§2.6, §5.4) ----
    constexpr uint32 SPELL_ICE_ARMOR_R1 = 7302;         // default vs melee (first camp)
    constexpr uint32 SPELL_MAGE_ARMOR_R1 = 6117;        // comp swap vs casters
    constexpr uint32 SPELL_MOLTEN_ARMOR_R1 = 30482;
    constexpr uint32 SPELL_FROST_ARMOR_R1 = 168;
    constexpr uint32 SPELL_ARCANE_INTELLECT_R1 = 1459;

    // §2.1: Human is the gladiator standard — EMFH is the trinket slot.
    constexpr uint32 SPELL_EMFH = 59752;

    // Proc auras — READ as gate inputs, never cast (guide §6.2/§6.3).
    constexpr uint32 AURA_FINGERS_OF_FROST = 44544;     // "target counts as frozen" (2 charges)
    constexpr uint32 AURA_BRAIN_FREEZE = 57761;         // next FFB instant + free ("Fireball!")

    // §1.1 PHYSICS: Deep Freeze / Shatter need a Frozen target — a root or
    // freeze mechanic on the victim, OR a banked Fingers of Frost charge.
    constexpr uint64 FROZEN_MECHANICS = (1ull << MECHANIC_ROOT) | (1ull << MECHANIC_FREEZE);

    // §1 breakable-CC damage embargo (R14, MAGE flavour). Deliberately
    // EXCLUDES root/freeze/stun: a rooted/frozen/deep-stunned target is
    // the shatter kill, not a hold. Only the damage-breaks-it families
    // (our Poly, a partner's Sap/Gouge/Blind, a Fear) hold fire.
    constexpr uint64 MAGE_BREAKABLE_CC = (1ull << MECHANIC_POLYMORPH) | (1ull << MECHANIC_DISORIENTED)
        | (1ull << MECHANIC_SLEEP) | (1ull << MECHANIC_SAPPED) | (1ull << MECHANIC_KNOCKOUT)
        | (1ull << MECHANIC_FEAR) | (1ull << MECHANIC_BANISH) | (1ull << MECHANIC_SHACKLE)
        | (1ull << MECHANIC_HORROR) | (1ull << MECHANIC_TURN);

    // The steal-on-sight list (guide §5.12) — Spellsteal has no engine
    // value term (P5), so the legacy walk curates targets by buff id
    // rather than "any positive magic aura" (which over-fires the mana).
    // Power Infusion, Bloodlust/Heroism, Hand of Freedom, Hand of
    // Protection, Innervate, PW:Shield, enemy mage Ice Barrier, Icy Veins.
    constexpr uint32 STEAL_LIST[] = {
        10060,                          // Power Infusion
        2825, 32182,                    // Bloodlust / Heroism
        1044,                           // Hand of Freedom
        1022, 5599, 10278,              // Hand of Protection ranks
        29166,                          // Innervate
        17,                             // Power Word: Shield (r1 head; family)
        11426, 12472                    // Ice Barrier / Icy Veins (mirror steals)
    };

    // Policy numbers (guide-sourced, none physics).
    constexpr float NOVA_RADIUS_YD = 12.0f;             // §1.6 Frost Nova ~12y (pre-Arctic-Reach base)
    constexpr float CONE_RADIUS_YD = 12.0f;             // §1.6 Cone of Cold ~12y
    constexpr float CAST_HOME_YD = 36.0f;               // §7 B3 home band ceiling (Frostbolt/Poly/CS)
    constexpr float EVOCATION_MANA_FRAC = 0.30f;        // §10.3 refill trigger
    constexpr float EVOCATION_SAFE_YD = 20.0f;          // §5.21 channel needs cover — no melee this close
    constexpr float ICEBLOCK_TTD_SEC = 4.0f;            // §10.2 block when the next 2 GCDs are lethal
    constexpr float MANASHIELD_TTD_SEC = 3.0f;          // §5.16 the last wall only
    constexpr float MIRROR_TTD_SEC = 8.0f;              // §5.20 defensive scramble under a real clock
    constexpr float ICELANCE_LAST_REACT_MS = 700.0f;    // §9.1 CS last-react window (juke deleted)
    constexpr uint64 SNARE_MECHANICS = (1ull << MECHANIC_SNARE) | (1ull << MECHANIC_ROOT)
        | (1ull << MECHANIC_FREEZE);

    // ---- target selectors + track helpers ----

    ObjectGuid FocusGuid(KitContext const& ctx)
    {
        if (!ctx.directive || !ctx.view->truth)
            return ObjectGuid::Empty;
        UnitTrack const* track = ctx.view->truth->Track(ctx.directive->focus);
        return track && track->alive && track->team != ctx.team ? track->guid : ObjectGuid::Empty;
    }

    ObjectGuid FocusTarget(KitContext const& ctx)
    {
        return FocusGuid(ctx);
    }

    ObjectGuid SelfTarget(KitContext const& ctx)
    {
        return ctx.self->GetGUID();
    }

    UnitTrack const* FocusTrack(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        return focus && ctx.view->truth ? ctx.view->truth->Track(focus) : nullptr;
    }

    UnitTrack const* SelfTrack(KitContext const& ctx)
    {
        return ctx.view->truth ? ctx.view->truth->Track(ctx.self->GetGUID()) : nullptr;
    }

    // §11/§13.2: sheep the HEALER (or the off-target), not the kill focus.
    // The team brain publishes ccAssignment; absent it, the nearest live
    // non-focus enemy. NB the engine path enumerates hostiles focus-only
    // (W9) — this whole second-hostile lane is legacy-walk only.
    ObjectGuid CcTargetGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        if (ctx.directive)
            if (UnitTrack const* track = truth->Track(ctx.directive->ccAssignment))
                if (track->alive && track->team != ctx.team)
                    return track->guid;

        ObjectGuid const focus = FocusGuid(ctx);
        ObjectGuid best;
        float bestDist = 1e9f;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || enemy.guid == focus)
                continue;
            float const dist = ctx.self->GetExactDist2d(&enemy.pos);
            if (dist < bestDist)
            {
                bestDist = dist;
                best = enemy.guid;
            }
        }
        return best;
    }

    ObjectGuid CcTarget(KitContext const& ctx)
    {
        return CcTargetGuid(ctx);
    }

    // §9.1: the enemy actually casting, inside the last-react window. With
    // perfect cast-bar info (track.castRemainMs) the fake-cast game is
    // gone — CS only ever lands on a real cast at the tick it commits.
    ObjectGuid CastingEnemyGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
            if (enemy.alive && enemy.castingNow && float(enemy.castRemainMs) <= ICELANCE_LAST_REACT_MS)
                return enemy.guid;
        return ObjectGuid::Empty;
    }

    ObjectGuid CastingEnemyTarget(KitContext const& ctx)
    {
        return CastingEnemyGuid(ctx);
    }

    uint32 FoesWithin(KitContext const& ctx, float radiusYd)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return 0;
        uint32 n = 0;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
            if (enemy.alive && ctx.self->GetExactDist2d(&enemy.pos) <= radiusYd
                && truth->RayLoS(ctx.self->GetPosition(), enemy.pos))
                ++n;
        return n;
    }

    // Gate 5.4: hard casts / channels price against movement's exported
    // stay-window (same contract as the warrior/priest hard casts).
    char const* CastFitsWindow(KitContext const& ctx)
    {
        if (!ctx.budget || !ctx.spec)
            return nullptr;
        float const castSec = float(ctx.spec->info->CalcCastTime(ctx.self)) / 1000.0f;
        if (castSec <= 0.0f)
            return nullptr;
        return ctx.budget->stayWindowSec >= castSec + CAST_SAFETY_MARGIN_SEC ? nullptr : "no-window";
    }

    // §1 breakable-CC embargo (R14, mage flavour): hold damage on a target
    // under CC that breaks on damage, or the team's planned-CC victim.
    // Root/freeze/stun are NOT here — those ARE the shatter kill.
    char const* MageFireGuard(KitContext const& ctx, ObjectGuid focus)
    {
        if (ctx.directive && ctx.directive->ccAssignment == focus && focus != ctx.directive->focus)
            return "cc-planned";
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (target && target->HasAuraWithMechanic(MAGE_BREAKABLE_CC))
            return "cc-breakable";
        return nullptr;
    }

    // §1.1 PHYSICS: the target "counts as Frozen" — a root/freeze aura, or
    // a banked Fingers of Frost charge on us. Deep Freeze is uncastable
    // otherwise; the shatter finishers snapshot on it.
    bool FrozenOrFoF(KitContext const& ctx, Unit* target)
    {
        if (ctx.self->HasAura(AURA_FINGERS_OF_FROST))
            return true;
        return target && target->HasAuraWithMechanic(FROZEN_MECHANICS);
    }

    // The four-armor family is mutually exclusive; a mage always carries
    // exactly one. "Already armored" = any of them up, so Ice Armor (the
    // first/default decl) self-selects and the others read "armored".
    bool HasAnyArmor(KitContext const& ctx)
    {
        for (uint32 r1 : { SPELL_ICE_ARMOR_R1, SPELL_MAGE_ARMOR_R1, SPELL_MOLTEN_ARMOR_R1, SPELL_FROST_ARMOR_R1 })
        {
            uint32 const rank = HighestKnownRank(ctx.self, r1);
            if (rank && ctx.self->HasAura(rank))
                return true;
        }
        return false;
    }

    // ---- offense (§8) ----

    // §5.1: the default action and the chill/proc bank. Held off a target
    // under breakable CC (would pop our own sheep). Hard cast, so it
    // prices against the stay-window.
    char const* FrostboltUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = MageFireGuard(ctx, focus))
            return reason;
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        return CastFitsWindow(ctx);
    }

    // §5.2: instant shatter finisher — a wand-with-a-GCD off-frozen, but
    // always a legal instant. The shatter/ghost-charge VALUE is the
    // engine's (M2, unpriced co-timing); the kit just refuses to break
    // our own CC with it.
    char const* IceLanceUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = MageFireGuard(ctx, focus))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §5.3/§6.3: hard-cast FFB is a worse Frostbolt — only fire it as the
    // Brain Freeze instant (self proc, read by hand; the engine has no
    // proc-consumption model, W3/H8 family).
    char const* FrostfireBoltUsable(KitContext const& ctx)
    {
        if (!ctx.self->HasAura(AURA_BRAIN_FREEZE))
            return "no-proc";
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = MageFireGuard(ctx, focus))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §5.4: instant fire-school filler / execute — the designated payload
    // under a frost lockout. Table order below Frostbolt/Ice Lance makes
    // it the filler it is.
    char const* FireBlastUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = MageFireGuard(ctx, focus))
            return reason;
        return ModelUsable(ctx, focus);
    }

    // §5.5: point-blank chill + damage when melee is on us anyway. Self-
    // anchored cone — gate on foes in the cone radius (T1 + count).
    char const* ConeOfColdUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        return FoesWithin(ctx, CONE_RADIUS_YD) > 0 ? nullptr : "victims:0";
    }

    // §5.7: the shatter primer and the peel button — roots everything in
    // radius (every rooted enemy becomes a Frozen shatter target). Self-
    // anchored PBAoE root.
    char const* FrostNovaUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        return FoesWithin(ctx, NOVA_RADIUS_YD) > 0 ? nullptr : "victims:0";
    }

    // §5.6: ground-targeted channel — BLOCKED. The order model has no
    // dest-target field (shared R10/H11); the entry sits dark so the
    // ability is visible in the book, never fired. When ground-target
    // lands, the fishing/denial doctrine (stealth sweep, choke Frostbite
    // fishing, corridor denial) becomes plannable.
    char const* BlizzardUsable(KitContext const& /*ctx*/)
    {
        return "no-ground-target";
    }

    // ---- control / interrupts (§9) ----

    // §9.1: fire on a REAL cast at the last-react window. The target
    // selector already resolved the casting enemy; here we only re-affirm
    // physics against it. CS is castable while moving and needs no facing
    // — it costs nothing positionally, the 24s hole is the only price.
    char const* CounterspellUsable(KitContext const& ctx)
    {
        ObjectGuid const caster = CastingEnemyGuid(ctx);
        if (!caster)
            return "no-cast";
        return ModelUsable(ctx, caster);
    }

    // §5.10/§11: the workhorse CC — sheep the healer/off-target, never the
    // focus (poly heals its target). Refuse a target already CC'd (don't
    // clip a live control lane). Poly's humanoid/beast restriction is
    // DBC target-type, derived in CheckT2. Second-hostile-lane = W9.
    char const* PolymorphUsable(KitContext const& ctx)
    {
        ObjectGuid const target = CcTargetGuid(ctx);
        if (!target)
            return "no-cc-target";
        if (char const* reason = ModelUsable(ctx, target))
            return reason;
        if (UnitTrack const* track = ctx.view->truth ? ctx.view->truth->Track(target) : nullptr)
            if (track->ccd)
                return "already-ccd";
        return CastFitsWindow(ctx);
    }

    // §8.2/§1.1: the 5s stun that opens the shatter window — uncastable
    // (PHYSICS) unless the focus is Frozen or we hold a FoF charge. The
    // frozen read is a hand condition (M-shared: the engine has no
    // mechanic-class frozen gate, only single-id TargetAuraSpell).
    char const* DeepFreezeUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = FocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!FrozenOrFoF(ctx, target))
            return "not-frozen";
        return nullptr;
    }

    // §5.12: steal a buff off the on-sight list. Offensive dispel has no
    // engine value term and Spellsteal has no effect mapping at all (P5)
    // — so the legacy walk curates by the STEAL_LIST and the engine path
    // never fires it. Targets whoever carries the buff.
    ObjectGuid SpellstealTargetGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive)
                continue;
            Unit* unit = ObjectAccessor::GetUnit(*ctx.self, enemy.guid);
            if (!unit)
                continue;
            for (uint32 buff : STEAL_LIST)
                if (unit->HasAura(buff))
                    return enemy.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* SpellstealUsable(KitContext const& ctx)
    {
        ObjectGuid const target = SpellstealTargetGuid(ctx);
        if (!target)
            return "nothing-to-steal";
        return ModelUsable(ctx, target);
    }

    ObjectGuid SpellstealTarget(KitContext const& ctx)
    {
        return SpellstealTargetGuid(ctx);
    }

    // §5.13: decurse the mage or a partner. Dispel has no value term and
    // no dispellable-aura surface on the engine path (P5) — the hand walk
    // scans applied auras for a CURSE by Dispel type. Prefer self, then
    // the worst-off ally in range.
    ObjectGuid DecurseTargetGuid(KitContext const& ctx)
    {
        auto hasCurse = [](Unit* unit) -> bool
        {
            if (!unit)
                return false;
            for (auto const& pair : unit->GetAppliedAuras())
                if (Aura const* aura = pair.second->GetBase())
                    if (aura->GetSpellInfo()->Dispel == DISPEL_CURSE)
                        return true;
            return false;
        };

        if (hasCurse(ctx.self))
            return ctx.self->GetGUID();

        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive || ally.guid == ctx.self->GetGUID())
                continue;
            if (ctx.self->GetExactDist2d(&ally.pos) > CAST_HOME_YD)
                continue;
            if (hasCurse(ObjectAccessor::GetUnit(*ctx.self, ally.guid)))
                return ally.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* RemoveCurseUsable(KitContext const& ctx)
    {
        ObjectGuid const target = DecurseTargetGuid(ctx);
        if (!target)
            return "no-curse";
        return ModelUsable(ctx, target);
    }

    ObjectGuid RemoveCurseTarget(KitContext const& ctx)
    {
        return DecurseTargetGuid(ctx);
    }

    // ---- defense (§10 layer stack, cheap → expensive) ----

    // §5.14: the maintained absorb — recast when no barrier stands. The
    // absorb-remaining refresh (recast at <40%) needs an absorb read the
    // model does not surface; "have a barrier at all" is the honest gate.
    char const* IceBarrierUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (ctx.self->HasAura(ctx.spellId))
            return "active";
        return nullptr;
    }

    // §5.11: the stun/root break and geometry tool. Defensive trigger: we
    // are rooted or stunned with a threat present. Usable-while-stunned
    // is derived (Blink breaks stuns). Offensive gap-close is a team-brain
    // read left to the engine.
    char const* BlinkUsable(KitContext const& ctx)
    {
        bool const trapped = ctx.self->HasUnitState(UNIT_STATE_ROOT)
            || ctx.self->HasUnitState(UNIT_STATE_STUNNED);
        if (!trapped)
            return "not-trapped";
        if (FoesWithin(ctx, NOVA_RADIUS_YD) == 0)
            return "no-threat";
        return ModelT1(ctx);
    }

    // §5.15: the discount school-matched absorbs. Pre-cast vs the matching
    // school; the hand gate only refuses a recast while one stands. Low in
    // the ladder (below Ice Barrier). Share a 30s category CD (ModelT1).
    char const* WardUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (ctx.self->HasAura(ctx.spellId))
            return "active";
        return ctx.self->IsInCombat() ? nullptr : "not-in-combat";
    }

    // §5.16: a liability that turns HP damage into mana damage — sanctioned
    // only as the last wall (TTD < 3s, no barrier standing).
    char const* ManaShieldUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (ctx.self->HasAura(HighestKnownRank(ctx.self, SPELL_ICE_BARRIER_R1)))
            return "barrier-up";
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > MANASHIELD_TTD_SEC)
            return "not-dying";
        return nullptr;
    }

    // §10.2/§5.17: 10s full immunity + cleanse. Fire when the next couple
    // of GCDs are lethal; usable-while-stunned is native (ATTR5). The
    // Hypothermia 30s re-block lock is a real per-spell cooldown, so
    // ModelT1 already refuses a re-block (PHYSICS §1.5). The cancel-block
    // rule (§10.2) is an abort the team brain owns, not a cast gate.
    char const* IceBlockUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > ICEBLOCK_TTD_SEC)
            return "not-dying";
        return nullptr;
    }

    // §2.1/§10.5: EMFH is the trinket slot — break CC only when the death
    // clock says the chain is lethal (mirrors warrior/priest EMFH).
    char const* EmfhUsable(KitContext const& ctx)
    {
        if (!ctx.self->HasUnitState(UNIT_STATE_LOST_CONTROL))
            return "not-ccd";
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > ICEBLOCK_TTD_SEC)
            return "not-dying";
        return ModelT1(ctx);
    }

    // §5.18/§10.4: resets ALL frost cooldowns (Block, Barrier, Icy Veins,
    // pet, Nova, Deep). The engine has NO cooldown-reset model (M3), so on
    // the engine path this derives value-less and never fires; the legacy
    // walk fires it only when a frost major it re-arms is actually on
    // cooldown AND we could use it now (Block down while dying, or Deep on
    // CD with the focus frozen). Kept conservative — the audit line is a
    // death with Snap unspent while Block sat on CD (§10.4).
    char const* ColdSnapUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        // Only worth it if a frost major it resets is on cooldown.
        bool const blockDown = ctx.self->HasSpellCooldown(SPELL_ICE_BLOCK);
        bool const deepDown = ctx.self->HasSpellCooldown(SPELL_DEEP_FREEZE);
        if (!blockDown && !deepDown)
            return "nothing-to-reset";
        UnitTrack const* self = SelfTrack(ctx);
        bool const dying = self && self->ttdSec <= ICEBLOCK_TTD_SEC;
        if (blockDown && dying)
            return nullptr;             // double-Block: reset a dead Block while lethal
        if (deepDown)
        {
            UnitTrack const* focus = FocusTrack(ctx);
            Unit* target = focus ? ObjectAccessor::GetUnit(*ctx.self, focus->guid) : nullptr;
            if (target && FrozenOrFoF(ctx, target))
                return nullptr;         // Deep II inside a live shatter window
        }
        return "hold";
    }

    // ---- windows / cooldowns (§5.19-§5.22, §8.3) ----

    // §5.19: the burst-window primer — haste + pushback immunity. It has
    // NO in-combat value term (self-buff prices zero in combat, W5), so
    // the engine will not press it; the legacy walk fires it when a real
    // pressure window is open (focus in the home band, alive, in combat).
    char const* IcyVeinsUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (!ctx.self->IsInCombat())
            return "not-in-combat";
        UnitTrack const* focus = FocusTrack(ctx);
        if (!focus || ctx.self->GetExactDist2d(&focus->pos) > CAST_HOME_YD)
            return "no-window";
        return nullptr;
    }

    // §5.20: defensive scramble / burst filler under a real death clock.
    char const* MirrorImageUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > MIRROR_TTD_SEC)
            return "not-pressured";
        return nullptr;
    }

    // §5.22: niche — fade a cast mid-flight / force a re-target. The fade
    // window eats damage, so the honest trigger is being focused with a
    // real clock and no cheaper layer left. Kept low in the ladder.
    char const* InvisibilityUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > MIRROR_TTD_SEC)
            return "not-pressured";
        return nullptr;
    }

    // §5.21: mana + self-heal channel — needs cover. Fire when low on mana
    // and no melee is inside the channel-break radius. Channel prices
    // against the stay-window.
    char const* EvocationUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->powerPct > EVOCATION_MANA_FRAC)
            return "mana-ok";
        if (FoesWithin(ctx, EVOCATION_SAFE_YD) > 0)
            return "no-cover";
        return CastFitsWindow(ctx);
    }

    // §5.8: the second cast bar and the Freeze button. The SUMMON is a
    // normal mage cast (works); the pet's Freeze COMMAND has no lane (H3
    // pet lane + R10 ground-target). Summon on first contact — the 180s
    // cooldown (ModelT1) is the "one at a time" gate, and it is exactly
    // what Cold Snap clears for the §10.4 double-pet play, so no separate
    // have-pet guard (that would refuse the sanctioned second summon).
    char const* WaterElementalUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        return ctx.self->IsInCombat() ? nullptr : "not-in-combat";
    }

    // ---- upkeep self-buffs (§2.6) ----

    // §5.4: Ice Armor is the default camp — fire when unarmored. Decl'd
    // FIRST so it self-selects; Mage Armor (the caster-comp swap) reads
    // "armored" behind it (the swap is a gates/team-brain call).
    char const* IceArmorUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        return HasAnyArmor(ctx) ? "armored" : nullptr;
    }

    char const* MageArmorUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        return HasAnyArmor(ctx) ? "armored" : nullptr;
    }

    // §2.6: the pre-match int buff — camp it OOC, don't refresh mid-fight.
    char const* ArcaneIntellectUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (ctx.self->HasAura(ctx.spellId))
            return "active";
        return nullptr;
    }

    // Priority = table order (legacy walk top-down; the engine reads it
    // only as a tie-break prior). Emergency reflexes first (each guards to
    // its trigger), then the §10 defensive ladder, then interrupts/CC,
    // then the §8 damage/bank list, then windows and OOC upkeep.
    KitEntry const MAGE[] =
    {
        { "EveryManForHimself", SPELL_EMFH,             &EmfhUsable,            &SelfTarget,          KIT_ALLOW_WHILE_STUNNED },
        { "IceBlock",           SPELL_ICE_BLOCK,        &IceBlockUsable,        &SelfTarget,          KIT_ALLOW_WHILE_STUNNED },
        { "IceBarrier",         SPELL_ICE_BARRIER_R1,   &IceBarrierUsable,      &SelfTarget,          0 },
        { "Blink",              SPELL_BLINK,            &BlinkUsable,           &SelfTarget,          KIT_ALLOW_WHILE_STUNNED },
        { "ColdSnap",           SPELL_COLD_SNAP,        &ColdSnapUsable,        &SelfTarget,          0 },
        { "ManaShield",         SPELL_MANA_SHIELD_R1,   &ManaShieldUsable,      &SelfTarget,          0 },
        { "FrostWard",          SPELL_FROST_WARD_R1,    &WardUsable,            &SelfTarget,          0 },
        { "FireWard",           SPELL_FIRE_WARD_R1,     &WardUsable,            &SelfTarget,          0 },
        { "Counterspell",       SPELL_COUNTERSPELL,     &CounterspellUsable,    &CastingEnemyTarget,  0 },
        { "FrostNova",          SPELL_FROST_NOVA_R1,    &FrostNovaUsable,       &SelfTarget,          KIT_PBAOE_SCAN_BOTH_SLOTS },
        { "DeepFreeze",         SPELL_DEEP_FREEZE,      &DeepFreezeUsable,      &FocusTarget,         0 },
        { "Polymorph",          SPELL_POLYMORPH_R1,     &PolymorphUsable,       &CcTarget,            0 },
        { "ConeOfCold",         SPELL_CONE_OF_COLD_R1,  &ConeOfColdUsable,      &SelfTarget,          KIT_PBAOE_SCAN_BOTH_SLOTS },
        { "Spellsteal",         SPELL_SPELLSTEAL,       &SpellstealUsable,      &SpellstealTarget,    0 },
        { "RemoveCurse",        SPELL_REMOVE_CURSE,     &RemoveCurseUsable,     &RemoveCurseTarget,   0 },
        { "IcyVeins",           SPELL_ICY_VEINS,        &IcyVeinsUsable,        &SelfTarget,          0 },
        { "FrostfireBolt",      SPELL_FROSTFIRE_BOLT_R1, &FrostfireBoltUsable,  &FocusTarget,         0 },
        { "Frostbolt",          SPELL_FROSTBOLT_R1,     &FrostboltUsable,       &FocusTarget,         0 },
        { "IceLance",           SPELL_ICE_LANCE_R1,     &IceLanceUsable,        &FocusTarget,         0 },
        { "FireBlast",          SPELL_FIRE_BLAST_R1,    &FireBlastUsable,       &FocusTarget,         0 },
        { "Blizzard",           SPELL_BLIZZARD_R1,      &BlizzardUsable,        &FocusTarget,         0 },
        { "MirrorImage",        SPELL_MIRROR_IMAGE,     &MirrorImageUsable,     &SelfTarget,          0 },
        { "Invisibility",       SPELL_INVISIBILITY,     &InvisibilityUsable,    &SelfTarget,          0 },
        { "Evocation",          SPELL_EVOCATION,        &EvocationUsable,       &SelfTarget,          0 },
        { "WaterElemental",     SPELL_WATER_ELEMENTAL,  &WaterElementalUsable,  &SelfTarget,          0 },
        { "IceArmor",           SPELL_ICE_ARMOR_R1,     &IceArmorUsable,        &SelfTarget,          0 },
        { "MageArmor",          SPELL_MAGE_ARMOR_R1,    &MageArmorUsable,       &SelfTarget,          0 },
        { "ArcaneIntellect",    SPELL_ARCANE_INTELLECT_R1, &ArcaneIntellectUsable, &SelfTarget,       0 },
    };

    // GATE 5 model layer — one line per ability. Order is book/enabler-
    // edge order; the mage has NO shapeshift postures (armors derive as
    // selfBuff, not Posture — no decl-order-camp semantics here). ROLE_
    // ANSWER (P12) is tagged on the CC/immunity breakers so ENEMY
    // perception builds answer clocks from this same table: Ice Block
    // (immunity + cleanse), Blink (stun/root break), EMFH (universal
    // break), Cold Snap (re-arms Block).
    AbilityDecl const MAGE_DECLS[] =
    { // name                  rank-1                    roles                                        semantics
        // ---- the control/shatter core ----
        { "Frostbolt",          SPELL_FROSTBOLT_R1,      ROLE_SUSTAIN | ROLE_SETUP,                   0 },
        { "IceLance",           SPELL_ICE_LANCE_R1,      ROLE_BURST | ROLE_CLOSER,                    0 },
        { "FrostfireBolt",      SPELL_FROSTFIRE_BOLT_R1, ROLE_BURST,                                  0 },
        { "FireBlast",          SPELL_FIRE_BLAST_R1,     ROLE_BURST,                                  0 },
        { "FrostNova",          SPELL_FROST_NOVA_R1,     ROLE_CC | ROLE_PEEL | ROLE_SETUP,            SEM_PBAOE_BOTH_SLOTS },
        { "ConeOfCold",         SPELL_CONE_OF_COLD_R1,   ROLE_PEEL | ROLE_SETUP,                      SEM_PBAOE_BOTH_SLOTS },
        { "DeepFreeze",         SPELL_DEEP_FREEZE,       ROLE_CC | ROLE_BURST,                        0 },
        { "Polymorph",          SPELL_POLYMORPH_R1,      ROLE_CC,                                     0 },
        { "Counterspell",       SPELL_COUNTERSPELL,      ROLE_INTERRUPT | ROLE_CC,                    0 },
        { "Blizzard",           SPELL_BLIZZARD_R1,       ROLE_BURST | ROLE_PEEL,                      0 },
        { "Spellsteal",         SPELL_SPELLSTEAL,        ROLE_DISPEL,                                 0 },
        { "RemoveCurse",        SPELL_REMOVE_CURSE,      ROLE_DISPEL,                                 0 },
        // ---- windows / mobility / survival ----
        { "IcyVeins",           SPELL_ICY_VEINS,         ROLE_BURST,                                  0 },
        { "MirrorImage",        SPELL_MIRROR_IMAGE,      ROLE_BURST | ROLE_SURVIVAL,                  0 },
        { "Blink",              SPELL_BLINK,             ROLE_MOBILITY | ROLE_SURVIVAL | ROLE_ANSWER, 0 },
        { "WaterElemental",     SPELL_WATER_ELEMENTAL,   ROLE_SETUP,                                  0 },
        { "Evocation",          SPELL_EVOCATION,         ROLE_SUSTAIN | ROLE_RESOURCE,                0 },
        { "Invisibility",       SPELL_INVISIBILITY,      ROLE_SURVIVAL,                               0 },
        // ---- the §10 defensive rack ----
        { "IceBarrier",         SPELL_ICE_BARRIER_R1,    ROLE_SURVIVAL,                               0 },
        { "FrostWard",          SPELL_FROST_WARD_R1,     ROLE_SURVIVAL,                               0 },
        { "FireWard",           SPELL_FIRE_WARD_R1,      ROLE_SURVIVAL,                               0 },
        { "ManaShield",         SPELL_MANA_SHIELD_R1,    ROLE_SURVIVAL,                               0 },
        { "IceBlock",           SPELL_ICE_BLOCK,         ROLE_SURVIVAL | ROLE_ANSWER,                 SEM_ALLOW_WHILE_STUNNED },
        { "ColdSnap",           SPELL_COLD_SNAP,         ROLE_RESOURCE | ROLE_SURVIVAL | ROLE_ANSWER, 0 },
        { "EveryManForHimself", SPELL_EMFH,              ROLE_SURVIVAL | ROLE_ANSWER,                 SEM_ALLOW_WHILE_STUNNED },
        // ---- OOC upkeep self-buffs ----
        { "IceArmor",           SPELL_ICE_ARMOR_R1,      ROLE_SETUP,                                  0 },
        { "MageArmor",          SPELL_MAGE_ARMOR_R1,     ROLE_SETUP,                                  0 },
        { "ArcaneIntellect",    SPELL_ARCANE_INTELLECT_R1, ROLE_SETUP,                                0 },
    };

    Kit const KIT{ "mage", MAGE, MAGE_DECLS };
}

// Called from RegisterAllKits() (kits/ArenaBotsKits.cpp) — the explicit
// registration chain that survives static-lib linking (finding A6).
void RegisterKitMage()
{
    RegisterKit(CLASS_MAGE, 0, KIT);
}

} // namespace Arenabots
