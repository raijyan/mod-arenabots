/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#include "ArenaBotsBrain.h"

#include "ArenaBotsAbilityBook.h"
#include "Chat.h"
#include "Log.h"
#include "Map.h"
#include "MotionMaster.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "Spell.h"
#include "StringFormat.h"
#include "Timer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace Arenabots
{

void ArenaBrain::Update(uint32 diff)
{
    // The match ended from inside this brain's own tick (a controlled bot's
    // cast landed the finisher). BrainMgr will tear the brain down on the
    // next safe tick; do not touch the roster it is about to free.
    if (_retiring)
        return;

    if (_roster.empty())
        return;

    _timer += diff;
    if (_timer < _tickMs)
    {
        // Between ticks: the cast pump (the queue — the world loop runs
        // ~every ms, so an armed order fires the moment its clocks open
        // instead of waiting out the tick quantum).
        for (auto& [guid, state] : _roster)
            if (state.order.cast.active)
                if (Player* bot = ObjectAccessor::FindPlayer(guid))
                    if (bot->IsInWorld() && bot->IsAlive())
                        _castExec.Pump(bot, state.order, _log);
        return;
    }

    _timer = 0;
    Think();
}

namespace
{
// H1 — Auto Shot. Not a button, a standing auto-repeat (spell 75) the core
// itself re-fires off the ranged weapon timer. VERIFIED on our core
// (Unit.cpp _UpdateAutoRepeatSpell): Auto Shot is exempt from the moving
// interrupt — it keeps firing on the run so long as CheckCast (facing,
// range, LoS, ammo) passes at each timer tick. So no stutter-step servo is
// needed here: the servo reduces to arming the repeat and keeping the
// facing honest while the movement layer holds the band.
constexpr uint32 AUTO_SHOT_SPELL = 75;

// Inside this the shot fails TOO_CLOSE and hands are the better weapon —
// matches the movement layer's dead ring (the kite leg is already pulling
// out; swing while it does).
constexpr float RANGED_SWING_MIN_YD = 8.0f;

char ObjectiveTag(Objective objective)
{
    switch (objective)
    {
        case Objective::HOLD:     return 'O';
        case Objective::HIDE:     return 'H';
        case Objective::PEEL:     return 'P';
        case Objective::PRESSURE: return 'R';
        case Objective::KILL:     return 'K';
        case Objective::ESCAPE:   return 'E';
    }
    return '?';
}
}

void ArenaBrain::Think()
{
    Map* map = nullptr;
    for (auto& [guid, state] : _roster)
    {
        if (Player* bot = ObjectAccessor::FindPlayer(guid))
        {
            if (bot->IsInWorld())
            {
                map = bot->GetMap();
                break;
            }
        }
    }

    _perception.Refresh(map, _roster);
    PerceptionView view = _difficulty.FilterPerception(_perception);

    // B14: CC ground truth, transition-filtered — one line per control
    // gain/drop per player, with the clock. Cheap (bool per track) and
    // permanently useful (the CC-chain workstream reads the same events).
    if (_log.IsOpen())
        for (TeamId side : { TEAM_ALLIANCE, TEAM_HORDE })
            for (UnitTrack const& track : _perception.Team(side))
            {
                bool& last = _lastCcd[track.guid];
                if (track.ccd != last)
                {
                    last = track.ccd;
                    _log.Event("CC", Acore::StringFormat(
                        "name={} on={} remain={}ms max={}ms base={}ms dr={} spell={}",
                        track.name, uint32(track.ccd), track.ccdRemainingMs,
                        track.ccdMaxMs, track.ccdBaseMs, track.ccdDrLevel, track.ccdSpellId));
                }
            }

    // Aura gain/loss transitions — one AURA event per aura applied/faded per
    // player. Mirrors the CC diff: a per-tick set diff, so the steady-state
    // passive/item auras log once (first sighting) then fall silent and only
    // real changes surface. This is the line that would have settled "was the
    // rogue stealthed?" — a gate-applied stealth casts no spell, so the gain
    // at match open and the loss when the opener breaks it are the only trail.
    if (_log.IsOpen())
        for (TeamId side : { TEAM_ALLIANCE, TEAM_HORDE })
            for (UnitTrack const& track : _perception.Team(side))
            {
                Player* p = ObjectAccessor::FindPlayer(track.guid);
                if (!p)
                    continue;
                std::unordered_set<uint32> cur;
                for (auto const& pair : p->GetAppliedAuras())
                    cur.insert(pair.first);
                std::unordered_set<uint32>& prev = _lastAuras[track.guid];
                for (uint32 id : cur)
                    if (!prev.contains(id))
                        _log.Event("AURA", Acore::StringFormat("name={} gain={}", track.name, id));
                for (uint32 id : prev)
                    if (!cur.contains(id))
                        _log.Event("AURA", Acore::StringFormat("name={} lose={}", track.name, id));
                prev = std::move(cur);
            }

    // GATE 5: team decisions rewrite every Directive.
    _teamPlay.Decide(view, _roster);

    bool const logging = _log.IsOpen();
    std::vector<BotTickRecord> records;
    if (logging)
        records.reserve(_roster.size());

    for (auto& [guid, state] : _roster)
    {
        Player* bot = ObjectAccessor::FindPlayer(guid);
        if (!bot || !bot->IsInWorld())
            continue;

        // Run 18: the dead don't plan. Only the EXECUTORS were alive-gated,
        // so a dead bot's corpse ran the full beam search for 29 seconds
        // (planScore ticking, CC-PASS firing on a 0-mana corpse). Orders
        // clear so nothing stale fires on a resurrect; the tick record
        // stays — the replay needs the body.
        if (!bot->IsAlive())
        {
            state.order.move.active = false;
            state.order.cast = CastOrder();
            if (logging)
                records.push_back(MakeRecord(bot, state));
            continue;
        }

        // A drill against a HUMAN runner registers no bot runners, so KILL
        // directives arrive with an empty focus (three warriors idling in
        // the doorway) — and a focus can die mid-match. Resolve to the
        // nearest live opponent; TeamPlay owns real focus selection at
        // gate 5. Movement, the closer kit and the swing loop all read
        // this one field.
        if (state.directive.objective == Objective::KILL)
        {
            UnitTrack const* focus = state.directive.focus.IsEmpty()
                ? nullptr
                : _perception.Track(state.directive.focus);
            if (!focus || !focus->alive || focus->team == state.team)
            {
                float best = std::numeric_limits<float>::max();
                for (UnitTrack const& enemy : _perception.OpponentsOf(state.team))
                {
                    if (!enemy.alive)
                        continue;
                    float const d = bot->GetExactDist2d(&enemy.pos);
                    if (d < best)
                    {
                        best = d;
                        state.directive.focus = enemy.guid;
                    }
                }
            }
        }

        // Gate-1 regression drill: the orbit carrot overrides the planner.
        if (state.order.orbiting)
            ThinkOrbit(bot, state.order);
        else
            state.order.move = _movePlanner.Plan(bot, state, view);        // GATE 3

        // Test 1 telemetry: one EQS line per positioning commit — where she
        // committed and what the score saw (the drill loop's diagnosis line).
        if (state.eqs.fresh)
        {
            if (logging)
                _log.Event("EQS", Acore::StringFormat(
                    "bot={} mode={} x={:.1f} y={:.1f} bearing={:.0f} score={:.2f} exp={:.2f} novel={} cands={}",
                    bot->GetName(), state.eqs.mode, state.eqs.x, state.eqs.y,
                    state.eqs.bearingDeg, state.eqs.score, state.eqs.exposure,
                    uint32(state.eqs.novelPath), uint32(state.eqs.candidates)));
            state.eqs.fresh = false;
        }

        state.order.cast = _castPlanner.Plan(bot, state, view, _log);      // GATE 2

        // Choke point OUT: difficulty may delay/perturb/veto (identity now).
        _difficulty.FilterOrders(getMSTime(), guid, state.order, _log);

        if (bot->IsAlive())
        {
            _moveExec.Execute(bot, state.order, _log);
            _castExec.Execute(bot, state.order, _log);                     // GATE 2

            // Chasers fight with their hands too: keep the melee swing loop
            // on the focus — real damage in makes the runner's death clock
            // (and the scream's value) mean something, and swings feed the
            // warriors' rage economy. Movement stays OURS; Attack() only
            // sets the victim and swing timer.
            if (state.directive.objective == Objective::KILL && !bot->HasUnitState(UNIT_STATE_LOST_CONTROL))
                if (Player* focus = ObjectAccessor::FindPlayer(state.directive.focus))
                    if (focus->IsInWorld() && focus->IsAlive())
                    {
                        // H1: the ranged fighter's swing loop. Victim latch
                        // WITHOUT the melee charge, the auto-repeat armed
                        // (and re-aimed on focus swaps — the standing
                        // repeat keeps its old target otherwise), facing
                        // held whenever the arc would eat the next shot.
                        if (IsRangedAutoFighter(bot) && bot->GetExactDist2d(focus) > RANGED_SWING_MIN_YD)
                        {
                            if (bot->GetVictim() != focus)
                                bot->Attack(focus, false);

                            Spell* repeat = bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL);
                            if ((!repeat || repeat->m_targets.GetUnitTargetGUID() != focus->GetGUID())
                                && !bot->HasUnitState(UNIT_STATE_CASTING) && bot->HasSpell(AUTO_SHOT_SPELL))
                                bot->CastSpell(focus, AUTO_SHOT_SPELL, false);

                            // Run-18 machinery: SetInFront writes the
                            // orientation the shot's CheckCast reads even
                            // mid-move; the spline call handles the
                            // planted case (band hold) for the client.
                            if (!bot->HasUnitState(UNIT_STATE_CASTING)
                                && !bot->HasInArc(2.0f * float(M_PI) / 3.0f, focus))
                            {
                                bot->SetInFront(focus);
                                bot->SetFacingToObject(focus);
                            }

                            // Run 20 (AUTO-MISS's first catch, result=51):
                            // the run-18 "no servo needed" claim was HALF
                            // right — _UpdateAutoRepeatSpell keeps the
                            // repeat armed while moving, but the per-shot
                            // CheckCast refuses IsAutoRepeat()+moving
                            // (Spell.cpp SPELL_FAILED_MOVING). The stutter-
                            // step lives after all: when the timer is ready
                            // and the shot would land (sight, range), plant
                            // for it — the shot fires within the world
                            // tick, the next brain tick resumes the path,
                            // and the move executor forgives the re-issue.
                            if (repeat && bot->isAttackReady(RANGED_ATTACK)
                                && bot->GetExactDist2d(focus) <= 35.0f
                                && _perception.RayLoS(bot->GetPosition(), focus->GetPosition()))
                            {
                                bot->StopMoving();
                                state.order.lostControl = true;
                            }

                            // Run 19: the gun was silent for 74 seconds and
                            // no field could say why — timer ready, repeat
                            // armed, arc green, zero shots (the pillar
                            // merry-go-round refusing LINE_OF_SIGHT at
                            // every timer tick). Surface the silent
                            // refusal, transition-filtered like CAST fails.
                            if (repeat && bot->isAttackReady(RANGED_ATTACK))
                            {
                                SpellCastResult const res = repeat->CheckCast(true);
                                uint32 const code = res == SPELL_CAST_OK ? 0 : uint32(res) + 1;
                                uint32& last = _lastAutoMiss[bot->GetGUID()];
                                if (code != last)
                                {
                                    last = code;
                                    if (code && _log.IsOpen())
                                        _log.Event("AUTO-MISS", Acore::StringFormat(
                                            "bot={} result={}", bot->GetName(), uint32(res)));
                                }
                            }
                        }
                        else if (bot->HasStealthAura() && bot->GetShapeshiftForm() != FORM_SHADOW_DANCE)
                        {
                            // R1: the STEALTH HOLD — the unconditional
                            // swing latch revealed the rogue in the gate
                            // phase and ate every Vanish ~50ms after
                            // purchase (a 2-minute cooldown converted to
                            // one brain tick). Stealth means hands off:
                            // drop any standing latch and let the kit's
                            // openers spend the stealth. Shadow Dance is
                            // explicitly NOT a hold — Dance wants autos
                            // rolling.
                            if (bot->GetVictim())
                                bot->AttackStop();
                        }
                        else if (UnitTrack const* ft = _perception.Track(focus->GetGUID());
                            ft && ft->ccd && ft->ccdBreakable && ft->ccdRemainingMs > 0)
                        {
                            // Gouge/Sap/Blind law (Mike): a BREAKABLE
                            // incapacitate breaks on ANY damage, so a white
                            // swing through our own Gouge spends it in ~0.1s —
                            // 45 energy for a fraction-second "kick" (drill
                            // fight-4-...69954: Gouge landed t=493, our auto
                            // broke it t=495). Sit the autos out so it rides the
                            // full 4s: energy regens ~40 back (net ~5), it pads
                            // time until Kidney is up, and Layer C walks us
                            // behind for a rear Backstab as it expires. An
                            // UNBREAKABLE stun (Cheap Shot/Kidney) is NOT
                            // ccdBreakable, so the Dance-burst autos are
                            // untouched — this only holds hands off breakable CC.
                            if (bot->GetVictim())
                                bot->AttackStop();
                        }
                        else
                        {
                            // B15: fear/confuse (SetControlled) clears
                            // UNIT_STATE_MELEE_ATTACKING but KEEPS m_attacking,
                            // and nothing core-side ever re-adds the state — so
                            // a victim-equality guard alone wedges the swing
                            // loop off forever after the first scream. Attack()
                            // on the unchanged victim just restores the state.
                            if (bot->GetVictim() != focus || !bot->HasUnitState(UNIT_STATE_MELEE_ATTACKING))
                                bot->Attack(focus, true);

                            // B9: a chaser HOLDING at reach no longer has the
                            // spline steering his orientation — keep him faced
                            // on the orbiting target or every auto whiffs the
                            // arc check (the zero-damage jiggle's other half).
                            if (!bot->HasUnitState(UNIT_STATE_CASTING) && bot->IsWithinMeleeRange(focus)
                                && !bot->HasInArc(float(M_PI) * 0.5f, focus))
                                bot->SetFacingToObject(focus);
                        }
                    }
        }

        if (logging)
            records.push_back(MakeRecord(bot, state));
    }

    ++_tickNo;
    if (logging)
        _log.Tick(_tickNo, records);
}

