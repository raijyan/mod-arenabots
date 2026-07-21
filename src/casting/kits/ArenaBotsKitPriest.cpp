/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * Priest kit — the full disc flagship pass from
 * docs/class-guides/wotlk-disc-priest-gladiator-guide.md (second proper
 * class fill, 2026-07-18, following the warrior). One decl line per
 * ability; conditions are POLICY over model queries (gate 5.2) — the
 * physics (cooldown, Weakened Soul, range windows, LoS, DR) stays derived.
 * Entries gate themselves on the bot's actual spellbook, so talent
 * abilities (Penance, Pain Suppression, Power Infusion, Inner Focus)
 * switch off on builds that lack them — the spellbook is the spec
 * detector, at ability granularity.
 *
 * TOOLSET REFRESH (engine slice 1 landed — status ledger in
 * docs/priest-kit-engine-gaps.md): the full book is searchable
 * (MAX_SPECS 32, P1); the ally lane enumerates heals/absorbs at the
 * mate with live ally-side gates (P2); Penance/PoM/Binding resolve
 * through their scripts, Penance channels PLANT, and dual-polarity
 * enumerates both jobs (P3); the mana war is priced (powerBurnedFrac +
 * power on the tracks — the burn selector below reads the VIEW, not
 * live units, P4); enemy cast identity is on the tracks (P7 — consumed
 * by the new SW:D self-break entry); silence is a gate clock (P8-part);
 * Borrowed Time weaves in-line (P10); and ROLE_ANSWER decls feed
 * answerReadyInSec (P12 — Fear Ward and EMFH tagged below).
 *
 * STILL OPEN, written against honestly: P2-remainder — the ally lane
 * covers Heal/Absorb kinds only, so Pain Suppression on the mate, ally
 * dispels, and partner Power Infusion stay walk-only; P5 no dispel
 * value model (hand aura-scans remain); P6 no Rapture/ICD clocks;
 * P8-remainder — own lockouts surface as plain cooldowns and the enemy
 * kick lockout is still a flat 4s; P9/W7 — the legacy walk's blanket
 * lost-control gate still stands, so PS-while-stunned and EMFH cannot
 * fire from inside CC on the walk, and as valueless Buffs (W5) they
 * cannot emit on the engine path either; P11 no fake-cast action.
 * Decl order is no longer a visibility fold — it remains the walk
 * mirror and the engine's tie-break prior.
 *
 * Doctrine encoded from the guide:
 *  - §1 priority between the three games: survival (TTD ladder, §5.1) →
 *    control (scream/dispel) → mana (burn as default filler).
 *  - §3.1 shields: pre-contact shielding at gates, Weakened Soul as the
 *    model's derived aura gate, never recast over a standing shield.
 *  - §4.3 school split: holy hard-casts only into kick-safe windows
 *    (enemy kickReadyInSec ledger); Mana Burn is the DESIGNATED bait and
 *    deliberately skips the kick-safe gate.
 *  - §5.1 escalation ladder: Penance/Flash strings → Pain Suppression on
 *    TTD<6 → Desperate Prayer → trinket (EMFH) last (§5.3.1: never
 *    trinket the opener — the TTD gate encodes it).
 *  - §3.4 dispel: landed hard-CC off the team first, never blind-dispel
 *    a UA carrier, ward-purge only ahead of our own scream window.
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

#include <algorithm>

namespace Arenabots
{

namespace
{
    // Absorb & heal kit (§3.1).
    constexpr uint32 SPELL_PW_SHIELD_R1 = 17;
    constexpr uint32 SPELL_PENANCE_R1 = 47540;
    constexpr uint32 SPELL_FLASH_HEAL_R1 = 2061;
    constexpr uint32 SPELL_GREATER_HEAL_R1 = 2060;
    constexpr uint32 SPELL_PRAYER_OF_HEALING_R1 = 596;
    constexpr uint32 SPELL_RENEW_R1 = 139;
    constexpr uint32 SPELL_PRAYER_OF_MENDING = 33076;
    constexpr uint32 SPELL_BINDING_HEAL = 32546;
    constexpr uint32 SPELL_HOLY_NOVA_R1 = 15237;
    constexpr uint32 SPELL_DESPERATE_PRAYER_R1 = 13908;
    constexpr uint32 SPELL_DIVINE_HYMN = 64843;

    // Offense kit (§3.2).
    constexpr uint32 SPELL_SW_PAIN_R1 = 589;
    constexpr uint32 SPELL_SW_DEATH_R1 = 32379;
    constexpr uint32 SPELL_HOLY_FIRE_R1 = 14914;
    constexpr uint32 SPELL_SMITE_R1 = 585;
    constexpr uint32 SPELL_MANA_BURN_R1 = 8129;
    constexpr uint32 SPELL_DEVOURING_PLAGUE_R1 = 2944;
    constexpr uint32 SPELL_SHADOWFIEND = 34433;
    constexpr uint32 SPELL_HYMN_OF_HOPE = 64901;

    // Control & dispel kit (§3.3, §3.4).
    constexpr uint32 SPELL_PSYCHIC_SCREAM_R1 = 8122;
    constexpr uint32 SPELL_FEAR_WARD = 6346;
    constexpr uint32 SPELL_SHACKLE_UNDEAD_R1 = 9484;
    constexpr uint32 SPELL_DISPEL_MAGIC_R1 = 527;
    constexpr uint32 SPELL_MASS_DISPEL = 32375;
    constexpr uint32 SPELL_ABOLISH_DISEASE = 552;

    // Cooldowns & upkeep (§3.5, §2).
    constexpr uint32 SPELL_PAIN_SUPPRESSION = 33206;
    constexpr uint32 SPELL_POWER_INFUSION = 10060;
    constexpr uint32 SPELL_INNER_FOCUS = 14751;
    constexpr uint32 SPELL_INNER_FIRE_R1 = 588;
    constexpr uint32 SPELL_PW_FORTITUDE_R1 = 1243;
    constexpr uint32 SPELL_DIVINE_SPIRIT_R1 = 14752;
    constexpr uint32 SPELL_EMFH = 59752;

    // Auras the hand conditions read (facts the model cannot derive yet).
    constexpr uint32 AURA_WEAKENED_SOUL = 6788;         // also the model's derived shield gate
    constexpr uint32 AURA_POM_BUFF_R1 = 41635;          // PoM's bounce buff (cast 33076 is a dummy — P3)
    constexpr uint32 GLYPH_PAIN_SUPPRESSION = 63248;    // core hard-codes the stunned-cast on this (Spell.cpp, P9)
    constexpr uint32 AURA_LICHBORNE = 49039;            // §3.3: a Lichborne DK shackles himself for you
    constexpr uint32 AURA_PRAYER_FORTITUDE_R1 = 21562;
    constexpr uint32 AURA_PRAYER_SPIRIT_R1 = 27681;

    // §3.4.4: dispelling a UA carrier = 5s silence on YOU. Rank chain
    // (30108 first) — never blind-dispel these targets.
    constexpr uint32 AURA_UNSTABLE_AFFLICTION_R1 = 30108;

