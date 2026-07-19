/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsPerception.h"

#include "ArenaBotsAbilityBook.h"
#include "ArenaBotsCoverData.h"
#include "Item.h"
#include "ItemTemplate.h"
#include "Map.h"
#include "MapCollisionData.h"
#include "Player.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "Timer.h"

#include <algorithm>
#include <cmath>

namespace Arenabots
{

namespace
{
// Sight rays run at eye height, not at the feet — a ground-level ray grazes
// terrain bumps and reads walls where a standing character sees past them.
constexpr float EYE_HEIGHT = 2.0f;

// Approach rays for occupiability start this far out from the candidate.
constexpr float APPROACH_DIST = 2.0f;

// Net-dps window for the death clock.
constexpr uint32 TTD_WINDOW_MS = 3000;

// N3: the PvP trinket / Medallion spell — "removes all movement-impairing
// and loss-of-control effects." The one item answer that matters in arena.
constexpr uint32 PVP_TRINKET_SPELL = 42292;

bool HasPvpTrinketEquipped(Player* player)
{
    for (uint8 slot : { EQUIPMENT_SLOT_TRINKET1, EQUIPMENT_SLOT_TRINKET2 })
        if (Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
            if (ItemTemplate const* tmpl = item->GetTemplate())
                for (uint8 s = 0; s < MAX_ITEM_PROTO_SPELLS; ++s)
                    if (tmpl->Spells[s].SpellId == int32(PVP_TRINKET_SPELL))
                        return true;
    return false;
}
}

float ClassReachYd(uint8 cls)
{
    switch (cls)
    {
        case CLASS_HUNTER:
            return 35.0f;       // ranged autos + the shot family
        case CLASS_MAGE:
        case CLASS_WARLOCK:
        case CLASS_PRIEST:
        case CLASS_SHAMAN:
        case CLASS_DRUID:
            return 30.0f;       // the standard 3.3.5 spell range
        default:
            return 5.0f;        // melee: MELEE_CONTACT_YD, arithmetic unchanged
    }
}

bool IsRangedAutoFighter(Player* player)
{
    return player->getClass() == CLASS_HUNTER
        && player->GetWeaponForAttack(RANGED_ATTACK, true);
}

// M1: a caster kiter fights at range through HARD casts (frost mage, and
// any future caster), so it wants the SAME band-hold the hunter's H2 gave
// the ranged autos — hold the band, kite on contact, never charge to
// melee. Keyed off the BOOK, not a ranged weapon: a bot marks as a caster
// kiter when its kit carries a hostile hard cast (baseCastMs > 0) reaching
// CASTER_HARDCAST_RANGE_YD. Instants (Fire Blast) and PBAoE (Frost Nova)
// don't qualify — the band exists to protect a hard cast a melee train
// would otherwise interrupt, not to kite on-the-move spells.
static constexpr float CASTER_HARDCAST_RANGE_YD = 28.0f;

static bool IsCasterKiter(Player* player)
{
    if (!player || IsRangedAutoFighter(player))
        return false;
    AbilityBook const* book = BookFor(player);
    if (!book)
        return false;
    for (AbilitySpec const& spec : book->Specs())
        if (spec.hostile && spec.baseCastMs > 0 && spec.maxRangeYd >= CASTER_HARDCAST_RANGE_YD)
            return true;
    return false;
}

// M1/H2: the union the movement band-hold gates on — every bot whose loss
// condition is being walked into melee and whose kit reaches out of it.
// The gun-only Auto Shot servo (brain) still gates on IsRangedAutoFighter.
bool WantsRangeBand(Player* player)
{
    return IsRangedAutoFighter(player) || IsCasterKiter(player);
}

void Perception::Refresh(Map* map, Roster const& /*roster*/)
{
    _map = map;
    _teams[TEAM_ALLIANCE].clear();
    _teams[TEAM_HORDE].clear();
    _cover = nullptr;

    if (!map)
        return;

    _cover = CoverFor(map->GetId());

    uint32 const nowMs = getMSTime();
    Map::PlayerList const& players = map->GetPlayers();
    for (Map::PlayerList::const_iterator itr = players.begin(); itr != players.end(); ++itr)
    {
        Player* player = itr->GetSource();
        if (!player || !player->IsInWorld() || player->IsSpectator() || player->IsGameMaster())
            continue;

        TeamId const team = player->GetBgTeamId();
        if (team != TEAM_ALLIANCE && team != TEAM_HORDE)
            continue;

        UnitTrack track;
        track.guid = player->GetGUID();
        track.name = player->GetName();
        track.team = team;
        track.pos = player->GetPosition();
        track.runSpeed = player->GetSpeed(MOVE_RUN);
        track.reachYd = ClassReachYd(player->getClass());
        track.healthPct = player->GetHealthPct() / 100.0f;
        track.alive = player->IsAlive();
        track.ccd = player->HasUnitState(UNIT_STATE_LOST_CONTROL);
        track.stealthed = player->HasStealthAura();
        // A channel (Penance, Mind Flay, Drain, Mind Sear) lives in
        // CURRENT_CHANNELED_SPELL, not the generic slot — reading only the
        // generic slot made every channel invisible to the interrupt gate,
        // so a "perfect" kick bot never kicked a Penance. Both slots set
        // UNIT_STATE_CASTING (Unit.cpp), and GetCastTimeRemaining() returns
        // m_timer — the cast-bar countdown for a hard cast, the channel
        // countdown for a channel — so one read covers both.
        Spell* cast = player->GetCurrentSpell(CURRENT_GENERIC_SPELL);
        if (!cast)
            cast = player->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
        track.castingNow = player->HasUnitState(UNIT_STATE_CASTING) && cast;
        if (track.castingNow)
        {
            // Non-const: core GetCastTimeRemaining() is unmarked.
            track.castRemainMs = uint32(std::max(0, cast->GetCastTimeRemaining()));
            // W8/P7: identity, not just existence — the reflect play,
            // landed-only dispels, swap detection and kick-school
            // pricing all key off WHAT is cast and AT WHOM.
            track.castSpellId = cast->GetSpellInfo()->Id;
            track.castTargetGuid = cast->m_targets.GetUnitTargetGUID();
        }

        // P4: the mana war needs power on the table — no layer could see
        // it (§4.5: "the bot can literally compute this", and it couldn't).
        track.powerType = Powers(player->getPowerType());
        track.maxPower = player->GetMaxPower(track.powerType);
        track.powerPct = track.maxPower
            ? float(player->GetPower(track.powerType)) / float(track.maxPower)
            : 0.0f;

        // The CC clock (perfect info first — gate 6 degrades): the longest
        // remaining loss-of-control aura. Planners answer "where must I be
        // when this breaks", not "is he harmless right now".
        if (track.ccd)
        {
            for (AuraType type : { SPELL_AURA_MOD_FEAR, SPELL_AURA_MOD_STUN, SPELL_AURA_MOD_CONFUSE })
                for (AuraEffect const* effect : player->GetAuraEffectsByType(type))
                    if (effect->GetBase()->GetDuration() > 0)
                    {
                        track.ccdRemainingMs = std::max(track.ccdRemainingMs, uint32(effect->GetBase()->GetDuration()));
                        // R14: mechanics-typed breakability — fear/
                        // knockout(sap/gouge)/poly/disorient(Blind)
                        // break on damage; stuns are the WINDOW.
                        uint32 const mech = effect->GetSpellInfo()->Mechanic;
                        if (mech == MECHANIC_FEAR || mech == MECHANIC_KNOCKOUT
                            || mech == MECHANIC_POLYMORPH || mech == MECHANIC_SAPPED
                            || mech == MECHANIC_DISORIENTED || mech == MECHANIC_HORROR)
                            track.ccdBreakable = true;
                    }
        }

        // Kit-armed hazard clocks (A18 generalised, gate 5.3): the unit's
        // own AbilityBook answers "when do the role-tagged buttons come
        // online" for ANY class — the warrior-only rank lists are gone.
        // Stance is deliberately ignored (a warrior dances into the
        // stance his armed closer needs); an unmet rage/mana pool reads
        // NEVER (banked-now was the old semantic and rage refill is not
        // an honest clock); OPENER-role closers count only out of combat
        // (Charge's constraint — kept explicit alongside the derived
        // attr so the movement bench semantics cannot drift).
        if (AbilityBook const* book = BookFor(player))
        {
            for (AbilitySpec const& spec : book->Specs())
            {
                bool const isCloser = spec.HasRole(ROLE_CLOSER);
                bool const isKick = spec.HasRole(ROLE_INTERRUPT);
                bool const isAnswer = spec.HasRole(ROLE_ANSWER);
                if (!isCloser && !isKick && !isAnswer)
                    continue;

                float readySec = player->HasSpellCooldown(spec.spellId)
                    ? float(player->GetSpellCooldownDelay(spec.spellId)) / float(IN_MILLISECONDS)
                    : 0.0f;
                if (spec.powerCost && player->GetPower(spec.powerType) < int32(spec.powerCost))
                    readySec = UnitTrack::NEVER_SEC;
                // W4: a Juggernaut warrior's Charge is an armed in-combat
                // closer — her threat model (closer windows, A18) must
                // see it, or she treats his 25y approach as safe air.
                if (isCloser && (spec.requiresOutOfCombat || spec.HasRole(ROLE_OPENER))
                    && player->IsInCombat() && !HasIgnoreAuraState(player, spec.info, 1))
                    readySec = UnitTrack::NEVER_SEC;

                if (isCloser)
                    track.closerReadyInSec = std::min(track.closerReadyInSec, readySec);
                if (isKick && readySec < track.kickReadyInSec)
                {
                    track.kickReadyInSec = readySec;
                    track.kickLockoutMs = 4000;     // 3.3.5 school-lockout kicks; refine per-spell on demand
                }
                // P12: answer buttons (ward/BR/WotF-class) share the
                // same clock scan — forcing-vs-landing CC pricing reads
                // "his answer is down for N more seconds".
                if (isAnswer)
                    track.answerReadyInSec = std::min(track.answerReadyInSec, readySec);
            }
            track.closerReady = track.closerReadyInSec <= 0.0f;
        }

        // N3: the PvP trinket (Medallion, spell 42292) is an ITEM — it
        // lives in no spellbook, so the ROLE_ANSWER scan above never saw
        // the universal CC-break that every §5.3.4 CC plan forks on. Its
        // use registers 42292 on cooldown, readable perfect-info; fold it
        // into the same answer clock. (The per-lane split — this is a
        // universal break, not a fear-specific one — is N4's job.)
        if (HasPvpTrinketEquipped(player))
        {
            float const trinketSec = player->HasSpellCooldown(PVP_TRINKET_SPELL)
                ? float(player->GetSpellCooldownDelay(PVP_TRINKET_SPELL)) / float(IN_MILLISECONDS)
                : 0.0f;
            track.answerReadyInSec = std::min(track.answerReadyInSec, trinketSec);
            track.hasItemBreak = true;
        }

        // The death clock: net health-loss rate across TTD_WINDOW_MS. Short
        // enough to react inside one fear's worth of time, long enough that
        // a single big hit doesn't read as sustained dps.
        {
            auto& hh = _healthHist[track.guid];
            hh.push_back({ nowMs, player->GetHealth() });
            while (hh.size() > 1 && getMSTimeDiff(hh.front().timeMs, nowMs) > TTD_WINDOW_MS)
                hh.pop_front();
            if (hh.size() > 1)
            {
                float const dt = float(getMSTimeDiff(hh.front().timeMs, nowMs)) / float(IN_MILLISECONDS);
                int64 const lost = int64(hh.front().health) - int64(player->GetHealth());
                if (dt >= 0.5f && lost > 0)
                {
                    track.dps = float(lost) / dt;
                    track.ttdSec = float(player->GetHealth()) / track.dps;
                }
            }
        }

        auto hist = _history.find(track.guid);
        if (hist != _history.end() && nowMs > hist->second.timeMs)
        {
            float const dt = float(getMSTimeDiff(hist->second.timeMs, nowMs)) / float(IN_MILLISECONDS);
            if (dt > 0.0f && dt <= 1.0f)
            {
                track.vx = (track.pos.GetPositionX() - hist->second.pos.GetPositionX()) / dt;
                track.vy = (track.pos.GetPositionY() - hist->second.pos.GetPositionY()) / dt;
            }
        }
        _history[track.guid] = { track.pos, nowMs };

        _teams[team].push_back(std::move(track));
    }
}

std::span<UnitTrack const> Perception::Team(TeamId team) const
{
    if (team != TEAM_ALLIANCE && team != TEAM_HORDE)
        return {};
    return _teams[team];
}

std::span<UnitTrack const> Perception::OpponentsOf(TeamId team) const
{
    if (team == TEAM_ALLIANCE)
        return _teams[TEAM_HORDE];
    if (team == TEAM_HORDE)
        return _teams[TEAM_ALLIANCE];
    return {};
}

UnitTrack const* Perception::Track(ObjectGuid guid) const
{
    for (auto const& side : _teams)
        for (UnitTrack const& track : side)
            if (track.guid == guid)
                return &track;
    return nullptr;
}

bool Perception::RayLoS(Position const& a, Position const& b) const
{
    if (!_map)
        return true;

    return _map->isInLineOfSight(
        a.GetPositionX(), a.GetPositionY(), a.GetPositionZ() + EYE_HEIGHT,
        b.GetPositionX(), b.GetPositionY(), b.GetPositionZ() + EYE_HEIGHT,
        PHASEMASK_NORMAL, LINEOFSIGHT_ALL_CHECKS, VMAP::ModelIgnoreFlags::Nothing);
}

bool Perception::RayHit(Position const& from, Position const& to, Position& hit) const
{
    if (!_map)
        return false;

    float hx, hy, hz;
    if (!_map->GetMapCollisionData().GetStaticTree().GetObjectHitPos(
            from.GetPositionX(), from.GetPositionY(), from.GetPositionZ() + EYE_HEIGHT,
            to.GetPositionX(), to.GetPositionY(), to.GetPositionZ() + EYE_HEIGHT,
            hx, hy, hz, -0.1f))
        return false;

    hit.Relocate(hx, hy, hz - EYE_HEIGHT);
    return true;
}

bool Perception::RayOccupiable(Position const& eye, Position const& p) const
{
    if (!_map)
        return true;

    // Approach rays from four bearings: a point that ≥3 of them cannot reach
    // is inside stone — the one signal navmesh and ground-z cannot give.
    int blocked = 0;
    for (int i = 0; i < 4; ++i)
    {
        float const a = float(i) * float(M_PI_2);
        Position const start(p.GetPositionX() + std::cos(a) * APPROACH_DIST,
                             p.GetPositionY() + std::sin(a) * APPROACH_DIST,
                             p.GetPositionZ());
        if (!RayLoS(start, p))
            ++blocked;
    }
    if (blocked >= 3)
        return false;

    return RayLoS(eye, p);
}

} // namespace Arenabots
