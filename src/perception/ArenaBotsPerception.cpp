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
#include "SpellMgr.h"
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

// Velocity EMA (drill 10, human priest): a jumping/jinking human's per-tick
// position delta reads as velocity spikes, and those poison EVERY
// TimeToClose consumer (the stealth hold/close flap, kite closing
// detection, lead pursuit). ~350ms time constant at the 100ms brain tick:
// real direction changes track within half a second; single-tick spikes
// are damped to noise.
constexpr float VEL_EMA_ALPHA = 0.3f;

// N3: the PvP trinket / Medallion spell — "removes all movement-impairing
// and loss-of-control effects." The one item answer that matters in arena.
constexpr uint32 PVP_TRINKET_SPELL = 42292;

// Weakened Soul: PW:Shield's recast-lockout debuff (15s) — its clock is what
// separates a burnable shield from a sticky one (Stage A / B4).
constexpr uint32 SPELL_WEAKENED_SOUL = 6788;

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

void Perception::Refresh(Map* map, Roster const& roster)
{
    _map = map;
    _teams[TEAM_ALLIANCE].clear();
    _teams[TEAM_HORDE].clear();
    _views.clear();
    _cover = nullptr;

    if (!map)
        return;

    _cover = CoverFor(map->GetId());

    // L0: the within-tick Player* set matching the tracks, handed to
    // BuildViews once the table is complete. Never stored past this call.
    std::vector<Player*> present;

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
        track.facing = player->GetOrientation();
        track.runSpeed = player->GetSpeed(MOVE_RUN);
        track.reachYd = ClassReachYd(player->getClass());
        track.healthPct = player->GetHealthPct() / 100.0f;
        track.maxHealth = float(std::max<uint32>(1, player->GetMaxHealth()));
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
            // Kick poker: a channel deals its effect in ticks starting at t=0,
            // so there is no bar-end to hold for — kick it on sight. A hard
            // cast pays off only on completion, so the kick is held late.
            track.castChanneled = cast->GetSpellInfo()->IsChanneled();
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
                        uint32 const rem = uint32(effect->GetBase()->GetDuration());
                        // TEMP (overlap probe): Cheap Shot is a 4s stun (Mike,
                        // live count) but the applied aura logs max=2800. Capture
                        // where 4000->2800 happens: base = the SpellInfo DBC
                        // duration (4000 => data is fine, runtime reduced it),
                        // applied max, and the DR level on the target for this
                        // spell's group (a non-zero level means a stun DR carried
                        // in and 2800 is real-on-this-target; level 0 means the
                        // reduction is a stun-duration aura/data issue, not DR).
                        if (rem > track.ccdRemainingMs)
                        {
                            track.ccdMaxMs = uint32(effect->GetBase()->GetMaxDuration());
                            track.ccdSpellId = effect->GetId();
                            track.ccdBaseMs = uint32(effect->GetSpellInfo()->GetMaxDuration());
                            DiminishingGroup const drg =
                                GetDiminishingReturnsGroupForSpell(effect->GetSpellInfo(), false);
                            track.ccdDrLevel = uint32(player->GetDiminishing(drg));
                        }
                        track.ccdRemainingMs = std::max(track.ccdRemainingMs, rem);
                        // R14: mechanics-typed breakability — fear/knockout/
                        // poly/disorient(Blind)/incapacitate(Gouge) break on
                        // damage; stuns (Cheap Shot/Kidney) are the WINDOW.
                        // The AUTHORITATIVE test is the aura's "removed by any
                        // damage" interrupt flag (same one the ability book uses
                        // for breaksOnDamage) — the mechanic whitelist alone
                        // MISSED Gouge (MECHANIC_INCAPACITATE), so a bot swung
                        // through its own Gouge and broke it in ~0.9s (drill
                        // fight-4-...71052 t=615 Gouge -> t=631 auto-attack).
                        // The flag catches every breakable CC and never a real
                        // stun; the mechanic list stays as a belt-and-braces OR.
                        uint32 const mech = effect->GetSpellInfo()->Mechanic;
                        if ((effect->GetSpellInfo()->AuraInterruptFlags & AURA_INTERRUPT_FLAG_TAKE_DAMAGE)
                            || mech == MECHANIC_FEAR || mech == MECHANIC_KNOCKOUT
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
                // Stage A (A1): the survival-side clock — the same scan, one
                // role mask wider, so enemy defensives are no longer invisible
                // to the kill-vs-control decision (ttk-mitigation-and-control).
                bool const isDefense = spec.HasRole(ROLE_SURVIVAL);
                // Lock-then-burst (Mike): a foe that can heal will heal our
                // damage back — so raw burst on a FREE healer is transient and
                // the kill-value discounts it, while a stun/silence that stops
                // the healing makes the same damage stick. Tag the capability
                // here (any heal-kind ability in its book); the engine reads
                // canHeal + "is it locked?" to price the discount.
                if (spec.HasKind(EffectKind::Heal))
                    track.canHeal = true;
                if (!isCloser && !isKick && !isAnswer && !isDefense)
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
                // Stage A (A1): survival buttons feed the mitigation clock —
                // "his next big defensive lands in N sec", the input the
                // commit-vs-control fork races against the kill clock.
                if (isDefense)
                    track.defenseReadyInSec = std::min(track.defenseReadyInSec, readySec);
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

        // Stage A (A2): the STANDING mitigation live on this unit — read off
        // its auras exactly as the self-side does (B13/B18), now for every
        // track so the eHP/TTK clock tells the truth on a shielded or
        // defended foe. Three families:
        //  - SCHOOL_ABSORB: a flat pool above the bar (PW:Shield, Ice Barrier).
        //  - MOD_DAMAGE_PERCENT_TAKEN (reductions only): combined
        //    multiplicatively, the core's own stacking (Pain Suppression,
        //    Shield Wall, Barkskin).
        //  - SCHOOL_IMMUNITY covering ALL schools: a broad damage immunity
        //    (Ice Block, Divine Shield). A magic-only immunity (Cloak of
        //    Shadows) is deliberately NOT broad, so it never reads as immune
        //    to a physical attacker — the per-school split vs the observer's
        //    damage school is a documented v1 simplification (B4's job).
        for (AuraEffect const* eff : player->GetAuraEffectsByType(SPELL_AURA_SCHOOL_ABSORB))
        {
            track.defAbsorb += float(std::max(0, eff->GetAmount()));
            track.shieldExpirySec =
                std::max(track.shieldExpirySec, float(eff->GetBase()->GetDuration()) / float(IN_MILLISECONDS));
        }

        float drMult = 1.0f;
        for (AuraEffect const* eff : player->GetAuraEffectsByType(SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN))
            if (eff->GetAmount() < 0)
                drMult *= 1.0f + float(eff->GetAmount()) / 100.0f;
        track.defDrPct = std::clamp(1.0f - drMult, 0.0f, 1.0f);

        for (AuraEffect const* eff : player->GetAuraEffectsByType(SPELL_AURA_SCHOOL_IMMUNITY))
            if ((uint32(eff->GetMiscValue()) & SPELL_SCHOOL_MASK_ALL) == SPELL_SCHOOL_MASK_ALL)
                track.defImmuneSec =
                    std::max(track.defImmuneSec, float(eff->GetBase()->GetDuration()) / float(IN_MILLISECONDS));

        // The re-shield lockout: Weakened Soul (6788) is PW:Shield's recast
        // gate — while it runs the priest cannot re-bubble. Read straight off
        // the debuff so B4 can tell a burnable shield (breakable inside this
        // clock) from a sticky one (outlives it → free re-buffer).
        if (Aura const* ws = player->GetAura(SPELL_WEAKENED_SOUL))
            track.reshieldLockSec = float(ws->GetDuration()) / float(IN_MILLISECONDS);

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
                float const rawVx = (track.pos.GetPositionX() - hist->second.pos.GetPositionX()) / dt;
                float const rawVy = (track.pos.GetPositionY() - hist->second.pos.GetPositionY()) / dt;
                track.vx = hist->second.vx + VEL_EMA_ALPHA * (rawVx - hist->second.vx);
                track.vy = hist->second.vy + VEL_EMA_ALPHA * (rawVy - hist->second.vy);
            }
        }
        _history[track.guid] = { track.pos, nowMs, track.vx, track.vy };

        _teams[team].push_back(std::move(track));
        present.push_back(player);
    }

    // L0: per-observer views over the completed track table — the honest
    // visibility boundary every scorer reads (ArenaBotsVisibleView.cpp).
    BuildViews(roster, present);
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