    // Immunity bubbles Mass Dispel exists to strip (§3.4): Divine Shield,
    // Ice Block, Hand of Protection ranks — same list the warrior's
    // Shattering Throw uses.
    constexpr uint32 BUBBLE_AURAS[] = { 642, 45438, 1022, 5599, 10278 };

    // Policy numbers (all guide-sourced, none physics).
    constexpr float SCREAM_RADIUS = 7.0f;               // 8y aura radius minus latency margin
    constexpr uint32 SCREAM_MIN_VICTIMS = 2;
    constexpr float SAVE_TTD_SEC = 6.0f;                // §5.1: PS at TTD<6; §5.3: trinket is the LAST rung
    constexpr float DESPERATE_HP_FRAC = 0.40f;
    constexpr float SHIELD_HP_FRAC = 0.95f;             // in combat: shield the pressured, not the topped
    constexpr float PENANCE_HP_FRAC = 0.85f;            // §3.1: the FIRST response to real damage
    constexpr float FLASH_HP_FRAC = 0.75f;
    constexpr float BINDING_HP_FRAC = 0.70f;            // §3.1: me trained AND the mate hurt
    constexpr float RENEW_HP_FRAC = 0.90f;
    constexpr float GREATER_HP_FRAC = 0.60f;            // §3.1: juke bait and free-window refill only
    constexpr float SWD_EXECUTE_HP_FRAC = 0.25f;        // §3.2: the kill-secure button
    constexpr float SWD_BACKLASH_HP_FRAC = 0.15f;       // §3.2: backlash is real damage to you
    constexpr float PI_HP_FRAC = 0.70f;                 // §3.5.2 defensive-self mode
    constexpr float PI_TTD_SEC = 12.0f;
    constexpr float FILLER_MANA_PCT = 40.0f;            // §3.2: burn/filler floor
    constexpr float FIEND_MANA_PCT = 60.0f;             // §3.2: fiend in a CALM window, not a panic
    constexpr float HYMN_MANA_PCT = 30.0f;              // §3.2: hymn behind a full reset
    constexpr float BURN_TARGET_MANA_FRAC = 0.10f;      // below this the burn stops paying
    // §3.2.2 (P7): the SW:D self-break fires inside the incoming cast's
    // final react window; stuns are not damage-breakable, so the gate is
    // the fear/incap mechanic family.
    constexpr uint32 SWD_BREAK_REACT_MS = 700;
    constexpr uint64 SWD_BREAKABLE_MECHANICS = (1ull << MECHANIC_CHARM) | (1ull << MECHANIC_FEAR)
        | (1ull << MECHANIC_SLEEP) | (1ull << MECHANIC_POLYMORPH) | (1ull << MECHANIC_HORROR);
    constexpr float TEAM_CALM_HP_FRAC = 0.90f;          // §3.2: "nobody needs a heal" filler gate
    constexpr float TEAM_CALM_TTD_SEC = 12.0f;
    constexpr float HYMN_CRISIS_HP_FRAC = 0.50f;        // Divine Hymn wants a two-man crisis
    constexpr float KICKER_RANGE_YD = 30.0f;            // §4.3: reachable-interrupt scan radius
    constexpr float KICK_SAFE_SLACK_SEC = 0.3f;
    constexpr float NOVA_STEALTH_RADIUS_YD = 10.0f;     // §3.1: sweep only on a TRUE restealth threat
    constexpr float NOVA_CC_GUARD_YD = 12.0f;           // never nova next to a sapped/feared enemy
    constexpr float EXPOSED_ENEMY_YD = 20.0f;           // once-per-game channels want a controlled window
    constexpr float HYMN_ENEMY_YD = 10.0f;
    constexpr float INNER_FIRE_MANA_PCT = 30.0f;

    UnitTrack const* SelfTrack(KitContext const& ctx)
    {
        return ctx.view->truth ? ctx.view->truth->Track(ctx.self->GetGUID()) : nullptr;
    }

    Player* ResolvePlayer(ObjectGuid guid)
    {
        return ObjectAccessor::FindPlayer(guid);
    }

    // The brain's focus is the HEAL target for healers (Directive contract)
    // — hostile entries must not aim at it blindly. An opponent focus is
    // used as-is; anything else falls back to the nearest live opponent
    // (the human-runner rule: offense never idles for want of a target).
    ObjectGuid HostileFocusGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        if (ctx.directive)
            if (UnitTrack const* track = truth->Track(ctx.directive->focus))
                if (track->alive && track->team != ctx.team)
                    return track->guid;

        ObjectGuid best;
        float bestDist = 1e9f;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive)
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

    ObjectGuid HostileFocusTarget(KitContext const& ctx)
    {
        return HostileFocusGuid(ctx);
    }

    ObjectGuid SelfTarget(KitContext const& ctx)
    {
        return ctx.self->GetGUID();
    }

