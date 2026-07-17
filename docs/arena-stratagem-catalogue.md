# Arena Stratagem Catalogue

Status: **seed** (started 2026-07-14). Collection doc for the class pass and the
later difficulty work — one entry per advanced play, written as it comes up so
nothing is lost between sessions. Becomes the implementation checklist the same
way `arena-game-sense.md` is for Phase F.

Entry format:

- **Trigger** — the observable game state that fires the play (must be
  expressible in brain terms: ledger state, DR state, auras, positions).
- **Sequence** — ordered actions, with participants when it's a team play.
- **Tier** — difficulty tier that unlocks it (placeholder buckets for now:
  `basic` / `skilled` / `cutthroat`; real tiers defined in the difficulty pass).
- Plays gated on knowledge (trinket state, CD tracking) inherit the ledger
  fidelity of the difficulty tier — a play can be *known* but mistimed at
  lower tiers.

---

## Team-level plays (cross-class, brain-driven)

| Play | Trigger | Sequence | Tier |
|---|---|---|---|
| Fear → trinket → blind | Priest fears enemy healer; ledger sees trinket spent | Rogue blinds immediately; brain calls the blind *before* committing so CC doesn't overlap | skilled |
| Blind → sap re-open | Blind lands, target has no trinket (ledger), rogue has vanish (or dance, see rogue) | Call "sap after blind"; target drops combat during blind → restealth → sap → full re-open | skilled |
| Trinket baiting | Kill target's trinket up; a cheap CC available (HoJ, opener fear) | Spend the cheap CC early to force trinket; hold the kill CC (blind, deep-sheep) for the real window ~30s later | cutthroat |
| Scatter-trap | Hunter comp; healer CC window needed | Trap placed *first* (arming delay), scatter-shot healer onto it | skilled |
| CD-trade probe | Enemy healer's big CD up (Pain Sup / NS / GS) | Half-burst you don't intend to finish to force the CD; hard-commit on the next window | cutthroat |
| Cross-CC kill window | KILL_WINDOW opens with 3 enemies up | Healer chained on one DR school, third player CC'd on a *different* school, burst the target | skilled |

## Rogue (from 2026-07-14 discussion — Mike)

Shadowstep + Shadow Dance alone open a whole layer:

| Play | Trigger | Sequence | Tier |
|---|---|---|---|
| Dance-sap (vanish saver) | End of a fear/blind on an enemy who'll drop combat; burst planned soon | Shadow Dance → sap without spending vanish; vanish stays banked for the burst (or as the defensive) | cutthroat |
| Dance cheap-shot peel | Own healer HUNTED by multiple melee | Shadow Dance → cheap shot *everything* on the healer in sequence — mass peel | skilled |
| Step-kick CC denial | Enemy caster starts a CC the healer cannot avoid (e.g. mage deep freeze → sheep on the frozen healer) | Shadowstep the caster → kick the sheep. Requires cast-detection reaction, so also gated on reaction-time tier | cutthroat |
| Dance-garrote | Enemy healer free-casting, silence needed, out of stealth | Shadow Dance → garrote for the silence (re-opener without vanish) | skilled |
| Step disengage + LoS | Rogue being trained; a different teammate is nearer own healer and can peel instead | Shadowstep away (to a distant target/teammate) and LoS behind cover — escape via mobility rather than cooldowns | skilled |

Baseline rogue items already flagged elsewhere: blind wiring (done, Phase B),
sap opener on stealth scout, dismantle vs melee burst, evasion/vanish as
defensives, kick juking discipline.

## Other classes (stubs — fill during the class pass)

- **Priest**: fear-juke around tremor ticks; Mass Dispel as the bubble/block
  answer; mana burn positioning (disc); PS timing already brain-driven.
- **Mage**: deep-sheep cross-CC; block as a CC-eat vs a health CD; spellsteal
  priorities (Freedom, shields).
- **Warlock**: demonic circle pre-set behind cover at gates; UA as dispel
  punisher; death coil as peel/interrupt.
- **Shaman**: grounding rotated for the *named* incoming CC (sheep/deep);
  tremor pre-drop vs fear comps; purge priorities.
- **Druid**: clone chains off trinket bait; barkskin-down = swap signal for
  enemies (and for our ledger); travel-form kiting.
- **Paladin**: pre-Freedom before a blind/nova connects; BoP the
  melee-trained teammate; HoJ as cross-CC not filler.
- **DK**: strangulate reserved for healer during swaps; death grip as a peel
  (grip the attacker off the healer); lichborne to eat a fear; AMS timing.
- **Warrior**: spell reflect timed for sheep/fear/clone; berserker rage
  pre-fear; Shattering Throw on bubble; intervene peels; disarm on burst.
- **Hunter**: scatter-trap (above); silencing shot held for healer during
  swaps; viper drains in ATTRITION_MANA; feign to juke casts; deterrence.

## Difficulty knobs (parked with tuning; recorded so the plays are written against them)

- Reaction latency to enemy casts.
- Juke probability — both fake-casting and *holding* kicks through the first fake.
- CC-chain planning depth: one-shot assignments vs full scripted sequences.
- Ledger fidelity: perfect trinket/CD tracking vs decaying estimates.
- Positioning discipline (see `arena-game-sense.md` §8).
- Play unlock tier: most of the above is *toggleable knowledge* — a casual bot
  simply doesn't know trap-baiting exists, which reads more human than slow
  reflexes.
