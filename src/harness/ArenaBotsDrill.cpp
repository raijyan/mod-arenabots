/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

/*
 * The drill: one command that logs on named bots and builds a private arena
 * around them — the test bench for every ArenaBrain gate. Ported from the
 * proven mod-playerbots harness (wip/arena-everything snapshot).
 *
 * This file is the module's ONE deliberate dependency on mod-playerbots, and
 * only on its hook layer (design doc §3): forced bot login
 * (PlayerbotHolder::AddPlayerBot), bot identification (GET_PLAYERBOT_AI), and
 * the world-thread operation queue for login retries / port enforcement.
 * Nothing above the hook layer is used.
 */

#include "ArenaBotsDrill.h"

#include "ArenaBotsBrainMgr.h"
#include "BattlegroundMgr.h"
#include "BattlegroundQueue.h"
#include "CharacterCache.h"
#include "Chat.h"
#include "DBCStores.h"
#include "Group.h"
#include "GroupMgr.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "Player.h"
#include "PlayerbotMgr.h"
#include "PlayerbotOperation.h"
#include "PlayerbotWorldThreadProcessor.h"
#include "Playerbots.h"
#include "RandomPlayerbotMgr.h"
#include "ScriptMgr.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace Arenabots
{

namespace
{

bool DrillAttempt(Player* commander, std::vector<std::string> const& enemyNames,
                  std::vector<std::string> const& allyNames, bool commanderPlays, bool commanderChases,
                  uint8 attempt, float aggression = 0.0f, bool mutualKill = false);

constexpr uint8 DRILL_MAX_ATTEMPTS = 8;        // x2s = ~16s of login grace
constexpr uint32 DRILL_RETRY_DELAY_MS = 2000;
constexpr uint8 PORT_ENFORCE_ATTEMPTS = 4;
constexpr uint32 PORT_ENFORCE_DELAY_MS = 1500;

// Yank a conscripted bot out of whatever the world was doing to it. Drills
// grab random bots mid-life: in combat (a jumped bot's invite rots - the
// core port handler refuses in-combat players), dead (the port handler never
// checks IsAlive and arenas have no spirit healer, so the corpse stays one
// all match), or on a taxi.
void Conscript(Player* bot)
{
    if (!GET_PLAYERBOT_AI(bot))
        return;

    if (bot->IsInFlight())
    {
        bot->GetMotionMaster()->MovementExpired();
        bot->CleanupAfterTaxiFlight();
    }

    if (!bot->IsAlive())
    {
        bot->ResurrectPlayer(1.0f);
        bot->SpawnCorpseBones();
    }

    if (bot->IsInCombat())
    {
        bot->CombatStop(true);
        bot->GetThreatMgr().RemoveMeFromThreatLists();
    }

    bot->RemoveAurasDueToSpell(15007);  // resurrection sickness
    bot->SetFullHealth();
    if (bot->getPowerType() == POWER_MANA)
        bot->SetPower(POWER_MANA, bot->GetMaxPower(POWER_MANA));
}

// Re-runs a drill attempt on the WORLD thread once triggered logins have had
// time to land. Scheduled from the commander's event processor (map thread),
// which only queues this - group and queue work never runs on a map thread.
class RetryOperation : public PlayerbotOperation
{
public:
    RetryOperation(ObjectGuid commanderGuid, std::vector<std::string> enemyNames, std::vector<std::string> allyNames,
                   bool commanderPlays, bool commanderChases, uint8 attempt, float aggression, bool mutualKill)
        : _commanderGuid(commanderGuid), _enemyNames(std::move(enemyNames)), _allyNames(std::move(allyNames)),
          _commanderPlays(commanderPlays), _commanderChases(commanderChases), _attempt(attempt), _aggression(aggression),
          _mutualKill(mutualKill)
    {
    }

    bool Execute() override
    {
        Player* commander = ObjectAccessor::FindPlayer(_commanderGuid);
        if (!commander || !commander->IsInWorld())
            return true;

        return DrillAttempt(commander, _enemyNames, _allyNames, _commanderPlays, _commanderChases, _attempt, _aggression, _mutualKill);
    }

    ObjectGuid GetBotGuid() const override { return _commanderGuid; }
    uint32 GetPriority() const override { return 50; }
    std::string GetName() const override { return "ArenaBotsDrillRetry"; }

private:
    ObjectGuid _commanderGuid;
    std::vector<std::string> _enemyNames;
    std::vector<std::string> _allyNames;
    bool _commanderPlays;
    bool _commanderChases;
    uint8 _attempt;
    float _aggression;
    bool _mutualKill;
};

// Ports the drill's bots into the arena OURSELVES instead of waiting on
// their AI to accept the invite - the accept path runs on the bot's tick and
// refuses whole classes of world state (see Conscript). Real players are
// never in the list; they keep their enter dialog. Re-checks a few times so
// a bot that re-aggroed something between conscription and the port isn't
// stranded.
class PortEnforceOperation : public PlayerbotOperation
{
public:
    PortEnforceOperation(ObjectGuid commanderGuid, std::vector<ObjectGuid> members, BattlegroundTypeId bgTypeId,
                         uint8 arenaType, uint8 attempt)
        : _commanderGuid(commanderGuid), _members(std::move(members)), _bgTypeId(bgTypeId), _arenaType(arenaType),
          _attempt(attempt)
    {
    }

    bool Execute() override
    {
        bool allIn = true;
        for (ObjectGuid guid : _members)
        {
            Player* member = ObjectAccessor::FindPlayer(guid);
            if (!member || !member->IsInWorld() || member->InBattleground())
                continue;

            allIn = false;
            if (member->IsBeingTeleported())
                continue;  // a port is already in flight - let it land

            Conscript(member);

            WorldPacket emptyPacket;
            member->GetSession()->HandleCancelMountAuraOpcode(emptyPacket);

            // same accept the bot AI sends on WAIT_JOIN - for arenas the
            // queue id comes purely from the arena type, the bg type only
            // has to name the actual instance (AA never resolves one)
            WorldPacket packet(CMSG_BATTLEFIELD_PORT, 20);
            packet << uint8(_arenaType) << uint8(0) << uint32(_bgTypeId) << uint16(0) << uint8(1);
            member->GetSession()->QueuePacket(new WorldPacket(packet));
        }

        if (allIn || _attempt + 1 >= PORT_ENFORCE_ATTEMPTS)
            return true;

        Player* commander = ObjectAccessor::FindPlayer(_commanderGuid);
        if (!commander || !commander->IsInWorld())
            return true;

        ObjectGuid const commanderGuid = _commanderGuid;
        std::vector<ObjectGuid> members = _members;
        BattlegroundTypeId const bgTypeId = _bgTypeId;
        uint8 const arenaType = _arenaType;
        uint8 const nextAttempt = _attempt + 1;
        commander->m_Events.AddEventAtOffset(
            [commanderGuid, members, bgTypeId, arenaType, nextAttempt]()
            {
                PlayerbotWorldThreadProcessor::instance().QueueOperation(std::make_unique<PortEnforceOperation>(
                    commanderGuid, members, bgTypeId, arenaType, nextAttempt));
            },
            Milliseconds(PORT_ENFORCE_DELAY_MS));
        return true;
    }

    ObjectGuid GetBotGuid() const override { return _commanderGuid; }
    uint32 GetPriority() const override { return 50; }
    std::string GetName() const override { return "ArenaBotsDrillPortEnforce"; }

private:
    ObjectGuid _commanderGuid;
    std::vector<ObjectGuid> _members;
    BattlegroundTypeId _bgTypeId;
    uint8 _arenaType;
    uint8 _attempt;
};

bool DrillAttempt(Player* commander, std::vector<std::string> const& enemyNames,
                  std::vector<std::string> const& allyNames, bool commanderPlays, bool commanderChases,
                  uint8 attempt, float aggression, bool mutualKill)
{
    ChatHandler chat(commander->GetSession());

    if ((commanderPlays || commanderChases) && (commander->InBattleground() || commander->InBattlegroundQueue()))
    {
        chat.SendSysMessage("arenabots drill: you are already in a battleground or queue - leave first");
        return true;
    }

    std::vector<Player*> enemies;
    std::vector<Player*> allies;
    std::vector<std::string> offlineNames;

    auto resolve = [&](std::string const& name, std::vector<Player*>& out) -> bool
    {
        Player* p = ObjectAccessor::FindPlayerByName(name);
        if (!p || !p->IsInWorld())
        {
            // offline: force the login (PlayerbotHolder::AddPlayerBot is
            // re-entry safe - the botLoading guard eats repeats) and let the
            // retry pass pick the character up once it lands
            ObjectGuid guid = sCharacterCache->GetCharacterGuidByName(name);
            if (!guid)
            {
                chat.PSendSysMessage("arenabots drill: no character named {}", name);
                return false;
            }

            // The commander's own alts come up mastered (his manager); every
            // other character comes up masterless like a random bot - only
            // mastered logins have the "allowed to control" gate, and
            // IsRandomBot() can't be trusted here (it only knows the bots in
            // the CURRENT rotation, so any offline rndbot fails it)
            uint32 const masterAccount = commander->GetSession()->GetAccountId();
            uint32 const accountId = sCharacterCache->GetCharacterAccountIdByGuid(guid);
            sRandomPlayerbotMgr.AddPlayerBot(guid, accountId == masterAccount ? masterAccount : 0);
            offlineNames.push_back(name);
            return true;
        }
        if (p == commander || std::find(out.begin(), out.end(), p) != out.end())
        {
            chat.PSendSysMessage("arenabots drill: {} listed twice", name);
            return false;
        }
        if (p->InBattleground() || p->InBattlegroundQueue())
        {
            chat.PSendSysMessage("arenabots drill: {} is already in a battleground or queue", p->GetName());
            return false;
        }
        Conscript(p);
        out.push_back(p);
        return true;
    };

    for (std::string const& name : enemyNames)
        if (!resolve(name, enemies))
            return true;
    for (std::string const& name : allyNames)
    {
        if (!resolve(name, allies))
            return true;
        if (!allies.empty() && std::find(enemies.begin(), enemies.end(), allies.back()) != enemies.end())
        {
            chat.PSendSysMessage("arenabots drill: {} is on both sides", allies.back()->GetName());
            return true;
        }
    }

    if (!offlineNames.empty())
    {
        std::string waiting;
        for (std::string const& name : offlineNames)
            waiting += (waiting.empty() ? "" : ", ") + name;

        if (attempt >= DRILL_MAX_ATTEMPTS)
        {
            chat.PSendSysMessage("arenabots drill: gave up waiting for {} to log in - re-run when they are online",
                                 waiting);
            return true;
        }

        chat.PSendSysMessage("arenabots drill: logging in {} - retrying ({}/{})", waiting, attempt + 1,
                             DRILL_MAX_ATTEMPTS);

        ObjectGuid const commanderGuid = commander->GetGUID();
        std::vector<std::string> enemiesCopy = enemyNames;
        std::vector<std::string> alliesCopy = allyNames;
        commander->m_Events.AddEventAtOffset(
            [commanderGuid, enemiesCopy, alliesCopy, commanderPlays, commanderChases, attempt, aggression, mutualKill]()
            {
                PlayerbotWorldThreadProcessor::instance().QueueOperation(std::make_unique<RetryOperation>(
                    commanderGuid, enemiesCopy, alliesCopy, commanderPlays, commanderChases, uint8(attempt + 1), aggression, mutualKill));
            },
            Milliseconds(DRILL_RETRY_DELAY_MS));
        return true;
    }

    // in watch mode the ally side anchors on its own first bot - the
    // commander is a bystander whose faction and level are irrelevant. When
    // he CHASES he is on the enemy side, so the ally side anchors the same
    // way and his faction/level are checked against the enemy group instead.
    Player* const anchor = commanderPlays ? commander : allies[0];

    Player* const enemyAnchor = commanderChases ? commander : enemies[0];
    for (Player* enemy : enemies)
        if (enemy->GetTeamId() != enemyAnchor->GetTeamId())
        {
            chat.SendSysMessage("arenabots drill: enemy team must be one faction (they share a group)");
            return true;
        }
    for (Player* ally : allies)
        if (ally->GetTeamId() != anchor->GetTeamId())
        {
            chat.PSendSysMessage("arenabots drill: {} is not on {}'s faction", ally->GetName(), anchor->GetName());
            return true;
        }

    // bracket sanity: the queue silently refuses mixed-bracket groups
    Battleground* bgt = sBattlegroundMgr->GetBattlegroundTemplate(BATTLEGROUND_AA);
    if (!bgt)
    {
        chat.SendSysMessage("arenabots drill: no arena template - is the arena system enabled?");
        return true;
    }
    auto bracketOf = [&](Player* p) -> int32
    {
        PvPDifficultyEntry const* diff = GetBattlegroundBracketByLevel(bgt->GetMapId(), p->GetLevel());
        return diff ? int32(diff->GetBracketId()) : -1;
    };
    int32 const anchorBracket = bracketOf(anchor);
    auto bracketCheck = [&](std::vector<Player*> const& side) -> bool
    {
        for (Player* p : side)
            if (bracketOf(p) != anchorBracket)
            {
                // hard error: we bypass CanJoinBattlegroundQueue below, so nothing
                // downstream would catch a mixed-bracket group any more
                chat.PSendSysMessage("arenabots drill: {} (level {}) is outside {}'s level bracket", p->GetName(),
                                     p->GetLevel(), anchor->GetName());
                return false;
            }
        return true;
    };
    if (!bracketCheck(enemies) || !bracketCheck(allies))
        return true;
    if (commanderChases && bracketOf(commander) != anchorBracket)
    {
        chat.PSendSysMessage("arenabots drill: you (level {}) are outside {}'s level bracket", commander->GetLevel(),
                             anchor->GetName());
        return true;
    }

    auto ungroup = [](Player* p)
    {
        if (Group* g = p->GetGroup())
            g->RemoveMember(p->GetGUID());
    };

    // Reset the commander to solo before assembling sides. The drill triggers
    // logins for offline alts, and playerbots auto-invites a master's alts into
    // his party as they come up - so by the retry the commander leads a party
    // that is NOT the drill roster. Adopting it wholesale (enemyGroup/allyGroup
    // = commander->GetGroup()) sweeps a bot destined for the OTHER side into
    // this side's group; a single ally with a chase-only commander then never
    // hits the ungroup/regroup branch and gets queued a second time as its own
    // side, tripping BattlegroundQueue::AddGroup's already-queued ASSERT (hard
    // server crash). Stripping the party here makes each side build cleanly
    // from the named lists alone.
    if (Group* cg = commander->GetGroup())
    {
        if (cg->GetLeaderGUID() != commander->GetGUID())
        {
            chat.SendSysMessage("arenabots drill: you must lead your group (or be solo)");
            return true;
        }

        std::vector<ObjectGuid> strays;
        for (GroupReference* itr = cg->GetFirstMember(); itr != nullptr; itr = itr->next())
            if (Player* member = itr->GetSource())
                if (member != commander)
                    strays.push_back(member->GetGUID());

        for (ObjectGuid stray : strays)
            cg->RemoveMember(stray);
    }

    // enemy side: fresh group under the first name - unless the commander
    // chases, then he leads it and the enemy bots join him (his own mind,
    // their brains: the human-chaser bench)
    Group* enemyGroup = nullptr;
    if (commanderChases)
    {
        enemyGroup = commander->GetGroup();
        if (enemyGroup && enemyGroup->GetLeaderGUID() != commander->GetGUID())
        {
            chat.SendSysMessage("arenabots drill: you must lead your group (or be solo)");
            return true;
        }
        for (Player* enemy : enemies)
        {
            if (enemyGroup && enemy->GetGroup() == enemyGroup)
                continue;
            ungroup(enemy);
            if (!enemyGroup)
            {
                enemyGroup = new Group();
                if (!enemyGroup->Create(commander))
                {
                    delete enemyGroup;
                    chat.SendSysMessage("arenabots drill: failed to form your group");
                    return true;
                }
                sGroupMgr->AddGroup(enemyGroup);
            }
            if (!enemyGroup->AddMember(enemy))
            {
                chat.PSendSysMessage("arenabots drill: could not add {} to your group", enemy->GetName());
                return true;
            }
        }
    }
    else if (enemies.size() > 1)
    {
        for (Player* enemy : enemies)
            ungroup(enemy);

        enemyGroup = new Group();
        if (!enemyGroup->Create(enemies[0]))
        {
            delete enemyGroup;
            chat.SendSysMessage("arenabots drill: failed to form the enemy group");
            return true;
        }
        sGroupMgr->AddGroup(enemyGroup);
        for (size_t i = 1; i < enemies.size(); ++i)
            if (!enemyGroup->AddMember(enemies[i]))
            {
                chat.PSendSysMessage("arenabots drill: could not add {} to the enemy group", enemies[i]->GetName());
                return true;
            }
    }

    // our side: commander leads and named allies join him - unless he's
    // watching, then the ally side mirrors the enemy side (fresh group under
    // its first bot) and the commander is left out entirely
    Group* allyGroup = nullptr;
    if (commanderPlays)
    {
        allyGroup = commander->GetGroup();
        if (allyGroup && allyGroup->GetLeaderGUID() != commander->GetGUID())
        {
            chat.SendSysMessage("arenabots drill: you must lead your group (or be solo)");
            return true;
        }
        for (Player* ally : allies)
        {
            if (allyGroup && ally->GetGroup() == allyGroup)
                continue;
            ungroup(ally);
            if (!allyGroup)
            {
                allyGroup = new Group();
                if (!allyGroup->Create(commander))
                {
                    delete allyGroup;
                    chat.SendSysMessage("arenabots drill: failed to form your group");
                    return true;
                }
                sGroupMgr->AddGroup(allyGroup);
            }
            if (!allyGroup->AddMember(ally))
            {
                chat.PSendSysMessage("arenabots drill: could not add {} to your group", ally->GetName());
                return true;
            }
        }
    }
    else if (allies.size() > 1)
    {
        for (Player* ally : allies)
            ungroup(ally);

        allyGroup = new Group();
        if (!allyGroup->Create(allies[0]))
        {
            delete allyGroup;
            chat.SendSysMessage("arenabots drill: failed to form the ally group");
            return true;
        }
        sGroupMgr->AddGroup(allyGroup);
        for (size_t i = 1; i < allies.size(); ++i)
            if (!allyGroup->AddMember(allies[i]))
            {
                chat.PSendSysMessage("arenabots drill: could not add {} to the ally group", allies[i]->GetName());
                return true;
            }
    }

    // bracket from the LARGER side - that's the whole point of a 2v3
    size_t const ourSize = allies.size() + (commanderPlays ? 1 : 0);
    size_t const enemySize = enemies.size() + (commanderChases ? 1 : 0);
    size_t const largest = std::max(ourSize, enemySize);
    uint8 const arenaslot = largest <= 2 ? 0 : (largest <= 3 ? 1 : 2);

    // Queue both sides DIRECTLY (bgQueue.AddGroup + status packets, the same
    // things the join handler does after validating) instead of via
    // CMSG_BATTLEMASTER_JOIN_ARENA: CanJoinBattlegroundQueue demands the
    // group size EQUAL the arena type ("Incorrect party size for this
    // arena"), which forbids the whole point of a 2v3 drill - while the
    // queue and the match itself handle under-sized teams fine. Side effect:
    // no battlemaster needed.
    ArenaType const arenatype =
        ArenaType(largest <= 2 ? ARENA_TYPE_2v2 : (largest <= 3 ? ARENA_TYPE_3v3 : ARENA_TYPE_5v5));
    BattlegroundTypeId const bgTypeId = bgt->GetBgTypeID();
    BattlegroundQueueTypeId const bgQueueTypeId = BattlegroundMgr::BGQueueTypeId(bgTypeId, arenatype);
    BattlegroundQueue& bgQueue = sBattlegroundMgr->GetBattlegroundQueue(bgQueueTypeId);

    PvPDifficultyEntry const* bracketEntry = GetBattlegroundBracketByLevel(bgt->GetMapId(), anchor->GetLevel());
    if (!bracketEntry)
    {
        chat.PSendSysMessage("arenabots drill: no level bracket for level {}", anchor->GetLevel());
        return true;
    }

    // Enter both sides into the queue for the bookkeeping only - the queue
    // slot is what the port-accept path looks up per player
    auto queueSide = [&](Player* leader, Group* group) -> GroupQueueInfo*
    {
        GroupQueueInfo* ginfo =
            bgQueue.AddGroup(leader, group, bgTypeId, bracketEntry, arenatype, false, false, 0, 0, 0, 0);

        auto enqueue = [&](Player* member)
        {
            uint32 const queueSlot = member->AddBattlegroundQueueId(bgQueueTypeId);
            WorldPacket data;
            sBattlegroundMgr->BuildBattlegroundStatusPacket(&data, bgt, queueSlot, STATUS_WAIT_QUEUE, 0, 0, arenatype,
                                                            TEAM_NEUTRAL);
            member->SendDirectMessage(&data);
            sScriptMgr->OnPlayerJoinArena(member);
        };

        if (group)
        {
            for (GroupReference* itr = group->GetFirstMember(); itr != nullptr; itr = itr->next())
                if (Player* member = itr->GetSource())
                    enqueue(member);
        }
        else
            enqueue(leader);

        return ginfo;
    };

    GroupQueueInfo* enemyInfo = queueSide(commanderChases ? commander : enemies[0], enemyGroup);
    GroupQueueInfo* allyInfo = queueSide(commanderPlays ? commander : allies[0], allyGroup);

    // ...then be the matchmaker OURSELVES: create the arena and invite
    // exactly these two groups to it. Never ScheduleQueueUpdate here - the
    // public matchmaker's whole job is to FILL teams to bracket size, and
    // given the chance it will. Invited groups are skipped by the queue
    // updater and arenas never backfill, so the roster is sealed the moment
    // the invites go out.
    Battleground* arena = sBattlegroundMgr->CreateNewBattleground(bgTypeId, bracketEntry, arenatype, false);
    if (!arena)
    {
        chat.SendSysMessage("arenabots drill: failed to create the arena instance");
        return true;
    }

    bgQueue.InviteGroupToBG(allyInfo, arena, TEAM_ALLIANCE);
    bgQueue.InviteGroupToBG(enemyInfo, arena, TEAM_HORDE);
    arena->StartBattleground();

    // Register the concept match with the brain manager: when the gates open
    // (OnBattlegroundStart) the "with" side runs (HIDE) and the enemy side
    // chases (KILL). Bots only — a playing commander keeps his own mind.
    {
        std::vector<ObjectGuid> runnerGuids;
        std::vector<ObjectGuid> chaserGuids;
        for (Player* ally : allies)
            if (GET_PLAYERBOT_AI(ally))
                runnerGuids.push_back(ally->GetGUID());
        for (Player* enemy : enemies)
            if (GET_PLAYERBOT_AI(enemy))
                chaserGuids.push_back(enemy->GetGUID());
        if (!runnerGuids.empty() || !chaserGuids.empty())
            sArenaBrainMgr->RegisterPendingDrill(arena->GetInstanceID(), std::move(runnerGuids), std::move(chaserGuids), aggression, mutualKill);
    }

    // don't wait on the bots' own accept ticks - port them in ourselves
    // (real players are excluded and keep their enter dialog)
    std::vector<ObjectGuid> botMembers;
    for (Player* p : enemies)
        if (GET_PLAYERBOT_AI(p))
            botMembers.push_back(p->GetGUID());
    for (Player* p : allies)
        if (GET_PLAYERBOT_AI(p))
            botMembers.push_back(p->GetGUID());
    if (!botMembers.empty())
    {
        ObjectGuid const commanderGuid = commander->GetGUID();
        BattlegroundTypeId const arenaTypeId = arena->GetBgTypeID();
        uint8 const arenaTeamSize = uint8(arenatype);
        commander->m_Events.AddEventAtOffset(
            [commanderGuid, botMembers, arenaTypeId, arenaTeamSize]()
            {
                PlayerbotWorldThreadProcessor::instance().QueueOperation(std::make_unique<PortEnforceOperation>(
                    commanderGuid, botMembers, arenaTypeId, arenaTeamSize, uint8(0)));
            },
            Milliseconds(PORT_ENFORCE_DELAY_MS));
    }

    std::string enemyList;
    if (commanderChases)
        enemyList = commander->GetName();
    for (Player* enemy : enemies)
        enemyList += (enemyList.empty() ? "" : "+") + enemy->GetName();
    std::string allyList;
    if (commanderPlays)
        allyList = commander->GetName();
    for (Player* ally : allies)
        allyList += (allyList.empty() ? "" : "+") + ally->GetName();

    if (commanderPlays || commanderChases)
        chat.PSendSysMessage("arenabots drill: {} ({}) vs {} ({}) - private {} arena created, accept the enter dialog",
                             allyList, ourSize, enemyList, enemySize,
                             arenaslot == 0 ? "2v2" : (arenaslot == 1 ? "3v3" : "5v5"));
    else
        chat.PSendSysMessage(
            "arenabots drill: {} ({}) vs {} ({}) - private {} arena created - \".spect spectate {}\" to watch, "
            "\".spect leave\" to exit",
            allyList, ourSize, enemyList, enemySize, arenaslot == 0 ? "2v2" : (arenaslot == 1 ? "3v3" : "5v5"),
            allies[0]->GetName());
    LOG_INFO("arenabots", "DRILL: {} vs {} (slot {}{})", allyList, enemyList, arenaslot,
             commanderChases ? ", commander chases" : (commanderPlays ? "" : ", watch"));
    return true;
}

} // namespace

// .arenabots drill [watch] <enemy1> [enemy2 ...] [with <ally1> ...] [fight] [aggr <-1..1>]
// One-command drill setup: enemy bots regrouped under the first name and
// queued, commander + "with" allies grouped and queued. With "watch" the
// commander stays OUT of the match (both sides are bots) and can follow it
// via the core arena spectator (".spect spectate <name>"). "me" (or the
// commander's own name) in the ENEMY list puts him on the chaser side —
// human hands against the runner's brain. "fight" (or "duel") makes the
// "with" side commit to KILL too (both teams fight to win, not one fleeing);
// "aggr <-1..1>" seeds both sides' baseline temperament. Offline names are
// force-logged-in (commander's alts under his account, random bots
// masterless) and the attempt retries until they land. Bracket comes from
// the LARGER side, so 2v3 queues 3v3 skirmish.
bool HandleDrillCommand(ChatHandler* handler, char const* args)
{
    Player* commander = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
    if (!commander)
    {
        handler->SendSysMessage("arenabots drill needs an in-game character");
        return true;
    }

    auto sameName = [](std::string const& a, std::string const& b)
    {
        return a.size() == b.size()
            && std::equal(a.begin(), a.end(), b.begin(),
                          [](char x, char y) { return std::tolower(uint8(x)) == std::tolower(uint8(y)); });
    };

    std::vector<std::string> enemyNames;
    std::vector<std::string> allyNames;
    bool watch = false;
    bool chases = false;
    bool inAllies = false;
    bool leading = true;
    bool wantAggr = false;      // the token after "aggr" is its value
    float aggression = 0.0f;    // baseline temperament seeded on both drill sides (design note Part 2)
    bool mutualKill = false;    // "fight": both sides commit to KILL each other (symmetric duel)
    std::istringstream tokens(args ? args : "");
    std::string token;
    while (tokens >> token)
    {
        if (wantAggr)
        {
            aggression = std::clamp(float(std::atof(token.c_str())), -1.0f, 1.0f);
            wantAggr = false;
            continue;
        }
        if (leading && token == "watch")
        {
            watch = true;
            continue;
        }
        // "aggr <-1..1>" — flag both drill sides' baseline temperament. Anywhere
        // on the line; the next token is the value. Aggressive re-weights the
        // score registry (↑kill/cc/util, ↓surv/reserve), passive inverts.
        if (token == "aggr" || token == "aggression")
        {
            leading = false;
            wantAggr = true;
            continue;
        }
        // "fight" (or "duel") — symmetric mode: the "with" side stops fleeing
        // and commits to KILL too, so both teams fight to win. Pair with "aggr"
        // for the degree of commitment.
        if (token == "fight" || token == "duel")
        {
            leading = false;
            mutualKill = true;
            continue;
        }
        leading = false;
        if (token == "with" || token == "vs")
        {
            inAllies = token == "with";
            continue;
        }
        if (!inAllies && (token == "me" || sameName(token, commander->GetName())))
        {
            chases = true;
            continue;
        }
        (inAllies ? allyNames : enemyNames).push_back(token);
    }

    if (watch && chases)
    {
        handler->SendSysMessage("arenabots drill: you cannot watch and chase - drop one");
        return true;
    }

    if ((enemyNames.empty() && !chases) || enemyNames.size() + (chases ? 1 : 0) > 5 || allyNames.size() > 4
        || ((watch || chases) && allyNames.empty()))
    {
        handler->SendSysMessage(
            "usage: .arenabots drill [watch] <enemy1|me> [enemy2 ...] [with <ally1> ...] [fight] [aggr <-1..1>] "
            "(watch mode and chasing yourself both need a with-list; fight = both sides commit to KILL)");
        return true;
    }

    return DrillAttempt(commander, enemyNames, allyNames, !watch && !chases, chases, 0, aggression, mutualKill);
}

} // namespace Arenabots