// One bot's line in the replay: position + ordered coordinate + the truth
// metrics ("the target never moved" must be a one-glance diagnosis).
BotTickRecord ArenaBrain::MakeRecord(Player* bot, BotState const& state)
{
    BotTickRecord rec;
    rec.bot = bot->GetGUID();
    rec.name = bot->GetName();
    rec.objective = ObjectiveTag(state.directive.objective);
    rec.pos = bot->GetPosition();
    rec.orderedDest = state.order.move.dest;
    rec.orderActive = state.order.move.active;
    rec.mmType = uint32(bot->GetMotionMaster()->GetCurrentMovementGeneratorType());
    rec.castOrderSpell = state.order.cast.spellId;
    rec.firedKitEntry = state.order.cast.kitEntry;
    rec.ordersIssued = state.order.ordersIssued;
    rec.reasserts = state.order.reasserts;
    rec.healthPct = bot->GetHealthPct() / 100.0f;
    rec.stealthed = bot->HasStealthAura();
    rec.inCombat = bot->IsInCombat();
    rec.power = bot->GetPower(bot->getPowerType());
    if (UnitTrack const* self = _perception.Track(bot->GetGUID()))
        rec.ttdSec = self->ttdSec;

    // B15: sample every gate of the core's white-swing loop against the
    // focus — run 6 had three in-range warriors land zero autos for 80s
    // and no log field could say which gate was eating the swings.
    if (state.directive.objective == Objective::KILL)
        if (Player* focus = ObjectAccessor::FindPlayer(state.directive.focus))
        {
            // H1: the ranged fighter samples the RANGED loop — bit 0x1 is
            // "auto-repeat armed" (his MELEE_ATTACKING equivalent), 0x4 is
            // "in band", the timer is the shot timer. Same one-glance
            // diagnosis the melee mask bought in B15, gun flavour.
            if (IsRangedAutoFighter(bot))
            {
                if (bot->GetCurrentSpell(CURRENT_AUTOREPEAT_SPELL))
                    rec.swingMask |= 0x1;
                if (bot->GetVictim() == focus)
                    rec.swingMask |= 0x2;
                float const dist = bot->GetExactDist2d(focus);
                if (dist > RANGED_SWING_MIN_YD && dist <= 35.0f)
                    rec.swingMask |= 0x4;
                if (bot->HasInArc(2.0f * float(M_PI) / 3.0f, focus))
                    rec.swingMask |= 0x8;
                if (bot->isAttackReady(RANGED_ATTACK))
                    rec.swingMask |= 0x10;
                // Run 19: the one gate the mask didn't sample was the one
                // eating every shot — sight to the focus.
                if (_perception.RayLoS(bot->GetPosition(), focus->GetPosition()))
                    rec.swingMask |= 0x20;
                rec.swingTimerMs = bot->getAttackTimer(RANGED_ATTACK);
            }
            else
            {
                if (bot->HasUnitState(UNIT_STATE_MELEE_ATTACKING))
                    rec.swingMask |= 0x1;
                if (bot->GetVictim() == focus)
                    rec.swingMask |= 0x2;
                if (bot->IsWithinMeleeRange(focus))
                    rec.swingMask |= 0x4;
                if (bot->HasInArc(2.0f * float(M_PI) / 3.0f, focus))
                    rec.swingMask |= 0x8;
                if (bot->isAttackReady(BASE_ATTACK))
                    rec.swingMask |= 0x10;
                rec.swingTimerMs = bot->getAttackTimer(BASE_ATTACK);
            }
        }

    rec.planFirstSpell = state.plan.firstSpell;
    rec.planSecondSpell = state.plan.secondSpell;
    rec.planScore = state.plan.score;
    rec.planAgeTicks = state.plan.ageTicks;
    rec.stayWindowSec = state.budget.computedMs ? state.budget.stayWindowSec : -1.0f;
    rec.castBidHoldSec = state.castBid.active ? state.castBid.holdSec : 0.0f;

    for (UnitTrack const& enemy : _perception.OpponentsOf(state.team))
    {
        if (!enemy.alive)
            continue;
        ++rec.enemiesTotal;
        float const d = bot->GetExactDist2d(&enemy.pos);
        if (rec.nearestEnemyDist < 0.0f || d < rec.nearestEnemyDist)
            rec.nearestEnemyDist = d;
        if (d > rec.farthestEnemyDist)
            rec.farthestEnemyDist = d;
        if (_perception.RayLoS(bot->GetPosition(), enemy.pos))
            ++rec.enemiesWithLoS;
    }

    // L0 audit: the view-gated hostile count beside the truth count —
    // visFoes < enemies in the log IS the honest-stealth gate firing.
    if (VisibleView const* view = _perception.ViewFor(bot->GetGUID()))
        for (VisibleUnit const& vu : view->units)
            if (vu.hostile && vu.track->alive)
                ++rec.visFoes;

    return rec;
}

