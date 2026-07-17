/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsCastPlanner.h"

#include "ArenaBotsAbilityBook.h"
#include "ArenaBotsFightLog.h"
#include "Config.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringFormat.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>

namespace Arenabots
{

namespace
{
    std::unordered_map<uint16, Kit>& Registry()
    {
        static std::unordered_map<uint16, Kit> registry;
        return registry;
    }

    uint16 KitKey(uint8 cls, uint8 spec)
    {
        return uint16(cls) << 8 | spec;
    }
}

// Kits declare rank-1 ids; the bot casts the highest rank it knows. Shared
// with kit conditions that gate on a SIBLING ability's readiness (e.g. the
// warrior's Battle Stance entry only fires FOR an off-cooldown Charge).
uint32 HighestKnownRank(Player* bot, uint32 spellId)
{
    SpellInfo const* info = sSpellMgr->GetSpellInfo(spellId);
    if (!info)
        return 0;

    SpellInfo const* rank = info->GetLastRankSpell();
    if (!rank)
        return bot->HasSpell(spellId) ? spellId : 0;

    for (; rank; rank = rank->GetPrevRankSpell())
        if (bot->HasSpell(rank->Id))
            return rank->Id;
    return 0;
}

void RegisterKit(uint8 cls, uint8 spec, Kit kit)
{
    Registry()[KitKey(cls, spec)] = kit;
}

Kit const* KitFor(uint8 cls, uint8 spec)
{
    auto itr = Registry().find(KitKey(cls, spec));
    return itr != Registry().end() ? &itr->second : nullptr;
}

char const* OffCooldown(KitContext const& ctx)
{
    if (!ctx.self->HasSpellCooldown(ctx.spellId))
        return nullptr;

    // Single-threaded world tick: a static buffer is safe and keeps the
    // Condition signature allocation-free.
    static char reason[24];
    std::snprintf(reason, sizeof(reason), "cd:%.1fs", float(ctx.self->GetSpellCooldownDelay(ctx.spellId)) / 1000.0f);
    return reason;
}

// The model queries — every physics fact a condition needs, answered by
// the derived spec instead of hand code (gate 5.2: conditions keep only
// POLICY; re-encoding a derivable fact by hand is the retired bug class).
char const* ModelT1(KitContext const& ctx)
{
    if (!ctx.spec)
        return "no-spec";
    return CheckT1(*ctx.spec, ctx.self);
}

char const* ModelUsable(KitContext const& ctx, ObjectGuid target)
{
    if (char const* reason = ModelT1(ctx))
        return reason;

    Unit* targetUnit = nullptr;
    if (!ctx.spec->selfAnchoredAoE)
    {
        targetUnit = target == ctx.self->GetGUID() ? ctx.self
            : (target ? ObjectAccessor::GetUnit(*ctx.self, target) : nullptr);
        if (!targetUnit)
            return "no-target";
    }

    if (char const* reason = CheckAuraGates(*ctx.spec, ctx.self, targetUnit))
        return reason;
    if (!ctx.view || !ctx.view->truth)
        return "no-perception";
    return CheckT2(*ctx.spec, ctx.self, targetUnit, *ctx.view->truth);
}

CastPlanner::CastPlanner()
{
    // 0 = the reactive kit walk (ablation baseline), 1 = utility without
    // look-ahead, 2 = act + follow-up (v1), 3 = compiled-in rogue depth.
    // A conf option so A/B runs need no rebuild.
    _searchDepth = uint8(std::clamp(
        sConfigMgr->GetOption<int32>("ArenaBots.Engine.SearchDepth", 2), 0, int32(PlanLine::MAX_DEPTH)));
}

CastOrder CastPlanner::Plan(Player* bot, BotState& state, PerceptionView const& view, FightLog& log)
{
    if (_searchDepth == 0)
        return PlanLegacy(bot, state, view, log);

    // The engine path has no blanket lost-control gate: T1 lets ALLOW_
    // WHILE_* abilities through exactly the states they are flagged for
    // (finding 135), and the executor mirrors the same per-spell rule.
    AbilityBook const* book = BookFor(bot);
    if (!book || book->Specs().empty())
        return PlanLegacy(bot, state, view, log);

    return _engine.Decide(bot, state, view, _searchDepth, log);
}

CastOrder CastPlanner::PlanLegacy(Player* bot, BotState& state, PerceptionView const& view, FightLog& log)
{
    // Mirror the executor's lost-control gate: a pick the executor must
    // refuse is noise, not a plan (fight-3-1784300899: 73 stance picks, all
    // while feared, zero casts).
    if (bot->HasUnitState(UNIT_STATE_LOST_CONTROL))
        return {};

    Kit const* kit = KitFor(bot->getClass(), 0);
    if (!kit || kit->entries.empty())
        return {};

    KitContext ctx;
    ctx.self = bot;
    ctx.view = &view;
    ctx.directive = &state.directive;
    ctx.budget = &state.budget;
    ctx.team = state.team;
    ctx.book = BookFor(bot);

    // Top-down: the first usable entry fires; everything above it explains
    // itself in the CAST-PICK line.
    std::string whyNots;
    for (uint32 i = 0; i < kit->entries.size(); ++i)
    {
        KitEntry const& entry = kit->entries[i];

        ctx.spellId = HighestKnownRank(bot, entry.spellId);
        ctx.spec = ctx.book ? ctx.book->SpecFor(entry.spellId) : nullptr;
        char const* reason = !ctx.spellId ? "unknown" : entry.usable(ctx);
        ShadowCompare(bot, i, entry, reason, ctx, log);
        if (reason)
        {
            whyNots += Acore::StringFormat("{}{}:{}", whyNots.empty() ? "" : " ", entry.name, reason);
            continue;
        }

        CastOrder order;
        order.active = true;
        order.spellId = ctx.spellId;
        order.target = entry.target ? entry.target(ctx) : bot->GetGUID();
        order.kitEntry = uint16(i + 1);

        std::string const line = Acore::StringFormat("CAST-PICK bot={} entry={} spell={}{}",
            bot->GetName(), entry.name, order.spellId,
            whyNots.empty() ? "" : Acore::StringFormat(" above[{}]", whyNots));
        LOG_INFO("arenabots", "{}", line);
        log.Event("CAST-PICK", line);
        return order;
    }

    return {};
}

// The shadow comparator (GATE 5 migration, stage 1). Hand conditions mix
// PHYSICS (facts the model derives — cooldown, stance, rage, the range
// window, LoS) with POLICY (healthy, victims:N, pooling rules). Only
// physics is comparable, and only when the model derives the same class
// of fact for that ability — a policy "in-combat" on the Battle Stance
// entry must not read as a divergence just because the stance spell
// itself carries no combat restriction.
void CastPlanner::ShadowCompare(Player* bot, uint32 entryIndex, KitEntry const& entry, char const* handReason,
    KitContext const& ctx, FightLog& log)
{
    if (!ctx.view || !ctx.view->truth)
        return;

    AbilityBook const* book = BookFor(bot);
    if (!book)
        return;

    AbilitySpec const* spec = book->SpecFor(entry.spellId);
    bool const handUsable = handReason == nullptr;

    // T0: the model dropped an unknown spell. Hand "unknown" agrees;
    // hand-usable against a missing spec is itself a divergence.
    std::string diverge;
    if (!spec)
    {
        if (handUsable)
            diverge = "hand=ok model=t0-unknown";
    }
    else
    {
        char const* model = CheckT1(*spec, bot);
        Unit* target = nullptr;
        bool targetResolvable = true;
        if (!model && !spec->selfAnchoredAoE)
        {
            ObjectGuid const targetGuid = entry.target ? entry.target(ctx) : bot->GetGUID();
            target = targetGuid == bot->GetGUID() ? bot
                : (targetGuid ? ObjectAccessor::GetUnit(*bot, targetGuid) : nullptr);
            targetResolvable = target != nullptr;
            if (target)
                model = CheckT2(*spec, bot, target, *ctx.view->truth);
        }

        bool const modelUsable = model == nullptr;
        if (handUsable && !modelUsable)
            diverge = Acore::StringFormat("hand=ok model={}", model);
        else if (!handUsable && modelUsable && targetResolvable)
        {
            // The hand said no for a reason the model also derives —
            // then the model must agree it is blocked.
            bool comparable = false;
            if (std::strncmp(handReason, "cd:", 3) == 0)
                comparable = true;
            else if (std::strcmp(handReason, "rage") == 0)
                comparable = spec->powerCost > 0;
            else if (std::strcmp(handReason, "stance") == 0)
                comparable = spec->requiredStanceMask != 0;
            else if (std::strcmp(handReason, "in-combat") == 0)
                comparable = spec->requiresOutOfCombat;
            else if (std::strcmp(handReason, "too-close") == 0 || std::strcmp(handReason, "out-of-range") == 0
                || std::strcmp(handReason, "no-los") == 0)
                comparable = true;
            if (comparable)
                diverge = Acore::StringFormat("hand={} model=ok", handReason);
        }
    }

    uint64 const key = uint64(bot->GetGUID().GetCounter()) << 8 | entryIndex;
    std::string& last = _lastDiverge[key];
    if (last == diverge)
        return;
    last = diverge;
    if (diverge.empty())
        return;     // back in agreement — stay quiet, the transition into divergence told the story

    std::string const line = Acore::StringFormat("MODEL-DIVERGE bot={} entry={} {}",
        bot->GetName(), entry.name, diverge);
    LOG_INFO("arenabots", "{}", line);
    log.Event("MODEL-DIVERGE", line);
}

} // namespace Arenabots
