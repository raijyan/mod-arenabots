/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsCastPlanner.h"

#include "ArenaBotsFightLog.h"
#include "Log.h"
#include "Player.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringFormat.h"

#include <cstdio>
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

// FINDING A6: kit TUs hold only self-registering statics, and the linker
// drops unreferenced objects from a static library — which silently
// unregisters every kit (the first live scream never fired: 3 chasers
// stacked at 0y, no CAST-PICK in the log). Each kit file exports an anchor
// and this referenced TU calls them, forcing the linker to keep them all.
void AnchorKitPriestDisc();
void AnchorKitRogueSub();
void AnchorKitWarrior();
namespace
{
    struct KitTuAnchors
    {
        KitTuAnchors()
        {
            AnchorKitPriestDisc();
            AnchorKitRogueSub();
            AnchorKitWarrior();
        }
    };
    KitTuAnchors const KIT_TU_ANCHORS;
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

CastOrder CastPlanner::Plan(Player* bot, BotState const& state, PerceptionView const& view, FightLog& log)
{
    Kit const* kit = KitFor(bot->getClass(), 0);
    if (!kit || kit->entries.empty())
        return {};

    KitContext ctx;
    ctx.self = bot;
    ctx.view = &view;
    ctx.directive = &state.directive;
    ctx.team = state.team;

    // Top-down: the first usable entry fires; everything above it explains
    // itself in the CAST-PICK line.
    std::string whyNots;
    for (uint32 i = 0; i < kit->entries.size(); ++i)
    {
        KitEntry const& entry = kit->entries[i];

        ctx.spellId = HighestKnownRank(bot, entry.spellId);
        char const* reason = !ctx.spellId ? "unknown" : entry.usable(ctx);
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

} // namespace Arenabots