// The carrot leads the bot around the ring from its ACTUAL bearing, so the
// circle is emergent and self-correcting: knockbacks, roots and collisions
// change where the bot is, never where the ring is.
void ArenaBrain::ThinkOrbit(Player* bot, BotOrder& order) const
{
    float cx = order.orbitCentre.GetPositionX();
    float cy = order.orbitCentre.GetPositionY();
    float ang = bot->GetExactDist2d(cx, cy) < 0.5f
        ? bot->GetOrientation()
        : std::atan2(bot->GetPositionY() - cy, bot->GetPositionX() - cx);
    float leadRad = std::clamp(order.orbitLead / order.orbitRadius, 0.3f, 1.6f);

    order.move.active = true;
    order.move.dest.Relocate(
        cx + order.orbitRadius * std::cos(ang + leadRad),
        cy + order.orbitRadius * std::sin(ang + leadRad),
        order.orbitCentre.GetPositionZ());
}

bool ArenaBrain::Adopt(Player* bot, ChatHandler* handler)
{
    if (!bot)
        return false;

    auto [itr, fresh] = _roster.try_emplace(bot->GetGUID());
    if (!fresh)
    {
        if (handler)
            handler->PSendSysMessage("ArenaBrain: {} is already controlled.", bot->GetName());
        return false;
    }

    // Fresh ability book per adoption — the model layer caches specs
    // against the spellbook, and a re-adopted bot may have respecced.
    InvalidateBook(bot->GetGUID());

    LOG_INFO("arenabots", "brain[{}]: adopt {} ({})", _matchId, bot->GetName(), bot->GetGUID().ToString());
    LogReadBack(bot, itr->second.order, "adopt", handler);
    return true;
}

