/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsBrainMgr.h"

#include "ArenaBotsBridge.h"
#include "Battleground.h"
#include "BattlegroundMgr.h"
#include "Config.h"
#include "Item.h"
#include "Log.h"
#include "MotionMaster.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "Spell.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringFormat.h"

#include <algorithm>
#include <array>
#include <utility>

namespace Arenabots
{

BrainMgr* BrainMgr::instance()
{
    static BrainMgr instance;
    return &instance;
}

void BrainMgr::LoadConfig()
{
    _enabled = sConfigMgr->GetOption<bool>("ArenaBots.Enable", true);
    _tickMs = std::clamp(sConfigMgr->GetOption<uint32>("ArenaBots.Brain.TickMs", 100), 50u, 200u);

    if (_drillBrain)
        _drillBrain->SetTickMs(_tickMs);
    for (auto& [id, brain] : _brains)
        brain->SetTickMs(_tickMs);

    LOG_INFO("arenabots", "brainmgr: config loaded (enabled={}, tick={}ms)", _enabled, _tickMs);
}

void BrainMgr::Update(uint32 diff)
{
    if (!_enabled)
        return;

    // Complete any teardown a re-entrant OnArenaEnd deferred out of a brain's
    // own tick — done here, before the loop, so no brain's Update is on the
    // stack when its unique_ptr (and roster) is freed.
    PurgeRetiring();

    _inBrainUpdate = true;
    if (_drillBrain)
        _drillBrain->Update(diff);

    for (auto& [id, brain] : _brains)
        brain->Update(diff);
    _inBrainUpdate = false;
}

ArenaBrain* BrainMgr::DrillBrain()
{
    if (!_drillBrain)
    {
        _drillBrain = std::make_unique<ArenaBrain>(0);
        _drillBrain->SetTickMs(_tickMs);
    }
    return _drillBrain.get();
}

ArenaBrain* BrainMgr::BrainOf(ObjectGuid guid)
{
    if (_drillBrain && _drillBrain->IsControlled(guid))
        return _drillBrain.get();

    for (auto& [id, brain] : _brains)
        if (brain->IsControlled(guid))
            return brain.get();

    return nullptr;
}

void BrainMgr::ObserveDamage(Unit* attacker, Unit* victim, uint32 damage)
{
    if (_drillBrain)
        _drillBrain->ObserveDamage(attacker, victim, damage);

    for (auto& [id, brain] : _brains)
        brain->ObserveDamage(attacker, victim, damage);
}

void BrainMgr::RegisterPendingDrill(uint32 instanceId, std::vector<ObjectGuid> runners, std::vector<ObjectGuid> chasers,
    float aggression, bool mutualKill)
{
    LOG_INFO("arenabots", "brainmgr: drill match pending on instance {} ({} runners, {} chasers, aggression={:+.2f}, mutualKill={})",
        instanceId, runners.size(), chasers.size(), aggression, mutualKill);
    _pending[instanceId] = PendingMatch{ std::move(runners), std::move(chasers), aggression, mutualKill };
}

// The hard AI handoff, per bot: playerbots suspended FIRST (the authority
// precondition — nothing else may write to the MotionMaster), motion cleared,
// Chasers mix the sim's three hunter brains in listed order — the pincer
// emerges from the mix, not from coordination code.
static constexpr std::array<std::pair<ChaseStyle, char const*>, 3> CHASE_STYLES = { {
    { ChaseStyle::DIRECT,    "direct" },
    { ChaseStyle::INTERCEPT, "intercept" },
    { ChaseStyle::LEAD,      "lead" },
} };

namespace
{
    // R8 harness poison curation. The playerbots apply the PvE set (Instant MH
    // + Deadly OH); a control rogue in PvP wants Wound (MH, -50% healing — the
    // Mortal-Strike job) + Crippling (OH, the snare that keeps kill targets in
    // the cleave's reach). Applied at warmup adopt while playerbots are already
    // suspended, so it sticks for the match. Casting the poison spell with the
    // weapon as the item target uses the core's own temp-enchant path — no
    // hardcoded enchant ids, correct rank per level, overriding the PvE poison.
    // (The higher-difficulty Mind-numbing "dagger-swap" cheat — apply it vs
    // casters with no real OH swap — is a future difficulty knob, not here.)
    constexpr uint32 SPELL_CRIPPLING_POISON = 3408;

