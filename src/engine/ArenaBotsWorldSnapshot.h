/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license: https://github.com/azerothcore/azerothcore-wotlk/blob/master/LICENSE-AGPL3
 */

#ifndef MOD_ARENABOTS_ARENABOTSWORLDSNAPSHOT_H
#define MOD_ARENABOTS_ARENABOTSWORLDSNAPSHOT_H

/*
 * GATE 5.5 — advance the clocks, don't simulate the game. A small value
 * type built once per search from perception + the enemy books, copied
 * and advanced per beam expansion. Everything is a scalar clock or a
 * capped linear extrapolation:
 *
 *  - positions: enemies march toward self at run speed, total lead capped
 *    (~1s) — beyond that the extrapolation is fiction;
 *  - HP: advances by tracked NET dps (heals already net out — the
 *    existing TTD machinery) plus the line's own projected effects;
 *  - opponent response: kit-armed hazard CLOCKS (kick/closer), never
 *    action search;
 *  - rays (LoS to self) are taken at BUILD time from current geometry;
 *    <=1.5s extrapolation rarely flips LoS and per-tick re-derivation
 *    catches it 20x/s.
 */

#include "ObjectGuid.h"

#include <algorithm>

namespace Arenabots
{

struct WorldSnapshot
{
    static constexpr uint8 MAX_UNITS = 7;
    // W1 (class pass): 12 hid decls 13+ from the search entirely — the
    // full class kits are 31-32 decls (warrior's Berserker Rage,
    // Bladestorm and the whole defensive kit sat below the fold). Two
    // float clocks per spec; the real budget guard is MAX_PROJECTIONS.
    static constexpr uint8 MAX_SPECS = 32;
    static constexpr float MARCH_LEAD_CAP_SEC = 1.0f;
    static constexpr float BIG_TTD_SEC = 600.0f;

    struct Foe
    {
        ObjectGuid guid;
        bool alive = false;
        bool losToSelf = false;     // build-time ray
        float x = 0.0f;
        float y = 0.0f;
        float hp = 0.0f;
        float maxHp = 1.0f;         // W3-slice: HEALTHLESS gates read the projected bar
        float netDps = 0.0f;        // net LOSS rate (heals netted out)
        float runSpeed = 7.0f;
        float distToSelf = 0.0f;
        // H2: sustained-damage reach (class-default via perception). A
        // ranged foe WITH sight is in contact inside this radius — the
        // contact clocks subtract it; melee stays 5 and prices as before.
        float reachYd = 5.0f;
        float ccSec = 0.0f;
        // R14: the running CC breaks on damage (fear/knockout/poly/sap
        // mechanics — NOT stuns). Valid while ccSec runs; gates the
        // hostile-damage embargo.
        bool ccBreakable = false;
        // R13: combo points the bot holds ON this foe. Filled live at
        // build, marched by the beam (a builder increments, a finisher
        // consumes) so [builder>finisher] plans and the finisher prices
        // at its real per-CP weight.
        uint8 comboPoints = 0;
        // P12: seconds until this foe's ROLE_ANSWER break comes online (Fear
        // Ward / trinket / WotF — the min over its answer set). CC pricing
        // forks on it: a disable landed while the answer is UP is a FORCING
        // cast (baits the break, priced down but never zero — the liveness
        // rule), one landed while it is DOWN is a LANDING cast at full value.
        float answerReadySec = 3600.0f;
        bool answerUniversal = false;   // N3: the answer set includes an ITEM break (trinket) — clears any mechanic, not just fear
        float kickReadySec = 3600.0f;
        float closerReadySec = 3600.0f;
        float marchedSec = 0.0f;    // extrapolation budget spent
        // B20: the victim's hard cast is a CLOCK, not a flag — a kick
        // planned for after the completion is a kick on empty air, and
        // Advance retires the window like every other countdown.
        float castRemainSec = 0.0f;
        uint32 castSpellId = 0;     // W8/P7: WHAT he casts (kick-school pricing, reflect)

        [[nodiscard]] bool CastingNow() const { return castRemainSec > 0.05f; }
    };

    float nowSec = 0.0f;

    // Self.
    float selfX = 0.0f;
    float selfY = 0.0f;
    float selfZ = 0.0f;
    float selfHp = 0.0f;
    float selfMaxHp = 1.0f;
    float selfNetDps = 0.0f;        // net INCOMING loss rate; <= 0 means not dying
    int32 selfPower = 0;
    int32 selfMaxPower = 1;
    // R16 (§6 pooling law): power to keep in reserve for the reactive
    // buttons (Kick/Gouge) — the cost of the priciest READY ROLE_INTERRUPT/
    // ROLE_PEEL spec, 0 when none is ready. A builder that spends below it
    // is "the rogue who can't Kick the Greater Heal because he Backstabbed."
    int32 powerReserve = 0;
    uint32 selfStanceMask = 0;
    float selfCcSec = 0.0f;
    float selfAbsorb = 0.0f;        // standing school-absorb (pushback coverage — B13)
    // P10: a next-cast modifier armed by an earlier slot in this line
    // (Borrowed Time after a shield press). Consumed by the first
    // cast-time cast; root-level procs need no model — live CalcCastTime
    // already reads the standing aura.
    float nextCastHasteMult = 1.0f;
    float stayWindowSec = 3600.0f;
    float repositionGainSec = 0.0f;