bool ArenaBrain::Release(ObjectGuid guid, ChatHandler* handler)
{
    auto itr = _roster.find(guid);
    if (itr == _roster.end())
        return false;

    if (Player* bot = ObjectAccessor::FindPlayer(guid))
    {
        // Drop the swing-loop's victim latch: Attack() state survives the
        // handback otherwise, and resumed playerbots warriors finished off
        // the resurrected runner AFTER the match (observed live) because
        // the brain left them mid-attack.
        bot->AttackStop();
        bot->GetMotionMaster()->Clear();
        bot->GetMotionMaster()->MoveIdle();

        LOG_INFO("arenabots", "brain[{}]: release {} ({})", _matchId, bot->GetName(), guid.ToString());
        if (handler)
            handler->PSendSysMessage("ArenaBrain: released {}.", bot->GetName());
    }
    else
    {
        LOG_INFO("arenabots", "brain[{}]: release {} (offline)", _matchId, guid.ToString());
        if (handler)
            handler->PSendSysMessage("ArenaBrain: released {} (offline).", guid.ToString());
    }

    _roster.erase(itr);
    return true;
}

void ArenaBrain::AssignRole(ObjectGuid guid, Objective objective, ObjectGuid focus, TeamId team, ChaseStyle chaseStyle, float aggression)
{
    auto itr = _roster.find(guid);
    if (itr == _roster.end())
        return;

    BotState& state = itr->second;
    state.directive.objective = objective;
    state.directive.focus = focus;
    state.directive.chaseStyle = chaseStyle;
    // Seed the static baseline; the effective value starts equal and TeamPlay
    // recomputes it each tick as baseline + team momentum.
    state.directive.baselineAggression = std::clamp(aggression, -1.0f, 1.0f);
    state.directive.aggression = state.directive.baselineAggression;
    state.team = team;

    // Fresh physical bookkeeping: the first planner order issues clean and
    // reasserts count from the handoff, not from whatever came before.
    state.order = BotOrder();

    LOG_INFO("arenabots", "brain[{}]: role {} -> objective={} style={} focus={} team={} aggression={:+.2f}",
        _matchId, guid.ToString(), uint32(objective), uint32(chaseStyle), focus.ToString(), uint32(team), state.directive.aggression);
}