    uint32 WoundPoisonForLevel(uint8 level)
    {
        if (level >= 78) return 57978;   // Wound Poison VII
        if (level >= 72) return 57977;   // VI
        if (level >= 64) return 27188;   // V
        if (level >= 56) return 13227;   // IV
        if (level >= 48) return 13226;   // III
        if (level >= 40) return 13225;   // II
        if (level >= 32) return 13219;   // I
        return 0;                        // too low to carry Wound Poison
    }

    void ApplyPoisonToSlot(Player* bot, uint32 spellId, uint8 equipSlot)
    {
        if (!spellId)
            return;
        Item* weapon = bot->GetItemByPos(INVENTORY_SLOT_BAG_0, equipSlot);
        if (!weapon)
            return;
        SpellInfo const* spellInfo = sSpellMgr->GetSpellInfo(spellId);
        if (!spellInfo)
            return;
        Spell* spell = new Spell(bot, spellInfo, TRIGGERED_FULL_MASK);
        SpellCastTargets targets;
        targets.SetItemTarget(weapon);
        spell->prepare(&targets);
    }

    void CurateRoguePoisons(Player* bot)
    {
        if (!bot || bot->getClass() != CLASS_ROGUE)
            return;
        ApplyPoisonToSlot(bot, WoundPoisonForLevel(bot->GetLevel()), EQUIPMENT_SLOT_MAINHAND);
        ApplyPoisonToSlot(bot, SPELL_CRIPPLING_POISON, EQUIPMENT_SLOT_OFFHAND);
    }
}

// Suspend playerbots + adopt (or re-role) one bot. The map guard is the
// same one the gate pass used: at warmup arrival the bot is on the arena
// map, but a straggler ported late may not be — false means "not yet, try
// again at the gate".
bool BrainMgr::AdoptOne(ArenaBrain* brain, Battleground* bg, ObjectGuid guid,
    Objective objective, ObjectGuid focus, ChaseStyle style, float aggression)
{
    Player* bot = ObjectAccessor::FindPlayer(guid);
    if (!bot || !bot->IsInWorld() || bot->GetMapId() != bg->GetMapId())
        return false;

    if (!brain->IsControlled(guid))
    {
        Bridge::SuspendPlayerbotAi(bot);
        bot->GetMotionMaster()->Clear();
        bot->GetMotionMaster()->MoveIdle();
        brain->Adopt(bot);
        CurateRoguePoisons(bot);        // R8: override the PvE poison set (Wound MH + Crippling OH)
    }
    brain->AssignRole(guid, objective, focus, bot->GetBgTeamId(),
        objective == Objective::KILL ? style : ChaseStyle::DIRECT, aggression);
    return true;
}

// The bot ARRIVES in the holding area (OnBattlegroundAddPlayer, gates still
// closed): the moment to take it off playerbots, before the module can do
// anything wrong in the start area (field: wrong poisons, no gate buffs).
// It stands in a HOLD — movement returns no order, so the core's own
// start-position keeper never fights us — and OnArenaStart flips it to its
// real KILL/HIDE role when the gates open.
void BrainMgr::OnArenaWarmupArrival(Battleground* bg, Player* player)
{
    if (!_enabled || !player)
        return;

    auto pend = _pending.find(bg->GetInstanceID());
    if (pend == _pending.end())
        return;

    ObjectGuid const guid = player->GetGUID();
    bool const isRunner = std::find(pend->second.runners.begin(), pend->second.runners.end(), guid)
        != pend->second.runners.end();
    bool const isChaser = std::find(pend->second.chasers.begin(), pend->second.chasers.end(), guid)
        != pend->second.chasers.end();
    if (!isRunner && !isChaser)
        return;     // a real player or an untracked bot keeps its own mind

    auto brainItr = _brains.find(bg->GetInstanceID());
    if (brainItr == _brains.end())
    {
        auto brain = std::make_unique<ArenaBrain>(bg->GetInstanceID());
        brain->SetTickMs(_tickMs);
        brainItr = _brains.emplace(bg->GetInstanceID(), std::move(brain)).first;
        _matchTypes[bg->GetInstanceID()] = uint32(bg->GetBgTypeID());
    }

    // HOLD until the gates open: stand, own the bot, do OOC setup the kit
    // can express. No fight log yet — the match starts at the gate.
    if (AdoptOne(brainItr->second.get(), bg, guid, Objective::HOLD, ObjectGuid::Empty, ChaseStyle::DIRECT, pend->second.aggression))
        LOG_INFO("arenabots", "brainmgr: warmup adopt {} ({}) on instance {} — playerbots suspended, holding",
            player->GetName(), isRunner ? "runner" : "chaser", bg->GetInstanceID());
}

// then re-roled to its standing objective. Most bots are already adopted
// (warmup arrival); a straggler ported in after the gates opened is picked
// up here for the first time.
void BrainMgr::OnArenaStart(Battleground* bg)
{
    if (!_enabled)
        return;

    auto pend = _pending.find(bg->GetInstanceID());
    if (pend == _pending.end())
    {
        // Every arena start leaves a trace — a silently-missed handoff must
        // never again read as "playerbots was still active" with no log.
        LOG_INFO("arenabots", "brainmgr: arena instance {} started with no pending drill ({} pending) — playerbots keeps it",
            bg->GetInstanceID(), _pending.size());
        return;
    }

    // The brain usually already exists from the warmup arrivals; create it
    // now only if no pending bot ever arrived to trigger it.
    auto brainItr = _brains.find(bg->GetInstanceID());
    if (brainItr == _brains.end())
    {
        auto brain = std::make_unique<ArenaBrain>(bg->GetInstanceID());
        brain->SetTickMs(_tickMs);
        brainItr = _brains.emplace(bg->GetInstanceID(), std::move(brain)).first;
        _matchTypes[bg->GetInstanceID()] = uint32(bg->GetBgTypeID());
    }
    ArenaBrain* brain = brainItr->second.get();

    ObjectGuid const runnerFocus = pend->second.runners.empty()
        ? ObjectGuid::Empty
        : pend->second.runners.front();
    ObjectGuid const chaserFocus = pend->second.chasers.empty()
        ? ObjectGuid::Empty
        : pend->second.chasers.front();
    bool const mutual = pend->second.mutualKill;    // symmetric duel: both sides commit to KILL

    std::string notes = Acore::StringFormat("drill map={} instance={}", bg->GetMapId(), bg->GetInstanceID());

    auto roleSide = [&](std::vector<ObjectGuid> const& guids, Objective objective, ObjectGuid focus, char const* role)
    {
        uint32 slot = 0;
        for (ObjectGuid guid : guids)
        {
            auto const& [style, styleName] = CHASE_STYLES[slot++ % CHASE_STYLES.size()];
            if (!AdoptOne(brain, bg, guid, objective, focus, style, pend->second.aggression))
            {
                LOG_ERROR("arenabots", "brainmgr: {} bot {} is not in the arena at start — NOT adopted (it will act on playerbots AI)",
                    role, guid.ToString());
                continue;
            }
            Player* bot = ObjectAccessor::FindPlayer(guid);
            if (objective == Objective::KILL)
                notes += Acore::StringFormat(" {}={}[{}]", role, bot->GetName(), styleName);
            else
                notes += Acore::StringFormat(" {}={}", role, bot->GetName());
        }
    };

    // Mutual-fight mode: both sides commit to KILL, each focusing the other
    // side's first bot — the symmetric "both committed" duel. Otherwise the
    // classic asymmetric chase: runners HIDE, chasers KILL the runner focus.
    roleSide(pend->second.runners, mutual ? Objective::KILL : Objective::HIDE,
        mutual ? chaserFocus : ObjectGuid::Empty, "runner");
    roleSide(pend->second.chasers, Objective::KILL, runnerFocus, "chaser");

    brain->OpenFightLog(bg->GetInstanceID(), notes);
    LOG_INFO("arenabots", "brainmgr: match brain LIVE on instance {} — {}", bg->GetInstanceID(), notes);

    _pending.erase(pend);
}

void BrainMgr::OnArenaEnd(Battleground* bg)
{
    uint32 const instanceId = bg->GetInstanceID();
    _pending.erase(instanceId);

    auto itr = _brains.find(instanceId);
    if (itr == _brains.end())
        return;

    // A controlled bot's finisher can end the match from inside this brain's
    // own Update (EndBattleground -> OnBattlegroundEnd fires synchronously).
    // Releasing the roster and erasing the brain here would free the very
    // container being iterated up the stack (crash: ArenaBrain::Update over a
    // freed _roster). Defer the teardown to the next safe tick; the brain is
    // flagged so it stops ticking in the meantime.
    if (_inBrainUpdate)
    {
        itr->second->MarkRetiring();
        _retiring.insert(instanceId);
        return;
    }

    RetireBrain(instanceId);
}

void BrainMgr::RetireBrain(uint32 instanceId)
{
    auto itr = _brains.find(instanceId);
    if (itr == _brains.end())
        return;

    ArenaBrain* brain = itr->second.get();
    for (ObjectGuid guid : brain->ControlledGuids())
    {
        brain->Release(guid);

        // March the bots straight out of the arena rather than parking them on
        // the WAIT_LEAVE score screen for the 2-minute auto-remove: the
        // instance stays occupied until every participant leaves, which blocks
        // queuing the next drill. Playerbots stays SUSPENDED (via _frozen)
        // until the core ports each bot out, where OnPlayerRemovedFromArena
        // resumes its AI — so nothing brawls in the corpse of the match on the
        // way out. Dead losers are stood up first: LeaveBattleground on a
        // corpse would strand a ghost at the entry point.
        _frozen[guid] = instanceId;
        if (Player* bot = ObjectAccessor::FindPlayer(guid))
        {
            if (!bot->IsAlive())
            {
                bot->ResurrectPlayer(1.0f);
                bot->SpawnCorpseBones();
            }
            bot->GetMotionMaster()->Clear();
            bot->GetMotionMaster()->MoveIdle();
            bot->StopMoving();
            bot->LeaveBattleground();
        }
    }

    brain->CloseFightLog();
    _brains.erase(itr);
    _matchTypes.erase(instanceId);
    _retiring.erase(instanceId);
    LOG_INFO("arenabots", "brainmgr: match brain retired on instance {}", instanceId);
}

void BrainMgr::PurgeRetiring()
{
    if (_retiring.empty())
        return;

    // RetireBrain erases from _retiring; iterate a snapshot.
    std::vector<uint32> ids(_retiring.begin(), _retiring.end());
    for (uint32 id : ids)
        RetireBrain(id);
    _retiring.clear();
}

void BrainMgr::OnPlayerRemovedFromArena(Battleground* bg, Player* player)
{
    auto itr = _frozen.find(player->GetGUID());
    if (itr == _frozen.end() || itr->second != bg->GetInstanceID())
        return;

    _frozen.erase(itr);
    Bridge::ResumePlayerbotAi(player);
    LOG_INFO("arenabots", "brainmgr: {} unfrozen leaving instance {}", player->GetName(), bg->GetInstanceID());
}

void BrainMgr::OnArenaDestroyed(Battleground* bg)
{
    OnArenaEnd(bg);

    // Backstop: a suspended bot outliving its arena is a zombie with no
    // owner — resume anyone the per-player removal hook somehow missed.
    for (auto itr = _frozen.begin(); itr != _frozen.end();)
    {
        if (itr->second != bg->GetInstanceID())
        {
            ++itr;
            continue;
        }

        if (Player* bot = ObjectAccessor::FindPlayer(itr->first))
        {
            Bridge::ResumePlayerbotAi(bot);
            LOG_INFO("arenabots", "brainmgr: {} unfrozen at destroy of instance {}", bot->GetName(), bg->GetInstanceID());
        }
        itr = _frozen.erase(itr);
    }
}

uint32 BrainMgr::EndDrillMatches()
{
    // EndBattleground / LeaveBattleground fire our end hooks synchronously,
    // which mutate _brains/_matchTypes — walk copies.
    std::vector<std::pair<uint32, uint32>> live(_matchTypes.begin(), _matchTypes.end());
    LOG_INFO("arenabots", "brainmgr: endmatch — {} tracked match(es), {} live brain(s)", live.size(), _brains.size());

    uint32 ended = 0;
    for (auto const& [instanceId, typeId] : live)
    {
        Battleground* bg = sBattlegroundMgr->GetBattleground(instanceId, BattlegroundTypeId(typeId));
        if (!bg)
        {
            // Typed lookup missed — search every type before giving up.
            bg = sBattlegroundMgr->GetBattleground(instanceId, BATTLEGROUND_TYPE_NONE);
            LOG_INFO("arenabots", "brainmgr: endmatch — typed lookup (type {}) missed instance {}, TYPE_NONE {}",
                typeId, instanceId, bg ? "found it" : "missed too");
        }

        if (bg && bg->GetStatus() != STATUS_WAIT_LEAVE)
        {
            // Roster before EndBattleground — its end hook retires the brain.
            std::vector<ObjectGuid> roster;
            if (auto b = _brains.find(instanceId); b != _brains.end())
                roster = b->second->ControlledGuids();

            LOG_INFO("arenabots", "brainmgr: endmatch — instance {} (status {}) ending in a draw", instanceId, uint32(bg->GetStatus()));
            bg->EndBattleground(TEAM_NEUTRAL);

            // March the bots straight out. A drawn arena otherwise sits in
            // WAIT_LEAVE for the 2-minute auto-remove, and the freshly
            // resumed playerbots AI spends it brawling in the corpse of the
            // match (field report: one died, "now they're stuck").
            for (ObjectGuid guid : roster)
            {
                Player* bot = ObjectAccessor::FindPlayer(guid);
                if (!bot || !bot->InBattleground())
                    continue;

                if (!bot->IsAlive())
                {
                    bot->ResurrectPlayer(1.0f);
                    bot->SpawnCorpseBones();
                }
                bot->LeaveBattleground();
                LOG_INFO("arenabots", "brainmgr: endmatch — marched {} out of instance {}", bot->GetName(), instanceId);
            }

            ++ended;
            continue;
        }

        // Last resort: no battleground object reachable, but the brain holds
        // the actual players — march every controlled bot out. An emptied
        // arena ends itself through core logic, firing the normal teardown.
        auto itr = _brains.find(instanceId);
        if (itr == _brains.end())
        {
            LOG_ERROR("arenabots", "brainmgr: endmatch — instance {} has no bg AND no brain; dropping tracking", instanceId);
            _matchTypes.erase(instanceId);
            continue;
        }

        LOG_INFO("arenabots", "brainmgr: endmatch — instance {} unreachable via mgr; forcing bots to leave", instanceId);
        for (ObjectGuid guid : itr->second->ControlledGuids())
            if (Player* bot = ObjectAccessor::FindPlayer(guid))
                if (bot->InBattleground())
                    bot->LeaveBattleground();
        ++ended;
    }
    return ended;
}

} // namespace Arenabots