    // Triage pick (§5.1): the friendly the ladder is about — lowest TTD
    // first (net-dps clock), health as the tie-break. Team() includes self.
    UnitTrack const* WorstFriendly(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return nullptr;

        UnitTrack const* best = nullptr;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive)
                continue;
            if (!best || ally.ttdSec < best->ttdSec
                || (ally.ttdSec == best->ttdSec && ally.healthPct < best->healthPct))
                best = &ally;
        }
        return best;
    }

    ObjectGuid HurtFriendlyGuid(KitContext const& ctx, float hpFrac)
    {
        UnitTrack const* worst = WorstFriendly(ctx);
        return worst && worst->healthPct <= hpFrac ? worst->guid : ObjectGuid::Empty;
    }

    // §3.2 filler gate: offense only while nobody needs a heal soon.
    char const* TeamCalm(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";
        for (UnitTrack const& ally : truth->Team(ctx.team))
            if (ally.alive && (ally.healthPct < TEAM_CALM_HP_FRAC || ally.ttdSec < TEAM_CALM_TTD_SEC))
                return "team-hurt";
        return nullptr;
    }

    // A hard cast's exposure: cast time, or the channel duration —
    // Penance is a channel, CalcCastTime reads 0 for it.
    float ExposureSec(KitContext const& ctx)
    {
        if (!ctx.spec)
            return 0.0f;
        float sec = float(ctx.spec->info->CalcCastTime(ctx.self)) / 1000.0f;
        if (sec <= 0.0f && ctx.spec->info->IsChanneled())
            sec = float(std::max(ctx.spec->info->GetDuration(), 0)) / 1000.0f;
        return sec;
    }

    // Gate 5.4: hard casts price against movement's exported stay-window
    // (release-then-travel, the same clock the hide scorer runs on).
    char const* CastFitsWindow(KitContext const& ctx)
    {
        if (!ctx.budget)
            return nullptr;
        float const castSec = ExposureSec(ctx);
        if (castSec <= 0.0f)
            return nullptr;
        return ctx.budget->stayWindowSec >= castSec + CAST_SAFETY_MARGIN_SEC ? nullptr : "no-window";
    }

    // §4.3.1: never expose a HOLY cast to a ready interrupt. The enemy
    // kick ledger is already on the tracks (kickReadyInSec); reachable =
    // inside 30y with LoS — kick/pummel are melee but CS/Wind Shear are
    // not, and the per-spell interrupt range read is engine material (P8).
    char const* KickSafe(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";

        float const castSec = ExposureSec(ctx);
        if (castSec <= 0.0f)
            return nullptr;    // instants cannot be kicked

        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || enemy.ccd)
                continue;
            if (enemy.kickReadyInSec > castSec + KICK_SAFE_SLACK_SEC)
                continue;
            if (ctx.self->GetExactDist2d(&enemy.pos) > KICKER_RANGE_YD)
                continue;
            if (truth->RayLoS(ctx.self->GetPosition(), enemy.pos))
                return "kick-ready";
        }
        return nullptr;
    }

    uint32 FoesWithin(KitContext const& ctx, float radiusYd, bool requireCcd)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return 0;
        uint32 n = 0;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
            if (enemy.alive && (!requireCcd || enemy.ccd)
                && ctx.self->GetExactDist2d(&enemy.pos) <= radiusYd)
                ++n;
        return n;
    }

    uint32 ExposedFoesWithin(KitContext const& ctx, float radiusYd)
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

    // ---- the escalation ladder (§5.1) — reflexes first, each guards
    // ---- itself to its trigger so the stack no-ops when calm ----

    // §5.3 trinket doctrine: the LAST rung — never the opener (rule 1
    // falls out of the TTD gate: the opener stun with shields banked
    // never reads TTD<6), only when dying inside CC.
    char const* EmfhUsable(KitContext const& ctx)
    {
        if (!ctx.self->HasUnitState(UNIT_STATE_LOST_CONTROL))
            return "not-ccd";
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->ttdSec > SAVE_TTD_SEC)
            return "not-dying";
        return ModelT1(ctx);
    }

    // §3.5: fires on PREDICTED time-to-die, not an hp% panic line
    // (SEM_TTD_TRIGGER — the paid-for §7 fact), on whichever friendly is
    // dying (prefer the partner: he has no armor and his shields DR to
    // dispels — encoded as plain worst-TTD triage). Castable while
    // stunned ONLY with the glyph — the core hard-codes aura 63248
    // (Spell.cpp, gaps doc P9), so the hand gate mirrors it to keep the
    // oracle quiet on unglyphed builds. STILL TRUE after engine slice 1:
    // the walk's blanket lost-control gate stands (W7) and PS remains a
    // valueless Buff to the search (W5) — the stunned save cannot fire
    // on either path; N-list headline in the gaps doc.
    char const* PainSuppressionUsable(KitContext const& ctx)
    {
        UnitTrack const* worst = WorstFriendly(ctx);
        if (!worst || worst->ttdSec > SAVE_TTD_SEC)
            return "not-dying";
        if (ctx.self->HasUnitState(UNIT_STATE_STUNNED) && !ctx.self->HasAura(GLYPH_PAIN_SUPPRESSION))
            return "no-glyph";
        return ModelUsable(ctx, worst->guid);
    }

    ObjectGuid SaveTarget(KitContext const& ctx)
    {
        UnitTrack const* worst = WorstFriendly(ctx);
        return worst ? worst->guid : ObjectGuid::Empty;
    }

    // §3.1: instant, free, holy school — the anti-train button ordered
    // before the trinket on the ladder (§5.1). A holy lockout surfaces
    // as "cd:" through T1 (lockouts land as per-spell cooldowns — P8).
    char const* DesperatePrayerUsable(KitContext const& ctx)
    {
        if (ctx.self->GetHealthPct() > DESPERATE_HP_FRAC * 100.0f)
            return "healthy";
        return ModelUsable(ctx, ctx.self->GetGUID());
    }

    // The sim's scare rule: fires only when it can hit TWO+ chasers at
    // once. Victim counting is the MODEL's PBAoE scan (per-victim
    // immunity on both slots, own Fear Ward never vetoes — 132/132b);
    // the 2+ demand and the latency-margin radius stay policy. (Later
    // this also fires on a single target when it reduces danger or
    // assists a kill — a separate entry, not a loosening of this one.
    // Window/forcing/peel scream classes (§3.3) are team-brain pricing.)
    char const* ScreamUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;

        Perception const* truth = ctx.view->truth;
        if (!truth || !ctx.spec)
            return "no-perception";

        uint32 const victims = PBAoEVictims(*ctx.spec, ctx.self, *truth, ctx.team, SCREAM_RADIUS);
        if (victims < SCREAM_MIN_VICTIMS)
            return victims == 0 ? "victims:0" : "victims:1";
        return nullptr;
    }

    ObjectGuid ScreamTarget(KitContext const& ctx)
    {
        return ctx.self->GetGUID();     // self-anchored PBAoE
    }

    // ---- dispel kit (§3.4) ----

    // Defensive priority 1-3: landed hard CC off the team — poly on
    // anyone instantly, fear on the trained mate, magic roots under a
    // shatter threat. Landed-ONLY discipline vs fake-sheep needs the
    // enemy cast read (P7); today every standing aura IS landed. Never
    // touch a UA carrier (§3.4.4).
    ObjectGuid DispelVictimGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        constexpr uint64 CC_MECHANICS = (1ull << MECHANIC_CHARM) | (1ull << MECHANIC_FEAR)
            | (1ull << MECHANIC_ROOT) | (1ull << MECHANIC_SILENCE) | (1ull << MECHANIC_SLEEP)
            | (1ull << MECHANIC_POLYMORPH) | (1ull << MECHANIC_HORROR);

        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            if (!unit)
                continue;
            if (unit->GetAuraOfRankedSpell(AURA_UNSTABLE_AFFLICTION_R1))
                continue;   // §3.4.4: the 5s-silence punish — heal through instead
            for (auto const& itr : unit->GetAppliedAuras())
            {
                AuraApplication const* aurApp = itr.second;
                if (aurApp->IsPositive())
                    continue;
                SpellInfo const* info = aurApp->GetBase()->GetSpellInfo();
                if (info->Dispel != DISPEL_MAGIC)
                    continue;
                if (info->GetAllEffectsMechanicMask() & CC_MECHANICS)
                    return ally.guid;
            }
        }
        return ObjectGuid::Empty;
    }

    char const* DispelCcUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = DispelVictimGuid(ctx);
        if (!victim)
            return "no-cc";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid DispelCcTarget(KitContext const& ctx)
    {
        return DispelVictimGuid(ctx);
    }

    // §5.2 mirror chess, the 2-GCD combo: purge the enemy Fear Ward only
    // when OUR scream is ready to follow. Rapture-ICD-timed shield purges
    // and the full offensive-purge economy are unpriceable today (P5/P6).
    ObjectGuid WardedEnemyGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || ctx.self->GetExactDist2d(&enemy.pos) > KICKER_RANGE_YD)
                continue;
            Player* unit = ResolvePlayer(enemy.guid);
            if (unit && unit->HasAura(SPELL_FEAR_WARD))
                return enemy.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* PurgeFearWardUsable(KitContext const& ctx)
    {
        uint32 const scream = HighestKnownRank(ctx.self, SPELL_PSYCHIC_SCREAM_R1);
        if (!scream)
            return "no-scream";
        if (ctx.self->HasSpellCooldown(scream))
            return "scream-cd";
        ObjectGuid const warded = WardedEnemyGuid(ctx);
        if (!warded)
            return "no-ward";
        return ModelUsable(ctx, warded);
    }

    ObjectGuid PurgeFearWardTarget(KitContext const& ctx)
    {
        return WardedEnemyGuid(ctx);
    }

    // §3.4: MD strips what Dispel cannot — Divine Shield/Ice Block/HoP.
    // T2's immunity check would veto the whole point of the cast (the
    // bubble IS the "immune" verdict — P5), so mirror the warrior's
    // Shattering Throw pattern: T1 + window + range by hand.
    char const* MassDispelUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!target)
            return "no-target";
        bool bubbled = false;
        for (uint32 aura : BUBBLE_AURAS)
            bubbled = bubbled || target->HasAura(aura);
        if (!bubbled)
            return "no-bubble";
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (char const* reason = CastFitsWindow(ctx))
            return reason;
        float const dist = ctx.self->GetExactDist(target);
        if (ctx.spec && ctx.spec->maxRangeYd > 0.0f && dist > ctx.spec->maxRangeYd)
            return "range:max";
        return nullptr;
    }

    // Abolish the DK diseases off the kill victim (§3.4.5) — dispel-safe
    // in 3.3.5.
    ObjectGuid DiseasedFriendlyGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            if (!unit)
                continue;
            for (auto const& itr : unit->GetAppliedAuras())
                if (!itr.second->IsPositive()
                    && itr.second->GetBase()->GetSpellInfo()->Dispel == DISPEL_DISEASE)
                    return ally.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* AbolishDiseaseUsable(KitContext const& ctx)
    {
        ObjectGuid const victim = DiseasedFriendlyGuid(ctx);
        if (!victim)
            return "no-disease";
        return ModelUsable(ctx, victim);
    }

    ObjectGuid AbolishDiseaseTarget(KitContext const& ctx)
    {
        return DiseasedFriendlyGuid(ctx);
    }

    // ---- absorb & heal kit (§3.1) ----

    // Shield the projected victim, keep everyone shielded pre-contact
    // (§5.1 anti-opener). Weakened Soul is the model's derived aura gate
    // (ExcludeTargetAuraSpell 6788); the selector skips WS carriers so
    // the OTHER mate gets picked instead of the entry stalling.
    ObjectGuid ShieldTargetGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        UnitTrack const* best = nullptr;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            if (!unit || unit->HasAura(AURA_WEAKENED_SOUL) || unit->GetAuraOfRankedSpell(SPELL_PW_SHIELD_R1))
                continue;
            // In combat: shield the pressured. At gates: shield everyone.
            if (ctx.self->IsInCombat() && ally.dps <= 0.0f && ally.healthPct >= SHIELD_HP_FRAC)
                continue;
            if (!best || ally.ttdSec < best->ttdSec
                || (ally.ttdSec == best->ttdSec && ally.healthPct < best->healthPct))
                best = &ally;
        }
        return best ? best->guid : ObjectGuid::Empty;
    }

    char const* ShieldUsable(KitContext const& ctx)
    {
        ObjectGuid const target = ShieldTargetGuid(ctx);
        if (!target)
            return "topped";
        return ModelUsable(ctx, target);
    }

    ObjectGuid ShieldTarget(KitContext const& ctx)
    {
        return ShieldTargetGuid(ctx);
    }

    // §3.1: highest HPS-per-second-exposed — the FIRST response to real
    // damage. P3 RESOLVED: the model resolves the heal/damage script
    // split, prices both polarities, and plants the channel; the search
    // enumerates the damage job at the focus itself. The walk entry
    // stays the HEAL job — offensive penance is window-support the team
    // brain calls.
    char const* PenanceUsable(KitContext const& ctx)
    {
        ObjectGuid const target = HurtFriendlyGuid(ctx, PENANCE_HP_FRAC);
        if (!target)
            return "topped";
        if (char const* reason = ModelUsable(ctx, target))
            return reason;
        return CastFitsWindow(ctx);    // channels standing (§3.1)
    }

    ObjectGuid PenanceTarget(KitContext const& ctx)
    {
        return HurtFriendlyGuid(ctx, PENANCE_HP_FRAC);
    }

    // §4.1: the bread cast under pressure (Borrowed Time riding is free
    // when the shield above just fired; the charged-bit planning is P10).
    char const* FlashHealUsable(KitContext const& ctx)
    {
        ObjectGuid const target = HurtFriendlyGuid(ctx, FLASH_HP_FRAC);
        if (!target)
            return "topped";
        if (char const* reason = ModelUsable(ctx, target))
            return reason;
        return CastFitsWindow(ctx);
    }

    ObjectGuid FlashHealTarget(KitContext const& ctx)
    {
        return HurtFriendlyGuid(ctx, FLASH_HP_FRAC);
    }

    // §3.1: the anti-"heal yourself or him" button — both hurt, one cast.
    ObjectGuid BindingMateGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        UnitTrack const* best = nullptr;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive || ally.guid == ctx.self->GetGUID() || ally.healthPct > BINDING_HP_FRAC)
                continue;
            if (!best || ally.healthPct < best->healthPct)
                best = &ally;
        }
        return best ? best->guid : ObjectGuid::Empty;
    }

    char const* BindingHealUsable(KitContext const& ctx)
    {
        if (ctx.self->GetHealthPct() > BINDING_HP_FRAC * 100.0f)
            return "self-fine";
        ObjectGuid const mate = BindingMateGuid(ctx);
        if (!mate)
            return "mate-fine";
        if (char const* reason = ModelUsable(ctx, mate))
            return reason;
        return CastFitsWindow(ctx);
    }

    ObjectGuid BindingHealTarget(KitContext const& ctx)
    {
        return BindingMateGuid(ctx);
    }

    // §3.1: instant, cheap, jumps on damage — keep it rolling on whoever
    // is being hit. P3 resolved the projection (the bounce heal prices);
    // the rolling check still reads the 41635 buff the dummy applies.
    ObjectGuid PomTargetGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive || ally.dps <= 0.0f)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            if (unit && !unit->GetAuraOfRankedSpell(AURA_POM_BUFF_R1))
                return ally.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* PomUsable(KitContext const& ctx)
    {
        ObjectGuid const target = PomTargetGuid(ctx);
        if (!target)
            return "rolling";
        return ModelUsable(ctx, target);
    }

    ObjectGuid PomTarget(KitContext const& ctx)
    {
        return PomTargetGuid(ctx);
    }

    // §3.1: the on-the-move heal and dispel chaff over the shield. The
    // executor's clip guard already refuses to overwrite a ticking copy.
    ObjectGuid RenewTargetGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        UnitTrack const* best = nullptr;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive || ally.healthPct > RENEW_HP_FRAC)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            if (!unit || unit->GetAura(ctx.spellId, ctx.self->GetGUID()))
                continue;
            if (!best || ally.healthPct < best->healthPct)
                best = &ally;
        }
        return best ? best->guid : ObjectGuid::Empty;
    }

    char const* RenewUsable(KitContext const& ctx)
    {
        ObjectGuid const target = RenewTargetGuid(ctx);
        if (!target)
            return "ticking";
        return ModelUsable(ctx, target);
    }

    ObjectGuid RenewTarget(KitContext const& ctx)
    {
        return RenewTargetGuid(ctx);
    }

    // §3.5: Inner Focus is never cast alone — it is a PREFIX the planner
    // should weld to the next expensive cast (the binding rule). The
    // engine has no next-cast-modifier concept (P10); the walk's interim
    // binding is adjacency: IF fires only when the Greater Heal directly
    // below it is about to fire, and the next tick GH rides it free+25%.
    char const* GreaterHealChecks(KitContext const& ctx)
    {
        if (char const* reason = KickSafe(ctx))
            return reason;
        return CastFitsWindow(ctx);
    }

    char const* InnerFocusUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (!ctx.book || !ctx.book->SpecFor(SPELL_GREATER_HEAL_R1))
            return "no-gh";
        if (!HurtFriendlyGuid(ctx, GREATER_HP_FRAC))
            return "no-deficit";

        // Judge the exposure with GREATER HEAL's spec, not Inner Focus's.
        KitContext ghCtx = ctx;
        ghCtx.spec = ctx.book->SpecFor(SPELL_GREATER_HEAL_R1);
        ghCtx.spellId = ghCtx.spec->spellId;
        return GreaterHealChecks(ghCtx);
    }

    // §3.1: juke bait and free-window refill ONLY — GH into a ready kick
    // at gladiator level is a thrown game (§4.3.1).
    char const* GreaterHealUsable(KitContext const& ctx)
    {
        ObjectGuid const target = HurtFriendlyGuid(ctx, GREATER_HP_FRAC);
        if (!target)
            return "no-deficit";
        if (char const* reason = ModelUsable(ctx, target))
            return reason;
        return GreaterHealChecks(ctx);
    }

    ObjectGuid GreaterHealTarget(KitContext const& ctx)
    {
        return HurtFriendlyGuid(ctx, GREATER_HP_FRAC);
    }

    // §3.5/§3.1 (audit add 2026-07-18): the free-window group topper and
    // a named Inner Focus weld target. Cast on self heals the whole
    // party (both mates in 2v2) in one GCD — worth it only when 2+ are
    // hurt, and only in a kick-safe holy window like Greater Heal. Below
    // GH in the walk: single-target refill is the default, PoH is the
    // both-hurt-and-safe upgrade.
    uint32 HurtFriendlyCount(KitContext const& ctx, float hpFrac)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return 0;
        uint32 n = 0;
        for (UnitTrack const& ally : truth->Team(ctx.team))
            if (ally.alive && ally.healthPct <= hpFrac)
                ++n;
        return n;
    }

    char const* PrayerOfHealingUsable(KitContext const& ctx)
    {
        if (HurtFriendlyCount(ctx, GREATER_HP_FRAC) < 2)
            return "one-hurt";
        if (char const* reason = ModelUsable(ctx, ctx.self->GetGUID()))
            return reason;
        return GreaterHealChecks(ctx);
    }

    // §5.2: default carrier self (your fear eaten = their window dead).
    // Ledger-driven predictive timing and the mage-carrier switch need
    // the answer-economy clocks (P12).
    char const* FearWardUsable(KitContext const& ctx)
    {
        if (ctx.self->HasAura(SPELL_FEAR_WARD))
            return "active";
        return ModelUsable(ctx, ctx.self->GetGUID());
    }

    // §3.1: stealth denial on a TRUE restealth threat only (perfect-info
    // tracks carry stealth positions) — and never next to a CC'd enemy:
    // nova damage breaks sap/fear/blind (the CC-break guard).
    char const* HolyNovaUsable(KitContext const& ctx)
    {
        if (char const* reason = ModelT1(ctx))
            return reason;
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";
        if (FoesWithin(ctx, NOVA_CC_GUARD_YD, true) > 0)
            return "cc-adjacent";

        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
            if (enemy.alive && enemy.stealthed
                && ctx.self->GetExactDist2d(&enemy.pos) <= NOVA_STEALTH_RADIUS_YD)
                return nullptr;
        return "no-stealth-threat";
    }

    // ---- offense kit (§3.2) ----

    // Cheap pressure + swap-deterrent; the DoT/CC deconfliction rules:
    // never on a CC'd or planned-CC target. Sap-tag timing (tag as the
    // CC ENDS) is team-brain scheduling.
    char const* SwPainUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        UnitTrack const* track = ctx.view->truth ? ctx.view->truth->Track(focus) : nullptr;
        if (track && track->ccd)
            return "cc-hold";
        if (ctx.directive && ctx.directive->ccAssignment == focus)
            return "cc-planned";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (target && target->GetAura(ctx.spellId, ctx.self->GetGUID()))
            return "ticking";
        return nullptr;
    }

    // §3.2: instant shadow DoT that heals you — filler on the kill target
    // when SW:P is already up, self-sustain while trained.
    char const* DevouringPlagueUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        UnitTrack const* track = ctx.view->truth ? ctx.view->truth->Track(focus) : nullptr;
        if (track && track->ccd)
            return "cc-hold";
        if (ctx.directive && ctx.directive->ccAssignment == focus)
            return "cc-planned";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;

        Unit* target = ObjectAccessor::GetUnit(*ctx.self, focus);
        if (!target)
            return "no-target";
        if (target->GetAura(ctx.spellId, ctx.self->GetGUID()))
            return "ticking";
        uint32 const swp = HighestKnownRank(ctx.self, SPELL_SW_PAIN_R1);
        if (swp && !target->GetAura(swp, ctx.self->GetGUID()))
            return "swp-first";
        return nullptr;
    }

    // §3.2.2 (P7 RESOLVED — the signature glad-priest tech): an incoming
    // breakable CC cast ON ME, inside its final react window, with no
    // dispel answer in time — SW:D's backlash breaks the CC the moment
    // it applies. Cast identity comes off the tracks (castSpellId +
    // castTargetGuid); the backlash self-damage is the priced cost, so
    // the same low-hp guard as the execute entry applies. Juke/LoS
    // alternatives are not modeled — the trade is taken whenever the
    // threat is real (doctrine calls it profitable; refine on evidence).
    bool IncomingBreakableCcOnMe(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return false;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || !enemy.castingNow || enemy.castTargetGuid != ctx.self->GetGUID())
                continue;
            if (enemy.castRemainMs > SWD_BREAK_REACT_MS)
                continue;
            SpellInfo const* info = sSpellMgr->GetSpellInfo(enemy.castSpellId);
            if (info && (info->GetAllEffectsMechanicMask() & SWD_BREAKABLE_MECHANICS))
                return true;
        }
        return false;
    }

    // The hit lands on an enemy whose own CC it cannot waste; if every
    // opponent is controlled, the break still wins the trade.
    ObjectGuid SwdBreakTargetGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        ObjectGuid best;
        float bestDist = 1e9f;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || enemy.ccd)
                continue;
            float const dist = ctx.self->GetExactDist2d(&enemy.pos);
            if (dist < bestDist)
            {
                bestDist = dist;
                best = enemy.guid;
            }
        }
        return best ? best : HostileFocusGuid(ctx);
    }

    char const* SwDeathBreakUsable(KitContext const& ctx)
    {
        if (!IncomingBreakableCcOnMe(ctx))
            return "no-threat";
        if (ctx.self->GetHealthPct() <= SWD_BACKLASH_HP_FRAC * 100.0f)
            return "backlash";
        ObjectGuid const target = SwdBreakTargetGuid(ctx);
        if (!target)
            return "no-target";
        return ModelUsable(ctx, target);
    }

    ObjectGuid SwDeathBreakTarget(KitContext const& ctx)
    {
        return SwdBreakTargetGuid(ctx);
    }

    // §3.2: the execute job (shares the SW:D decl with the break entry
    // above — one decl per spellId, two policies).
    char const* SwDeathUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (ctx.self->GetHealthPct() <= SWD_BACKLASH_HP_FRAC * 100.0f)
            return "backlash";
        UnitTrack const* track = ctx.view->truth ? ctx.view->truth->Track(focus) : nullptr;
        if (!track || track->healthPct > SWD_EXECUTE_HP_FRAC)
            return "hp>25";
        if (track->ccd)
            return "cc-hold";
        return ModelUsable(ctx, focus);
    }

    // §3.5.2 interim: defensive-self mode only (shield/flash spam through
    // a train, −20% cost). Partner-PI at window start and PI'd burn
    // windows are team-brain calls the engine cannot price yet (W5).
    char const* PowerInfusionUsable(KitContext const& ctx)
    {
        UnitTrack const* self = SelfTrack(ctx);
        if (!self || self->dps <= 0.0f
            || (self->healthPct > PI_HP_FRAC && self->ttdSec > PI_TTD_SEC))
            return "calm";
        return ModelT1(ctx);
    }

    // §3.2/§4.5: the 2v2 win condition. Deliberately NOT kick-safe-gated:
    // Mana Burn is the designated juke spell — a kicked burn buys 8-10s
    // of free holy casting and is priced as a WIN (§4.3.2). P4 RESOLVED:
    // power is on the tracks now — the selector reads the VIEW (the one
    // read path the difficulty filter will later degrade), not live
    // units.
    ObjectGuid BurnTargetGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;

        if (ctx.directive && ctx.directive->ccAssignment)
        {
            UnitTrack const* ccTrack = truth->Track(ctx.directive->ccAssignment);
            if (ccTrack && ccTrack->alive && !ccTrack->ccd && ccTrack->powerType == POWER_MANA && ccTrack->powerPct >= BURN_TARGET_MANA_FRAC)
                return ctx.directive->ccAssignment;
        }

        ObjectGuid best;
        float bestMana = 0.0f;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive || enemy.ccd)      // burning a CC'd target risks the break; hold
                continue;
            if (enemy.powerType != POWER_MANA || !enemy.maxPower
                || enemy.powerPct < BURN_TARGET_MANA_FRAC)
                continue;
            float const mana = enemy.powerPct * float(enemy.maxPower);
            if (mana > bestMana)
            {
                bestMana = mana;
                best = enemy.guid;
            }
        }
        return best;
    }

    char const* ManaBurnUsable(KitContext const& ctx)
    {
        if (char const* reason = TeamCalm(ctx))
            return reason;
        if (ctx.self->GetPowerPct(POWER_MANA) < FILLER_MANA_PCT)
            return "mana-low";
        ObjectGuid const target = BurnTargetGuid(ctx);
        if (!target)
            return "no-mana-target";
        if (char const* reason = ModelUsable(ctx, target))
            return reason;
        return CastFitsWindow(ctx);
    }

    ObjectGuid ManaBurnTarget(KitContext const& ctx)
    {
        return BurnTargetGuid(ctx);
    }

    // §3.2: free-window HOLY filler — these expose the heal school to a
    // kick (SEM_HEAL_LOCKOUT_RISK), so the kick-safe gate is mandatory.
    char const* HolyFillerUsable(KitContext const& ctx)
    {
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        if (char const* reason = TeamCalm(ctx))
            return reason;
        if (ctx.self->GetPowerPct(POWER_MANA) < FILLER_MANA_PCT)
            return "mana-low";
        UnitTrack const* track = ctx.view->truth ? ctx.view->truth->Track(focus) : nullptr;
        if (track && track->ccd)
            return "cc-hold";
        if (char const* reason = ModelUsable(ctx, focus))
            return reason;
        if (char const* reason = KickSafe(ctx))
            return reason;
        return CastFitsWindow(ctx);
    }

    // §3.2: mana return in a CALM window, never at 5% in a panic — a
    // killed fiend loses the game.
    char const* ShadowfiendUsable(KitContext const& ctx)
    {
        if (ctx.self->GetPowerPct(POWER_MANA) > FIEND_MANA_PCT)
            return "mana-ok";
        if (char const* reason = TeamCalm(ctx))
            return reason;
        UnitTrack const* self = SelfTrack(ctx);
        if (self && self->dps > 0.0f)
            return "pressured";
        ObjectGuid const focus = HostileFocusGuid(ctx);
        if (!focus)
            return "no-focus";
        return ModelUsable(ctx, focus);
    }

    // §3.2: only behind a full LoS reset (the tug-of-war disengage is the
    // natural home — team-brain); the hand gate demands a genuinely
    // covered window for the 8s channel.
    char const* HymnOfHopeUsable(KitContext const& ctx)
    {
        if (ctx.self->GetPowerPct(POWER_MANA) > HYMN_MANA_PCT)
            return "mana-ok";
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (ExposedFoesWithin(ctx, EXPOSED_ENEMY_YD) > 0)
            return "exposed";
        return CastFitsWindow(ctx);
    }

    // §3.1: once per game, game-winning in a fully covered two-man
    // crisis, thrown away anywhere else.
    char const* DivineHymnUsable(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return "no-perception";
        uint32 hurt = 0;
        for (UnitTrack const& ally : truth->Team(ctx.team))
            if (ally.alive && ally.healthPct <= HYMN_CRISIS_HP_FRAC)
                ++hurt;
        if (hurt < 2)
            return "no-crisis";
        if (char const* reason = ModelT1(ctx))
            return reason;
        if (ExposedFoesWithin(ctx, HYMN_ENEMY_YD) > 0)
            return "exposed";
        return CastFitsWindow(ctx);
    }

    // §3.3: a DK who pops Lichborne to dodge the scream becomes
    // shackle-legal — own the reaction.
    ObjectGuid LichborneEnemyGuid(KitContext const& ctx)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& enemy : truth->OpponentsOf(ctx.team))
        {
            if (!enemy.alive)
                continue;
            Player* unit = ResolvePlayer(enemy.guid);
            if (unit && unit->HasAura(AURA_LICHBORNE))
                return enemy.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* ShackleUsable(KitContext const& ctx)
    {
        ObjectGuid const target = LichborneEnemyGuid(ctx);
        if (!target)
            return "no-lichborne";
        Unit* unit = ObjectAccessor::GetUnit(*ctx.self, target);
        if (unit && unit->GetAura(ctx.spellId))
            return "shackled";
        if (char const* reason = ModelUsable(ctx, target))
            return reason;
        return CastFitsWindow(ctx);
    }

    ObjectGuid ShackleTarget(KitContext const& ctx)
    {
        return LichborneEnemyGuid(ctx);
    }

    // ---- upkeep (§2/§3.5) ----

    char const* InnerFireUsable(KitContext const& ctx)
    {
        if (ctx.self->GetAuraOfRankedSpell(SPELL_INNER_FIRE_R1))
            return "active";
        if (ctx.self->IsInCombat() && ctx.self->GetPowerPct(POWER_MANA) < INNER_FIRE_MANA_PCT)
            return "pooling";
        return ModelT1(ctx);
    }

    ObjectGuid MissingBuffFriendlyGuid(KitContext const& ctx, uint32 selfRankR1, uint32 prayerRankR1)
    {
        Perception const* truth = ctx.view->truth;
        if (!truth)
            return ObjectGuid::Empty;
        for (UnitTrack const& ally : truth->Team(ctx.team))
        {
            if (!ally.alive)
                continue;
            Player* unit = ResolvePlayer(ally.guid);
            if (!unit)
                continue;
            if (!unit->GetAuraOfRankedSpell(selfRankR1) && !unit->GetAuraOfRankedSpell(prayerRankR1))
                return ally.guid;
        }
        return ObjectGuid::Empty;
    }

    char const* FortitudeUsable(KitContext const& ctx)
    {
        if (ctx.self->IsInCombat())
            return "in-combat";     // pre-match upkeep; combat GCDs belong to the ladder
        ObjectGuid const target = MissingBuffFriendlyGuid(ctx, SPELL_PW_FORTITUDE_R1, AURA_PRAYER_FORTITUDE_R1);
        if (!target)
            return "buffed";
        return ModelUsable(ctx, target);
    }

    ObjectGuid FortitudeTarget(KitContext const& ctx)
    {
        return MissingBuffFriendlyGuid(ctx, SPELL_PW_FORTITUDE_R1, AURA_PRAYER_FORTITUDE_R1);
    }

    char const* DivineSpiritUsable(KitContext const& ctx)
    {
        if (ctx.self->IsInCombat())
            return "in-combat";
        ObjectGuid const target = MissingBuffFriendlyGuid(ctx, SPELL_DIVINE_SPIRIT_R1, AURA_PRAYER_SPIRIT_R1);
        if (!target)
            return "buffed";
        return ModelUsable(ctx, target);
    }

    ObjectGuid DivineSpiritTarget(KitContext const& ctx)
    {
        return MissingBuffFriendlyGuid(ctx, SPELL_DIVINE_SPIRIT_R1, AURA_PRAYER_SPIRIT_R1);
    }

    // Priority = table order (legacy walk top-down; the engine reads it
    // only as a tie-break prior). The §1 game order is the spine:
    // survival reflexes → control/dispel → the heal string → free-window
    // refill → answer chess → shadow pressure → the mana war → once-per-
    // game buttons → upkeep. Every entry guards itself to its trigger,
    // so the stack no-ops down to the filler when calm.
    KitEntry const PRIEST[] =
    {
        { "EveryManForHimself", SPELL_EMFH, &EmfhUsable, &SelfTarget, KIT_ALLOW_WHILE_STUNNED },
        { "PainSuppression", SPELL_PAIN_SUPPRESSION, &PainSuppressionUsable, &SaveTarget, KIT_ALLOW_WHILE_STUNNED },
        { "SwDeathBreak",       SPELL_SW_DEATH_R1,         &SwDeathBreakUsable,    &SwDeathBreakTarget,  0 },
        { "DesperatePrayer",    SPELL_DESPERATE_PRAYER_R1, &DesperatePrayerUsable, &SelfTarget,          0 },
        { "PsychicScream",      SPELL_PSYCHIC_SCREAM_R1, &ScreamUsable, &ScreamTarget, KIT_PBAOE_SCAN_BOTH_SLOTS },
        { "DispelCC",           SPELL_DISPEL_MAGIC_R1,     &DispelCcUsable,        &DispelCcTarget,      0 },
        { "PowerWordShield",    SPELL_PW_SHIELD_R1,        &ShieldUsable,          &ShieldTarget,        0 },
        { "Penance",            SPELL_PENANCE_R1,          &PenanceUsable,         &PenanceTarget,       0 },
        { "FlashHeal",          SPELL_FLASH_HEAL_R1,       &FlashHealUsable,       &FlashHealTarget,     0 },
        { "BindingHeal",        SPELL_BINDING_HEAL,        &BindingHealUsable,     &BindingHealTarget,   0 },
        { "PrayerOfMending",    SPELL_PRAYER_OF_MENDING,   &PomUsable,             &PomTarget,           0 },
        { "Renew",              SPELL_RENEW_R1,            &RenewUsable,           &RenewTarget,         0 },
        { "InnerFocus",         SPELL_INNER_FOCUS,         &InnerFocusUsable,      &SelfTarget,          0 },
        { "GreaterHeal",        SPELL_GREATER_HEAL_R1,     &GreaterHealUsable,     &GreaterHealTarget,   0 },
        { "PrayerOfHealing",    SPELL_PRAYER_OF_HEALING_R1, &PrayerOfHealingUsable, &SelfTarget,         0 },
        { "FearWard",           SPELL_FEAR_WARD,           &FearWardUsable,        &SelfTarget,          0 },
        { "HolyNova",           SPELL_HOLY_NOVA_R1, &HolyNovaUsable, &SelfTarget, KIT_PBAOE_SCAN_BOTH_SLOTS },
        { "MassDispel",         SPELL_MASS_DISPEL,         &MassDispelUsable,      &HostileFocusTarget,  0 },
        { "PurgeFearWard",      SPELL_DISPEL_MAGIC_R1,     &PurgeFearWardUsable,   &PurgeFearWardTarget, 0 },
        { "ShadowWordPain",     SPELL_SW_PAIN_R1,          &SwPainUsable,          &HostileFocusTarget,  0 },
        { "DevouringPlague",    SPELL_DEVOURING_PLAGUE_R1, &DevouringPlagueUsable, &HostileFocusTarget,  0 },
        { "ShadowWordDeath",    SPELL_SW_DEATH_R1,         &SwDeathUsable,         &HostileFocusTarget,  0 },
        { "PowerInfusion",      SPELL_POWER_INFUSION,      &PowerInfusionUsable,   &SelfTarget,          0 },
        { "ManaBurn",           SPELL_MANA_BURN_R1,        &ManaBurnUsable,        &ManaBurnTarget,      0 },
        { "HolyFire",           SPELL_HOLY_FIRE_R1,        &HolyFillerUsable,      &HostileFocusTarget,  0 },
        { "Smite",              SPELL_SMITE_R1,            &HolyFillerUsable,      &HostileFocusTarget,  0 },
        { "Shadowfiend",        SPELL_SHADOWFIEND,         &ShadowfiendUsable,     &HostileFocusTarget,  0 },
        { "AbolishDisease",     SPELL_ABOLISH_DISEASE,     &AbolishDiseaseUsable,  &AbolishDiseaseTarget, 0 },
        { "ShackleUndead",      SPELL_SHACKLE_UNDEAD_R1,   &ShackleUsable,         &ShackleTarget,       0 },
        { "HymnOfHope",         SPELL_HYMN_OF_HOPE,        &HymnOfHopeUsable,      &SelfTarget,          0 },
        { "DivineHymn",         SPELL_DIVINE_HYMN,         &DivineHymnUsable,      &SelfTarget,          0 },
        { "InnerFire",          SPELL_INNER_FIRE_R1,       &InnerFireUsable,       &SelfTarget,          0 },
        { "PowerWordFortitude", SPELL_PW_FORTITUDE_R1,     &FortitudeUsable,       &FortitudeTarget,     0 },
        { "DivineSpirit",       SPELL_DIVINE_SPIRIT_R1,    &DivineSpiritUsable,    &DivineSpiritTarget,  0 },
    };

    // GATE 5 model layer — one line per ability (PurgeFearWard and
    // SwDeathBreak share their spells' decls: one decl per spellId).
    // P1 RESOLVED: MAX_SPECS is 32, the whole book is searchable — order
    // is no longer a visibility window, just the tie-break prior, so the
    // disc core leads. ROLE_ANSWER tags (P12) are what perception's scan
    // turns into answerReadyInSec on OUR track — that is the clock the
    // enemy planner's forcing logic reads, and in mirrors it is
    // symmetric. Mind Control is deliberately absent (§3.3:
    // off-doctrine).
    AbilityDecl const PRIEST_DECLS[] =
    { // name                  rank-1                      roles                            semantics
        { "PowerWordShield",    SPELL_PW_SHIELD_R1,        ROLE_SURVIVAL,                   SEM_MAINTAIN_PROTECTIVE },
        { "PsychicScream",      SPELL_PSYCHIC_SCREAM_R1,   ROLE_PEEL | ROLE_CC,             SEM_PBAOE_BOTH_SLOTS },
        { "Penance",            SPELL_PENANCE_R1,          ROLE_SURVIVAL | ROLE_SUSTAIN,    0 },
        { "FlashHeal",          SPELL_FLASH_HEAL_R1,       ROLE_SURVIVAL | ROLE_SUSTAIN,    0 },
        { "Renew",              SPELL_RENEW_R1,            ROLE_SUSTAIN,                    SEM_MAINTAIN_PROTECTIVE },
        { "PrayerOfMending",    SPELL_PRAYER_OF_MENDING,   ROLE_SUSTAIN,                    0 },
        { "PainSuppression",    SPELL_PAIN_SUPPRESSION,    ROLE_SURVIVAL,                   SEM_TTD_TRIGGER },
        { "ShadowWordPain",     SPELL_SW_PAIN_R1,          ROLE_SUSTAIN | ROLE_SETUP,       0 },
        { "ShadowWordDeath",    SPELL_SW_DEATH_R1,         ROLE_BURST,                      0 },
        { "DesperatePrayer",    SPELL_DESPERATE_PRAYER_R1, ROLE_SURVIVAL,                   0 },
        { "ManaBurn",           SPELL_MANA_BURN_R1,        ROLE_RESOURCE,                   0 },
        { "DispelMagic",        SPELL_DISPEL_MAGIC_R1,     ROLE_DISPEL | ROLE_PEEL,         0 },
        { "EveryManForHimself", SPELL_EMFH,                ROLE_SURVIVAL | ROLE_ANSWER,     SEM_ALLOW_WHILE_STUNNED },
        { "BindingHeal",        SPELL_BINDING_HEAL,        ROLE_SURVIVAL | ROLE_SUSTAIN,    0 },
        { "GreaterHeal",        SPELL_GREATER_HEAL_R1,     ROLE_SUSTAIN,                    0 },
        { "PrayerOfHealing",    SPELL_PRAYER_OF_HEALING_R1, ROLE_SUSTAIN,                   0 },
        { "InnerFocus",         SPELL_INNER_FOCUS,         ROLE_RESOURCE | ROLE_SETUP,      0 },
        { "FearWard",           SPELL_FEAR_WARD,           ROLE_SURVIVAL | ROLE_ANSWER,     0 },
        { "HolyNova",           SPELL_HOLY_NOVA_R1,        ROLE_SETUP,                      SEM_PBAOE_BOTH_SLOTS },
        { "MassDispel",         SPELL_MASS_DISPEL,         ROLE_DISPEL | ROLE_SETUP,        0 },
        { "DevouringPlague",    SPELL_DEVOURING_PLAGUE_R1, ROLE_SUSTAIN,                    0 },
        { "PowerInfusion",      SPELL_POWER_INFUSION,      ROLE_BURST | ROLE_SURVIVAL,      0 },
        { "HolyFire",           SPELL_HOLY_FIRE_R1,        ROLE_SUSTAIN,                    SEM_HEAL_LOCKOUT_RISK },
        { "Smite",              SPELL_SMITE_R1,            ROLE_SUSTAIN,                    SEM_HEAL_LOCKOUT_RISK },
        { "Shadowfiend",        SPELL_SHADOWFIEND,         ROLE_RESOURCE,                   0 },
        { "AbolishDisease",     SPELL_ABOLISH_DISEASE,     ROLE_DISPEL,                     0 },
        { "ShackleUndead",      SPELL_SHACKLE_UNDEAD_R1,   ROLE_CC,                         0 },
        { "HymnOfHope",         SPELL_HYMN_OF_HOPE,        ROLE_RESOURCE,                   0 },
        { "DivineHymn",         SPELL_DIVINE_HYMN,         ROLE_SURVIVAL,                   0 },
        { "InnerFire",          SPELL_INNER_FIRE_R1,       ROLE_SETUP,                      0 },
        { "PowerWordFortitude", SPELL_PW_FORTITUDE_R1,     ROLE_SETUP,                      0 },
        { "DivineSpirit",       SPELL_DIVINE_SPIRIT_R1,    ROLE_SETUP,                      0 },
    };

    Kit const KIT{ "priest", PRIEST, PRIEST_DECLS };
}

// Called from RegisterAllKits() (kits/ArenaBotsKits.cpp) — the explicit
// registration chain that survives static-lib linking (finding A6).
void RegisterKitPriest()
{
    RegisterKit(CLASS_PRIEST, 0, KIT);
}

} // namespace Arenabots