std::vector<ObjectGuid> ArenaBrain::ControlledGuids() const
{
    std::vector<ObjectGuid> guids;
    guids.reserve(_roster.size());
    for (auto const& [guid, state] : _roster)
        guids.push_back(guid);
    return guids;
}

void ArenaBrain::OpenFightLog(uint32 matchId, std::string const& notes)
{
    _tickNo = 0;
    _teamPlay.Reset();      // fresh match opens at neutral momentum (brains are reused across drills)
    _log.Open(matchId, ReadBackHeader{ _tickMs, notes });
}

void ArenaBrain::CloseFightLog()
{
    _log.Close();
}

void ArenaBrain::ObserveDamage(Unit* attacker, Unit* victim, uint32 damage)
{
    if (!_log.IsOpen() || !victim)
        return;

    if (!_roster.contains(victim->GetGUID())
        && !(attacker && _roster.contains(attacker->GetGUID())))
        return;

    _log.Event("DMG", Acore::StringFormat("from={} to={} amt={}",
        attacker ? attacker->GetName() : "none", victim->GetName(), damage));
}

void ArenaBrain::StartOrbit(float radius, float leadYards, ChatHandler* handler)
{
    if (_roster.empty())
    {
        if (handler)
            handler->SendSysMessage("ArenaBrain: no controlled bots — `.arenabots enable` one first.");
        return;
    }

    for (auto& [guid, state] : _roster)
    {
        Player* bot = ObjectAccessor::FindPlayer(guid);
        if (!bot || !bot->IsInWorld())
            continue;

        BotOrder& order = state.order;
        order.orbiting = true;
        order.orbitCentre.Relocate(bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ());
        order.orbitRadius = radius;
        order.orbitLead = leadYards;
        order.everIssued = false;
        order.ordersIssued = 0;
        order.reasserts = 0;

        LOG_INFO("arenabots", "brain[{}]: orbit-start {} radius={:.1f} lead={:.1f}y centre=({:.1f}, {:.1f}, {:.1f})",
            _matchId, bot->GetName(), radius, leadYards,
            order.orbitCentre.GetPositionX(), order.orbitCentre.GetPositionY(), order.orbitCentre.GetPositionZ());
        LogReadBack(bot, order, "orbit-start", handler);
    }
}