    // Own book clocks, indexed like AbilityBook::Specs(). readySec is the
    // SOFT clock (cooldown/GCD — emission slack tolerated, the server
    // queues); gateSec is the HARD clock (B16: aura gates as CLOCKS,
    // not filters — a standing Renew or Weakened Soul is a countdown to
    // castability, and the plan may hold/position for the unlock). A cast
    // fires the first tick its gate reads open — never speculatively.
    float specReadySec[MAX_SPECS] = {};
    float specGateSec[MAX_SPECS] = {};

    Foe foes[MAX_UNITS];
    uint8 foeCount = 0;
    // R18: the kill target's index into foes[] (the focus, or nearest alive).
    // A hard stun on this foe earns the team-enabling value.
    int8 focusFoeIdx = -1;

    // W9/P2 — the ALLY LANE. For the healer this is the class: shields
    // on the rogue, Pain Suppression on the dying mate, every partner
    // heal. Triage state only (ttd, deficit, reachability) — allies run
    // their own brains; this model answers "who needs my globals".
    struct Ally
    {
        ObjectGuid guid;
        bool alive = false;
        bool losToSelf = false;     // build-time ray
        float hp = 0.0f;
        float maxHp = 1.0f;
        float netDps = 0.0f;        // net LOSS rate (their heals netted out)
        float distToSelf = 0.0f;
        float ccSec = 0.0f;
        // R18: position + contact reach, so a stun on the kill target can
        // price the team's free-damage window (which allies are in reach of
        // the held target). Build-time; the ally lane runs its own brain.
        float x = 0.0f;
        float y = 0.0f;
        float reachYd = 5.0f;

        [[nodiscard]] float TtdSec() const
        {
            return netDps > 1.0f ? hp / netDps : BIG_TTD_SEC;
        }
    };

    Ally allies[MAX_UNITS];
    uint8 allyCount = 0;

    // B18: the absorb pool is health ABOVE the bar (shield ADDS
    // health above 100%) — it extends the death clock exactly like hp,
    // but it is never hp: heals still see the true deficit under it.
    [[nodiscard]] float SelfTtdSec() const
    {
        return selfNetDps > 1.0f ? (selfHp + selfAbsorb) / selfNetDps : BIG_TTD_SEC;
    }

    [[nodiscard]] float FoeTtdSec(Foe const& foe) const
    {
        return foe.netDps > 1.0f ? foe.hp / foe.netDps : BIG_TTD_SEC;
    }

    // Clocks down, chasers march (CC consumed first, total lead capped),
    // HP bleeds at the tracked net rate.
    void Advance(float dt)
    {
        if (dt <= 0.0f)
            return;

        nowSec += dt;
        selfCcSec = std::max(0.0f, selfCcSec - dt);
        stayWindowSec = std::max(0.0f, stayWindowSec - dt);
        if (selfNetDps > 0.0f)
        {
            // B18: incoming eats the absorb pool before the bar.
            float const dmg = selfNetDps * dt;
            float const soaked = std::min(selfAbsorb, dmg);
            selfAbsorb -= soaked;
            selfHp = std::max(0.0f, selfHp - (dmg - soaked));
        }
        for (float& ready : specReadySec)
            ready = std::max(0.0f, ready - dt);
        for (float& gate : specGateSec)
            gate = std::max(0.0f, gate - dt);

        for (uint8 i = 0; i < foeCount; ++i)
        {
            Foe& foe = foes[i];
            if (!foe.alive)
                continue;

            float const freeDt = std::max(0.0f, dt - foe.ccSec);
            foe.ccSec = std::max(0.0f, foe.ccSec - dt);
            foe.kickReadySec = std::max(0.0f, foe.kickReadySec - dt);
            foe.answerReadySec = std::max(0.0f, foe.answerReadySec - dt);
            foe.closerReadySec = std::max(0.0f, foe.closerReadySec - dt);
            foe.castRemainSec = std::max(0.0f, foe.castRemainSec - dt);
            if (foe.netDps > 0.0f)
                foe.hp = std::max(0.0f, foe.hp - foe.netDps * dt);

            float const lead = std::min(freeDt, std::max(0.0f, MARCH_LEAD_CAP_SEC - foe.marchedSec));
            if (lead > 0.0f)
            {
                foe.marchedSec += lead;
                foe.distToSelf = std::max(0.0f, foe.distToSelf - foe.runSpeed * lead);
            }
        }

        // Allies bleed and their CC runs down; they steer themselves, so
        // no march model — distToSelf stays the build-time read.
        for (uint8 i = 0; i < allyCount; ++i)
        {
            Ally& ally = allies[i];
            if (!ally.alive)
                continue;
            ally.ccSec = std::max(0.0f, ally.ccSec - dt);
            if (ally.netDps > 0.0f)
                ally.hp = std::max(0.0f, ally.hp - ally.netDps * dt);
        }
    }
};

} // namespace Arenabots

#endif // MOD_ARENABOTS_ARENABOTSWORLDSNAPSHOT_H
