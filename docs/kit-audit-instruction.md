# Class-kit ability audit + fleshing-out pass — standing instruction

You are auditing and completing a class kit in `src/casting/kits/`.
The last passes missed real abilities silently. The rule of this pass:
**nothing is allowed to be missing without being visible.** An ability
may be excluded — it may never be *ignored*.

## Step 1 — build the exhaustive inventory FIRST

Before touching the kit, enumerate every ability the class has at 80:
every trainable spell (all schools/trees, including things "nobody
uses"), every core racial, and the shared item-class actions (trinkets,
engineering-class actives if the drill bots carry them). Sources: the
class guide, the DBC/spell_ranks on THIS core (verify rank-1 heads —
Steady Shot was 56641 not 34120), and the actual drill character's
spellbook where one exists. List them ALL in the gaps doc under an
`## Inventory` table before writing any code.

## Step 2 — every inventory row gets exactly one of three fates

1. **DECL** — an `AbilityDecl` in the kit (one line: roles + semantics
   bits only for facts living in core spell SCRIPTS, not DBC).
2. **EXCLUDED** — no decl, but a one-line entry in the gaps doc:
   the ability name + WHY (e.g. "Distracting Shot — taunt, no arena
   use", "Eyes of the Beast — novelty"). Excluded-with-reason is fine;
   thin reasons are fine; ABSENT is not.
3. **BLOCKED** — it belongs in the kit but a layer can't deliver it
   (item lane, ground-target, equip-swap, value term missing…). Decl
   it anyway if it can at least sit dark, reference the finding number
   (existing W/P/H/R/N numbers where shared — check the other three
   gap docs before minting a new one), and put it in the doc's tier
   list. The engine session drains these; it can only drain what's
   written down.

The audit is DONE when `inventory rows == decls + excluded + blocked`
and the doc says so with counts. A reviewer must be able to diff the
inventory against the class's trainer list and find zero unaccounted
rows.

## Step 3 — work backwards to "when"

Only after the inventory closes, write/refresh policy: for each DECL,
the guide doctrine for when it fires (kit walk order + conditions).
Where the honest answer is "needs machinery we lack", that is a
BLOCKED note, not a silent simplification. Known traps, learned the
hard way this week:

- Posture decl ORDER is semantic (doctrine camp = first Posture-kind;
  Shadow Dance/forms count as Posture — check the derivation).
- Tag `ROLE_ANSWER` on every setup-canceling button (ward, WotF,
  BR-class) or enemy answer clocks read NEVER for your class.
- Hand conditions must mirror derived gates (MODEL-DIVERGE 0 target);
  hand-mirroring a fact the model COULD derive is itself a finding.
- Rank-check every decl on this core; conscript drill bots run
  level-58-era books — note curation needs (ammo, daggers, poisons,
  proper ranks) in the watchlist section.
- Openers/stealth/stance interactions: verify against the engine's
  actual gates (B1 stance rule, stealth hold R1) before assuming.

## Step 4 — the doc contract

The gaps doc is the ONLY channel to the engine session. Per finding:
what the kit cannot express, the live evidence (log line or code
line), and a fix direction. Keep numbers stable; prune resolved ones
to one-liners. End with: tier-list triage, first-run watchlist, and
the inventory counts line.

**Definition of ignored (forbidden):** any ability a reader can find
on the trainer that appears in neither the kit nor the doc. If you
run out of time, an inventory row marked "TODO — not yet assessed" is
acceptable; absence is the only failure mode.