void ArenaBrain::StopOrbit(ChatHandler* handler)
{
    for (auto& [guid, state] : _roster)
    {
        BotOrder& order = state.order;
        if (!order.orbiting && !order.move.active)
            continue;

        order.orbiting = false;
        order.move.active = false;
        order.everIssued = false;

        if (Player* bot = ObjectAccessor::FindPlayer(guid))
        {
            bot->GetMotionMaster()->Clear();
            bot->GetMotionMaster()->MoveIdle();
            LOG_INFO("arenabots", "brain[{}]: orbit-stop {} after {} orders, {} reasserts",
                _matchId, bot->GetName(), order.ordersIssued, order.reasserts);
            if (handler)
                handler->PSendSysMessage("ArenaBrain: stopped {} ({} orders, {} reasserts).",
                    bot->GetName(), order.ordersIssued, order.reasserts);
        }
    }
}

void ArenaBrain::ReportStatus(ChatHandler* handler)
{
    if (handler)
        handler->PSendSysMessage("ArenaBrain[{}]: tick={}ms controlled={}", _matchId, _tickMs, _roster.size());

    LOG_INFO("arenabots", "brain[{}]: status tick={}ms controlled={}", _matchId, _tickMs, _roster.size());

    for (auto& [guid, state] : _roster)
    {
        if (Player* bot = ObjectAccessor::FindPlayer(guid))
            LogReadBack(bot, state.order, "status", handler);
        else if (handler)
            handler->PSendSysMessage("READBACK[status] bot={} OFFLINE", guid.ToString());
    }
}

// The runtime read-back header (design §6.1): config claims are hypotheses
// until a log proves them. Every state change prints what is ACTUALLY
// running — motion generator per slot, position, tick — never what we
// believe we configured.
void ArenaBrain::LogReadBack(Player* bot, BotOrder const& order, char const* context, ChatHandler* handler)
{
    MotionMaster* mm = bot->GetMotionMaster();
    std::string line = Acore::StringFormat(
        "READBACK[{}] bot={} guid={} map={} pos=({:.1f}, {:.1f}, {:.1f}) tick={}ms mmtop={} slots(idle/active/controlled)={}/{}/{} orbiting={} orders={} reasserts={}",
        context, bot->GetName(), bot->GetGUID().ToString(), bot->GetMapId(),
        bot->GetPositionX(), bot->GetPositionY(), bot->GetPositionZ(), _tickMs,
        uint32(mm->GetCurrentMovementGeneratorType()),
        uint32(mm->GetMotionSlotType(MOTION_SLOT_IDLE)),
        uint32(mm->GetMotionSlotType(MOTION_SLOT_ACTIVE)),
        uint32(mm->GetMotionSlotType(MOTION_SLOT_CONTROLLED)),
        order.orbiting, order.ordersIssued, order.reasserts);

    LOG_INFO("arenabots", "{}", line);
    if (handler)
        handler->SendSysMessage(line);
}

} // namespace Arenabots
