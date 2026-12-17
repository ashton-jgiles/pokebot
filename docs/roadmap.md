# Roadmap

The milestone plan from the project proposal, with the current status of each.
**Last reviewed:** 2026-12-16.

| # | Milestone | Status |
|---|---|---|
| M0 | Project setup | ✅ Done |
| M1 | Card data, decklist parser, deck validator | ✅ Done |
| M2 | Basic engine | ✅ Done |
| M3 | Effects system and every card in the four decks | ✅ Done |
| M3b | Standard coverage: card-text translator and coverage report | ✅ Done |
| M4 | Observation layer, command-line client, replays | ✅ Done |
| M5 | Greedy agent, match harness, profiling | ✅ Done |
| M6 | Model 1: turn planner (or-tree and and-tree modes) | ✅ Done |
| M7 | Determinization and flat Monte Carlo | ✅ Done |
| M8 | Model 2: IS-MCTS | ✅ Done |
| M9 | Model 3: endgame solver (expectiminimax) | ✅ Closed: the solver ties IS-MCTS (see the sign-off) |
| M10 | Learned evaluation function | ✅ Done |
| M11+ | Stretch and long-term goals: a deck-testing lab, and the foundation, card content and model research it needs (see [M11+](#m11-the-stretch-and-long-term-goals)) | 🔶 In progress: phases 1–3's coverage done (see [where it stands](#where-it-stands-2026-12-16)) |

Each milestone from M5 on produces a new agent that must beat the previous one:
Random → Greedy → Planner → Flat MC → IS-MCTS → IS-MCTS + endgame solver → learned evaluation.

## M0 — Project setup ✅

**Done when:** the build and an empty test suite pass.

- CMake + C++20, presets for MinGW g++ (`debug`, `release`) and Visual Studio (`msvc`).
- Catch2 test suite; nlohmann/json for JSON.
- MinGW builds link the C++ runtime statically, so executables don't pick up a wrong `libstdc++` DLL from PATH.
- `.clang-format` encodes the project style. Both decklists chosen.

## M1 — Card data and decks ✅

**Done when:** both decks load and validate, and an illegal deck is rejected.

| Piece | Status | Where |
|---|---|---|
| Decklist parser | ✅ | [`src/core/decklist`](src/core/decklist.md) |
| Card definition format (`CardDef`, JSON) | ✅ | [`src/cards/card`](src/cards/card/card.md) |
| Card database + effects-file merging | ✅ | [`src/cards/card_db`](src/cards/db/card_db.md) |
| Card importer (TCGdex download, cache, convert) | ✅ | [`tools/import`](tools/import/main.md) |
| All 80 cards (4 decks) imported and loading | ✅ | `pokebot-import` on all decks |
| Tera review of every Pokémon ex | ✅ | [`data/cards/effects/`](data/cards/README.md#recording-tera) |
| Deck validator, run by `pokebot-import` on every deck | ✅ | [`src/cards/deck_validator`](src/cards/validator/deck_validator.md) |

All four decks validate as legal, and deliberately illegal decks are rejected with every problem listed.

## M2 — Basic engine ✅

**Done when:** 100,000 random-vs-random games run with no crashes or broken invariants.

The core rules engine (`src/engine`): setup and mulligans, the turn loop, benching, evolving,
attaching Energy, retreating, attacks with Weakness and Resistance, Knock Outs, Prize cards (1 / 2 for ex /
3 for Mega ex), promoting a new Active, and every way to win, including both players winning at once.
Card *effects* are not included: attacks deal their printed damage only, and Trainers can't be played yet.

**Sign-off run (2026-11-16):** `pokebot-sim --games 100000 --agent biased` on all four decks, with the
invariant checker after every action (about 10 million actions): **no problems found, every game finished.**

| Measure | Result |
|---|---|
| How games ended (biased random agents) | Prize cards 38.7%, no Pokémon left 19.6%, deck-out 41.6%, draws 0 |
| Speed, release build, no checks | about 10,000 games/s, 1 million actions/s |
| Speed, release build, checking every action | about 4,100 games/s |
| Player who went first won | 31.6% of decided games (they can't attack on turn 1) |

Tools added: `pokebot-sim` (run many games, or `--print` one game move by move), random and biased random
agents, the invariant checker, and text descriptions of any state or action.

## M3 — Effects system ✅

**Done when:** `pokebot-import` reports 0 attacks, abilities and cards still needing effects (88 today,
across all four decks), every card has a test, and the 100,000-game stress test still passes.

**Format (decided 2026-11-16): data + C++ hybrid.** Effects are written as data in
`data/cards/effects/<id>.json`, compiled into a flat list of steps, and run by an interpreter that can
pause for a player's choice and resume. Where a running effect is up to is stored in `GameState`, so
search can copy a half-finished Ultra Ball like anything else. A `custom` step calls registered C++
for the few one-of-a-kind cards. A translator from card text to effects is deferred until the format
has been proven on these 88.

The 88 texts come in five shapes:

| Shape | Examples | About |
|---|---|---|
| One-shot step programs | Ultra Ball, Boss's Orders, Lillie's Determination, Phantom Dive | 50 |
| Damage formulas | "30 per damage counter", "+120 if Knocked Out last turn", flip until tails | 14 |
| Lasting effects | "can't attack next turn", "can't retreat", Budew's Item lock | 9 |
| Passive modifiers | Air Balloon, N's Castle, Hero's Cape, Fairy Zone, Area Zero, Tera | 10 |
| Abilities and triggers | Run Errand, Teal Dance, Meowth ex on Bench, Risky Ruins, Ignition Energy | 16 |

| Step | Builds | Status |
|---|---|---|
| 3.1 | **Engine foundations** from the Standard scan: every rule cards can bend is a [question](src/engine/rules/rules.md) with the rulebook's default answer; Pokémon ids, `AttackRef` and `EffectContext` (effects run for "this Pokémon", which makes copy attacks work); attacks per turn with an `ExtraAttack` decision; [events](src/engine/events/events.md) at every moment cards react to; three turns of game history | ✅ |
| 3.2 | **Effect language:** the effects-file format, loader and compiler, the resumable step interpreter (its state stored in `GameState`), new decisions (choose cards / Pokémon / attack / yes-no), and the first building blocks, proven on simple attack effects. *Done: [effect language](src/cards/effects/program.md), [interpreter](src/engine/effects/interpreter.md), 7 attacks from our decks* | ✅ |
| 3.3 | Trainer rules (Item, Supporter, Stadium, Tool, play conditions) and the simple Trainers. *Done: the rules, `"requires"`, `if`, new building blocks and filters, 16 Trainers from our decks* | ✅ |
| 3.4 | Special Conditions and the full Pokémon Checkup. *Done: all five [conditions](src/engine/actions/conditions.md), the Checkup, Absolute Snow and Mind Bend* | ✅ |
| 3.5 | Attack effects: damage formulas, damage to Benched Pokémon, damage counters, Tera bench protection, copy attacks. *Done: damage formulas, flips and counts (3.5a); targets, Bench damage, damage counters, Tera protection, Tuck Tail, copy attacks and Crushing Hammer (3.5b)* | ✅ |
| 3.6 | Lasting effects ("during your opponent's next turn") and the rest of the game history. *Done: five [lasting effects](src/engine/actions/lasting.md), Knock Outs by attacks in history, 8 cards* | ✅ |
| 3.7 | Abilities (once per turn, triggers on events, passive modifiers that change the rule questions), Tools and Stadiums in play, Festival Lead. *3.7a done: always-on effects (Tools, N's Castle, Skyliner, Fairy Zone) and Shred. 3.7b done: Abilities you use (9) and Surfing Beach. 3.7c done: triggered effects (3 Abilities, Risky Ruins). Festival Lead isn't in our decks; the extra-attack flow is ready for it. Area Zero Underdepths moves to 3.9; Psyduck's Damp waits until a Standard card needs it* | ✅ |
| 3.8 | Special Energy and full Energy cost matching. *Done: Energy units, exact cost matching, Retreat paid in Energy, Neo Upper and Ignition Energy (3.8a); attaching and moving Energy, 6 Trainers (3.8b)* | ✅ |
| 3.9 | One-of-a-kind cards in custom C++ (Night Joker, Transformation Tome, Rare Candy, Area Zero, …). *Done: [custom effects](src/engine/effects/custom.md) for Rare Candy and Transformation Tome, Area Zero Underdepths as a `bench_size` passive, the 8-space Bench and forced discards down to the limit. Night Joker was done in 3.5b. Only Psyduck's Damp is left unwritten* | ✅ |
| 3.10 | Sign-off: 0 missing, a test per card, test-only cards for unused mechanics, 100k-game stress test, and profiling the engine (speed fell from 1.0 to 0.5 million actions/s with effects; a game is now 2,624 bytes, up from 1,920). *Done: 0 missing (Damp marked `no_effect`), a [coverage test](tests/README.md#every-card-is-tested) that uses every chosen effect in random games, the unused mechanics listed with their tests, and `apply_legal` plus fewer allocations for speed (0.5 → 0.8 million actions/s). 100,000 games with checks: no problems* | ✅ |

**Sign-off run (2026-11-18):** `pokebot-sim --games 100000 --agent biased` on all four decks, with the
invariant checker after every action (about 15 million actions): **no problems found, every game finished.**
`pokebot-import` reports 0 attacks, abilities and cards still needing effects, and 218 tests pass.

| Measure | Result |
|---|---|
| How games ended (biased random agents) | Prize cards 31.1%, no Pokémon left 18.3%, deck-out 50.6%, draws 43 (0.04%) |
| Speed, release build, no checks | about 5,480 games/s, 0.8 million actions/s (151.7 actions a game, up from about 100 in M2) |
| Speed, release build, checking every action | about 1,920 games/s |
| Player who went first won | 51.0% of decided games (Supporters and Abilities make up for not attacking on turn 1) |

Known approximations, each documented where it lives: Adrena-Brain always moves as many damage counters
as it can; Crispin doesn't check that its two Energy are different types; damage formulas count Energy
cards, not units; Psyduck's Damp does nothing with our cards; Chien-Pao's Icicle Loop can't be paid for
in `basic-box`, so it's only tested with a made-up card.

**Designed for all of Standard (2026-11-16).** A scan of every Standard-legal card
(TEF–DLR: 2,213 distinct cards, 1,455 distinct effect texts) found that 97.6% of texts use known, templated
mechanics. It also listed the 25 rules that cards change (HP, Retreat Cost, attack cost, Energy provided,
damage, prevention, Abilities, evolution, Prize cards, Bench size…), the events cards react to, and the game
history they check. M3 builds that whole vocabulary, so any Standard card can be expressed, but writes
effects only for our four decks. Covering the rest of Standard is M3b.

## M3b — Standard coverage ✅

A **translator from card text to effects**, in the importer, plus a coverage report: how many Standard cards have all
their effects, and exactly what the rest need. Hand-written effects files override what it produces.

**Done when (2026-11-25, before any of it was built):**

- at least 60% of the distinct cards that TCGdex marks Standard-legal, as [the coverage report](tools/import/standard.md) counts them (2,097 on
  2026-11-25, so 1,259), have all their effects. The 60% was set against the prototype's 2,109;
- four new decks, chosen by the end of 3b.2, are fully playable, with hand-written effects for what the translator misses;
- a person checks a random 200 translated texts: at most 4 wrong. Each wrong one's rule is fixed, and a fresh sample must pass;
- 100,000 random games with the invariant checks find no problems, and the old decks are at most 10% slower.

**What the measurements showed (2026-11-25):** every card was downloaded again (TEF to DLR and both promo sets), and a
prototype phrase grammar in Python, kept out of the repo, sorted every text:

| | Cards, of 2,109 | |
|---|---|---|
| No text, or everything expressible with today's vocabulary | 846 | 40.1% |
| Every text parsed, if all the vocabulary it needs is built | 1,540 | 73.0% |

- **Both are estimates.** In a random 60 of the texts marked expressible about 1 in 10 wasn't, and the rules for passives match
  loosely, so 73% is an upper estimate for this grammar. Against that, it parses only 57 of our own decks' 85 texts, nearly
  all of which have working effects, so a better grammar finds more.
- **The 97.6% of the 2026-11-16 scan isn't a share of translatable texts.** It counts texts that mention a known mechanic. The
  1,455 texts have 1,374 different sentence templates, 230 of them used more than once, so whole sentences can't be matched.
- **Trainers lag:** 129 of 244 parse (all 2,213 cards counted).
- **Delta Reign is left out of the 2,109.** TCGdex doesn't mark it legal and its data is incomplete: every Pokémon ex there is a
  Basic (Mega Golisopod ex, for one, evolves from Wimpod), and 16 of its Trainers and Energy have no text. It's reported apart.
- **TCGdex has wrong data, and the importer copied it.** Six Pokémon ex of 30th Celebration are stored as Basic but are evolutions
  (checked on Limitless). **One is in mega-greninja: Greninja ex (30C 21), which is a Stage 2,** so every earlier run let that
  deck play it as a 300-HP Basic. It's one card of 60. What it changed isn't measured, except that both sides of a
  matchup had it. Other importer problems: 10 cards of Delta Reign write `EX` and were read as not ex, 53 write Weakness as `x2`, 8 Energy are named
  "Basic …", and 53 evolutions don't say what they evolve from.
- **Labels TCGdex doesn't have:** Tera (159 non-Mega ex to check), Ancient and Future.

**The design:** the translator must use every word of a text or it produces nothing, so a misread fails loudly. Its effects go into
`generated/`, marked as translated, which git ignores. It must compile to the same program as our hand-written effects wherever it
translates one. After the Greninja fix, the old decks mustn't change: each step repeats one 320-game IS-MCTS run exactly.

| Step | Builds | Status |
|---|---|---|
| 3b.1 | **Data:** corrections to TCGdex's data, the importer's fixes, whole sets imported, reprints matched, the coverage report, the scan document restored and corrected. *[Corrections](data/cards/README.md#correctionsjson) to TCGdex's data and the importer's fixes are built. All 460 tests pass, the re-import changes only Greninja ex (30C 21), and M10's result stands after the fix: 57.8% (56.6% to 59.0%). The bulk import and the [coverage report](tools/import/standard.md) are built: all 466 tests pass, and 373 of the 2,097 distinct cards (17.8%) have all their effects. The scan document is restored and corrected. Reprints in decklists move to 3b.2* | ✅ |
| 3b.2a | **Any deck export imports:** set codes found through TCGdex's series, reprints using their card's effects (`same_as`), and a report for each deck. Decks that aren't playable yet wait in `data/decks/incoming/`, which the sim and the tests don't read. *Done: all 470 tests pass, the four new decks import with 0 failures, 6 printings use a reprint's effects, and the reference run repeats. Results below* | ✅ |
| 3b.2 | **Translator** for today's vocabulary, checked against the hand-written effects. *Done: the four decks are chosen, and the translator reads 81 of the 88 hand-written texts the same, completes 471 Standard cards with no effects file (844 complete in all, 40.2%), and passed its audit of 50. The design and the substeps are below* | ✅ |
| 3b.3 | Damage, healing, counts and conditions. *Done: 1,047 of the 2,097 cards complete (49.9%, from 40.2%), the focused audit of 50 found none wrong, and the reference run repeats. The design and the substeps are below* | ✅ |
| 3b.4 | Lasting effects and damage passives, built in one step: the engine's lasting kinds, damage passives and prevention, the translator's sentences, and the runs. *Built: all 502 tests pass, 81 hand-written texts the same with the same 7 not read, 1,132 of the 2,097 cards complete (54.0%), and the reference run repeats in what's played. The audit with the right words found none of 50 wrong. Timed back to back against 3b.3, the same games took about 6 to 8% longer, and after a speed fix they're level. Results below* | ✅ |
| 3b.5 | **Ranked vocabulary**, 3b.5 and 3b.6 merged (2026-11-26): the sentences worth the most complete cards first, whatever their kind, until 60% or the list flattens. *Done: 1,276 of 2,097 cards complete (60.8%) after three batches. The plan and results are below* | ✅ |
| 3b.6 | Merged into 3b.5 | — |
| 3b.7 | The four decks: hand-written and custom cards, built in one step (2026-11-26): 31 effects files' texts on 28 cards, with the engine they need. *Done: all 526 tests pass, every card of the four decks is ready, the hand-written check finds 88 the same, 0 different and the 38 pinned texts not read, and the reference run repeats. The results and fixes are below. The decks stay in `incoming/` until a new reference run is decided* | ✅ |
| 3b.7.1 | **The move** (2026-11-26): the four decks into `data/decks` with two variants each, `mega-venasaur` renamed `mega-venusaur`, the sim's `--decks`, tests that pick decks by name, and two reference runs. *Done: all 528 tests pass, the old reference repeats exactly with `--decks`, and the first 8-deck reference is the new baseline. The fixes and results are below* | ✅ |
| 3b.8 | **Sign-off** (2026-11-29): the coverage recount, the audit of 200, 100,000 random games each with the biased and the uniform agent on all eight decks, and the old decks' speed against M10, back to back. *Done: coverage 1,307 (62.3%); the audit found none of 200 wrong, and the user agreed; both 100,000-game runs pass after two Knock Out fixes; and the old decks run at 0.95× (engine) and 0.92× (IS-MCTS) of M10's time on identical games, after the slowdown was bisected and profiled to its causes and fixed. The results are below* | ✅ |

**Rules for the re-measurement (2026-11-25, before any run):** after the fix, IS-MCTS with the final θ plays hand θ, 6,400 games on seeds from
3,200,001, no invariant checks. M10's result stands if the whole interval is above 50%; mega-greninja's matchups are reported. The
weights aren't refitted. Then 320 games of the defaults (`--games 20 --seed 2000001`) are the run that later steps must repeat.

**What the fix measured (2026-11-25):**

- **The re-import** (`--offline data/decks data/archetypes`): 80 cards, 0 failures, 0 missing effects, all 16 lists legal. Checked
  against the 80 raw TCGdex files, nothing else the new importer does differently touches any of them, so only Greninja ex changed.
  The old cards, rebuilt from today's with that one put back, are in `replays/cards-m10/`, which git ignores, for replaying M10's
  training games. That copy is a reconstruction; it hasn't been checked by playing one back.
- **All 460 tests pass** on the new cards.
- **M10's result stands:** the final θ against hand θ, 6,400 games from 3,200,001, scores **57.8% (56.6% to 59.0%)**: 3,697 won,
  2,703 lost. The sign-off had 57.6%.
- **Mega-greninja isn't measurably weaker:** its score against the other decks, both sides together, is 62.2% (± 1.9) against
  64.1% (± 1.2) at the sign-off, on different seeds. Its matchups, both seatings averaged (± about 3.5, the sign-off's ± about
  2.1): basic-box 54.9% (53.3%), dragapult 60.4% (63.7%), ns-zoroark 53.1% (55.1%), its mirror 55.2% (54.6%).
- **By the deck A plays,** A less B (± about 3.8): dragapult +23.6, ns-zoroark +14.7, basic-box +12.0, mega-greninja +11.8. Each
  is within its error of the sign-off's.
- **The reference run** (IS-MCTS's defaults on both sides, `--agents ismcts,ismcts --games 20 --no-check --threads 16 --seed 2000001`): **158 to 162**, 18.4 turns and 140.8 actions a game,
  ended by Prize cards 266, no Pokémon left 37, deck-out 17. Later steps must repeat it in everything but the times.

**The first coverage report (2026-11-25):** `pokebot-import --standard`, 23 requests, then the same with `--offline` and 0 requests.

| | Complete | Missing effects | Problems | Total |
|---|---|---|---|---|
| Pokémon | 329 | 1,512 | 0 | 1,841 |
| Trainers | 34 | 196 | 1 | 231 |
| Energy | 10 | 15 | 0 | 25 |
| **All** | **373 (17.8%)** | 1,723 | 1 | 2,097 |

- **21 sets, 3,594 printings.** Left out as not legal: Delta Reign's 141, 121 old SVP promos, 30 classic reprints of 30th
  Celebration, 29 of Prismatic Evolutions and 21 others; and 30th Celebration's three Mew with letters for numbers.
- **2,097, not the prototype's 2,109:** 8 Basic Energy named "Basic Grass Energy" and the like are now the same cards as "Grass
  Energy", and 4 corrected 30th Celebration ex (Greninja, Espeon, Sylveon, Umbreon) now match their MEP promos exactly, which
  the promos' stage and HP confirm. A Python check repeats 2,097.
- **Complete today:** the cards with no text, our decks' cards and their reprints. The 40.1% expressible with today's vocabulary
  is what the translator would add; none of it is written yet.
- **One problem:** 30th Celebration's Ultra Ball has no text in TCGdex. The six corrected 30th Celebration ex no longer clash with
  their other printings.
- **Tera not checked: 163** Pokémon ex.
- **The reference run repeats** 158 to 162 in everything but the times, so nothing played changed.

**The four new decks (2026-11-25, chosen by the user):** `alakazam` and `festival-lead`, two popular single-Prize decks, and
`mega-lucario` and `mega-venasaur`, two evolution decks, in [`data/decks/incoming/`](data/decks/README.md) until they're playable. Sorted by the prototype
grammar, against the downloaded sets (distinct cards in each list):

| Deck | Cards | Already complete | Need nothing new | Need new vocabulary | Not parsed |
|---|---|---|---|---|---|
| `alakazam` | 24 | 12 | 3 | 5 | 4 |
| `festival-lead` | 27 | 11 | 3 | 4 | 9 |
| `mega-lucario` | 27 | 14 | 1 | 6 | 6 |
| `mega-venasaur` | 25 | 13 | 3 | 5 | 3, and Ultra Ball (PAF 91) |

- **What they need most:** damage prevention (three decks), Abilities on evolving or when played, Ability locks, self-damage,
  Energy counts, HP passives and next-turn damage effects (two each).
- **The hardest:** `festival-lead`. Festival Grounds, Dipplin and Seaking attacking twice (the extra-attack flow is built, but
  no card uses it yet), Forest of Vitality (the rule question exists), Kieran's "choose 1", and Gladion's Final Battle's "only
  when it is the last card in your hand".
- **Special Energy with triggers or prevention:** Telepathic, Enriching and Mist Energy in `alakazam`, Growing and Rocky
  Energy in the others. Meganium's "each Basic {G} Energy provides {G}{G}" is a rule question (Energy provided) with no passive
  for it yet.
- **Printings from rotated sets:** Rare Candy (SVI 191), Switch (SVI 194), Boss's Orders (PAL 172) and Ultra Ball (PAF 91).
  Their sets aren't in `sets.json`, so the importer can't find them yet.
- **Variants for later:** other `basic-box` and `dragapult` lists, and `basic-box` lists with Mew ex or Mega Rayquaza ex,
  as [archetype lists](data/archetypes/README.md). Mega Rayquaza ex is a Delta Reign card, whose data isn't trusted yet.

**3b.7's design (2026-11-26, before any of it was built):** the four incoming decks need 31 texts on 28 cards, most of them engine
work: passives on Special Energy; Ability locks (a Stadium's, and the Active facing Flutter Mane); Energy that provides two (Wild
Growth); evolving the turn played (Forest of Vitality); immunity to Special Conditions (Festival Grounds); no counters on the Bench
(Battle Cage); an ACE SPEC lock (ACE Nullifier); one fewer Prize (Lillie's Pearl); attacking twice (Festival Lead); a trigger on
attaching Energy from the hand (Telepathic Psychic Energy, Enriching Energy); counters for each card in hand (Powerful Hand);
"choose 1" (Kieran); the last card in hand and a damage bonus by attacker (Gladion's Final Battle, Premium Power Pro); healing a
Mega and taking its Energy (Wally's Compassion); looking at the top with "up to" and a shuffle (Bug Catching Set); protection of
Benched Pokémon (Spherical Shield, Flower Curtain); `has_ability` filters (Cornerstone Stance, Boom Boom Groove); and Brave
Bangle's bonus against Pokémon ex. Each card's effects file keeps what the translator already read of it, so the hand-written
check compares those parts too. Cornerstone Mask Ogerpon ex is recorded as Tera, as the other masks are.

**Its rules (2026-11-26, before any of it was built):** every card of the four decks has its effects; every new engine piece has a
test; the hand-written check passes, with the new texts it can't read added to the pinned list; random games with the four decks
keep every card accounted for and every invariant; the reference run repeats 158 to 162 while the decks stay in `incoming/`.
Moving them into `data/decks` changes the reference run, so it's a step of its own, with a new baseline decided first.

**Known approximations:** an Ability lock is all or nothing (a Pokémon with the excepted Ability keeps all of its Abilities); a
locked Pokémon still counts as "has an Ability" for `has_ability` filters; Festival Grounds clears a Special Condition at Pokémon
Checkup or when Energy is attached from the hand, not the moment it's played; Wally's Compassion needs any damaged Pokémon to be
played; Kieran's two choices are asked as yes or no.

**Its results (2026-11-26):** the first test run had 3 failures, all fixed. Random games with the incoming decks overflowed
the list of Abilities used this turn (12), because Mega Venusaur ex's Solar Transfer can be used as often as you like and each
use was recorded; now only Abilities limited to once per turn or one per name are recorded. A card-rules test fixture swapped a
Prize card for one both players had seen, which broke the Prize-card invariant; it now swaps in a card nobody knows the place
of. A translator test from 3b.5.3 expected a `may` the translator rightly drops ("you may ... up to"). After the fixes all
526 tests pass. The import reports every card of the four decks ready (19 of them by translation). The hand-written check
finds 88 the same, 0 different and the 38 pinned texts not read. The translator still reads every text of 1,270 of Standard's
2,097 cards, as after 3b.5.3; that count leaves out effects files, so 3b.7's own files don't add to it. The reference run
repeats: 158–162, 18.4 turns and 140.8 actions a game, ended by Prize cards 266, no Pokémon 37, deck-out 17.

**3b.7.1's design (2026-11-26, before any of it was built):** the four decks move from `incoming/` into `data/decks`, and
`mega-venasaur` becomes `mega-venusaur`, since a deck's file name is its archetype's name everywhere. Each gets an archetype
folder with `main.txt` and two variants of a few slots from the 139 ready cards, as the first four have. The sim plays every deck
in `data/decks`, so it gets `--decks a,b,...`: the named decks, sorted as before, with the archetype library cut to their
archetypes (`ArchetypeLibrary::only`), since IS-MCTS's opponent model would otherwise guess among 24 lists instead of 12. Game
`i`'s seed and pairing depend only on `i` and the sorted decks, so `--decks` with the first four plays the old games exactly.
Tests that took `decks[0]` and `decks[1]` (basic-box and dragapult, as the filesystem listed them) now name them, and the real
decks load sorted. Tests that loop over every pairing now play the new decks too. The client's default decks are named
(`basic-box` against `dragapult`) instead of "the first two".

**Its rules (2026-11-26, before any run):** all tests pass, with the archetype test seeing 8 archetypes of at least 3 lists
each. **The old reference** is the reference command with `--decks basic-box,dragapult,mega-greninja,ns-zoroark`; it must repeat
158–162, 18.4 turns and 140.8 actions a game, endings 266/37/17, and any difference is a bug. 3b.8's speed check uses it. **The
new reference** is the reference command with `--games 10` on all eight decks: 64 pairings, 640 games. Its first result is the
baseline, with no target, but it must have no draws and no games ended by the action limit, as either would mean a stuck game.
Later steps must repeat it unless they're meant to change play. Ten games a pairing is too few to read anything into a pairing's
win rate.

**Its results (2026-11-29):** the new decks found two bugs and two tests that leaned on the old deck set.
- **A card lost:** `attach_spread` with no Pokémon to attach to (Mega Lucario ex's Aura Jab with an empty Bench) still took the
  Energy from the discard pile. Now nothing is offered, and `move_chosen` never takes a card it has nowhere to put. It has a test.
- **A stack overflow:** the and-tree is a depth-first recursion bounded by its node budget, not its depth, and Mega Venusaur ex's
  Solar Transfer ("as often as you like") gives a turn hundreds of distinct free actions, so the 8-deck run died after 32 games
  (exit code 0xC00000FD). `AndTreeOptions::max_depth` (100) stops it; it has a test, and the old reference shows it never binds there.
- **Tests:** the endgame agent's real-deck test now names the two pairings its seeds used to give. The coverage test plays 4,000
  games, so each deck plays about as often as before, and lists Genesect's Magnetic Blast ({M}) and Applin's Rolling Tackle ({R})
  as unpayable in their decks.
- **The import:** all 8 decks and 24 lists ready and legal. All 528 tests pass.
- **The old reference** (`--decks basic-box,dragapult,mega-greninja,ns-zoroark`) repeats exactly: 158–162, 18.4 turns and 140.8
  actions a game, endings 266/37/17.
- **The first 8-deck run** (all eight decks, `--agents ismcts,ismcts --games 10 --no-check --threads 16 --seed 2000001`): 328–312
  (51.2%, 47.4% to 55.1%), 18.6 turns and 171.3 actions a game, ended by Prize cards 510, no Pokémon left 106, deck-out 24, no
  draws and none at the action limit. The greedy fix below replaced it as the baseline.
- **Cost:** the 8-deck run took 1,195 s for 640 games, 1.87 s a game, about 5½× the old decks' time per game on the same machine that day
  (0.34 s a game, 109 s for 320). Playout actions per game roughly tripled (65,552 and 56,042 against 21,852 and 20,991), which points at
  playouts on the new decks running far longer, not at the search. That's for the speed goal, not a fault in play.
- **Why (2026-11-29, measured after the fix):** the playouts' greedy policy used Solar Transfer over and over.
  Moving an Energy leaves e unchanged (the Energy feature counts all of a side's Energy, and the learned weights put about 0 on
  ready attackers), while ending the turn lets the opponent draw, so a pointless move scored better than ending the turn, up to a
  playout's 2,000-action limit. Greedy now takes an Ability usable as often as you like only if it scores strictly better than
  the position as it is. No card in the first four decks has one, so the old reference can't change; the 8-deck reference
  changes and its baseline must be measured again.
- **After the fix:** all 529 tests pass. The old reference repeats exactly (158–162, 18.4 turns, 140.8 actions, 266/37/17).
  Playout actions a game fell from 65,552 and 56,042 to **19,008 and 19,304**, below the old decks' 21,852 and 20,991, and the
  8-deck run took 566.7 s instead of 1,194.6 s, so the loop was the cause.
- **The new reference** (all eight decks, `--agents ismcts,ismcts --games 10 --no-check --threads 16 --seed 2000001`): **328–312**
  (51.2%, 47.4% to 55.1%), 18.4 turns and 166.1 actions a game, ended by Prize cards 515, no Pokémon left 103, deck-out 22, no
  draws and none at the action limit. Later steps must repeat it unless they're meant to change play.
- **What's still slower:** an 8-deck game costs 0.89 s against the old decks' 0.32 s (102.8 s for 320, the same day), and a
  playout action about 220 µs against 73 µs (4.19 s of playouts for 19,008 actions, against 1.59 s for 21,852). The new decks'
  rules work (Ability locks, Energy passives, more modifiers to visit) and greedy's wider choices are the likely costs; they're
  for the speed goal, not measured further here.

**3b.8's design and rules (2026-11-29, before any run):** the done-when checks still open, each with its rule.
- **Coverage:** `pokebot-import --offline --standard` must count at least 1,259 of the 2,097 cards complete (1,276 at 3b.5.3).
- **The audit:** `pokebot-import --offline --audit 200 --seed 38`, 200 translated texts of cards without an effects file, chosen
  at random, so attacks, Abilities and Trainers come in their shares. Claude checks every one against its effects and what the
  compiler adds and writes a review sheet with a verdict for each; the user reviews it and has the last word. At most 4 may be
  wrong. With none wrong, the audit is done. Otherwise each wrong one's rule is fixed, with a test and the text pinned, and a
  fresh 200 (`--seed 39`) must have at most 4 wrong.
- **Random games:** `pokebot-sim --games 100000 --agent biased --seed 1`, and the same with `--agent random`, on all eight decks
  with the invariant checks: no broken invariant and no crash. Games ended by the action limit are reported, and if there are any,
  one is looked at before the sign-off.
- **Speed:** M10's commit (`4bab2b9`) is checked out beside the repo (`git worktree add ..\pokebot-m10 4bab2b9`) and built for
  release, with `replays/cards-m10` (the 80 cards as M10 had them) as its `data/cards/generated`. From that folder, so both play
  M10's data, M10's build and today's run `--agents ismcts,ismcts --games 10 --no-check --threads 16 --seed 2000001` and
  `--games 20000 --agent biased --no-check --seed 1`, in the order M10, today, M10, today, each build's two times added. Today's
  must be at most 1.10× M10's in both. Every M3b change was meant to leave the old cards alone, so both builds should play the
  same games (the same results line); if they don't, time per action is compared instead and the difference is found before the
  sign-off. Over 10%, the cost is found and fixed before the sign-off.

**3b.8's results so far (2026-11-29):**
- **Coverage:** 1,307 of 2,097 cards complete (62.3%), above the 1,259 needed; 903 of them by translation alone.
- **The audit** (seed 38): 200 of 1,344 translated texts, 186 attacks, 9 Abilities and 5 Trainers. Claude found none wrong;
  the review sheet, with the judgment calls first, is research/m3b-audit-200.md. **The user
  reviewed it and agreed (2026-11-29), so the audit passes** and no fresh sample is needed.
- **The random games broke an invariant in both runs:** a Stage 2 Pokémon whose damage had reached its HP less Gravity Mountain's
  30 wasn't Knocked Out (Dragapult ex, biased game 3691; Meganium, uniform game 566). Knock Outs were checked after damage and
  effects, not after a Stadium, a Tool, evolving or a retreat that lowers HP with no effect running. Now every main-phase
  action that finishes with no effect running and only the main-phase decision left checks for Knock Outs, and so does a
  retreat that ends by choosing its Energy. With nothing Knocked Out the check changes nothing, so the old reference shouldn't
  move. It has a test. Both runs are to be repeated.
- **After that fix:** all 530 tests pass, and the old reference repeats exactly. **The biased run passes:** 100,000 games in
  122.5 s, no broken invariant, 37.0 turns and 142.1 actions a game, ended by Prize cards 37,736, no Pokémon left 23,999,
  deck-out 38,230, 35 draws, none at the action limit; the first player won 51.2% of decided games.
- **The uniform run stopped in the middle of a retreat** (game 18844): the Active Thwackey, with 100 damage and Growing Grass
  Energy's +20 HP, had that Energy discarded as the first of its Retreat Cost, and the check fired while the second was still to
  be chosen. A Retreat Cost is paid at once, so nothing is Knocked Out halfway; the engine only asks for the Energy one at a time.
  Once the retreat finishes, the check after it Knocks the Pokémon Out on the Bench, which is the right result. So the invariant
  now waits while a retreat's Energy is being chosen, and a test plays this through. The uniform run is to be repeated.
- **The speed check failed.** Both builds played exactly the same games on M10's data, every results line equal, so M3b
  changes nothing the old decks play. But today's build took 61.8 + 62.3 = **124.1 s** for IS-MCTS against M10's 42.7 + 45.7 =
  88.4 s (**1.40×**), and 8.3 + 7.8 = **16.1 s** for the plain engine against 7.1 + 7.0 = 14.1 s (**1.14×**), both over 1.10×.
  The search lost more than the engine, so the cost is in what runs on every action. `GameState` grew only 72 bytes (2,696 to
  2,768), and M3b's rules are each skipped by a `CardTable` flag when no card in the game uses them. What isn't is the new Knock
  Out check, which ran `handle_knockouts` after every main-phase action: the max HP of up to 12 Pokémon, each a walk over every
  passive in play, and the search applies actions far more often than a game does. HP can only fall outside damage and effects
  by evolving, or by a Stadium, Tool or retreat when some card in the game changes max HP, so the check now runs only then.
  The check is to be run again; if it still fails, the next cost is found before the sign-off.
- **After both fixes:** all 531 tests pass. **The uniform run passes:** 100,000 games in 216.6 s, no broken invariant, 47.8 turns
  and 205.8 actions a game, ended by Prize cards 2,909, no Pokémon left 2,976, deck-out 94,108, 7 draws, none at the action
  limit. **The speed check still fails**, again on identical games: IS-MCTS 59.3 + 59.7 = 119.0 s against M10's 42.1 + 47.4 =
  89.5 s (**1.33×**), the engine 8.0 + 7.6 = 15.6 s against 6.9 + 7.0 = 13.9 s (**1.12×**). So the Knock Out check was a small
  part. Every M3b rule is gated and the hashes add only a few bits, so the rest is spread over what runs constantly (bigger
  `Modifier`, `CardFilter` and `Step` structs, more checks in `applies` and `matches`) or in something not yet seen. It has to
  be measured, not guessed: a profiler, or the 16 commits since M10 that touch the engine or the agents, bisected.
- **How it's bisected (2026-11-29, before any run):** three points first, each in its own worktree beside the repo and built for
  release: `5242999` (3b.3's vocabulary in the engine), `beebfdd` (3b.4 with its speed fix) and `fd490b8` (3b.7). A script runs
  M10, the three and today's working tree from M10's folder, in that order, twice: 60,000 biased games without checks, then
  IS-MCTS with `--games 5`. It adds each build's two times, gives each against M10, and warns if a build plays different games.
  The stretch where the ratio grows is then narrowed the same way, until the commits that cost the most are known.
- **The first bisect:** every build played M10's games. Against M10, summed over two rounds:

  | Build | Engine | IS-MCTS |
  |---|---|---|
  | `5242999` (3b.3) | 1.04× | 1.02× |
  | `beebfdd` (3b.4) | 1.19× | 1.18× |
  | `fd490b8` (3b.7) | 1.11× | 1.33× |
  | today | 1.10× | 1.36× |

  The engine figures move up and down by more than the steps between them (3b.4 slower than 3b.7 can't be real), so they
  can't be read at this size. IS-MCTS grows in two stretches: 3b.3 to 3b.4 (+27% in one round, +6% in the other, so
  uncertain), and 3b.4 to 3b.7 (+13% in both rounds). The next round builds the commits inside them, `d669334`, `be33bf5` and
  `b6044d0`, and times IS-MCTS alone over three rounds.
- **The second bisect** (IS-MCTS, three rounds, every build on M10's games): M10 1.00×, `5242999` 1.04×, **`d669334` 1.16×**,
  `beebfdd` 1.17×, `be33bf5` 1.16×, `b6044d0` 1.18×, **`fd490b8` 1.33×**. Two commits hold the cost: 3b.4's engine (+12%) and
  3b.7 (+15%), steady in every round; the others cost nothing.
- **The cause:** the search builds a `World` for every sampled world (greedy alone builds 3 for each decision it scores), and
  each `World` builds a `CardTable`, whose constructor ran `find_damage_passives`: a walk over all 120 cards, their passives and
  each of their Abilities' passives. 3b.4's speed fix added that walk to save walks over the passives in play, which is why
  `beebfdd` came out level with `d669334`: it moved the cost rather than removing it. 3b.7 made the walk cover every kind of
  passive and Energy. **The fix:** `CardDB::add` works out each card's `modifier_kinds` once, when it's loaded, and the
  `CardTable` ORs the 120 masks. The flags are the same, so nothing played changes. To be measured again.
- **After it** (three rounds, M10 against today): the engine **1.10×** (69.4 s against 63.2, 2.0 to 2.1 s slower in every round, so
  just within the limit), IS-MCTS **1.25×** (105.0 s against 83.8), down from 1.33×. So the walk was 3b.7's part, and 3b.4's
  +12% (`d669334`) is something else: that commit added no walk that isn't gated now, and each candidate on its hot path (two
  more loops over the lasting effects in `attack_damage`, a `CardFilter` more in every `Modifier`, `LastingEffect` from 12 to 14
  bytes) looks too small alone. It can't be bisected further, being one commit.
- **The profile** (gprof, the same MinGW compiler, built with `-pg` and linked with `--disable-dynamicbase`, since gprof can't
  match addresses under ASLR; 16 IS-MCTS games on the main thread from M10's folder, `5242999` against `d669334`): the call
  counts match exactly, as the same games must. One function grew: **`rules::attack_damage`, 3.59 s to 4.80 s (+34%) over
  260 million calls**, mostly from the evaluation's turns to Knock Out. `max_hp` (224 million calls, 3.54 and 3.39 s) and
  `weakness` (170 million, 3.14 and 2.93 s) stayed level, but they're as hot. **The fix:** every passive walk on that path is
  now skipped when no card in the game has a passive of its kind: `attack_damage` walks for `damage_dealt` only if some card
  has one, and `max_hp`, `weakness`, `retreat_cost` and `bench_size` look only if some card changes them. The answers are the
  same, so nothing played changes. A pairing whose two decks have no passive of a kind now skips walks M10 made too (only
  basic-box changes max HP or Weakness, and only ns-zoroark adds damage). To be measured again.
- **After it** (three rounds, M10 against today, identical games): the engine **0.95×** (58.2 s against 61.0, faster in every
  round), IS-MCTS **0.92×** (71.6 s against 77.6, faster in every round). **The speed check passes,** with room: today's code is
  faster than M10's on the old decks.

**M3b's sign-off (2026-11-29):** every done-when is met.
- **Coverage:** 1,307 of the 2,097 Standard cards complete (62.3%), against the 1,259 needed; 903 of them by translation alone.
- **The four new decks** (alakazam, festival-lead, mega-lucario, mega-venusaur) are fully playable and in `data/decks`, with two
  archetype variants each. The 8-deck reference was measured before 3b.8's Knock Out fixes, so A1 ran it again after them and
  recorded that run as the baseline ([A1's result](#a-foundation)).
- **The audit:** none of 200 translated texts wrong, which the user reviewed and agreed to.
- **Random games:** 100,000 biased and 100,000 uniform random games on all eight decks with every invariant checked, no problems.
- **Speed:** the old decks at 0.95× (engine) and 0.92× (IS-MCTS) of M10's time, on identical games.
- **Found and fixed on the way:** a card lost by `attach_spread` with an empty Bench; a stack overflow in the and-tree from Solar
  Transfer; greedy playouts looping on it; Pokémon not Knocked Out when a Stadium, Tool, evolution or retreat lowered their HP;
  and the slowdown, which came from rebuilding each `CardTable`'s passive flags for every world and from passive walks that could
  find nothing on the hottest rules calls.

**Why 3b.5 and 3b.6 were merged (2026-11-26):** 3b.5's own vocabulary (triggers, Abilities with costs, locks, HP and
Retreat Cost) is a long tail. Of Standard's 300 Ability texts, the commonest unread shapes are evolving from the hand (10),
being damaged by an attack (11, and 2 on Tools), Knocking Out itself (3) and not being Knocked Out (4); the rest are mostly
one-offs. Read, they might complete 15 to 30 cards, while 127 more are needed for 60%. 3b.6's attack shapes are commoner. But
the counts so far are of the first sentence each text can't read, not of cards completed, since a card with two unread texts
gains nothing from one.

| Step | Builds | Status |
|---|---|---|
| 3b.5.1 | **The measurement:** `--check-translations` also counts, over cards without an effects file and with exactly one text not read, that text's first unread sentence, so shapes rank by the cards they'd complete. *Done: 883 cards without an effects file have exactly one text not read, and the list is flat: the top shape stops 13 cards, the 40th 2* | ✅ |
| 3b.5.2 | **The first batch**, built in one step: the gust the opponent chooses and damage to the new Active, drawing up to a hand size, discarding the opponent's Tool before damage, random cards from their hand and the top of a deck, a condition on damaged Benched Pokémon, "this Pokémon can't retreat" next turn, healing the Active, and the triggers on evolving and on being damaged by an attack. At most about 80 cards by the list, perhaps 50 to 70. *Built: all 511 tests pass, 81 hand-written texts the same with the same 7 not read, 1,214 of the 2,097 cards complete (57.9%, 82 more), and the reference run repeats. The audit, with the right words, found 1 of 50 wrong, and its rule is fixed. The speed check wasn't run* | ✅ |
| 3b.5.3 | **The second batch**, in one step: typed Energy counts and coins for each Energy, Pokémon with a named attack, "−" damage per counter, "you may do N more damage", "discard a card from your hand, if you do", no damage counters, Pokémon on the Bench, extra Energy beyond the cost, for each heads an Energy, Special Energy and Tera as nouns, Energy attached in any way you like, and the first turn. At most about 55 cards by the list. *Done: all 516 tests pass, 81 hand-written texts the same with the same 7 not read, 1,276 of the 2,097 cards complete (60.8%), so M3b's 60% is reached, the audit of 50 found none wrong, and the reference run repeats* | ✅ |
| 3b.5.4 on | Batches from the top of that list, each as 3b.3 was: engine, translator, then audit and runs. The evolving and damaged-by-attack triggers go in the first batch whatever their rank, as they're cheap (the events exist) and open a recurring Ability shape. The one-off Abilities are left to 3b.7, which writes the four decks' cards | ⬜ |

**Its rules (2026-11-26, before any of it was built):** each batch: every hand-written text read loads the same; an audit of 50
texts using that batch's vocabulary, at most 1 wrong; the reference run repeats, 158 to 162; and timed back to back against
3b.3's commit (`..\pokebot-base`), within noise. M3b's 60% stays the target; no batch has its own.

**What 3b.5.3 measured (2026-11-26):**

- **On all of Standard:** **1,276 of 2,097 cards complete (60.8%)**, against 1,214, so **62 more**, above the list's 55. **M3b's coverage
  rule (at least 60%, 1,259) is met.** 903 complete by translation. Texts read: attacks 1,278 of 1,757 (72.7%), Abilities 75 of 300,
  Trainers 68 of 164.
- **The incoming decks:** mega-lucario 19 of 27 cards ready (Aura Jab now reads), mega-venasaur 22 of 25; alakazam 15 of 24 and
  festival-lead 14 of 27 unchanged.
- **The audit** (`--audit 50 --seed 5 --using of:self_energy,has_attack,extra_energy_at_least,first_turn,special,attach_spread,`
  `self_damaged:false`): 50 of the 53 texts using this batch's vocabulary. Each was checked by hand; **none was wrong**. It had typed
  Energy counts 20, Energy in any way you like 12, the first turn 4, extra Energy 4, the Round attack 4, Special Energy 4, no
  damage counters 2. **Two approximations it showed:**
  - Marnie's Grimmsnarl ex's "you may search … Then, shuffle your deck" shuffled even when you said no. **Fixed:** the shuffle goes
    inside the `may` after `attach_spread` too, as it already did after a search, and a test pins it.
  - Enhanced Hammer ("discard a Special Energy from 1 of your opponent's Pokémon") offers any of their Pokémon with Energy, so one
    without Special Energy can be chosen and nothing happens. It doesn't stop a play the rules allow; it's left as a known
    approximation.
- **The reference run repeats** 158 to 162, 18.4 turns and 140.8 actions a game, in 95.3 s.
- **The ranked list now:** 778 cards with exactly one text not read; the top shape stops 12 ("your opponent reveals their hand"),
  then 7, 6, 5 and 4s.

**What 3b.5.2 measured (2026-11-26):**

- **On all of Standard:** **1,214 of 2,097 cards complete (57.9%)**, against 1,132, so **82 more**, at the top of the guess of 50 to
  70 and near the list's 80. 841 complete by translation. Texts read: attacks 1,205 of 1,757 (from 1,128), Abilities 73 of 300
  (from 51), Trainers 64 of 164 (from 59). **45 more are needed for 60% (1,259).**
- **The incoming decks:** alakazam 15 of 24 cards ready (from 14), mega-lucario 18 of 27 (from 17), mega-venasaur 20 of 25 (from 19).
- **The audit's words were wrong again:** `until` is also the key of every lasting effect, so 35 of the 50 drawn were lasting
  effects from 3b.2 and 3b.4. All 50 were checked by hand and none was wrong, but only 15 used this batch's vocabulary (the
  top of a deck 7, drawing until 3, the gust, a random card, the Tools, and the damage trigger twice), and none the evolve
  trigger or the Bench condition. It's run again with `until:5` to `until:8` in place of `until`. **The lesson for `--using`:** a
  word must be an op, or a key or `key:value` that only the new vocabulary has.
- **The reference run repeats** 158 to 162, 18.4 turns and 140.8 actions a game, in 100.9 s.
- **The audit again** (`until:5` to `until:8` in place of `until`): 50 of the 95 texts, every one this batch's vocabulary: the top
  of a deck 19, the gust 9, drawing until 5, the Tools 4, the evolve trigger 5, the damage trigger 3, a random card 4, the Bench
  condition 2 (some texts have two). **One was wrong:** Samurott's Torrential Whirlpool ("you may switch your Active Pokémon … If
  you do, switch out your opponent's Active Pokémon") required the opponent to have a Benched Pokémon, so it couldn't be used to
  switch your own when they had none. **The fix:** effects after "If you do" add no requirements. A test pins it.
- **The speed check wasn't run:** the 3b.3 copy for timing back to back was removed. Speed is taken up as a goal of its own
  ([long-term goals](#a-foundation)); the 10% check of M3b's sign-off stays.
- **The ranked list now:** 823 cards have exactly one text not read; the top shape ("your opponent reveals their hand") stops
  11, the next 7, and then 6, 4 and 3s.

**3b.4's design (2026-11-25, before any of it was built):** in the cached Standard sets, lasting damage changes and prevention
(about 80 texts: less damage next turn 28, prevention next turn about 35, the Defending Pokémon doing less 10, taking more 3, this
Pokémon doing more next turn 4) and passives (about 20: less damage 9, prevention from Pokémon ex 2, on the Bench 3, less damage
while Active 3, effects prevented 3), plus "the Defending Pokémon can't use attacks" (6) and the attack coin flip (4). Left for
later: triggers when damaged (11, 3b.5), "effects of attacks and Abilities" (4), and discarding the Defending Pokémon (2).
**A guess, to be measured:** about 110 texts, perhaps 40 to 90 more cards complete. Two rules questions are taken as
approximations until checked against a ruling: being switched by an attack isn't counted as an effect that prevention stops,
and "takes less damage from attacks" doesn't reduce damage a Pokémon does to itself.

**Its rules (2026-11-25, before any of it was built):** every hand-written text the translator reads must load the same, and a
text leaves the pinned list only if it's then read and loads the same; an audit of 50 texts using the new vocabulary (`--seed 3`,
with `--using`): at most 1 wrong, each wrong one's rule fixed; the reference run repeats, 158 to 162, 18.4 turns and 140.8
actions a game; no coverage threshold.

**What 3b.4 measured (2026-11-26):**

- **Against the hand-written cards:** 88 texts, 81 the same, 0 different, the same 7 not read.
- **On all of Standard:** **1,132 of 2,097 cards complete (54.0%)**, against 1,047, so **85 more**, inside the guess of 40 to 90.
  759 complete by translation. Texts read: attacks 1,128 of 1,757 (from 1,043), Abilities 51 of 300 (from 35).
- **The incoming decks:** mega-lucario 17 of 27 cards ready (from 16), mega-venasaur 19 of 25 (from 18).
- **The audit's words were wrong.** `--using` matches ops, keys and `key:value`, and the new lasting kinds and passives are values
  (`effect:takes_less`, `modify:damage_taken`), so the words `takes_less`, `deals_less`, `takes_more`, `attack_flip`,
  `damage_taken` and `prevent_damage` matched nothing. The 50 drawn (of 78) were prevention with effects (16), the Bench barrier
  (2), less damage while Active (2), this Pokémon doing more next turn (3), and 27 "can't attack" texts, mostly 3b.2's vocabulary.
  All 50 were checked by hand and none was wrong, but the sample has no texts for less damage, more damage taken, the attack flip
  or damage passives, so it doesn't meet the rule. It's run again with `effect:` and `modify:` words.
- **The audit again** (`--audit 50 --seed 3 --using effect:takes_less,effect:prevent_damage,effect:deals_less,effect:takes_more,`
  `effect:attack_flip,effect:damage_bonus,modify:damage_taken,modify:prevent_damage,modify:prevent_effects,if_active,if_benched`):
  50 of the 97 texts that use 3b.4's vocabulary. Each was checked by hand. **None was wrong**, within the rule of at most 1. The
  sample: less damage next turn 14, prevention with effects 12, prevention of damage only 2, up to an amount 1, from Basic Pokémon
  3, the Defending Pokémon doing less 5 or taking more 2, the attack flip 2, this Pokémon doing more next turn 2, and passives:
  less damage 4, prevention from Pokémon ex 1, less damage while Active 2.
- **The protection tests' deck had 8 copies of one card**, so every one of their games was refused; it has 4 now.
- **One approximation the audit showed:** "attacks used by your opponent's Active Pokémon do N less damage" uses `damage_dealt`,
  which applies only to damage to the Active Pokémon, so a spread attack's damage to the Bench isn't reduced.
- **The reference run repeats** 158 to 162, 18.4 turns and 140.8 actions a game, the same endings, but took **229.3 s**, against 84 to
  100 s. The first 112 games went about five times slower than before (16 games in 22 to 31 s), and the rest at the old pace (16
  in 3 to 5 s). A slowdown from the code would show in every game, so this looks like the machine being busy at the start, but it
  isn't known; the run is repeated.
- **Repeated, it took 134.5 s,** again with a slow stretch (games 80 to 112), and search time per game went from about 2.4 s to
  3.3 s. Repeated in the same place, that points at the code, though it isn't proven: the damage calculation, which the agents
  call very often, now walked the Tools and Abilities in play twice, and choosing targets for an attack walked them once per
  Pokémon. **The fix:** one walk per damage calculation for all three passives (`damage_dealt`, `damage_taken`, `prevent_damage`),
  and choosing targets walks once to see whether any effects prevention is in play at all before checking each Pokémon.
- **After the fix, all 502 tests pass, and the run repeats again but took 341.6 s,** slow from the first game to the last, with every
  part of the search about three times slower, the or-tree too (0.06 s a game against 0.02), though the fix only made the code do
  less. Single runs on this machine have now taken 84, 88, 100, 229, 134 and 342 s, so they can't show a slowdown. **Next:** the
  same games from 3b.3's commit and from today's code, built in two folders and run one after the other.
- **Back to back** (one run each, 3b.3 first, then 3b.4): IS-MCTS, 96 games (`--games 5`), **25.1 s against 27.1 s** (+8%), search
  1.97 and 1.86 s a game against 2.11 and 2.00 (+7%); the plain engine, 20,000 biased games, **2,981.6 against 2,814.1 games a
  second** (5.6% slower). Both played exactly the same games, so 3b.4 changes nothing the old decks play. The long single runs
  were the machine, not the code. The cost is real but small: under M3b's limit of 10%, which counts all of M3b against M10, so
  3b.5 and 3b.6 have little room left. A way to win it back: decide once, when a game's cards are loaded, whether any of them
  has a damage passive, and skip the walk when none does.
- **The speed fix (2026-11-26):** `CardTable::has_damage_passives()`, set when the table is built. Without a damage passive, the damage
  calculation looks through the passives only when the defender is Active, as before 3b.4, and effects prevention doesn't look
  at all. *Done: all 503 tests pass. Back to back again, 3b.3 first: IS-MCTS 28.0 s against 26.8 s, search 2.19 and 2.07 s a
  game against 2.09 and 1.98; the plain engine 2,889.3 against 2,858.0 games a second (1.1% slower). 3b.3's own times moved by
  up to 12% between the two pairs (25.1 to 28.0 s), so the remaining difference is inside the noise: the cost is won back.*

**How 3b.4 is built:** prevention and reductions are effects on the defender, so `ignore_defender_effects` skips them for an Active
defender. Effects prevention is checked as each effect happens: a shielded Pokémon can't be chosen for anything but damage, and
gets no Special Condition or lasting effect. The new lasting fields are hashed so that an effect without them hashes as before.

**3b.3's design (2026-11-25, before any of it was built):** the vocabulary most often missing, counted in the cached Standard sets
(2,108 cards, 2,316 texts): healing (about 100 texts), damage to the attacker itself (83), "if tails, this attack does nothing" (44),
conditions on the opponent's Active Pokémon (60) and on the attacker (67, some already read), counts (about 40 not yet expressible),
Weakness or Resistance ignored (25), damage to each of several Pokémon (15), and discarding an Energy from the opponent's Active
Pokémon (28). Left for later: healing "the same amount of damage you did", counts of one Energy type, "extra Energy beyond this
attack's cost", and "if you can't discard …, this attack does nothing". **A guess, to be measured:** these shapes are in about
300 texts, but many of them have another sentence 3b.3 doesn't read, so perhaps 100 to 250 more cards become complete.

| Step | Builds | Status |
|---|---|---|
| 3b.3.1 | The engine's vocabulary: `heal_self` and `heal_to`, `damage_self`, `"each": true` targets, `"on": "active"`, `ignore_weakness` and `ignore_resistance`, five conditions and five counts. *Done: all 492 tests pass, and the reference run repeats 158 to 162, 18.4 turns and 140.8 actions a game, with the same endings (88.2 s against 84.4 s, one run each, so not a measured slowdown; speed is checked at sign-off)* | ✅ |
| 3b.3.2 | The translator's sentences for them, and "if tails, this attack does nothing". *[Done](tools/import/translate.md#how-it-reads): all 493 tests pass, the 81 hand-written texts read still load the same with the same 7 not read, and 1,047 of the 2,097 cards are complete (49.9%), 674 of them by translation* | ✅ |
| 3b.3.3 | `--audit --using`, the runs, the audit and the record. *[Done](tools/import/main.md#--audit-a-sample-of-translations): the audit of 50 found none wrong, and the reference run repeats* | ✅ |

**Its rules (2026-11-25, before any of it was built):**

- every hand-written text the translator reads must load the same; a text leaves the pinned list of texts not read only if it's
  then read and loads the same;
- an audit of 50 texts whose effects use the new vocabulary (`--seed 2`, with `--using`): at most 1 wrong, and each wrong one's rule
  is fixed;
- the reference run repeats, 158 to 162, 18.4 turns and 140.8 actions a game;
- no coverage threshold; the gain is reported against the guess above.

**What 3b.3.3 measured (2026-11-25):**

- **The audit** (`--audit 50 --seed 2 --using` the new ops, conditions, counts, `each`, `on:active` and `damage_inside_if`): 50 of the
  276 texts that use 3b.3's vocabulary, 49 attacks and 1 Ability. Each was checked by hand against its effects. **None was wrong**,
  within the rule of at most 1. The sample had damage to itself (11), healing (11, one of them Potion), "if tails, this attack does
  nothing" (5), discarding an Energy from the opponent's Active (6), conditions on the opponent's Active (8), counts (4), damage to
  each Benched Pokémon (3) and Weakness or Resistance ignored (2).
- **Two choices the audit leans on, as designed:** an Item or Ability that heals 1 of your Pokémon needs a damaged one, as our
  hand-written cards leave out a card that would do nothing; and "Pokémon ex or Pokémon V" reads as a Pokémon ex, since no Pokémon V
  is in Standard.
- **The reference run repeats** 158 to 162, 18.4 turns and 140.8 actions a game, the same endings. It took 100.4 s, after 84.4 s and
  88.2 s. 3b.3.2 and 3b.3.3 changed only the importer, which the sim doesn't run, so these times vary by at least 14% from run to
  run on this machine; speed is measured at sign-off, not from single runs.

**What 3b.3.2 measured (2026-11-25):**

- **Against the hand-written cards:** 88 texts, 81 the same, 0 different, the same 7 not read.
- **On all of Standard:** **1,047 of 2,097 cards complete (49.9%)**, against 844 after 3b.2, so **203 more**, inside the guess of
  100 to 250. 674 of them are complete by translation. Texts read: attacks 1,043 of 1,757 (from 774), Abilities 35 of 300 (from
  30), Trainers 59 of 164 (from 57); Tools, Stadiums and Special Energy unchanged.
- **The incoming decks:** festival-lead 14 of 27 cards ready (from 13), mega-venasaur 18 of 25 (from 17); alakazam and
  mega-lucario unchanged. The old decks and archetype lists are still ready with none by translation.
- **The sentences now most often not read** are 3b.4's and 3b.6's: damage reduction and prevention next turn (28, 22, 10, 9, 5),
  gusting by the opponent's choice (13), the opponent's hand (12, 9) and deck (9, 7), Abilities that trigger on evolving (10).

**How 3b.3.1 is built:** damage to itself is damage counters on the attacker, which is exact while nothing reduces damage; 3b.4's
damage passives revisit it. `heal_to` offers only damaged Pokémon. `"each"` and `"on": "active"` choose every matching Pokémon with no
decision, so a run's targets now hold up to 9 (a Bench of 8 and the Active). The new flags are hashed so that a run without them
hashes as before.

**3b.2's design (2026-11-25, before any of it was built):** a [translator](tools/import/translate.md) in the importer, strict: it
reads all of a text or none of it. Its effects go into `generated/`, marked `translated: true`, only for cards with no effects file
of their own and no reprint link, so a hand-written file owns its whole card and the old decks can't change.

| Step | Builds | Status |
|---|---|---|
| 3b.2.1 | Cleaning and splitting text, the parts of sentences, `==` for programs, attack sentences, and `--check-translations`. *Done: all 477 tests pass, all 36 hand-written attacks translate to the same program, and 561 of Standard's 1,448 attack texts are read* | ✅ |
| 3b.2.2 | Trainers and Abilities: play conditions, once per turn, "you may"; Tools and Stadiums with today's passives; Special Energy that only provides a type. *[Done](tools/import/translate.md#cards-other-than-attacks): all 480 tests pass, 80 of the 88 hand-written texts are read and all 80 load the same, and 836 of the 2,097 cards have every text read* | ✅ |
| 3b.2.3 | The importer writes translations, the coverage report counts them, and an audit command; the runs, the audit and the record. *[Built](tools/import/standard.md#translations): all 482 tests pass, 81 of the 88 hand-written texts are read and all 81 load the same, 471 cards are complete by translation, the audit of 50 found none wrong, and the reference run repeats* | ✅ |

**Its rules (2026-11-25, before any of it was built):**

- **Against the hand-written effects:** every hand-written text it reads must compile to the same program, unless the hand effect is
  a known approximation listed here.
- **A person checks a sample:** 50 random translated texts from all of Standard (seed 1), each checked and recorded; at most 1 wrong,
  and every wrong one's rule fixed.
- **The old decks repeat** the reference run, 158 to 162.
- **No threshold for coverage** in this step; the prototype suggests 650 to 850 of the 2,097 cards complete, up from 373. On its own
  it makes about 10 of the four new decks' cards ready.

**What 3b.2.2 measured (2026-11-25):** `pokebot-import --offline --check-translations`.

- **Against the hand-written cards:** 88 texts with an effects file. **80 are read, and all 80 load the same** (programs, requirements,
  passives, Ability flags, triggers, what Energy provides); none is different. The rule is met.
- **The 8 not read:** Rare Candy and Transformation Tome (custom code), Crispin ("of different types"), Janine's Secret Art (a
  choice in one sentence used in the next), Area Zero Underdepths (its Bench rule), Adrena-Brain (moving up to 3 damage counters),
  Damp (no effect), and **Crushing Hammer, which should have been read**: "If heads, discard an Energy from 1 of your opponent's
  Pokémon" is today's vocabulary, but no sentence rule was written for it. It's added in 3b.2.3.
- **On all of Standard:** 2,097 distinct cards, **836 with every text read (39.9%)**, cards with no text included, against 373 complete
  today. The prototype's estimate was 846. Texts read: attacks 774 of 1,757 (44.1%), Trainers 55 of 164 (33.5%), Stadiums 4 of 31,
  Special Energy 3 of 17, Tools 3 of 34 (plus one counted apart, under its name "Fluorite", by a bug in the report's sorting: Technical
  Machine: Fluorite has ": " in its name), Abilities 30 of 300 (10.0%).
- **The test against the real cards didn't catch three bugs that the made-up cards did** ("only if you discard…", "+50 HP" written as one
  word, and a noun followed by "with"), because it only fails on texts read differently, not on texts that stop being read. Ultra Ball,
  Secret Box, Hero's Cape and Surfing Beach were quietly skipped until then. In 3b.2.3 it gets the list of texts not read, so one that
  stops being read fails it.
- **The sentences most often not read** need new vocabulary: damage to the attacker (76), healing (43, and 9 and 6 more), a lasting
  damage change on the attacker (28) or the defender (10), "If tails, this attack does nothing" (22), lasting prevention (20 and 5),
  gusting the opponent's choice (13), the opponent's Active Pokémon's Energy (12 and 8) and type (12), the opponent's hand (12 and 9),
  and Abilities that trigger on evolving (10).
- **The reference run repeats** 158 to 162, so Fairy Zone's tidied filter changed nothing played.

**What 3b.2.3 measured (2026-11-25):**

- **Against the hand-written cards** (`--check-translations`): 88 texts, **81 read and all 81 load the same**, none different.
  Crushing Hammer now reads; the 7 not read are exactly the ones the test pins.
- **On all of Standard** (`--standard`): 2,097 distinct cards, **844 complete (40.2%)**, against 373 before translations were
  stored; **471 of them complete by translation**, with no effects file. One problem: 30C-128 Ultra Ball, which TCGdex gives no
  text. `--check-translations` counts 838 cards with every text read; the 6 more complete are hand-written cards whose texts it
  doesn't read, such as Rare Candy. Texts read: attacks 774 of 1,757, Trainers 57 of 164, Tools 3 of 35 (Fluorite now counted
  among them), Stadiums 4 of 31, Special Energy 3 of 17, Abilities 30 of 300.
- **The audit** (`--audit 50 --seed 1`): 50 of the 791 translated texts, 49 attacks and 1 Ability. Each was checked by hand
  against its effects and what the compiler adds (an attack's printed damage is placed first unless a `damage` step is
  written; "can't use" records the attack that set it). **None was wrong**, within the rule of at most 1. The sample is all
  short attack texts, since those are most of what's read; Trainers and Abilities get their share of the 200 in M3b's audit.
- **The four incoming decks** stay incoming: alakazam 14 of 24 cards ready (2 by translation), festival-lead 13 of 27 (2),
  mega-lucario 16 of 27 (2), mega-venasaur 17 of 25 (3). The rest need 3b.3 to 3b.6's vocabulary and Special Energy written by
  hand. The four old decks and every archetype list are ready with none by translation, as designed.
- **The reference run repeats** 158 to 162, 18.4 turns and 140.8 actions a game, ended by Prize cards 266, no Pokémon left 37,
  deck-out 17, so the stored translations changed nothing the old decks play.
- **3b.2's rules are met:** every hand-written text read loads the same (81 of 81), the audit of 50 found none wrong, and the
  reference run repeats.

**How 3b.2.3 was built:** the importer stores each translation in its card's `generated/` file under a `translation` key,
rather than marking merged effects `translated: true` as the design said, so the card's own data stays as TCGdex gave it
and a stale translation is easy to take away. `CardDB::load` merges it only when the card has no effects file and no
`same_as`, as designed. `--standard` counts translated cards as complete, and `pokebot-import --audit N --seed S` prints a
seeded sample of translated texts. With it: a rule for Crushing Hammer's sentence, the report's sorting of Technical
Machine: Fluorite, and the real-card test pinned to the 7 texts it's known not to read.

**3b.2.2's one data change:** Lillie's Clefairy ex's Fairy Zone (`JTG-56`) filtered its passive with `"kind": "pokemon"`, which N's
Castle and Skyliner leave out. A passive only looks at Pokémon in play, so it changes nothing played; it's dropped, as the translator
writes it.

**3b.2.1's one data change:** Raging Bolt ex's Bellowing Thunder (`TEF-123`) filtered "Basic Energy from your Pokémon" with
`"kind": "energy"`, which Mega Greninja ex's file leaves out for attached Energy. Everything attached there is Energy, so it changes
nothing played; it's dropped so both files say it the same way, the way the translator does.

**What 3b.2.1 measured (2026-11-25):** `pokebot-import --offline --check-translations`.

- **Against the hand-written effects:** all 36 attacks with text are read, and all 36 compile to the same program as their
  effects files. None is different and none is unread. That's every hand-written attack, so the rule is met.
- **On all of Standard:** 561 of the 1,448 distinct attack texts are read (38.7%). The prototype estimated about a third of
  attack texts with today's vocabulary.
- **The reference run repeats** 158 to 162, so Bellowing Thunder's tidied filter changed nothing played. All 477 tests pass. Two
  test names first failed with "No tests ran": CTest on Windows passes a test's name as a filter in another encoding, so names
  with "é" match nothing. They're spelled "Pokemon", as the other tests are.
- **The sentences most often not read** need vocabulary the engine doesn't have yet:

| Texts | Sentence | Needs |
|---|---|---|
| 50 | This Pokémon also does # damage to itself | damage to the attacker |
| 30 | Heal # damage from this Pokémon | healing |
| 25 | During your opponent's next turn, this Pokémon takes # less damage from attacks | a lasting damage change on the attacker |
| 12 | If heads, during your opponent's next turn, prevent all damage from and effects of attacks done to this Pokémon | lasting prevention |
| 12 | If your opponent's Active Pokémon is a Pokémon ex, this attack does # more damage | a condition on the defender |
| 11 | Your opponent reveals their hand | the opponent's hand |
| 9 + 7 | Discard the top # card(s) of your opponent's deck | milling |
| 9 | During your opponent's next turn, attacks used by the Defending Pokémon do # less damage | a lasting damage change on the defender |
| 8 | If tails, this attack does nothing | ending the attack |
| 8 | If your opponent's Active Pokémon already has any damage counters on it, this attack does # more damage | a condition on the defender |

  Two of the commoner ones need only grammar, the vocabulary being there: "Discard a Stadium in play" (5) and "During your opponent's
  next turn, that Pokémon can't retreat" (5). They go into 3b.2.2.

**What 3b.2a measured (2026-11-25):** `pokebot-import data/decks/incoming`, 75 requests, 82 new cards, 0 failures, 0 name mismatches,
all four decks legal.

| Deck | Cards ready | Still missing effects |
|---|---|---|
| `alakazam` | 12 of 24 | 12 cards, 15 effects |
| `festival-lead` | 11 of 27 | 16 cards, 20 effects |
| `mega-lucario` | 14 of 27 | 13 cards, 16 effects |
| `mega-venasaur` | 14 of 25 | 11 cards, 13 effects |

- **Set codes found through TCGdex:** SVI, PAL and PAF.
- **6 printings use a reprint's effects:** the older Rare Candy (SVI 191), Switch (SVI 194), Boss's Orders (PAL 172) and Ultra Ball
  (PAF 91), and Ultra Ball (ASC 213) and Night Stretcher (SFA 61). The old decks get no links: every one of their cards has its own
  effects file.
- **The ready counts match the prototype's,** and mega-venasaur's PAF Ultra Ball, which the prototype couldn't place, is ready.
- **To check by hand:** Cornerstone Mask Ogerpon ex (TWM 112) for Tera, and what five Special Energy provide (Growing Grass,
  Rocky Fighting, Telepathic Psychic, Enriching, Mist).
- **The reference run repeats** 158 to 162, so nothing played changed, and all 470 tests pass with the new cards in `generated/`.

## M4 — Observation layer, client, replays ✅

**Done when:** agents only see what their player could see at the table (tests prove two games that
differ only in hidden cards look identical), 10,000 simulated games round-trip through replays
exactly, and a full game against the random agent can be played in the terminal.

**Opponent decks (decided 2026-11-18):** agents never get the opponent's decklist. They see the cards
the opponent has shown and, from M7, guess the list from a library of known archetype lists, the
way a player recognises Dragapult from a Dreepy and then wonders whether it's the Crushing Hammer or
the Blaziken ex version. M4 makes sure the list can't leak and records what each player has seen.

| Step | Builds | Status |
|---|---|---|
| 4.1 | **Who knows what:** each player's `located` and `seen` cards, revealed searches (`"reveal": true`), looking at the top of the deck, mulligans showing the hand, face-down setup, shuffles forgetting, and card numbers shuffled per game. See [knowledge](src/engine/knowledge/knowledge.md) | ✅ |
| 4.2 | **`Observation`:** what one player can see, with card definitions only for cards they've seen; their own deck and Prize cards as one unordered list; the opponent's seen cards; `describe(observation)`; identical observations for games that differ only in hidden cards. See [observation](src/engine/observation/observation.md) | ✅ |
| 4.3 | **Agents see observations:** `Agent::choose(const Observation&, actions)`, with no `GameState` or `CardTable`; `ask` builds the deciding player's view; every action offered names only cards that player knows (a deck search now shows its owner the whole deck). See [agent](src/agents/agent.md) | ✅ |
| 4.4 | **Replays:** decks, seed and actions as JSON, replayed exactly; viewed as either player or with everything shown; `--save-replay`, and a saved replay whenever an invariant breaks. See [replay](src/harness/replay.md) | ✅ |
| 4.5 | **Command-line client:** `pokebot play` (you against an agent, seeing only your view), `watch` and `replay`; `HumanAgent`; actions described from an observation; the opponent's Pokémon named as theirs. See [client](src/client/main.md) | ✅ |
| 4.6 | Sign-off: 100,000 games with checks, 10,000 games through replays (`pokebot-sim --check-replays`), and the known approximations listed. *Done: no problems in either run, 263 tests pass* | ✅ |

**Sign-off run (2026-11-18):** `pokebot-sim --games 100000 --agent biased --seed 1` on all four decks,
with the invariant checker after every action (about 15 million actions): **no problems found, every
game finished.** Then `--games 10000 --check-replays`: **every game was saved, loaded and played back
to exactly the same final state.** 263 tests pass, and a full game against an agent was played by hand
with `pokebot play`.

| Measure | Result |
|---|---|
| How games ended (biased random agents) | Prize cards 31.1%, no Pokémon left 18.2%, deck-out 50.7%, draws 41 (0.04%) |
| Speed, release build, no checks | about 2,860 games/s, 0.4 million actions/s (151.7 actions a game) |
| Speed, release build, checking every action | about 1,420 games/s |
| Speed, release build, checking every replay | about 1,090 games/s |
| Player who went first won | 50.9% of decided games |

The games end the same way as at the M3 sign-off: hiding cards from the agents changes nothing for
random agents, as it shouldn't. The cost is speed, from building an observation at every decision.

Known approximations, each documented where it lives:
- **A revealed card is named only once it's revealed.** When the opponent picks cards in a search that
  reveals them (Cyrano), the picks show as "an unseen card" until the search ends and the cards are
  shown. The opponent's hand then names them, so nothing is hidden that should be shown for long.
- **Building an observation costs about as much as an action** (about 1.2 µs), and recording who knows
  what after every action is a sweep of the visible cards. With the random agents the simulator runs at
  about 2,860 games/s, down from 5,480 at the end of M3. Search agents will spend far longer per
  decision, so this was left as it is; recording cards as they move would be faster.
- **Replays depend on the card data and the engine.** A replay made before either changes may no longer
  play back; it then stops with the action that failed rather than showing a different game.
- **The client has had only light play-testing.** Its prompts and descriptions are tested with typed
  input, and a full game has been played by hand.

## M5 — Greedy agent, match harness, profiling ✅

**Done when:** Greedy clearly beats Random over at least 1,000 seeded games per deck pairing in both
seat orders, and the simulator's throughput is recorded.

**How Greedy judges actions (decided 2026-11-18):** agents get only an `Observation`, so Greedy builds
a game state consistent with it, tries each action there and scores the result with the evaluation
function `e`. Its own deck and Prize cards are dealt from `deck_or_prizes` (their contents are known
exactly); the opponent's unseen cards are an inert placeholder until M7 deals them from a guessed
decklist. Actions that use no chance and reveal nothing come out the same whatever the hidden cards
are; the rest are averaged over a few sampled states. `e` reads only what both players can see, so
it can't use hidden cards either, and gives the same value in a world as in the real game. The turn
planner (M6) needs the same states.

| Step | Builds | Status |
|---|---|---|
| 5.1 | **The engine's stack in `Observation`:** every pending decision, and the effects resolving with their chosen cards hidden from a viewer who can't place them. See [observation](src/engine/observation/observation.md) | ✅ |
| 5.2 | **Consistent states:** a [`World`](src/agents/world.md), a `GameState` built from an observation that observes back to the same observation, with the viewer's own hidden cards dealt from their known contents and the opponent's unseen cards a placeholder | ✅ |
| 5.3 | **The evaluation function** `e` (features φ1–φ8 as 10 features, hand-set weights), zero-sum and reading only what both players can see. See [evaluation](src/agents/evaluation/evaluation.md) | ✅ |
| 5.4 | **Greedy agent:** one action ahead, averaged over 3 worlds with the same luck for every action, and a fixed rule for setup; `--agent greedy` in `pokebot-sim` and `pokebot`. See [greedy agent](src/agents/greedy/greedy_agent.md) | ✅ |
| 5.5 | **Match harness:** one agent against another on every deck pairing, each seed in both seats, on several threads with results that don't depend on how many; win rates with 95% Wilson intervals overall, by who went first and per pairing; replays kept; `pokebot-sim --agents A,B`. See [arena](src/harness/arena.md) | ✅ |
| 5.6 | Sign-off: Greedy against Random on every deck pairing, and profiling. *First full run (16,000 games): Greedy 77.7% (95% CI 77.1% to 78.4%), but only 39.3% to 51.2% with ns-zoroark against three of the decks: it draws its deck away (Trade with an empty deck) and scores effects half-way through. So 5.6 is done in steps, each measured:* | ✅ |
| 5.6a | How A won and lost (Prize cards, no Pokémon left, deck-out), so a loss by A's own deck-out shows. *Baseline: Greedy lost 3,566 games, 3,457 (97%) by its own deck running out; of its 12,434 wins, 7,223 were Random decking out and 4,206 by Prize cards* | ✅ |
| 5.6b | Rebalance deck against hand in e: the deck counts up to 30 cards, the hand only up to 7. See [evaluation](src/agents/evaluation/evaluation.md#features). *Greedy 82.5% (95% CI 81.9% to 83.1%), up from 77.7%; losses by its own deck-out 2,667, down from 3,457; 13 of 16 pairings better, but ns-zoroark against basic-box, dragapult and mega-greninja still 50.4%, 52.6% and 46.2%: starting Trade is scored before its discard and draw happen* | ✅ |
| 5.6c | Greedy finishes its own choices inside an effect before scoring. See [greedy agent](src/agents/greedy/greedy_agent.md#how-it-chooses). *Greedy 91.3% (95% CI 90.8% to 91.7%); losses by its own deck-out 1,321, down from 2,667; the ns-zoroark rows 79.8%, 86.8% and 76.8%; about 3.3 times slower* | ✅ |
| 5.6d | Sign-off: the full run with invariant checks, Random against Random as a fairness check, Greedy against biased, speed recorded; same-agent matches labelled A and B | ✅ |

**Sign-off run (2026-11-19):** `pokebot-sim --agents greedy,random --games 1000` on all 16 deck
pairings (16,000 games, every seed once with Greedy in each seat), with the invariant checker after
every action: **no problems found**, and exactly the same results as without the checks.

| Measure | Result |
|---|---|
| Greedy's score against Random | **91.3%** (95% CI 90.8% to 91.7%): 14,605 won, 1,395 lost, 0 drawn |
| By who went first | Greedy first 91.1% (90.6% to 91.6%), Random first 91.9% (91.0% to 92.7%) |
| Every deck pairing | 76.8% to 99.9%; the lowest lower end is 74.1% (ns-zoroark against mega-greninja) |
| How Greedy won | Random's deck ran out 8,201, Prize cards 5,154, no Pokémon left 1,250 |
| How Greedy lost | Its own deck ran out 1,321, Prize cards 60, no Pokémon left 14 |
| Greedy against biased random | 75.8% (75.2% to 76.5%); every pairing's lower end above 56% |
| Random against Random (fairness check) | 49.6% (48.8% to 50.3%); mirror pairings 48.5% to 51.4% |
| Speed, Greedy against Random | about 856 games/s on 16 threads, 92 on one |
| Speed, engine (`--agent biased`, as at M4) | about 2,880 games/s: the observation's new fields cost nothing measurable |

How each change in 5.6 moved Greedy, on the same 16,000 seeded games against Random:

| Greedy | Score (95% CI) | Lost by own deck-out | Lowest pairing | Games/s (16 threads) |
|---|---|---|---|---|
| As built in 5.4 | 77.7% (77.1% to 78.4%) | 3,457 | 39.3% | about 2,890 |
| 5.6b: deck counted up to 30, hand up to 7 | 82.5% (81.9% to 83.1%) | 2,667 | 46.2% | about 2,810 |
| 5.6c: follow-up choices played out | 91.3% (90.8% to 91.7%) | 1,321 | 76.8% | about 856 |

Known limits, each documented where it lives:
- **Greedy sees one action ahead.** It misses a win two actions away: in a saved game it switched
  in the N's Zoroark ex with no Energy, when switching in the one with Energy and attacking would
  have taken its last 2 Prize cards. Finding such lines is the turn planner's job (M6).
- **It still decks itself out sometimes** (1,321 of its 1,395 losses to Random): e values each
  card in the deck the same, however many turns the game has left.
- **The opponent's unseen cards are a placeholder** in Greedy's worlds until M7 deals them from a
  guessed decklist.
- **Greedy is slow** for what it does (about 9 ms a game on one thread), which matters once M7
  uses it for playouts: profiling it is a good first task there.
- **The weights θ are set by hand,** two of them adjusted in 5.6b after measuring; M10 learns them.

## M6 — Model 1: turn planner ✅

**Done when:** the or-tree mode finds the win in every position of a hand-built test suite, and the
and-tree mode's Planner beats Greedy. The suite also reports the nodes expanded with and without the
closed set, and with and without f_bound.

The planner searches the certain part of the current turn: Det actions, ending in one Bnd action.
The or-tree mode looks for the first plan that reaches a goal (a win, a Knock Out, k Prize cards); the
and-tree mode finds the best plans by branch-and-bound. Until IS-MCTS (M8), the Planner plays the
or-tree's winning plan if there is one, and the and-tree's best plan otherwise.

**How actions are classed (decided 2026-11-19):** by applying the action once: Det if it uses no
chance (the random number generator didn't move), reveals nothing (the player knows the place of no
new card) and leaves the player in their main phase; Fin if only the last fails. A Prize card taken
for a Knock Out doesn't count as revealing for Fin, and the engine now takes Prize cards from the end
of the pile rather than at random, so a Knock Out needs no chance.

| Step | Builds | Status |
|---|---|---|
| 6.1 | **Action classes** Det, Fin and the rest of Bnd, by applying the action once. See [action classes](src/agents/planner/action_class.md) | ✅ |
| 6.2 | **State hash and closed set:** a 64-bit hash of everything but the random number generator and the hand's order, so equivalent orders of the same actions hash the same. See [state hash](src/agents/planner/state_hash.md) | ✅ |
| 6.3 | **Plans and plan value:** δ*, and e (or u) at the end after the player's follow-up choices, averaged over m sampled worlds when the last action is uncertain, with the same worlds for every action at one state. See [plans](src/agents/planner/plan.md) | ✅ |
| 6.4 | **Or-tree mode:** goals γ_win, γ_KO and γ_prize^k, best-first by h_KO, children ordered by action class, node budget B_or. See [or-tree](src/agents/planner/or_tree.md) | ✅ |
| 6.5 | **And-tree mode:** branch-and-bound for the top-K plans (one per end state), depth-first with the best child first, f_bound from a relaxed problem, node budget B_tp. Plan values now deal each state's sampled worlds from its hash, so they don't depend on the search's order. See [and-tree](src/agents/planner/and_tree.md) | ✅ |
| 6.6 | **Planner agent:** in its main phase, the or-tree's win, else the and-tree's best plan, followed while its observation is what the plan expected and planned again when not; Greedy for every other decision; `--agent planner`. See [planner](src/agents/planner/planner_agent.md). *First run, 100 games per pairing: Planner 73.2% (95% CI 71.0% to 75.3%) against Greedy, but ns-zoroark against mega-greninja only 41.0%, and 7.5 games/s on 16 threads. So the Planner now times its parts, agents report counters to the match harness, and `pokebot-sim` shows progress. With one sampled world instead of three: 73.8% (95% CI 71.6% to 75.9%) at 38.0 games/s, so one is now the default (`--planner-samples` and `--planner-or-budget`/`--planner-and-budget` change the settings). The weak pairing is the deck, not the Planner: with Greedy on both sides ns-zoroark wins only 21% (95% CI 14.2% to 30.0%) against mega-greninja, and 22% to 30% against the other decks, so the Planner's 38% there is still 17 points better than Greedy's* | ✅ |
| 6.7 | **Test positions:** the win found in every one, and nodes expanded with and without the closed set and f_bound. The [planner lab](src/harness/planner_lab.md) measures both on positions from Greedy-against-Greedy games (`pokebot-sim --planner-lab N`), besides the hand-built positions in the tests. *64 games, 928 positions searched to the end: no false wins, but the 200-node win search found only 9 of 12 wins (the deepest took 1,420 nodes); the closed set cuts both searches by about 2.3 times; f_bound never changed the best value but saves only 3%. With a 2,000-node win search the Planner scores 74.2% (95% CI 72.1% to 76.3%) against Greedy at 23.3 games/s, no better than 73.8% at 200 nodes and 38.0 games/s: the and-tree's best plan is worth 1 when it wins, so it finds most of the wins the or-tree misses. The budget stays 200* | ✅ |
| 6.8 | **Sign-off:** Planner against Greedy on every deck pairing, and speed | ✅ |

**Sign-off run (2026-11-19):** `pokebot-sim --agents planner,greedy --games 1000` on all 16 deck
pairings (16,000 games, every seed once with the Planner in each seat; 1 sampled world, or-tree
budget 200, and-tree budget 300), with the invariant checker after every action: **no problems
found**.

| Measure | Result |
|---|---|
| The Planner's score against Greedy | **73.8%** (95% CI 73.1% to 74.4%): 11,800 won, 4,200 lost, 0 drawn |
| By who went first | Planner first 75.5% (74.5% to 76.4%), Greedy first 72.0% (71.0% to 73.0%) |
| Every deck pairing | 40.5% to 92.6%; only ns-zoroark against mega-greninja is below 56.5% |
| How the Planner won | Prize cards 10,036, Greedy's deck ran out 953, no Pokémon left 811 |
| How the Planner lost | Prize cards 3,268, its own deck ran out 740, no Pokémon left 192 |
| Per game | 22.3 plans, 0.63 wins found by the or-tree, 57.0 actions from plans and 10.1 from Greedy; 2,293 or-tree and 3,035 and-tree nodes; 10,187 plan endings scored, 8,821 of them uncertain |
| Speed, Planner against Greedy | about 33.9 games/s on 16 threads without checks (32.5 with), 3.5 on one |

The Planner beats Greedy on every pairing but one, and that one is the deck: with Greedy on both
sides, ns-zoroark wins only 21% against mega-greninja (step 6.6), so the Planner's 40.5% there is
still about 20 points better than Greedy's.

Known limits, each documented where it lives:
- **The or-tree's 200-node budget misses some wins** (9 of 12 in the [planner lab](src/harness/planner_lab.md)),
  but the and-tree's best plan finds most of them, and 2,000 nodes scored no better.
- **f_bound saves little:** 3% of and-tree nodes. It never changed the best value in 928 positions,
  but it isn't proven sound.
- **The Planner is slow** for what it adds: about 290 ms a game on one thread, against about 11 ms
  for a game of Greedy against Random. Two thirds of that is scoring plan endings in sampled worlds.
- **e barely sees what a deck is built to do:** ns-zoroark's Abilities and copied attacks are worth
  little to its 10 features, which is why that deck gains least. M10 learns the weights.
- **The opponent's unseen cards are a placeholder** in the worlds until M7 deals them from a
  guessed decklist.

## M7 — Determinization and flat Monte Carlo ✅

**Done when:** Flat MC beats the Planner over at least 1,000 seeded games per deck pairing in both
seat orders.

A determinization ŵ deals the cards the searching player can't see over the hidden zones (the
opponent's hand, both decks, both Prize piles), each at its observed size. The opponent's cards are
dealt from a decklist guessed from a library of archetype lists, never from the list they're really
playing. Flat MC, the stepping stone to IS-MCTS (M8), scores each of the and-tree's top-K plans by
playing on from it in m determinizations and takes the best average.

**Decisions (2026-11-21):**
- **Archetype library:** each deck's list plus two variants of it, in `data/archetypes/<archetype>/<variant>.txt`,
  with a uniform prior over archetypes and then over each archetype's variants.
- **Belief:** P(L | S) ∝ P(L)·∏_c f(n_c(L), k_c(S)) over the opponent cards seen S, where
  f(n, k) = C(n, k) when k ≤ n and ε^(k−n) otherwise (a card no list explains). Every list has 60
  cards, so the hypergeometric denominator cancels.
- **Playouts:** each player decides from its own observation of ŵ, so nothing that decides for the
  searching player sees more than they can. The deck model is needed for playouts: with placeholder
  cards the opponent's reply turn can't play anything. Agents inside playouts keep the placeholder
  in their own worlds.
- **Decisions outside the main phase** go to Greedy, as in the Planner; searching the ones with
  several actions is measured in 7.6.
- **Budgets are counts, not time:** N playouts a decision, split evenly over the plans, so results
  repeat and don't depend on the thread count. One playout is comparable to one IS-MCTS iteration.
  Time budgets come later for live play.
- **Speed (profiled 2026-11-19, release, one thread, mid-game):** an and-tree search 23 ms at budget
  300 (the same for keep 1, 4 or 8); one turn played by Greedy with 3 worlds 0.79 ms, with 1 world
  0.28 ms, by biased random 0.018 ms; a `World` 2.2 µs. Starting point K = 4, m = 8, r = 1, Greedy
  with 1 world: about 0.8 s a game of Flat MC against the Planner on one thread, so about 23 minutes
  for 16,000 games on 16 threads.

| Step | Builds | Status |
|---|---|---|
| 7.1 | **Archetype library:** `data/archetypes/<archetype>/<variant>.txt` in the decklist format, each deck's list as `main` plus two variants using only cards with effects (12 lists); loaded and checked (legal, every card's effects written) on its own, never from the decks a game uses; `pokebot-import` takes folders, so `pokebot-import data/decks data/archetypes` checks every list. See [deck model](src/agents/flat_mc/deck_model.md) and [archetypes](data/archetypes/README.md) | ✅ |
| 7.2 | **Belief over lists:** `DeckModel`, P(L \| S) ∝ P(L)·∏ f(n_c, k_c) from the opponent's cards seen, hypergeometric counts with ε = 0.01 for each copy no list explains, uniform over archetypes and then variants, in logs. Tests: the prior with nothing seen, one archetype's card settling it, a tech card picking the variant, unexplained cards keeping it defined; on the real decks, the same cards seen giving the same belief whatever the real list, and the opponent's archetype found, even with its exact list left out. See [deck model](src/agents/flat_mc/deck_model.md#the-belief) | ✅ |
| 7.3 | **Determinization:** `World(observation, rng, &model)` draws a list from the belief and deals its cards, less the ones seen, to the opponent's never-seen cards; cards seen that the list doesn't explain leave out random ones; each hidden zone keeps its observed size; without a model it keeps the placeholder and uses `rng` exactly as before. Tests: on the real decks against all 12 lists, worlds observe back, keep the invariants and offer the same actions, deal only from the list drawn, draw several lists, and never the opponent's list when the library leaves it out. See [world](src/agents/world.md#with-a-deck-model) | ✅ |
| 7.4 | **Playouts:** from ŵ, play until the searching player's r-th next main phase with a policy (Greedy with w worlds, or biased random), each player deciding from its own observation, then score with e, or u if the game is over: `play_out` stops at the start of the searching player's r-th next main phase (counting only later turns), the game's end or 2,000 actions, its agents seeded from one seed. Leak test: on the real decks, games differing only in cards the searcher can't see give exactly the same playouts. See [playout](src/agents/flat_mc/playout.md). *Cost, from Flat MC's counters in its first match (step 7.5, release, 16 threads): 624 playouts a game, 7.1 actions each, about 0.56 ms a playout with Greedy (1 world) at r = 1, so 0.35 s a game, more than its and-tree's 0.22 s* | ✅ |
| 7.5 | **Flat MC agent:** the or-tree's win, else the and-tree's top-K plans, each scored by its mean over the same m determinized playouts; the best mean is played and followed as the Planner does; Greedy for every other decision. It also reports its ranked plans with their means and playout counts (for the analysis mode later). `--agent flatmc` and its settings. *Done: `FlatMcAgent` with K = 4, N = 32 (m = 8), r = 1 and Greedy with 1 world by default, every plan played out in the same worlds with the same seeds, the root world and playouts dealt from the deck model, the `--planner-*` budgets shared with the Planner; `--mc-plans`, `--mc-playouts`, `--mc-depth`, `--mc-policy`, `--mc-greedy-worlds`; counters for playouts and their time. See [flat MC](src/agents/flat_mc/flat_mc_agent.md). First match, `--agents flatmc,planner --games 100` (1,600 games): Flat MC 55.2% (95% CI 52.8% to 57.7%) against the Planner at 18.4 games/s on 16 threads; 28% to 88% by pairing, lowest ns-zoroark against mega-greninja (28%), basic-box (34%) and dragapult against basic-box (36%); it lost 60 games by its own deck running out and won 18 that way. Per game: 20.0 plans, 19.5 of them played out, 624 playouts, 0.22 s in the and-tree and 0.35 s in playouts* | ✅ |
| 7.6 | **Tuning against the Planner,** one change at a time on the same seeded games: playout policy, r, K, m, searching decisions outside the main phase, and the Planner with the deck model as a control. *First six runs below: the deck model alone adds nothing (K = 1 scores 49.4%), so the gain is the playouts; playing further (r = 2) and more playouts (N = 64) each add about 5 points; Greedy with 3 worlds adds 2 at 3.5 times the playout cost; biased playouts and r = 0 are worse than the defaults. Next three: r = 3 no better than r = 2; r = 2 with N = 64 62.1%; and with K = 8 as well, 67.1% (95% CI 64.7% to 69.3%) at 6.7 games/s. Then K = 16: 67.9% at the same cost, and 69.6% with N = 128 at half the speed. Defaults set to r = 2, N = 64, K = 16. Playing out the decisions outside the main phase too: 73.8% (95% CI 71.5% to 75.8%) at 4.7 games/s, the best of 7.6, so it's on by default (`--mc-greedy-choices` turns it off). Final defaults: K = 16, N = 64, r = 2, Greedy playouts with 1 world, choices played out* | ✅ |
| 7.7 | **Sign-off:** Flat MC against the Planner on every deck pairing, with invariant checks; speed; known limits. *Done: 72.9% (95% CI 72.2% to 73.6%) over 16,000 games, no invariant problems, 5.3 games/s* | ✅ |

How each setting moved Flat MC against the Planner in 7.6, on the same 1,600 seeded games (`--agents flatmc,planner
--games 100 --no-check`, release, 16 threads), one change at a time from the defaults (K = 4, N = 32, r = 1, Greedy
playouts with 1 world):

| Flat MC | Score (95% CI) | Lowest pairing | Lost by own deck-out | Playout s a game | Games/s |
|---|---|---|---|---|---|
| Defaults (step 7.5) | 55.2% (52.8% to 57.7%) | 28% ns-zoroark vs mega-greninja | 60 | 0.35 | 18.4 |
| K = 1: no playouts, the Planner with the deck model (control) | 49.4% (47.0% to 51.9%) | 19% ns-zoroark vs basic-box | 30 | 0 | 29.6 |
| r = 0: scored right after the plan | 47.3% (44.9% to 49.8%) | 17% ns-zoroark vs basic-box | 21 | 0.01 | 24.4 |
| r = 2: to the searching player's second next turn | 60.3% (57.9% to 62.7%) | 30% dragapult vs basic-box | 65 | 0.82 | 12.3 |
| Greedy with 3 worlds in the playouts | 57.3% (54.9% to 59.7%) | 31% ns-zoroark vs basic-box | 46 | 1.22 | 8.6 |
| Biased random playouts | 51.7% (49.2% to 54.1%) | 24% ns-zoroark vs basic-box | 34 | 0.04 | 16.1 |
| N = 64 (m = 16) | 60.4% (58.0% to 62.8%) | 35% ns-zoroark vs basic-box | 50 | 0.91 | 10.3 |
| r = 3 | 60.4% (58.0% to 62.8%) | 33% dragapult vs basic-box | 50 | 1.47 | 7.8 |
| r = 2, N = 64 (m = 16) | 62.1% (59.7% to 64.5%) | 36% dragapult vs basic-box | 58 | 1.94 | 6.4 |
| r = 2, N = 64, K = 8 (m = 8) | 67.1% (64.7% to 69.3%) | 39% ns-zoroark vs mega-greninja | 56 | 1.84 | 6.7 |
| r = 2, N = 64, K = 16 (m = 4) | **67.9% (65.6% to 70.2%)** | 41% ns-zoroark vs basic-box | 62 | 1.89 | 6.6 |
| r = 2, N = 128, K = 16 (m = 8) | 69.6% (67.3% to 71.8%) | 47% dragapult vs basic-box | 64 | 4.01 | 3.5 |
| New defaults with choices played out: **the final defaults** | **73.8% (71.5% to 75.8%)** | 44% ns-zoroark vs basic-box | 59 | 2.89 (0.97 of it choices) | 4.7 |

- **The deck model alone is worth nothing measurable:** with K = 1 Flat MC is the Planner with its root world dealt
  from the model, and it scores 49.4%. The opponent's hidden cards barely matter to e or to Det plans; they matter in
  playouts, where the opponent has to play real cards.
- **r = 0 is worse than the Planner** (47.3%): it re-ranks the and-tree's plans by e in single worlds without the
  follow-up choices the Planner's scorer plays out, so the noise only hurts.
- **Seeing the opponent's reply is what helps:** r = 1 gives 55.2%, r = 2 60.3%, and twice the playouts 60.4%. Better
  playout play (Greedy with 3 worlds) helps less per second than more or longer playouts; biased playouts are too
  weak to rank plans.
- **Depth stops paying at r = 2:** r = 3 scores the same as r = 2 (60.4% and 60.3%) at nearly twice the playout cost,
  and r = 2 with N = 64 only adds 2 points over either alone.
- **More plans matter more than more playouts per plan:** with the same 64 playouts, K = 8 (m = 8) scores 67.1%
  against 62.1% for K = 4 (m = 16), at the same cost. The and-tree's 5th to 8th plans are often better than its
  top 4 once the opponent's reply is played out: e at the end of a turn ranks plans less well than playouts do.
  K = 16 at the same 64 playouts scores 67.9%, no clearly better than K = 8: the gain from more plans levels off.
- **Doubling the playouts again buys little:** N = 128 with K = 16 scores 69.6%, 1.7 points more for twice the
  playout time (3.5 games/s, so about 80 minutes for a 16,000-game sign-off against about 40 at N = 64).
- **Playing out the decisions outside the main phase is worth 6 points:** 73.8% against 67.9% with the same
  settings, for 8.7 choices a game (a new Active, what a search takes, what to discard) that Greedy made before.
  Only 2.3 decisions a game are left to Greedy, all in setup. It costs about 1 s a game, 4.7 games/s against 6.6.
  Greedy's one action ahead was the weakest part of Flat MC's play, more than its plan ranking.
- **Deck-outs grow with depth:** Flat MC loses more games to its own deck running out (65 at r = 2, 21 at r = 0). Longer
  playouts reward drawing, and e counts the deck only up to 30 cards. A limit to keep in mind for M10's learned e.

**Sign-off run (2026-11-22):** `pokebot-sim --agents flatmc,planner --games 1000` on all 16 deck pairings (16,000
games, every seed once with Flat MC in each seat; Flat MC with K = 16, N = 64, r = 2, Greedy playouts with 1 world
and its choices played out; the Planner as signed off in M6, 1 sampled world and budgets 200 and 300, which Flat MC
shares), with the invariant checker after every action: **no problems found**.

| Measure | Result |
|---|---|
| Flat MC's score against the Planner | **72.9%** (95% CI 72.2% to 73.6%): 11,668 won, 4,332 lost, 0 drawn |
| By who went first | Flat MC first 75.7% (74.8% to 76.7%), Planner first 70.1% (69.1% to 71.1%) |
| Every deck pairing | 45.5% to 92.1%; only ns-zoroark against basic-box is below 50% (45.5%, 42.4% to 48.6%), and ns-zoroark against mega-greninja is even (50.7%); every other pairing's lower end is above 50% |
| How Flat MC won | Prize cards 10,642, no Pokémon left 921, the Planner's deck ran out 105 |
| How Flat MC lost | Prize cards 3,588, its own deck ran out 518, no Pokémon left 226 |
| Per game | 18.7 plans, 0.64 wins found by the or-tree, 26.8 decisions played out (8.8 of them choices outside the main phase), 1,686 playouts of 17.1 actions each, 57.4 plan actions, 2.3 Greedy decisions (setup); 1,347 or-tree and 1,735 and-tree nodes |
| Time per game (on 16 busy threads) | 0.18 s in the and-tree, 2.59 s in playouts (0.88 s of it for choices), about 0.1 s a searched decision |
| Speed, Flat MC against the Planner | about 5.3 games/s on 16 threads with invariant checks |

Flat MC beats the Planner on 15 of the 16 pairings. The one it loses, ns-zoroark against basic-box, is the deck the
evaluation reads worst (M5 and M6): with the M7 defaults Flat MC won only 28% to 34% there, and playing the opponent's
reply out has brought it to 45.5%.

How M7 got there, on the same 1,600 seeded games (the full table is above):

| Flat MC | Score against the Planner |
|---|---|
| As built in 7.5: K = 4, N = 32, r = 1, choices to Greedy | 55.2% |
| K = 1, no playouts: the Planner with the deck model (control) | 49.4% |
| r = 2, N = 64, K = 16 | 67.9% |
| and choices played out (the sign-off settings) | 73.8%, and 72.9% over the 16,000 sign-off games |

Known limits, each documented where it lives:
- **Flat MC decks itself out:** 518 of its 4,332 losses are its own deck running out, against 105 wins that way.
  Playouts reward drawing, and e counts the deck only up to 30 cards, however many turns the game has left. M10's
  learned e is where this belongs.
- **e still decides what a playout's end is worth.** ns-zoroark's Abilities and copied attacks are worth little to e's
  10 features, which is why its pairing against basic-box is still below even.
- **The deck model adds nothing measurable on its own** (49.4% with K = 1). The opponent's hidden cards matter in
  playouts, where the opponent has to play real cards, not to e or to Det plans. The library holds the real lists as
  each archetype's `main`; agents facing lists the library doesn't hold are tested in the deck model's and world's
  tests, not yet in an arena.
- **Opponents in a determinization forget what they saw.** In ŵ the opponent knows its own sampled hand and what's in
  the open, but not the searcher's cards it was shown earlier (a mulligan, a revealed search).
- **Flat MC is flat:** each plan's playouts are averaged with no tree below it, and every plan gets the same
  playouts, however clearly it's losing. IS-MCTS (M8) shares one tree across determinizations and puts its playouts
  where they matter.
- **The cost is mostly playouts:** 2.6 of its roughly 2.8 s of search a game. One playout is comparable to one IS-MCTS
  iteration, so M8 starts from the same budget: 64 playouts a decision, about 0.1 s.

## M8 — Model 2: IS-MCTS ✅

**Done when:** IS-MCTS beats Flat MC over at least 1,000 seeded games per deck pairing in both seat orders, and its
win rate is measured as a function of the time budget.

IS-MCTS shares one tree across determinizations: each iteration deals a world ŵ, walks down the tree choosing by UCB1
among the moves legal in ŵ, adds one move, plays out from it and backs the result up. Nodes are information sets of the
searching player, so plays that only work when the hidden cards are known aren't overvalued (strategy fusion).

**Decisions (2026-11-22):**
- **A node is the searcher's information set:** children are keyed by a hash of the searcher's observation after the
  move, so an opponent move or chance outcome that looks the same to the searcher in every world leads to the same
  node. Cards are hashed by what they are, not by their number, since the opponent's unseen cards are numbered
  differently in each world.
- **Macro-actions:** the searcher's from the full and-tree, cached by information set; the opponent's from a cheap
  and-tree, since its hand changes from world to world; decisions outside the main phase as single actions. The
  and-tree costs about 23 ms mid-game, so the opponent's budget is chosen from measurements.
- **Compared with Flat MC at equal time,** set as iteration counts so runs repeat: the iteration budget that matches
  Flat MC's time per decision, and for the time curve about 0.5, 1, 2 and 4 times it, with the measured time per
  decision as the x-axis.
- **It follows its most-visited plan** while the observation is the one it expected, as the Planner and Flat MC do,
  and searches again otherwise.
- **Rewards** are e in [−1, 1] (u at the end of a game), negated for the opponent; C starts at 0.7 and is tuned.

| Step | Builds | Status |
|---|---|---|
| 8.1 | **Information-set key:** a 64-bit hash of an `Observation`, with every card hashed by its definition (or as unseen) rather than its number, the hand and the unordered lists sorted. Tests: equal observations and the hand's order; two worlds where the opponent attaches a different-numbered copy of the same Energy hashing the same; changes the viewer can see changing it. See [information-set key](src/agents/is_mcts/info_set.md) | ✅ |
| 8.2 | **The tree:** nodes (actor, N, Q for each player, A), children keyed by the observation after the move, UCB1 with availability counts over the children legal in ŵ, backpropagation with Q negated for the other player. Tests on a small hand-built game: visits concentrate on the best move, and availability counts only legal siblings. See [tree](src/agents/is_mcts/tree.md) | ✅ |
| 8.3 | **Macro-actions at a node:** the actor's moves in ŵ, the searcher's from the full and-tree cached by information set, the opponent's from a cheap and-tree, single actions outside the main phase; cost and quality measured, and the opponent's budget chosen. *`MacroActions` and the [budget lab](src/harness/budget_lab.md) (`pokebot-sim --budget-lab N`) are built. The lab (64 games, 1,234 positions): the 300-node reference 15.0 ms a search; 25 nodes 1.9 ms, the same best plan 79% of the time, 0.031 of e lost on average; 50 nodes 3.4 ms, 85%, 0.021; 100 nodes 5.9 ms, 91%, 0.010. Every budget found 3.84 plans. The opponent's budget is 25, with 50 and 100 measured in 8.6. See [macro-actions](src/agents/is_mcts/macro_actions.md)* | ✅ |
| 8.4 | **IS-MCTS search:** determinize, select, expand one untried macro-action, evaluate (r turns of Greedy, then e or u), backpropagate; an iteration budget; the most-visited root plan, with the root's visits and means as the analysis. Tests: the same seed gives the same result; the hidden-card leak test. *`IsMcts::search`: 200 iterations, C = 0.7, r = 1 by default; children keyed by the searcher's observation, so chance outcomes need no chance nodes; a root with one move returns it at once. See [IS-MCTS search](src/agents/is_mcts/is_mcts.md)* | ✅ |
| 8.5 | **IS-MCTS agent:** the or-tree's win, else IS-MCTS for every decision after setup, the plan followed while the observation matches; `--agent ismcts` and its settings; counters for iterations, nodes and time. *`IsMctsAgent` with 64 iterations to start; `--mcts-iterations`, `--mcts-c`, `--mcts-depth`, `--mcts-plans`, `--mcts-opponent-budget`, `--mcts-opponent-plans`, the `--planner-*` budgets shared. See [IS-MCTS agent](src/agents/is_mcts/is_mcts_agent.md). The first arena run stopped with "hidden cards don't add up": the searcher's plans were cached by card identity, so a plan found where it had drawn one copy of a card was reused in a world where it had drawn another, and moved a card that wasn't there. The cache now numbers the searcher's cards and checks any cached plan that names an opponent card. The next run stopped with "not an answer to an effect decision" (game seed 18, now saved as a replay by the arena): a plan's Det actions are classed in the world it was found in, and a few depend on how the player's hidden cards split between deck and Prize cards, which they can't see, so the same plan's next action met a pending choice in another world. Plans applied outside their own world now go through `apply_plan_checked` (IS-MCTS's tree and plan walk, Flat MC's scoring); in game 18, 42 of IS-MCTS's moves were unplayable in the world they were tried in. First full match, `--agents ismcts,flatmc --games 100` (1,600 games, no failures): IS-MCTS 41.6% (95% CI 39.2% to 44.0%) against Flat MC at 2.6 games/s. Its 64 iterations already match Flat MC's time: 0.103 s a search (1.6 ms an iteration: 0.7 ms playouts, 0.4 ms the opponent's and-trees, 0.3 ms the searcher's) against 0.106 s a searched decision for Flat MC. Per game: 31.3 searches, 2,003 iterations, 1,049 single-action nodes, 105 searcher and-trees with 1,676 cache hits, 363 opponent and-trees, 0.17 moves unplayable in a world* | ✅ |
| 8.6 | **Tuning against Flat MC** at matched time, one change at a time on the same seeded games: C, r, the opponent's macro-action budget, K at the searcher's nodes. *First four runs below: no setting beats Flat MC; r = 2 (46.2%) and twice the iterations (45.2%) help, at 1.5 and 1.9 times the time; fewer root plans and less exploration don't. The cause found: the searcher's moves were keyed by what came after them, so a plan ending in a draw split into one root child per draw and never built up visits. The searcher's moves are now move nodes with outcome nodes under them, and matched worlds and choosing by mean are options. Matched worlds is what closes the gap (50.9%, and 52.0% with r = 2 at 42 iterations); choosing by mean adds nothing on top. The agent's defaults are now matched worlds, r = 2 and 48 iterations. 48 was meant to match Flat MC's time but takes about 1.16 times it: the time per game is the fair comparison (see below), and 42 iterations match it, so the default is now 42* | ✅ |
| 8.7 | **Sign-off:** IS-MCTS against Flat MC on every deck pairing with invariant checks; win rate against the time budget (4 points); speed; known limits. *16,000 games at 42 iterations, about Flat MC's time: IS-MCTS 51.3% (50.5% to 52.1%); the first run at 48 iterations, with invariant checks, 51.8% and no problems found. Win rate against the time budget: 40.8% at 12 iterations, 46.7% at 24, 51.3% at 42, 57.1% at 96. Details and known limits below* | ✅ |

How each setting moved IS-MCTS against Flat MC in 8.6, on the same 1,600 seeded games (`--agents ismcts,flatmc
--games 100 --no-check`, release, 16 threads), one change at a time from 64 iterations, C = 0.7, r = 1, 16 plans at the
searcher's nodes and a 25-node opponent and-tree keeping 4. The last column but one compares the time each agent spends
searching a game: IS-MCTS's search against Flat MC's and-tree and playouts (its choices included), as both search
the same 28 to 30 decisions a game. (Earlier notes compared seconds a search with 0.106 s a searched decision for
Flat MC, which isn't like for like; by time per game, step 8.5's 64 iterations took about 1.2 times Flat MC's time.)

| IS-MCTS | Score (95% CI) | Lowest pairing | Search s a game | s a search | Games/s |
|---|---|---|---|---|---|
| Defaults (step 8.5) | 41.6% (39.2% to 44.0%) | 15% ns-zoroark vs mega-greninja | 3.22 | 0.103 | 2.6 |
| 6 plans at the searcher's nodes | 39.5% (37.1% to 41.9%) | 21% dragapult vs basic-box, ns-zoroark mirror | 3.26 | 0.109 | 2.5 |
| r = 2 | 46.2% (43.8% to 48.7%) | 23% ns-zoroark vs basic-box | 4.97 | 0.162 | 2.0 |
| C = 0.3 | 40.9% (38.6% to 43.4%) | 20% ns-zoroark vs mega-greninja | 3.30 | 0.104 | 2.5 |
| 128 iterations (twice the time) | 45.2% (42.8% to 47.6%) | 15% ns-zoroark vs mega-greninja | 5.98 | 0.191 | 1.9 |
| Move and outcome nodes (the new tree) | 43.5% (41.1% to 45.9%) | 20% ns-zoroark vs mega-greninja | 3.17 | 0.105 | 2.7 |
| New tree, matched worlds | 50.9% (48.5% to 53.4%) | 30% ns-zoroark vs mega-greninja | 2.98 | 0.099 | 2.8 |
| New tree, final by mean (3 visits) | 45.1% (42.7% to 47.6%) | 20% ns-zoroark vs mega-greninja | 3.07 | 0.101 | 2.9 |
| New tree, r = 2 at 42 iterations (the same time) | 46.4% (43.9% to 48.8%) | 24% ns-zoroark vs mega-greninja | 2.66 | 0.093 | 3.1 |
| Matched worlds, r = 2 at 42 iterations | 52.0% (49.6% to 54.4%) | 27% ns-zoroark vs basic-box | 2.58 | 0.090 | 3.1 |
| Matched worlds, final by mean | 50.2% (47.7% to 52.6%) | 27% dragapult vs basic-box | 2.95 | 0.097 | 2.9 |
| Matched worlds, final by mean, r = 2 at 42 iterations | 50.4% (48.0% to 52.9%) | 30% ns-zoroark vs mega-greninja | 2.56 | 0.090 | 3.1 |

- **Every root plan gets too few visits to tell them apart.** With 16 plans, 64 iterations give each 2 to 4 visits,
  each from a different world and a different playout seed. Flat MC gives each of its 16 plans 4 playouts on the
  same 4 worlds with the same seeds, so its comparison between plans is much less noisy. IS-MCTS's most visited plan,
  on that few visits, is close to chance among the good ones.
- **Fewer plans is worse, not better** (39.5%): as Flat MC found in 7.6, the and-tree's lower plans are often the best
  once the opponent's reply is played out, and 6 plans cuts them.
- **Less exploration changes nothing** (40.9%): with so few visits, UCB1 barely gets to exploit.
- **Looking further and searching longer both help**, but neither reaches even with twice Flat MC's time.
- **The new tree helps a little** (43.5%, from 41.6%, inside the noise): a plan ending in a draw now keeps its
  visits on one move node, with 1,340 outcome nodes a game under the moves.
- **Matched worlds is the big change** (50.9%, even with Flat MC for the first time, at 1.12 times its time): the
  n-th visit to every root move sees the same world and playout seed, so the root compares plans as Flat MC does.
  The worst pairing rises from 20% to 30%. Cache hits (1,646 to 383 a game) and single-action nodes (982 to 289) fall
  because matched mode takes the root's moves from a list instead of asking for them every iteration, so they don't
  show a shallower search; opponent and-trees, which are only run below the root, barely change (591 to 557). (An
  earlier version of this note read the drop as the descent stopping at the root.)
- **Choosing by mean and r = 2 at 42 iterations each help a little** (45.1%, 46.4%), on the unmatched tree.
- **On matched worlds, r = 2 adds a little and choosing by mean nothing:** 52.0% with r = 2 at 42 iterations (the best
  so far, its interval just touching 50%), 50.2% and 50.4% with the mean. Matched visits already make the means
  comparable, so the most visited move is the best mean.
- **Time against Flat MC, search seconds a game over Flat MC's:** the new tree 1.22, matched worlds 1.12, final by
  mean 1.25, r = 2 at 42 iterations 1.07, matched with r = 2 at 42 iterations 1.02, matched with the mean 1.15, all
  three 1.01. So matched worlds with r = 2 at 42 iterations is the setting that wins at Flat MC's time.

**Sign-off run (2026-11-23):** `pokebot-sim --agents ismcts,flatmc --games 1000 --no-check` on all 16 deck pairings
(16,000 games, every seed once with IS-MCTS in each seat; IS-MCTS with its defaults, 42 iterations, C = 0.7, r = 2,
matched worlds, 16 plans at its nodes and a 25-node opponent and-tree keeping 4; Flat MC as signed off in M7). The
invariant checks ran on the first sign-off, the same 16,000 games at 48 iterations (2026-11-22): **no problems
found**.

| Measure | Result |
|---|---|
| IS-MCTS's score against Flat MC | **51.3%** (95% CI 50.5% to 52.1%): 8,206 won, 7,794 lost, 0 drawn |
| By who went first | IS-MCTS first 54.5% (53.4% to 55.6%), Flat MC first 48.1% (47.0% to 49.2%) |
| Every deck matchup, both seatings averaged (2,000 games each) | 49.5% (the basic-box mirror) to 53.6% (dragapult and ns-zoroark); 8 of the 10 above 50%, the other two the basic-box and ns-zoroark mirrors (49.5%, 49.6%) |
| Every deck pairing | 26.9% (ns-zoroark against mega-greninja) to 75.2% (mega-greninja against ns-zoroark): a pairing mostly measures the decks, so the matchup averages above are the fair comparison |
| How IS-MCTS won | Prize cards 7,388, no Pokémon left 411, Flat MC's deck ran out 407 |
| How IS-MCTS lost | Prize cards 6,846, its own deck ran out 518, no Pokémon left 430 |
| Per game | 28.5 searches of 42.0 iterations, 1,772 tree nodes (899 of them outcome nodes), 0.45 wins found by the or-tree, 80 searcher and-trees with 202 cache hits, 292 opponent and-trees, 161 single-action nodes, 0.04 moves unplayable in a world, no matched iterations skipped |
| Time per game (on 16 busy threads) | IS-MCTS 2.98 s searching (1.73 s playouts, 0.59 s its own and-trees, 0.55 s the opponent's); Flat MC 2.79 s (0.15 s and-tree, 2.64 s playouts): IS-MCTS 1.07 times Flat MC's time (1.02 in 8.6; this run stalled once, 800 games taking 861 s) |
| Speed, IS-MCTS against Flat MC | about 2.8 games/s on 16 threads without checks, 2.0 with them |
| The first sign-off, 48 iterations, with invariant checks | 51.8% (51.0% to 52.5%) at 1.16 times Flat MC's time; no problems found |

**Win rate against the time budget,** IS-MCTS's iterations varied against the default Flat MC (1,600 games each,
`--games 100 --no-check`, except the 16,000 of the sign-off at 42):

| IS-MCTS iterations | Time against Flat MC's | Score (95% CI) | Games/s |
|---|---|---|---|
| 12 | 0.26 | 40.8% (38.4% to 43.2%) | 3.8 |
| 24 | 0.56 | 46.7% (44.3% to 49.1%) | 4.0 |
| 42 (the sign-off) | 1.07 | 51.3% (50.5% to 52.1%) | 2.8 |
| 96 | 2.50 | 57.1% (54.6% to 59.5%) | 1.6 |

The score rises steadily with the budget, about 5 to 6 points a doubling, and crosses 50% near Flat MC's own time.
At a quarter of Flat MC's time IS-MCTS still wins 40.8%.

**Known limits:**

- **The lead at equal time is small:** 1.3 points, its interval's lower end 0.5 points above even, at 1.02 to 1.07
  times Flat MC's time. Flat MC beat the Planner by 22.9 points.
- **The sign-off's seeds include 8.6's.** A 1,600-game run plays the first 50 of a sign-off's 500 seeds a pairing, with
  the same agent seeds, so the runs that chose the defaults are 10% of it (`slot_of` in `arena.cpp`). Without those
  1,600 games, taking them from 8.6's run at the same settings: 51.2% (50.4% to 52.0%) over 14,400.
- **Where the lead comes from isn't measured.** Matched worlds made the largest difference in 8.6, which is a change
  at the root, but how much the tree below adds was never isolated. (An earlier version said most iterations stop at
  the root, from the fall in cache hits; that fall comes from how the root's moves are looked up, see 8.6.)
- **The curve varies only IS-MCTS's budget.** Flat MC stays at its default throughout, so the curve shows what
  IS-MCTS gains from time against a fixed opponent, not how the two compare at every budget.
- **Going second it is slightly behind** (48.1%), and ns-zoroark is still the weakest deck for both agents.
- **Times are noisy:** both long runs stalled once, which inflates both agents' seconds.

## M9 — Model 3: endgame solver ✅

**Done when:** the solver's values match a brute-force search without pruning on small positions, and IS-MCTS with the
solver beats IS-MCTS alone over at least 1,000 seeded games per deck pairing in both seat orders.

The endgame solver replaces sampling with enumeration where the game is short enough: an expectiminimax search over
turn segments, the searcher's plans at OR nodes, the opponent's at AND-min nodes and chance outcomes at AND-chance
nodes, pruned by alpha-beta and Star1, with iterative deepening under a budget.

**What the proposal's trigger meets (2026-11-23).** The proposal enumerates every world at the root and triggers when
there are at most N_end. A scratch measurement over 400 Greedy-against-Greedy games on all 16 pairings counted the
worlds at each main-phase decision, by card definition, with the opponent's true list (so a lower bound):

| Smaller prize count left | Decisions a game | Median worlds | With at most 10⁴ worlds | Opponent's hidden hand (median) |
|---|---|---|---|---|
| 1 | 4.2 | 10¹⁰ | 0.7% | 8 cards |
| 2 | 5.9 | 10¹¹ | 0.2% | 8 cards |
| 3 | 6.8 | 10¹² | 0.1% | 8 cards |

The opponent's hidden hand gives about 10⁸ of them; the split of the searcher's own deck and Prize cards about 10².
65% of games reach 2 or fewer prizes for someone, so endgames are common, but exact enumeration at the root almost
never applies.

**Decisions (2026-11-23):**
- **The root:** the worlds are enumerated when there are at most N_end, and otherwise M are sampled from the
  [deck model](src/agents/flat_mc/deck_model.md). The trigger is the smaller prize count at most P_end (2 to start,
  about 10% of decisions). Only plans playable in every root world are compared. So the solver is exact over chance
  and the next few turns, and a sampled search over the opponent's hand: the change from the proposal.
- **Chance in the tree:** a one-card draw branches on each distinct card left in the deck (about 14 late in a game),
  by moving a copy to the top of the world's deck; coin flips through a scripted `Rng`, replaying the action for each
  heads and tails sequence; big draws (a Supporter's 6 or 7 cards) sampled, or the segment ends there. Cards whose
  deck position the player knows stay where they are.
- **Moves and depth:** the and-tree's top plans as in IS-MCTS (16 for the searcher, 4 for the opponent at 25 nodes),
  not every end state; depth in turn segments, deepened one at a time, e at the depth limit, children ordered by e.
  One turn and the opponent's draw and reply cost about 16 × 14 × 2 ms ≈ 0.45 s a world before pruning, so pruning
  and ordering decide what's affordable; 9.1 measures it.
- **Budgets:** a node budget, so runs repeat, set so a solver decision costs about an IS-MCTS search; only about 10%
  of decisions qualify, so even three times that adds about 20% a game.
- **The agent:** `EndgameAgent` (`--agent endgame`) runs the proposal's decision procedure: the solver if the
  trigger holds, else the or-tree's win, else IS-MCTS; IS-MCTS too if the first depth doesn't finish.
- **Checks:** brute-force agreement on small positions; an endgame suite of positions at 2 or fewer prizes saved
  from IS-MCTS games, each played to the end many times by each agent; nodes pruned by alpha-beta and Star1. The
  sign-off, `endgame,ismcts` at about 2.5 to 2.8 games/s, takes about 1.5 to 2 hours for 16,000 games.

| Step | Builds | Status |
|---|---|---|
| 9.1 | **Endgame lab:** world counts, chance branching and the solver's cost on positions from real games (`pokebot-sim --endgame-lab N`); P_end, M and the depth chosen. *The scratch measurement above is its first table. The [endgame lab](src/harness/endgame_lab.md) is built (`pokebot-sim --endgame-lab N [--every K] [--endgame-prizes P]`): world counts at every main-phase decision, and at qualifying ones a two-segment search in the true world without pruning, with its value, size and time. `--endgame-lab 160` (15,754 decisions, 95 s): 63% of games reach 2 or fewer Prize cards, 10.4 decisions a game (11%); median worlds 10¹¹, at most 10⁴ in under 1%; an unpruned two-segment tree a world has 15 plans (6.6 of them stopping mid-turn after a draw), 107 draw branches, 425 replies, and takes 0.15 s at the median, 0.27 on average, 0.7 at p90. Chosen: P_end = 2; worlds enumerated at most 16, else M = 4 sampled from the deck model (2, 4 and 8 tuned in 9.6); iterative deepening 1 to 2 segments; one-card draws for either player enumerated by card, 2 or 3 cards enumerated up to 32 outcomes and sampled at 8 beyond, 4 or more sampled; a plan stopping on a draw is a chance node and then the searcher's next segment from a 25-node and-tree keeping 4, counting one level of depth; coin flips scripted; a node budget set from 9.3's pruning* | ✅ |
| 9.2 | **Chance outcomes:** a boundary action's outcomes in a world, with probabilities: one-card draws by card, coin flips through a scripted `Rng`, big draws sampled; tests that the probabilities add up to 1 and match brute force over deck orders. *[`chance_outcomes`](src/agents/endgame/chance.md) and `Rng::script_flips` are built: flips enumerated by script up to 8; the deck's touched top cards found by a probe run and every combination placed there (up to 32, else 8 sampled), for both players, so ending the turn branches on the opponent's draw; a shuffle before a draw sampled; outcomes that look the same to both players merged, so a search is one outcome. `count_placements` moved here from the lab. `GameState` grows by the script's 8 bytes: a clean rebuild. All tests pass* | ✅ |
| 9.3 | **Expectiminimax with alpha-beta and Star1:** OR, AND-min and AND-chance nodes over and-tree plans, values in [−1, 1], depth in turn segments, children ordered by e; the same values as a brute-force search on small positions; nodes pruned counted. *[`expectiminimax`](src/agents/endgame/expectiminimax.md) is built: and-tree plans at main-phase decisions (16 at 300 nodes at the root, 4 at 25 deeper), every legal action at other decisions without using depth, chance through `chance_outcomes`, fail-soft alpha-beta and Star1; move lists and chance seeded from each node's state hash, so the search with and without pruning sees the same tree. Tests compare it with the search without pruning on sample cards and real-deck endgames. All tests pass* | ✅ |
| 9.4 | **Root and iterative deepening:** worlds enumerated (at most N_end) or sampled from the deck model, only plans playable in every world, deepening under a node budget, the deepest finished iteration's best plan. *The [endgame solver](src/agents/endgame/endgame_solver.md) is built: M worlds always sampled (enumeration dropped: under 1% of endgame decisions have at most 10⁴ worlds); the root a chance node over the worlds under the OR node over the plans, with Star1; plans dropped unless playable in every world; depth 1, 2, … under a shared `max_nodes`, each depth in the last one's order. The endgame lab now runs the solver too (`--endgame-worlds M`, `--endgame-depth D`), to set the budget. `--endgame-lab 160` (332 solves, no budget): every solve with more than one plan reached depth 2, in about 39,000 nodes and 1.2 s at the median (3 s mean, 6 s p90), with about 1,300 and-trees a solve (the time isn't profiled); Star1 cut 4,600 to 8,500 outcomes a solve, alpha-beta under 100 moves; no root plan dropped. The default budget is 10,000 nodes (about 1 s); 2,500, 10,000 and 40,000, M = 2 or 4 and 8 or 16 root plans are tuned in 9.6, with IS-MCTS also given the solver's time at the same decisions* | ✅ |
| 9.5 | **Endgame agent:** the solver, else the or-tree's win, else IS-MCTS; `--agent endgame`, its settings and counters. *[`EndgameAgent`](src/agents/endgame/endgame_agent.md) is built: at a main-phase decision with either player at 2 or fewer Prize cards, unless IS-MCTS is partway through a plan, the solver's best plan, followed like IS-MCTS's; on no plan, a fallback on IS-MCTS, which decides everything else (its or-tree's win first). `--agent endgame`, `--endgame-prizes`, `--endgame-worlds`, `--endgame-depth`, `--endgame-nodes`; the solver's moves follow the `--mcts-*` plan settings. First match, `--agents endgame,ismcts --games 100 --no-check` (1,600 games): **45.9% (43.5% to 48.4%)**, so the solver as it stands makes IS-MCTS worse, at 1.8 games/s. Per game: 2.9 endgame decisions, all solved (no fallbacks), 1.7 of them only to depth 1 within 10,000 nodes and 1.2 to depth 2; 2.5 s in the solver, so the agent takes about 1.6 times IS-MCTS's time. Going first 50.5%, second 41.4%. 9.6 looks for why* | ✅ |
| 9.6 | **Endgame suite and tuning:** positions at 2 or fewer prizes saved from IS-MCTS games; the solver's win rate from them against IS-MCTS alone; P_end, M, the depth and the budget tuned at matched time *The first runs, in the table below: playing only depth-2 solves gets back to even (50.1%); every solve at depth 2, at five times the time, is no better (49.3%); so more depth-2 solves and more time didn't help. The cause isn't isolated (see below). The default plays only depth-2 solves (`min_depth` 2); the endgame suite and further tuning are left until after M10* | ✅ |
| 9.7 | **Sign-off:** `endgame` against `ismcts` on every deck pairing, at least 1,000 games each, with invariant checks; brute-force agreement; nodes pruned by alpha-beta and Star1; speed; known limits *16,000 games with checks, below: 50.5% (49.7% to 51.3%), no problems found. The brute-force test is met; beating IS-MCTS isn't* | ✅ |

How the endgame agent did against IS-MCTS in 9.6, on the same 1,600 seeded games (`--agents endgame,ismcts --games 100
--no-check`, release, 16 threads), one change at a time from the defaults (the solver at 2 or fewer Prize cards, 4
worlds, depth 2, 10,000 nodes, its plan played if the solve reached depth 1). IS-MCTS spends about 2.6 to 3.4 s a
game searching throughout.

| Endgame agent | Score (95% CI) | Solves a game: played, depth 2, fallbacks | Solver s a game | Games/s |
|---|---|---|---|---|
| Defaults (step 9.5) | 45.9% (43.5% to 48.4%) | 2.9, 1.2, 0 | 2.5 | 1.8 |
| Only depth-2 solves played (`--endgame-min-depth 2`) | 50.1% (47.7% to 52.6%) | 1.4, 1.4, 2.0 | 2.4 | 2.0 |
| No node budget (`--endgame-nodes 0`): every solve depth 2 | 49.3% (46.9% to 51.8%) | 4.0, 4.0, 0 | 15.5 | 0.6 |
| The solver at 1 Prize card (`--endgame-prizes 1`) | 48.9% (46.4% to 51.3%) | 1.2, 0.6, 0 | 0.8 | 2.7 |

- **Depth-1 solves are what lost** (45.9% to 50.1% without them): scoring a plan by e after the searcher's own turn,
  with no reply, is worse than IS-MCTS's search with its two-turn playouts.
- **A full depth-2 solve is only as good as IS-MCTS** (49.3%), at about six times the default's solver time. Why isn't
  isolated: no run changed the leaf evaluation, the number of worlds, the plans kept (16 and 4) or the opponent's model.
  e at the leaves is the leading guess; 4 sampled worlds, the opponent's 4 cheap plans, and an opponent who sees its
  hand in each world are others.
- **Solving only at the last Prize card changes little** (48.9%), with depth-1 solves still played.

**Sign-off run (2026-11-24):** `pokebot-sim --agents endgame,ismcts --games 1000` on all 16 deck pairings (16,000
games, every seed once with the endgame agent in each seat; the solver at 2 or fewer Prize cards left, 4 worlds from the
deck model, depth up to 2 within 10,000 nodes, its plan played only if the solve reached depth 2, IS-MCTS as signed off in
M8 otherwise and on the other side), with the invariant checker after every action: **no problems found**.

| Measure | Result |
|---|---|
| The endgame agent's score against IS-MCTS | **50.5%** (95% CI 49.7% to 51.3%): 8,077 won, 7,923 lost, 0 drawn |
| By who went first | the endgame agent first 53.5% (52.4% to 54.6%), IS-MCTS first 47.5% (46.4% to 48.6%) |
| Every deck matchup, both seatings averaged (2,000 games each) | 48.6% (dragapult and ns-zoroark) to 51.5% (basic-box and ns-zoroark); 8 of the 10 at 50% or above |
| How it won | Prize cards 7,097, IS-MCTS's deck ran out 522, no Pokémon left 458 |
| How it lost | Prize cards 6,703, its own deck ran out 784, no Pokémon left 436 |
| Per game | 3.35 endgame decisions: 1.34 solves reached depth 2 and were played (3.9 plan actions), 2.01 stopped at depth 1 and went to IS-MCTS; about 24,900 solver nodes, 950 and-trees, 4,350 outcomes cut by Star1 and 68 moves by alpha-beta; no root plan dropped |
| Time per game (on 16 busy threads) | the solver 3.66 s and the agent's IS-MCTS 3.84 s, against IS-MCTS's 4.22 s: about 1.8 times its time |
| Speed, the endgame agent against IS-MCTS | about 1.4 games/s on 16 threads with invariant checks (the run stalled once: 800 games took 3,935 s) |

**Against the done-when:** the solver's values match a brute-force search without pruning on small positions and on
real-deck endgames (the 9.3 and 9.4 tests); **IS-MCTS with the solver does not beat IS-MCTS alone**: 50.5%, its interval
including even, at about 1.8 times the time. M9 is closed with that result rather than tuned further: 9.6's four runs
didn't beat even, and didn't isolate why.

**Known limits:**

- **The sign-off's seeds include 9.6's** (see M8's limits). Without those 1,600 games, taking them from 9.6's
  `min_depth` 2 run (whose totals 10.1 repeated exactly): 50.5% (49.7% to 51.3%) over 14,400, still a tie.
- **Why the solver only ties isn't known.** With every solve at depth 2 and about six times the solver's time, the
  agent still ties IS-MCTS (49.3% in 9.6). The leaf evaluation e was the leading guess, but with M10's learned e on both
  sides the agent still ties (49.7% in 10.7), so this better e doesn't change it. No run isolated the 4 sampled worlds, the
  plans kept, or the opponent's model.
- **Depth-1 solves lose** (45.9% when they were played): a plan scored by e after the searcher's own turn, with no reply.
  Within 10,000 nodes, 60% of solves stop at depth 1, so the solver plays in only 1.3 decisions a game.
- **It is slow:** a full depth-2 solve averages about 3 s and 39,000 nodes, with about 1,300 and-trees. Where the time
  goes isn't profiled: about 2 ms an and-tree (the budget lab's mid-game figure) would account for most of it, but the
  chance outcomes' replays and hashing aren't timed.
- **The root is sampled, not enumerated** (worlds with at most 10⁴ placements are under 1% of endgame decisions), so with
  the opponent's hand unknown the solver is a sampled search over it, not exact; and the opponent in each world sees its
  hand, so its replies are the best against that world.
- **It loses more games by deck-out** (784 against 522 won that way).
- **Not built:** the endgame suite of saved positions (9.6), choices outside the main phase, and a transposition table.

## M10 — Learned evaluation function ✅

**Done when:** learned θ beats hand-set θ: IS-MCTS with the learned weights against IS-MCTS with the hand-set ones, over
at least 1,000 seeded games per deck pairing in both seat orders, on seeds no earlier run used.

M10 fits e's weights to the results of self-play games. tanh(z) = 2σ(2z) − 1, so logistic regression of the winner on
the features makes e an estimate of the expected result. Better prediction doesn't guarantee better play, so the arena
decides.

**What the code showed (2026-11-24):**
- **A negative weight turns off `f_bound`:** `upper_bound` returns 1 if any θ is negative, so the and-tree searches
  differently on the same budget.
- **The weights are copied into many option structs.** `IsMctsAgentOptions::weights` only reaches its Greedy setup rule;
  the playouts, macro-actions and endgame solver hold their own. No sim flag sets any of them.
- **Tuning seeds have been inside sign-off seeds** (M8's and M9's limits).

**Decisions (2026-11-24):**
- **Measure e before fitting it:** log loss and calibration on held-out games, by prizes left and by deck, against a
  prizes-only baseline and the hand θ with its best single scale. If the hand θ is close to the fitted one, new weights
  can't gain much: go to new features, or stop and report that.
- **Training games:** IS-MCTS self-play, where e is used (16,000 games, an estimated 1.5 to 2.5 hours); whether a fit on
  cheaper Planner games predicts IS-MCTS games as well is measured.
- **Deck strength is a confound:** the fit has a term for each deck pairing and for going first, dropped at play time,
  and is repeated with each deck left out.
- **Choosing weights (2026-11-24, before any fit was run):** by deck-adjusted held-out loss, since raw loss rewards using
  features to recognise the deck, and within a game the pairing never changes. The θ ≥ 0 fit unless the free fit's
  advantage is outside its 95% interval. On to 10.5 if the chosen fit beats the scaled hand θ outside the 95% interval
  and isn't clearly worse on any left-out deck; otherwise on to new features.
- **10.5's runs (2026-11-24, before any was run):** seeds from 2,000,001, used by no other step. Learned θ is
  `data/weights/m10/fitted-nonneg.txt`. The main run is IS-MCTS with learned θ against hand θ at C = 0.7, 6,400 games;
  Greedy and Flat MC the same way, to see where a difference starts; and IS-MCTS with `hand-scaled-terms.txt` against hand
  θ, to tell a better θ from a better scale. C is re-checked by playing learned θ with another C against learned θ with
  0.7, and changed only if that wins outside its 95% interval. The search seconds of both sides are reported, since the
  weights can change how much work 42 iterations are. If the main run isn't above 50% outside its interval, the Greedy and
  Flat MC runs say where to look before anything is tuned.
- **10.6's rules (2026-11-25, before any run):** the candidates are late prizes, Knock Out threat, payable damage, evolved,
  board HP and deck-out. Whose turn it is is dropped as a feature: at the end of a full-depth playout it would be almost a
  constant, and elsewhere mostly a price on ending the turn. One passes if, with θ ≥ 0 on parts 1 to 4, its adjusted loss is at least
  0.0010 below that of the played features, outside the 95% interval, and it isn't clearly worse on any left-out deck.
  The best that passes is added and the rest are measured again on top of it, until none passes. If none passes at first,
  10.6 ends without new features; if all six together gain much more than any one, that's reported and decided then.
  Otherwise the chosen ones get their `upper_bound` terms and one match, IS-MCTS with the new θ against
  `fitted-nonneg`, 6,400 games on seeds from 2,100,001: the new θ is kept only if its whole interval is above 50%, and, if it
  takes more than 10% more search time, if its lead is also more than that time is worth at 5.5 points a doubling.
  Candidates that aren't kept are removed.
- **10.7's rules (2026-11-25, before any run):** the final θ is `fitted-evolved-deck_out.txt` as the match tested it, not
  refitted. First the cleanup is checked: 320 games of it against `fitted-nonneg` (`--games 20 --seed 2000001`) must repeat
  173 to 147 with every count the same. Part 5 is looked at once, with `hand-scaled-terms` (the reference), `hand`,
  `fitted-nonneg` and the final θ: if the final θ isn't better than the reference outside its interval, adjusted, stop and look into
  it before the sign-off. The sign-off is IS-MCTS with the final θ against hand θ, 16,000 games with invariant checks on
  seeds from 3,000,001: M10 passes if the whole interval is above 50% and no invariant breaks. Each deck, each mirror and
  both sides' search times are reported, and, if the final θ takes over 10% longer, what that's worth at 5.5 points a
  doubling. Then `endgame` against `ismcts`, both with the final θ, 6,400 games on seeds from 3,100,001: the endgame agent
  counts as better only if its whole interval is above 50%.
- **Split by seed,** never by position or game: a game's positions share one result, and the arena plays each deal
  twice (pairing (i, j) in one seat and (j, i) in the other), so 16,000 games hold 8,000 deals.
- **The data:** IS-MCTS against itself with the hand weights, seeds 1,000,001 to 1,000,500 in five parts of 100 seeds
  (3,200 games each). Parts 1 to 4 are for fitting and choosing, by cross-validation over seeds; part 5 is kept aside
  and looked at once, for the final weights. (Its counts and going-first score were checked with the others; nothing
  about e was.) The files are in `replays/self-play/`, which git ignores: keep a copy, since a change to how agents
  play or to the cards means they can't be made again.
- **Negative weights:** fitted free and with θ ≥ 0; the non-negative one unless the free one is clearly better, and then
  `upper_bound` is extended first.
- **Features:** the 10 refitted first; then whose turn it is, turns until deck-out, and prizes with turns to Knock Out,
  one at a time, kept if held-out loss improves.
- **Judging:** separate seeds for training, tuning (at least 6,400 games, about ±1.2 points) and one sign-off. Rescaling θ
  changes e's spread, so UCB's C is re-checked.

| Step | Builds | Status |
|---|---|---|
| 10.1 | **Weights in one place:** θ files, one function that sets every copy in an agent, weights per side in the sim; default weights play exactly today's games. *[Weights files and `set_weights`](src/agents/evaluation/weights.md) are built: `data/weights/hand.txt` holds the hand-set weights, `set_weights` sets every copy in the Planner's, Flat MC's, IS-MCTS's and the endgame agent's options, and the sim has `--weights`, `--weights-a` and `--weights-b`. All tests pass. `--agents ismcts,ismcts --games 20 --no-check --seed 300001` (320 games) plays identically with `--weights-b data/weights/hand.txt` and without: the score, every pairing and every count. With `data/weights/prizes.txt` (only the prizes weight) for B on the same seeds, the hand weights score 69.1% (63.8% to 73.9%), so each side gets its own weights. `--agents endgame,ismcts --games 100 --no-check` repeats 9.6's `min_depth` 2 run from before 10.1 exactly: 802 to 798, every pairing and every count* | ✅ |
| 10.2 | **Self-play data:** whole games saved, and from them the features at each turn's start and one later main phase, with game, player, prizes left and result. *[`self_play`](src/harness/self_play.md) is built: games saved as replays, one a line, and positions worked out by playing them back, so new features need no new games. A turn's end is the next turn's start, so a random later main phase is recorded instead. `--save-games`, `--check-games`. All tests pass. A trial of 320 games (`--seed 310001`, 3.2 games/s) played back to its results: 160 different deals, 6,612 turn starts and 5,896 later main phases. The data run: 16,000 games in five parts, each 3,200 games of 100 seeds and 1,600 different deals, all played back to their saved result, none without positions. 622,664 positions (329,470 turn starts, 293,194 later), 498,549 of them in parts 1 to 4. The player who went first scored 53.3%, 50.9%, 52.9%, 51.6% and 49.8% by part, 51.7% in all* | ✅ |
| 10.3 | **Evaluation lab:** held-out log loss and calibration of e against the baselines. *[`evaluation_lab`](src/harness/evaluation_lab.md) is built: a coin flip, prizes with a fitted scale, the hand θ as played and with a fitted scale, scored on seeds they weren't fitted on (10 folds by seed), with errors clustered by seed. `--evaluate FILE,...`. How far to go needs the fitted θ, so that decision moves to the end of 10.4. All tests pass. The results on parts 1 to 4 are below* | ✅ |
| 10.4 | **The fit:** logistic regression in C++ (Newton, L2), pairing and first-player terms, optional θ ≥ 0, leave-one-deck-out; recovers known weights on made-up data. *[`weight_fit`](src/harness/weight_fit.md) is built, with terms for each pairing, going first and the player to move, and the [evaluation lab](src/harness/evaluation_lab.md) scores every model raw and with those terms fitted on the training folds (deck-adjusted), and on decks left out of the fit. `--evaluate` compares the fits and `--save-weights` saves them. All tests pass, and the raw losses repeat 10.3's from a different solver. The results on parts 1 to 4 are below. `data/weights/m10/fitted-nonneg.txt` goes to 10.5* | ✅ |
| 10.5 | **Arena tuning:** learned against hand θ in Greedy, Flat MC and IS-MCTS; C re-checked. *The main run: IS-MCTS with learned θ scores 52.4% (51.2% to 53.6%) against hand θ over 6,400 games; the hand θ only rescaled scores 49.0% (47.8% to 50.3%), and C stays at 0.7. `--mcts-c-a` and `--mcts-c-b` are built for the C run. Greedy with learned θ loses: 42.9% (42.2% to 43.7%). Flat MC with learned θ scores 52.4% (51.1% to 53.6%). Learned θ takes about 9% more search time a game in IS-MCTS. Playouts played with hand θ instead make no measurable difference (50.3%), so learned θ plays them. The runs are below* | ✅ |
| 10.6 | **New features,** one at a time, with their `upper_bound` terms. *The measuring: six candidate features that weighed 0 until chosen, a lab mode for them (both removed since), and `evaluate` skipping features that weigh 0. All tests pass, and 320 games of 10.5's main run repeat exactly. Round 1 adds `evolved` and round 2 `deck_out`, and in round 3 nothing passes: `data/weights/m10/fitted-evolved-deck_out.txt`. The rounds are below. Their [`upper_bound` terms](src/agents/planner/and_tree.md#the-upper-bound) are built, and all tests pass. The match: the new θ scores 55.1% (53.9% to 56.4%) against `fitted-nonneg` over 6,400 games, with 1% more search time, so it's kept. The four candidates that weren't kept are removed, the older weights files list the two new features with 0, and 454 tests are left* | ✅ |
| 10.7 | **Sign-off:** IS-MCTS with learned against hand θ, 16,000 games with invariant checks on unused seeds; the endgame agent re-tested; known limits. *`--score-weights` in the [evaluation lab](src/harness/evaluation_lab.md#saved-weights) is built, for part 5. All 454 tests pass, the cleanup check repeats exactly, and part 5 agrees with the folds: the final θ's adjusted loss is 0.0208 ± 0.0049 below the reference's. The sign-off passes: 57.6% (56.8% to 58.4%) against hand θ over 16,000 games, with no invariant problems. The endgame agent with the final θ still ties IS-MCTS: 49.7% (48.5% to 50.9%) over 6,400 games. Results and known limits below* | ✅ |

**What 10.3 measured (2026-11-24):** parts 1 to 4, 12,800 games, 498,549 positions, 400 seeds; 95% intervals by seed.

| Model | Held-out log loss | Change from hand, scaled |
|---|---|---|
| Coin flip | 0.6931 | +0.0949 ± 0.0049 |
| Prizes, scaled (θ = 1.718) | 0.6049 | +0.0066 ± 0.0024 |
| Hand, as played | 0.6260 | +0.0277 ± 0.0032 |
| Hand, scaled (× 0.588) | 0.5983 | 0 |

- **The hand θ is overconfident:** predictions of 10% to 40% win 12 to 16 points more often than predicted, and those of
  70% to 90% about 10 points less. A scale of 0.588 fits best. As played it predicts worse than prizes alone.
- **The other nine features add little as weighted:** prizes alone give 93% of the scaled hand θ's gain over a coin flip.
- **Before any prize is taken (41% of positions) the hand θ predicts worse than a coin flip:** 0.7056 scaled and 0.7469 as
  played, against 0.6931. With prizes taken, the scaled hand θ beats prizes alone at every count. One scale can't fix
  this: scaled, it's still overconfident in the middle (30% to 40% wins 42%) and underconfident at the top (80% to 90%
  wins 91%), while prizes alone fit a larger prizes weight (1.718 against 1.175).
- **The player to move at a turn's start does better than predicted,** by 4.6 ± 0.1 points (0.6 later in the turn). With
  prizes alone it's 2.2 and 1.7.
- **Decks:** mega-greninja wins 13.3 ± 1.0 points more than predicted and ns-zoroark 7.2 ± 0.9 less. These mix the decks'
  strength with any misreading of their positions; the lab can't tell them apart.

**What 10.4 measured (2026-11-24):** parts 1 to 4 again, with the change from the hand θ scaled with terms; 95% intervals by
seed. 24.7 s on 16 threads.

| Model | Raw loss | Change | Adjusted loss | Change |
|---|---|---|---|---|
| Coin flip | 0.6931 | +0.0947 ± 0.0051 | 0.6565 | +0.0880 ± 0.0048 |
| Prizes, scaled | 0.6049 | +0.0065 ± 0.0025 | 0.5823 | +0.0138 ± 0.0023 |
| Hand, as played | 0.6260 | +0.0276 ± 0.0030 | 0.5896 | +0.0211 ± 0.0028 |
| Hand, scaled with terms (× 0.614) | 0.5984 | 0 | 0.5685 | 0 |
| Fitted | 0.5941 | −0.0043 ± 0.0029 | 0.5572 | −0.0113 ± 0.0017 |
| Fitted, θ ≥ 0 | 0.5934 | −0.0050 ± 0.0025 | 0.5580 | −0.0106 ± 0.0016 |
| Fitted, L2 1,000 | 0.5918 | −0.0066 ± 0.0025 | 0.5574 | −0.0111 ± 0.0016 |
| Fitted, L2 10,000 | 0.5922 | −0.0062 ± 0.0016 | 0.5641 | −0.0045 ± 0.0014 |
| Fitted without terms | 0.5816 | −0.0168 ± 0.0021 | 0.5639 | −0.0047 ± 0.0018 |

- **The fits beat the scaled hand θ,** and on every deck left out of the fit: by 0.0072 to 0.0098 (free) and 0.0073 to
  0.0091 (θ ≥ 0), each outside its interval. By the rules above, M10 goes on to 10.5. This is prediction, not play.
- **Raw loss does reward recognising decks:** the fit without terms has the best raw loss and a worse adjusted loss than
  the fits with terms.
- **The free fit against the θ ≥ 0 fit, paired** (`--reference fitted-nonneg`): better by 0.0007 ± 0.0003 adjusted, outside
  its interval, so the rule above picks the free fit. But on decks left out it's worse on basic-box (+0.0016 ± 0.0008) and
  dragapult (+0.0011 ± 0.0008) and better on ns-zoroark (−0.0006 ± 0.0005); mega-greninja is level (−0.0003 ± 0.0005). The
  rule said nothing about this comparison on left-out decks.
- **The choice: θ ≥ 0, against the rule, after seeing the result.** The free fit does no better on left-out decks; its
  conditions weight swings from −0.07 to −0.39 with the deck left out; its gain is 0.0007 of about 0.011; and a negative
  weight turns off `f_bound`, which would mix a weaker search into every arena test.
- **L2 doesn't help** (1,000 is level with none, 10,000 is worse), so none is used.
- **What changed, against the scaled hand θ:** energy 0.18 to 0.97, deck 0.31 to 0.62, hand 0.12 to 0.28, turns to Knock
  Out 0.49 to 0.29, and ready attackers 0.25 to about 0. Conditions (−0.29 ± 0.11) and prizes at risk (−0.16 ± 0.05) come
  out negative, which is the opposite of what they were written for; the cause isn't known.
- **Before any prize is taken, even the fit is little better than a coin flip** (0.6533 against 0.6595, adjusted), so that's
  where new features have most to add: 41% of the positions.
- **The player to move's term isn't the same all game:** with one term, predictions are 1.5 points too high before any
  prize is taken and 1.3 to 1.9 too low at 1 to 3 prizes. A whose-turn feature in 10.6 may need to depend on prizes.

**What 10.5 measured:** IS-MCTS's defaults on both sides, 400 games per pairing, `--seed 2000001`, no invariant checks.

| A against B | A's score |
|---|---|
| IS-MCTS, learned θ against hand θ, C = 0.7 (2026-11-24) | **52.4%** (51.2% to 53.6%): 3,355 won, 3,045 lost |
| IS-MCTS, hand θ scaled (× 0.614) against hand θ, C = 0.7 | 49.0% (47.8% to 50.3%): 3,139 won, 3,261 lost |
| IS-MCTS, learned θ, C = 0.4 against C = 0.7 | 50.2% (49.0% to 51.5%): 3,215 won, 3,185 lost |
| Flat MC, learned θ against hand θ | **52.4%** (51.1% to 53.6%): 3,351 won, 3,049 lost |
| IS-MCTS, learned θ, A's playouts played with hand θ against learned θ throughout (2026-11-25) | 50.3% (49.1% to 51.5%): 3,220 won, 3,180 lost |
| Greedy, learned θ against hand θ, 1,000 games per pairing | **42.9%** (42.2% to 43.7%): 6,869 won, 9,130 lost, 1 drawn |

- **Greedy gets worse with learned θ,** with every deck (by 10 to 17 points), while IS-MCTS gets better. It loses 4,019 games by
  running out of cards against 2,653 won that way; 41.7% of Greedy's games end in deck-out, against 6.4% of the IS-MCTS
  run's. The cause isn't known: θ was fitted on IS-MCTS's positions, and Greedy scores every single action with it. Flat
  MC's and IS-MCTS's playouts are played by Greedy with the same θ, so learned θ at the leaves with hand θ playing the
  playouts is worth testing.
- **Flat MC gains as much as IS-MCTS,** so the gain doesn't need the tree search. By the deck it plays: dragapult +12.1 ± 3.7,
  ns-zoroark +4.4 ± 3.7, basic-box +2.1 ± 3.7, mega-greninja +0.5 ± 3.7. The mega-greninja mirror is 45.8% (40.9% to 50.6%).
  It takes about 6% more search seconds a game (3.73 against 3.51), and its and-trees expand 19% more nodes.
- **The gain isn't from the scale:** rescaling the hand θ alone doesn't help at C = 0.7, though it was most of the gain in
  log loss. What's left is the other change in θ, its direction.
- **C stays at 0.7:** 0.4 doesn't beat it outside its interval. Only 0.4 was tried.
- **By the deck it plays,** learned less hand θ over the same 1,600 games each: dragapult +12.1 ± 3.8 points, ns-zoroark +6.3
  ± 3.7, basic-box +3.0 ± 3.8, mega-greninja −2.0 ± 3.8. In the mega-greninja mirror it scores 43.8% (39.0% to 48.6%).
- **Time:** 3.87 search seconds a game against 3.90, but the machine stalled for about 800 s during the run, which adds
  about 2 s a game to one side or the other at random, so this run doesn't settle it. By counts, learned θ makes 3% more
  iterations a game and 7% more playout actions an iteration, and 6% fewer opponent and-trees. The scaled run had no stall
  (2.59 s on both sides, 3.1 games/s); the C run had several, so its times mean nothing either.
- **Time, measured again** on 320 of the main run's games (`--games 20`, 2.4 games/s, no stall; 173 to 147): 3.44 search
  seconds a game for learned θ against 3.16, 9% more, of which 3% is more searched decisions. At M8's 5 to 6 points a
  doubling that's worth about 0.6 to 0.7 of the 2.4-point lead: an estimate, not a run at matched time. The lead doesn't
  come from time alone.
- **Playout weights (2026-11-24, before the run):** `policy_weights` in [`playout`](src/agents/flat_mc/playout.md) and
  `--playout-weights-a`/`-b` let a side's playouts be played with other weights than they're scored with. One run, IS-MCTS
  with learned θ on both sides and A's playouts played with hand θ, 6,400 games on the same seeds: hand θ plays the
  playouts from then on only if A wins outside its 95% interval. All tests pass.
- **Playout weights, the result (2026-11-25):** 50.3% (49.1% to 51.5%), so by the rule learned θ goes on playing the
  playouts. Greedy with learned θ being much weaker doesn't show up as weaker search through the playouts: an effect of
  more than about 1.5 points either way is ruled out, a smaller one isn't. By the deck it plays, A less B: basic-box +3.6,
  ns-zoroark +1.2, mega-greninja −0.8, dragapult −1.3, all within about ± 3.8. A loses more games by running out of cards
  (223 against 148) and wins more on prizes (2,819 against 2,697); the cause isn't known. Its playouts are 5% shorter (17.4
  actions an iteration against 18.3) and it spends 3% less search time a game (2.89 s against 2.98). The run had slow
  stretches (2.7 games/s), so the seconds are rough.

**What 10.6 measured:** parts 1 to 4, θ ≥ 0, adjusted loss and its change from the played features; 95% intervals by seed.

Round 1 (2026-11-25; 30.9 s on 16 threads). Without a candidate the loss is 0.5580, as in 10.4.

| Candidate | Change | Weight | Left-out basic-box | dragapult | mega-greninja | ns-zoroark | Passes |
|---|---|---|---|---|---|---|---|
| `late_prizes` | −0.0004 ± 0.0003 | 0.52 | −0.0001 | −0.0005 | −0.0007 | −0.0005 | no: under 0.0010 |
| `knockout_threat` | −0.0017 ± 0.0004 | 0.42 | −0.0012 | −0.0022 | −0.0025 | +0.0007 ± 0.0007 | too close to call, and not the best |
| `payable_damage` | −0.0021 ± 0.0006 | 0.36 | −0.0012 | −0.0029 | −0.0033 | +0.0062 ± 0.0013 | no: worse on ns-zoroark |
| `evolved` | **−0.0083 ± 0.0016** | 0.82 | −0.0091 | −0.0102 | −0.0086 | −0.0084 | **yes, and the best: added** |
| `board_hp` | −0.0040 ± 0.0010 | 0.40 | +0.0103 ± 0.0035 | −0.0039 | −0.0047 | −0.0047 | no: worse on basic-box |
| `deck_out` | −0.0043 ± 0.0008 | 1.15 | −0.0034 | −0.0064 | −0.0026 | −0.0053 | yes |
| all six | −0.0162 ± 0.0020 | | −0.0086 | −0.0201 | −0.0156 | −0.0099 | not a candidate |

Round 2 (2026-11-25), on top of `evolved`: without another candidate the loss is 0.5496.

| Candidate | Change | Weight | Left-out basic-box | dragapult | mega-greninja | ns-zoroark | Passes |
|---|---|---|---|---|---|---|---|
| `late_prizes` | −0.0004 ± 0.0003 | 0.52 | +0.0002 | −0.0003 | −0.0007 | −0.0005 | no: under 0.0010 |
| `knockout_threat` | −0.0012 ± 0.0003 | 0.37 | −0.0011 | −0.0016 | −0.0017 | +0.0013 ± 0.0006 | no: worse on ns-zoroark |
| `payable_damage` | −0.0011 ± 0.0004 | 0.26 | −0.0011 | −0.0014 | −0.0016 | +0.0060 ± 0.0011 | no: worse on ns-zoroark |
| `board_hp` | −0.0022 ± 0.0007 | 0.32 | +0.0049 ± 0.0025 | −0.0019 | −0.0022 | −0.0020 | no: worse on basic-box |
| `deck_out` | **−0.0039 ± 0.0008** | 1.10 | −0.0031 | −0.0058 | −0.0020 | −0.0046 | **yes, the only one: added** |
| all five | −0.0079 ± 0.0013 | | +0.0005 ± 0.0033 | −0.0099 | −0.0070 | −0.0015 | not a candidate |

Round 3 (2026-11-25), on top of `evolved` and `deck_out`: without another candidate the loss is 0.5457.

| Candidate | Change | Weight | Left-out basic-box | dragapult | mega-greninja | ns-zoroark | Passes |
|---|---|---|---|---|---|---|---|
| `late_prizes` | −0.0004 ± 0.0003 | 0.56 | +0.0002 | −0.0004 | −0.0008 | −0.0006 | no: under 0.0010 |
| `knockout_threat` | −0.0013 ± 0.0003 | 0.38 | −0.0012 | −0.0016 | −0.0017 | +0.0014 ± 0.0006 | no: worse on ns-zoroark |
| `payable_damage` | −0.0011 ± 0.0004 | 0.27 | −0.0011 | −0.0014 | −0.0016 | +0.0062 ± 0.0011 | no: worse on ns-zoroark |
| `board_hp` | −0.0021 ± 0.0007 | 0.31 | +0.0047 ± 0.0025 | −0.0019 | −0.0021 | −0.0020 | no: worse on basic-box |
| all four | −0.0040 ± 0.0009 | | +0.0036 ± 0.0029 | −0.0041 | −0.0049 | +0.0031 ± 0.0015 | not a candidate |

- **Chosen: `evolved` (0.808) and `deck_out` (1.105),** a loss of 0.5457 against 0.5580, more than refitting the ten weights
  gained (0.0106). With the other four added, left-out basic-box and ns-zoroark get worse.
**The match (2026-11-25):** IS-MCTS's defaults, `fitted-evolved-deck_out` for A against `fitted-nonneg` for B, 400 games per
pairing, `--seed 2100001`, no invariant checks. **A scores 55.1% (53.9% to 56.4%): 3,529 won, 2,871 lost.**

- **The rule is met:** the whole interval is above 50%, and the search takes 2.39 s a game against 2.36, 1% more, well inside
  10%, so the new θ is kept.
- **It's bigger than the refit's gain** (52.4% against hand θ), on different seeds and against a different opponent. The two don't add up
  to a score against hand θ, which is 10.7's to measure.
- **By the deck it plays,** A less B over the same 1,600 games each, all ± about 3.8: dragapult +14.1, mega-greninja
  +13.6, ns-zoroark +9.4, basic-box +4.0. Basic-box's is just outside its error; its mirror is 50.0% (45.1% to 54.9%).
- **The mirrors:** mega-greninja 60.8% (55.9% to 65.4%), dragapult 58.8% (53.9% to 63.5%), ns-zoroark 55.5% (50.6% to
  60.3%). Mega-greninja's was the one `fitted-nonneg` did badly in against hand θ; against hand θ with the new θ it's
  for 10.7.
- **It runs out of cards less:** A loses 98 games that way and wins 193. All games: 4.5% end so, against 6.4% in 10.5's main run.
- **What won't be known from this:** which of the two features does it, as only both were played together.

- **Most of the early-game gain is `evolved`'s:** before any prize is taken the loss goes from 0.6533 to 0.6434, and to 0.6432 with all
  six. A coin flip with terms is 0.6595. This is still prediction, not play.
- **Skipping features that weigh 0 changes nothing but time:** `--games 20` of 10.5's main run is 173 to 147 again, with every
  count the same. Learned θ, with three weights of 0, now takes 2.03 search seconds a game against hand θ's 2.18, 7% less,
  where it took 9% more. (The machine was faster this time, so only the two sides of a run compare.)

**What 10.7 measured:**

- **The cleanup check (2026-11-25):** 173 to 147 again, with every count the same as before the cleanup.
- **Part 5, looked at once (2026-11-25):** 3,200 games, 124,115 positions, weights as saved; the change is from
  `hand-scaled-terms`, 95% by seed.

| Weights | Raw loss | Change | Adjusted loss | Change | Change in the folds of parts 1 to 4 (10.4, 10.6) |
|---|---|---|---|---|---|
| `hand-scaled-terms` | 0.5950 | 0 | 0.5578 | 0 | 0 |
| `hand` | 0.6222 | +0.0272 ± 0.0055 | 0.5775 | +0.0197 ± 0.0049 | +0.0211 ± 0.0028 |
| `fitted-nonneg` | 0.5913 | −0.0037 ± 0.0044 | 0.5480 | −0.0097 ± 0.0031 | −0.0106 ± 0.0016 |
| `fitted-evolved-deck_out` | 0.5639 | −0.0311 ± 0.0051 | 0.5370 | **−0.0208 ± 0.0049** | −0.0228 (0.5457 against 0.5685) |

- **The rule is met,** and the gains on part 5 are within its intervals of those in the folds, so there's no sign that the
  features were chosen by luck. Both fitted weights gain slightly less here, but the differences are well
  inside the intervals.
- **Better on every deck's games,** by 0.0163 to 0.0256, each outside its interval, and at every prize count. Before any prize is
  taken it's 0.6415 against 0.6549, still not far from a coin flip.
- **As played it isn't perfectly calibrated:** predictions of 20% to 50% win 4 to 6 points more often than predicted, and
  those of 70% and more 3 to 4 more. The result averages 2.1 points above the prediction, as the player to move does better than e
  says, and that isn't in e.

**The sign-off (2026-11-25):** IS-MCTS's defaults, the final θ for A against hand θ for B, 1,000 games per pairing,
`--seed 3000001`, with invariant checks. **A scores 57.6% (56.8% to 58.4%): 9,214 won, 6,786 lost,** and no problems were found.

- **The rule is met, and so is M10's done-when:** the whole interval is above 50% on seeds no earlier run used, and no invariant
  broke.
- **It isn't bought with time:** 42 iterations a search on both sides, and the search takes 2.50 s a game against 2.69, 7% less,
  with 5% more searches a game. Less time, so there's nothing to estimate at 5.5 points a doubling.
- **By the deck it plays,** A less B over the same 4,000 games each, all ± about 2.4: dragapult +25.4, ns-zoroark +13.7,
  mega-greninja +13.4, basic-box +8.3.
- **By matchup,** both seatings averaged (2,000 games, ± about 2.0; mirrors 1,000, ± about 3.0):

| | basic-box | dragapult | mega-greninja | ns-zoroark |
|---|---|---|---|---|
| basic-box | 50.7% | 56.0% | 53.3% | 56.7% |
| dragapult | | 68.0% | 63.7% | 63.1% |
| mega-greninja | | | 54.6% | 55.1% |
| ns-zoroark | | | | 52.5% |

- **All 10 matchups are above 50%;** only the basic-box mirror (47.6% to 53.8%) and the ns-zoroark mirror (49.4% to 55.6%) have
  50% in their intervals.
- **The mega-greninja mirror is won:** 54.6% (51.5% to 57.7%), where `fitted-nonneg` scored 43.8% in IS-MCTS and 45.8% in Flat MC
  against hand θ in 10.5.
- **Dragapult gains most, and basic-box least.** Every Pokémon in basic-box is a Basic, so `evolved` never counts its
  own side, which may be why; it wasn't tested.
- **By who went first:** A first 61.1%, B first 54.1% for A. Going first is worth about 3.5 points to either side.
- **Deck-outs:** A loses 335 games that way and wins 545. All games: 5.5% end so.

**The endgame run (2026-11-25):** `--agents endgame,ismcts`, the final θ on both sides, 400 games per pairing,
`--seed 3100001`, no invariant checks. **The endgame agent scores 49.7% (48.5% to 50.9%): 3,181 won, 3,219 lost.**

- **It doesn't count as better:** the interval includes 50%, as in M9 (50.5%, 49.7% to 51.3%). It isn't shown to be worse either.
- **By matchup,** both seatings averaged, 47.5% (dragapult and mega-greninja, ± 3.4) to 51.2% (the basic-box mirror, ± 4.9); every one's
  interval includes 50%.
- **Time:** the solver 4.24 s a game and the agent's IS-MCTS 4.54 s, against IS-MCTS's 4.75 s: 1.85 times its time, as in M9
  (1.8). The machine slowed to about a third of its speed during the run, so only the two sides compare.
- **The solver plays about as little as before:** 3.35 decisions a game, of which 1.23 reached depth 2 and were played (1.34 in M9);
  the other 2.12 went to IS-MCTS. This θ doesn't get more solves to depth 2 within 10,000 nodes.
- **It still runs out of cards more:** it loses 178 games that way and wins 118 (784 and 522 in M9).
- **What it says about e:** both sides use the same θ, so this doesn't measure how much e matters to the solver, only that learning it
  doesn't help the solver more than IS-MCTS.

**Against the done-when:** met by the sign-off (57.6%, on unused seeds).

**Known limits:**

- **Four decks only,** the same four that θ was fitted on, though on unused seeds. How far it holds for a deck it wasn't fitted on is
  only known from the leave-one-deck-out losses, not from play.
- **θ is fitted once, on hand-θ games.** Games played by IS-MCTS with the final θ weren't used to refit it, so what a second round
  would add isn't known.
- **Only IS-MCTS and the endgame agent were played with the final θ,** and the endgame agent only against IS-MCTS with the same θ.
  Flat MC was played with `fitted-nonneg` only (52.4%), and Greedy lost with it (42.9%), for reasons that aren't known.
- **C was re-checked with `fitted-nonneg`** (0.4 against 0.7), not with the final θ, and no other value was tried.
- **Which of the two new features does it isn't known from play,** since both were always played together; their losses were
  −0.0083 for `evolved` and −0.0039 for `deck_out` (10.6).
- **One card was wrong:** Greninja ex (30C 21) in mega-greninja was played as a Basic, though it's a Stage 2 (see M3b), in every run and all
  the training games. After the fix the final θ scores 57.8% (56.6% to 59.0%) against hand θ over 6,400 games, so the
  result stands; θ wasn't refitted.
- **Not perfectly calibrated:** the player to move does better than e says, by 2.1 points on average, and before any prize is taken the loss
  (0.6415, adjusted) is not far from a coin flip's with the same terms (0.6595 in the folds).
- **`ready_attackers`, `conditions` and `prizes_at_risk` are fitted at 0** (θ ≥ 0), so they're skipped. In 10.4's free fit
  of the ten features, `conditions` and `prizes_at_risk` came out negative, for reasons that aren't known, so their 0 is the
  limit rather than a fitted value; `ready_attackers` came out about 0.

**The default (2026-11-25):** the final θ, `learned_weights()`, is now IS-MCTS's and the endgame agent's default. Greedy, the
Planner and Flat MC keep the hand-set weights, since they haven't been played with the final θ. The earlier IS-MCTS and endgame
runs above that name no weights files were played with the hand-set ones: `--weights data/weights/hand.txt` repeats them.

- **All 456 tests pass,** and three checks of 320 games repeat earlier or matching runs in everything but the times: IS-MCTS on the
  default against `fitted-nonneg` (`--seed 2000001`) plays 10.6's games; the endgame agent on the default plays the same games as with
  the weights file (`--seed 3100001`); and `fitted-nonneg` against `hand.txt` (`--seed 2000001`) plays 10.5's.
- **The score alone wouldn't have shown it:** 173 to 147 is both `fitted-nonneg` against hand θ and the final θ against
  `fitted-nonneg` on these seeds, by chance. The games differ (19.9 and 18.5 turns).

## M5 onward

The full definitions of M5–M11 (what each builds and its "done when" test) are in the project
proposal. The table at the top lists them in order. Two changes since:

- **M7 starts with an opponent deck model:** a library of archetype lists (`data/archetypes/`), a
  belief over them updated from the cards seen (Bayes' rule, with a small chance for cards no list
  explains), and dealing the opponent's unseen cards from a list drawn from that belief. Lists can
  only use cards the engine has effects for, so M3b widens what they can hold.
- **M11's opponent inference** becomes the learned, stronger version of that model.

## M11+: the stretch and long-term goals

Organized 2026-11-29, after M3b, and reorganized 2026-12-01 around the deck lab. This replaces the earlier back-burner list, which
recorded the client, analysis mode, speed and more decks from 2026-11-19 on. Nothing here is designed yet: each goal gets its
design, and its rules written before any run, when it starts, as every milestone has.

### The product: a deck lab

TCG Live has a test mode: you play your deck against a weak bot. pokebot's aim is to grow that into a full lab for testing a deck
against agents far stronger than that bot, which M5–M10 have built. You bring your own list, then:
- **play it yourself** against an agent, with a chess-engine-style assistant if you want one;
- **have the agents play it** against a gauntlet of current decks, hundreds of seeded games, and read the matchup report;
- **compare two versions** of your list on the same games, to see whether a change is real or noise;
- **learn from the games:** insights from the replays, a review of each game, and later, suggested changes.

Every other goal serves this. It has its own name and look; it isn't a copy of TCG Live's feature.

**What's already there:** a pasted list in the standard export format (`4 Dreepy TWM 128`) already parses; the agents never see
the opponent's list; the arena already plays deck against deck in both seats with Wilson intervals; and an 8-deck IS-MCTS game
takes about 0.9 s on one thread, so 500 games against a deck take about 30 s on 16 threads.

**A caveat the lab states openly:** when the agents play your deck, the result measures how well the agent plays it, not how well
you would. A deck that needs intricate lines can test worse than it is. Playing it yourself (D4), with the assistant (D5), covers
that.

### Decisions so far

- **pokebot is a passion project.** It started from CPSC 433's ideas, but goals are no longer chosen by how they fit the course.
- **A fully local program.** If it's ever released, people download an installer and install it like any other program. The client
  runs the agents itself, with nothing hosted and no multiplayer.
- **The client is one C++ program with an embedded web UI.** A `webview` window (WebView2 on Windows) shows a UI built with React,
  TypeScript, Vite and Tailwind, with Observable Plot and D3 for charts. The engine and agents run on background threads in the
  same process, and the two talk through a JSON protocol that doesn't depend on how messages travel. In development the window
  loads Vite's dev server, for hot reload.
- **No real card art.** Cards are drawn from their data.
- **The rules text the client shows is our own,** written from the effects files, so it describes exactly what the engine does.
  Real card names are for internal use only while we build. Where card text comes from is one swappable layer, so the decision on
  names for a release can wait.

### A: Foundation

| | Goal | Done when |
|---|---|---|
| A1 | Run the 8-deck reference again (it was measured before 3b.8's Knock Out fixes) | The result is recorded as the baseline. ✅ 2026-12-01 |
| A2 | Refit θ on all 8 decks (M10's was fitted on four) | The new θ beats M10's in the arena. ✅ 2026-12-06 |
| A3 | Speed: explain why new-deck games cost about 3× the old decks' | The cause is found and fixed. ✅ 2026-12-05 |
| A4 | Make the engine ready to install | Data is found next to the program, user files go in `%LOCALAPPDATA%\pokebot`, release builds link statically |

**A1's rules (before the runs):** the old reference must repeat exactly, or it's a bug. The 8-deck run becomes the baseline
whatever it gives: the same as before means the new Knock Out check never fired on these seeds, and a difference is put down to
3b.8's fixes, since the old reference shows nothing else moved for the old decks.

**A1's result (2026-12-01):**
- **The old reference repeats exactly:** 158–162, 18.4 turns and 140.8 actions a game, endings 266/37/17 (78.8 s).
- **The 8-deck reference, the new baseline** (`--agents ismcts,ismcts --games 10 --no-check --threads 16 --seed 2000001`):
  **328–312** (51.2%, 47.4% to 55.1%), 18.4 turns and 166.1 actions a game, ended by Prize cards **513**, no Pokémon left **105**,
  deck-out 22, no draws and none at the action limit; ismcts-A 51.9% going first and 50.6% going second. Playout actions a game
  19,008.36 (ismcts-A) and 19,277.16 (ismcts-B).
- **It differs from the run before the fixes,** though the score, turns and actions match: two games ended by no Pokémon left
  rather than by Prize cards (515/103 before), and ismcts-B's playout actions fell from 19,304. That's the kind of change a
  newly found Knock Out makes. Which games changed isn't known, since the earlier run's per-pairing table wasn't kept; this
  run's is saved below for later steps to compare against.
- **Cost, for A3:** 1,280.9 s for 640 games (2.0 s a game) against 566.7 s before the fixes, while the old reference took less
  time than its last recorded run (78.8 s against 102.8 s). Searching took 15.2 and 16.3 s a game per agent, against 1.9 s on the
  old decks, with the same playout actions as before. One timed run can vary up to 3×, so this is only a lead: A3 first measures
  this build against the one that gave 566.7 s, back to back on the 8 decks.

<details><summary>The 8-deck baseline by pairing (ismcts-A's deck against ismcts-B's, 10 games each, ismcts-A's score)</summary>

| A \ B | alakazam | basic-box | dragapult | festival-lead | mega-greninja | mega-lucario | mega-venusaur | ns-zoroark |
|---|---|---|---|---|---|---|---|---|
| alakazam | 70% | 10% | 30% | 80% | 60% | 50% | 30% | 70% |
| basic-box | 100% | 50% | 60% | 90% | 50% | 60% | 60% | 50% |
| dragapult | 70% | 30% | 30% | 70% | 30% | 40% | 40% | 40% |
| festival-lead | 30% | 40% | 30% | 50% | 20% | 30% | 10% | 70% |
| mega-greninja | 60% | 50% | 50% | 90% | 60% | 50% | 60% | 70% |
| mega-lucario | 50% | 60% | 30% | 80% | 70% | 60% | 50% | 80% |
| mega-venusaur | 70% | 70% | 50% | 80% | 60% | 40% | 30% | 80% |
| ns-zoroark | 60% | 30% | 40% | 50% | 40% | 20% | 20% | 20% |

</details>

**A3's rules (2026-12-03, before any run):**
- **First, is A1's slowdown real?** `137bceb` (the build that gave 566.7 s) and today's build, each built for release, run
  `.vscode/speed_compare.ps1` from this repo's folder, so both read the same data: all eight decks, IS-MCTS with `--games 4`
  (256 games) and the engine with 60,000 biased games, two rounds, alternating. The only code between them is 3b.8's Knock Out
  checks and the `has_modifier` gates, so the games differ slightly and the script's "different games" warning is expected.
  - **At most 1.10× of `137bceb`:** A1's 1,280.9 s was the machine, not the code, and A3 goes on to the 3× question below.
  - **Over 1.10×:** 3b.8's commits are bisected (`020dff7`, `4bcafb4`, `50be073`) to the one that costs it, and that's fixed first.
- **Its result (2026-12-05):** today's build is the faster one. Engine 121.6 s against 136.0 s (**0.89×**), IS-MCTS 2,027.5 s
  against 2,587.9 s (**0.78×**), faster in all four IS-MCTS rounds; the games differ slightly, as expected. So 3b.8 cost nothing,
  its gates saved time on the new decks too, and A1's 1,280.9 s was the machine. The machine's state moved a lot that day:
  both builds took 917 to 1,342 s for 256 IS-MCTS games, about 4 to 5 times `137bceb`'s 0.89 s a game on 2026-11-29, and the
  same engine run took 51.7 s and 84.3 s minutes apart. Only back-to-back ratios mean anything until that's understood (power
  plan, heat under a long 16-thread load).
- **Then the 3× question:** why a new-deck game costs about 3× an old-deck one, and a playout action about 220 µs against 73 µs.
  gprof profiles of `--agent ismcts --games 16` (gprof sees only the main thread) on the old decks and on all eight, from the same
  build, are compared function by function. Nothing is changed before the profiles say where the time goes; the target is set
  from them.
- **The profiles (2026-12-05,** a `-pg` build without link-time optimization, 16 games each, `--seed 2000001`): the old decks
  took 42.8 s, all eight 175.2 s. On all eight, **53% of the time (57.7 s) was in `visit_modifiers` called from
  `abilities_locked`**, against nothing on the old decks. Two cards lock Abilities, Team Rocket's Watchtower (mega-lucario) and
  Flutter Mane (alakazam). When either is among a game's cards, even only in a deck or a dealt list, every `each_modifier`
  walked each Pokémon in play and, for each, walked every passive in play again to see whether a lock applied: about a dozen
  walks for every `max_hp`, `weakness` or `attack_damage`, hundreds of millions of times. `attack_damage` (5.45 s against
  2.23 s), `weakness` (4.99 s against 1.83 s) and `applies` (2.31 s against 0.11 s) are also up.
- **Fix 1, the Ability locks:** each walk collects the `no_abilities` passives in play once, then checks each Pokémon against
  only those (none, usually). It asks `applies` the same question about the same passives in the same order, so nothing played
  can change.
- **Its result (2026-12-05):** ctest passes, and both references repeat exactly (158–162, 18.4 turns, 140.8 actions, 266/37/17;
  328–312, 18.4 turns, 166.1 actions, 513/105/22, playout actions 19,008.36 and 19,277.16). Back to back against the build
  before it (all eight decks, two rounds, no "different games" warning): engine 44.7 s against 67.6 s (**0.66×**), IS-MCTS
  199.8 s against 357.9 s (**0.56×**), faster in every round. The 8-deck baseline took 246.6 s (2.6 games/s) against A1's
  1,280.9 s. The old reference took 180.0 s against A1's 78.8 s, though it has no lock card and plays the same games; its
  progress lines show a stall (16 games took 27 s mid-run, 2 to 5 s elsewhere), so that's the machine again.
- **The second profile (2026-12-05,** the same 16 games on all eight decks): 83.0 s against 175.2 s, and the old decks' 42.8 s.
  Leaving out gprof's own overhead (`_mcount_private`, `__fentry__`), the functions took 35.9 s against 89.5 s before Fix 1 and
  17.9 s on the old decks. About 19.6 s of the 35.9 is still walking the passives in play: collecting the locks (5.1 s, now done
  before every walk), then `weakness` (3.8 s), the damage passives (3.5 s), `max_hp` (3.5 s) and `applies` (1.7 s). The old
  decks spend almost nothing there, and the rest (16.3 s) is about what they spend in total. So the walks are the whole gap.
  Nearly all of them come from the evaluation: `turns_to_knockout` asks `attack_damage` about every attack against the other
  side's front Pokémon (203 million times, about 15 for each of 14 million evaluations), and each answer walks the passives
  about four times over a position that doesn't change.
- **The target:** the 8-deck profile's functions within 1.2× of the old decks' (about 21.5 s), with play unchanged.
- **Fix 2, the passives once per evaluation:** `rules::passives_in_play` collects the passives in play once, Ability locks
  already applied, and `max_hp`, `remaining_hp`, `weakness` and `attack_damage` take that list as an option. The evaluation builds
  it once for each position and passes it down. The list keeps the walk's order and its 64 places fall back to the walk when
  full, so every answer is the same.
- **Its result (2026-12-05):** both references repeat exactly. Back to back against Fix 1 (no "different games" warning):
  IS-MCTS 155.1 s against 209.1 s (**0.74×**), faster in both rounds; the engine 45.8 s against 44.3 s (1.03×, noise: the
  biased agent doesn't evaluate). The 8-deck baseline took 177.1 s (3.6 games/s), the old reference 61.6 s (5.2 games/s, against
  78.8 s at A1). **The third profile:** 57.7 s; its functions took 21.9 s, **1.22×** the old decks' 17.9 s, so just over the
  target. About 6.8 s of it is still walking: the lock collection (2.1 s) and `max_hp` (1.9 s) lead, and most of those
  `max_hp` walks are the Knock Out check, which asks `is_knocked_out` of every Pokémon in play after every action (98 million
  times in 16 games).
- **Fix 3, the Knock Out check:** `handle_knockouts` first asks, with one `passives_in_play` list, whether anything is Knocked Out
  at all, and only then runs its loop as before. The answers are the same, so nothing played can change.
- **Its result (2026-12-05):** both references repeat exactly (60.3 s and 164.8 s). Back to back against Fix 2 (no "different
  games" warning): IS-MCTS 142.5 s against 205.7 s (**0.69×**), faster in both rounds. The engine gave 1.01×, but each build
  took about 22 s in one round and 65 s in the other, so that measures the machine, not the code. **The fourth profile:** 55.6 s;
  its functions took **20.3 s, 1.13× the old decks' 17.9 s**, inside the target. About 4.3 s is still walking the passives
  (collecting the locks 1.2 s, building the lists 0.7 s, `applies` 0.6 s, the damage passives 0.6 s, the rest under 0.4 s
  each), no longer the largest cost.
- **A3 is done (2026-12-05):** the 3× was the passive walks, 53% of all the time at first, mostly a re-walk for Ability locks
  that only mega-lucario's and alakazam's cards set off. Three fixes, each keeping every game the same, brought the 8-deck
  profile from 175.2 s to 55.6 s and the 8-deck reference from 1,280.9 s at A1 to 164.8 s, though the machine was slow that
  day. ctest passed after each fix.
- **Every fix keeps play the same:** the old reference repeats exactly (158–162, 18.4 turns, 140.8 actions, 266/37/17), and so
  does the 8-deck baseline (328–312, 18.4 turns, 166.1 actions, 513/105/22, playout actions 19,008.36 and 19,277.16). A fix that
  changes a game is a bug until it's explained.
- **Done when:** the gap is explained by the profiles, and the fixes the target asks for are in, each measured back to back.

Speed is measured as 3b.4's fix was: two builds playing the same games back to back, since single timed runs on one machine vary
by up to 3 times. M3b's check (the old decks at most 10% slower than at M10) still applies. Matchup reports run on the user's
machine, so speed is a lab feature, not only a research one.

**A2's rules (2026-12-05, before any run):**
- **The data:** IS-MCTS against itself on today's defaults (M10's final θ on both sides), all eight decks, seeds 4,000,001 to
  4,000,250 in five parts of 50 seeds (`--games 100`, 6,400 games a part, 32,000 in all, 500 a pairing), used by no other step.
  M10 fitted on hand-θ games; these are the agent the lab will use, and they answer M10's open question of what a fit on its
  own games adds. Each part is checked with `--check-games`. The files go in `replays/a2/`, which git ignores: keep a copy.
- **Fitting and choosing, on parts 1 to 4 only,** as in M10: ten folds by seed, chosen by adjusted loss. All 12 features are
  fitted, free (`fitted`) and with θ ≥ 0 (`fitted-nonneg`); the non-negative one unless the free one is better by more than
  twice its error, and then `upper_bound` is extended before it's played. The left-out decks are reported: how θ does on a deck
  it wasn't fitted on is what a user's own deck will get.
- **Prediction on part 5,** looked at once: `--score-weights` with M10's θ and the chosen fit. It's reported; it doesn't decide.
- **The arena decides:** the chosen θ (A) against M10's (B), IS-MCTS's defaults otherwise, all eight decks, `--games 100`
  (6,400 games), seeds from 4,100,001, no invariant checks. The new θ is kept only if its whole 95% interval is above 50%. Each
  deck and both sides' search times are reported, and, if the new θ takes over 10% longer, what that costs at 5.5 points a
  doubling.
- **If it's kept:** it becomes `learned_weights()`, saved as `data/weights/a2/`, with M10's kept in `data/weights/m10/`. The
  default then plays differently, so both references are run again and become the new ones; a run with
  `--weights data/weights/m10/fitted-evolved-deck_out.txt` must still repeat the old ones exactly. C stays at 0.7, a known limit.
  Greedy, the Planner and Flat MC keep the hand-set weights.
- **If it isn't,** M10's θ stays, and the fit and the left-out decks are recorded for E1 and E2.
- **The data (2026-12-05 to 06):** five parts of 6,400 games, each about 28 to 33 minutes, all played back to their saved
  results, 3,200 different deals a part and none without positions. 1,119,694 positions in all (897,572 in parts 1 to 4),
  about 35 a game against M10's 39: games on the eight decks are a little shorter. The player who went first scored 53.4%, 51.1%,
  53.2%, 53.2% and 52.0% by part (52.6% in all, against M10's 51.7%).
- **The fit (2026-12-06,** parts 1 to 4: 25,600 games, 200 seeds, 897,572 positions, 178 s on 16 threads; 95% by seed). Adjusted
  loss against the hand θ scaled with terms (0.5271): `fitted` 0.5141 (−0.0131 ± 0.0013), `fitted-nonneg` 0.5145 (−0.0127 ±
  0.0012). The free fit is better by 0.0004, well inside either error, so **`fitted-nonneg` is chosen**
  (`data/weights/a2/fitted-nonneg.txt`). As in M10, the free fit puts `conditions` (−0.28) and `prizes_at_risk` (−0.12) below 0.
- **Against M10's θ,** in weights: prizes 1.08 (1.10), active HP 0.26 (0.28), turns to Knock Out 0.23 (0.16), ready attackers
  0.15 (0), Energy 0.62 (1.06), Bench 0.24 (0.12), hand 0.29 (0.27), deck 0.39 (0.60), evolved 0.43 (0.81), deck-out 0.99
  (1.10); conditions and Prizes at risk 0 in both. Energy and evolving count for much less on the eight decks, and
  `ready_attackers` is played again, so e costs a little more to work out. Which θ is better isn't known from these numbers:
  M10's θ wasn't among the models, so part 5 and the arena decide.
- **Decks it wasn't fitted on:** fitted without a deck and scored on its games, `fitted-nonneg` gains −0.0060 (mega-lucario) to
  −0.0136 (ns-zoroark) on the reference, each outside its error and close to the −0.0127 of the folds. So θ carries to a deck
  it hasn't seen, the case of a user's own deck, though less for mega-lucario and mega-greninja (−0.0092).
- **Calibration** is like M10's: e is too sure in the middle (predicted 50% to 80%, 1.2 to 1.5 points fewer wins) and gives
  too little to the player behind late (1.4 points more at 1 smaller prize, 1.7 fewer at 6). B3's calibration is for that.
- **Part 5 (2026-12-06,** looked at once; 6,400 games, 222,122 positions): against M10's θ as played, the new θ's adjusted loss
  is 0.5141 against 0.5192 (**−0.0051 ± 0.0021**), raw 0.5602 against 0.5719 (−0.0116 ± 0.0025), lower at every prize count and
  on every deck's games (outside its error only on alakazam's, −0.0111). As played, M10's θ was far too sure of losing (7.5 and
  8.3 points more wins than predicted at 10% to 30%); the new θ less so (2.3 and 5.0).
- **The arena (2026-12-06,** seeds 4,100,001 on, 6,400 games, 1,910 s): **the new θ scores 55.2% (54.0% to 56.4%): 3,531 won,
  2,869 lost.** 57.8% when it went first, 52.6% when M10's θ did. Its whole interval is above 50%, so **it's kept**. On each
  deck, its score with the deck less M10's θ's with it (about ±4.9 points): basic-box +14.2, alakazam +13.4, festival-lead
  +11.2, ns-zoroark +10.9, mega-lucario +10.4, mega-greninja +10.1, dragapult +7.6, mega-venusaur +4.9. It wins more by
  Knocking Out the last Pokémon (411 won, 240 lost that way) and decks out less (100 won, 132 lost).
- **Its cost:** 2.64 s of search a game against 2.08 (**27% more**), mostly in playouts (1.49 s against 1.06): 10% more playout
  actions, and each costs more with `ready_attackers` back in e. At 5.5 points a doubling that's worth about 1.9 points, so at
  equal time the new θ would still be about 3 points ahead. Games are a little longer, 18.7 turns and 184.3 actions against the
  baseline's 18.4 and 166.1.
- **The default (2026-12-06):** `learned_weights()` is now A2's θ, and the weights test checks it against
  `data/weights/a2/fitted-nonneg.txt`. The endgame agent uses it too, and hasn't been played with it yet: a known limit, as is C
  (still 0.7). ctest passes, and with `--weights data/weights/m10/fitted-evolved-deck_out.txt` both old references repeat
  exactly (158–162, 18.4 turns, 140.8 actions, 266/37/17; 328–312, 18.4 turns, 166.1 actions, 513/105/22, playout actions
  19,008.36 and 19,277.16).
- **The references from here on** (2026-12-06, A2's θ, `--no-check --threads 16 --seed 2000001`; later steps must repeat them
  exactly unless they mean to change play):
  - **Old decks** (`--agents ismcts,ismcts --games 20 --decks basic-box,dragapult,mega-greninja,ns-zoroark`): **150–170**
    (46.9%), 18.6 turns, 145.7 actions, endings 283/23/14, playout actions 22,362.33 and 22,583.99; 84.0 s.
  - **All eight decks** (`--agents ismcts,ismcts --games 10`): **303–337** (47.3%), 18.6 turns, 184.9 actions, endings
    524/87/29, playout actions 20,697.90 and 20,992.41; 204.6 s (3.1 games/s, against 4.0 with M10's θ in the run before,
    the extra search time the arena measured).
- **A2 is done (2026-12-06):** A2's θ beats M10's by 55.2% (54.0% to 56.4%) over 6,400 games, and predicts better on held-out
  games (−0.0051 ± 0.0021). Open: the endgame agent with it, C, Greedy and Flat MC with it, and a further round fitted on its
  own games.

**A4's rules (2026-12-06, before any change):**
- **Finding data:** one function, `data_dir()`, used by the client and the sim for cards, decks and archetypes. It takes the
  first of: `POKEBOT_DATA` if set; `data` in the working folder; `data` next to the program, then in each folder above it. A
  folder counts only if it has `cards/effects`, and finding none is an error naming where it looked. The working folder comes
  first so that every command run from the repo reads exactly what it reads today, and `speed_compare` keeps every build on
  one folder's data. Next to the program is where an installed one keeps its data, and the folders above are how a build finds
  the repo's from anywhere.
- **User files:** `user_dir()` is `POKEBOT_USER_DIR` if set; on Windows `%LOCALAPPDATA%\pokebot`; elsewhere
  `$XDG_DATA_HOME/pokebot` or `~/.local/share/pokebot`. It's made only when something is written there. The first user files
  are the player's own decks: the client finds a deck by name in `user_dir()/decks` as well as in data's `decks`, and a name in
  both is an error. The sim keeps data's decks only, so no run depends on a user's files. Paths given on a command line stay as
  given, and the sim and the import tool, which are tools for working in the repo, write where they do today.
- **Static linking:** MinGW builds already link with `-static`. The release programs import only `KERNEL32.dll` and the
  Universal C Runtime, which every Windows 10 and later has, so they run without MinGW installed. The MSVC preset gets the
  static runtime as well.
- **Checks:** tests of the search order and of `user_dir()` with made-up folders, and that a test build finds the repo's data;
  all tests pass; both references repeat exactly from the repo; and the release sim, run from another folder, plays the
  old-deck reference identically.

### B: The engine as a service

| | Goal | Depends on |
|---|---|---|
| B1 | JSON protocol: observations, legal actions, events, analysis, and a card view (name, facts, our text) | — |
| B2 | Anytime search with time budgets, streaming ranked candidates (IS-MCTS, the endgame solver) ✅ 2026-12-07 | — |
| B3 | A calibrated win probability, so a shown win chance is honest ✅ 2026-12-07 | A2 |
| B4 | A results store: matchup runs, replays, ratings ✅ 2026-12-08 | — |

The arena keeps iteration budgets, so its results repeat; time budgets are for live play. The best agents should move in a few
seconds, on machines slower than the development one.

B2–B4's rules and results were in this section until the roadmap edit of 2026-12-08 (`ab151ec`) took them out; the full
record is in `git show ab151ec^:docs/roadmap.md`. In short:
- **B2 (2026-12-07):** IS-MCTS and the endgame solver take `seconds` beside their iteration cap (never stopping before every
  root plan is tried once), a progress callback at most every 0.25 s and a stop flag; the sim has `--seconds`; `analyze`
  streams `analysis` messages and the session has a thread-safe `stop()`. Measured: the reference agent (42 iterations)
  takes about 0.04 s a search on one thread; at 0.5 s a search (about 344 iterations) it scores 67.2% (61.9% to 72.1%)
  against itself at 42, and no 0.5 s search took over 1 s. So `analyze` and the session's `ismcts` agents search 0.5 s by
  default, and the arena stays on 42 iterations so its results repeat.
- **B3 (2026-12-07):** a plan's shown chance of winning is `(1 + mean) / 2`: a fitted map (`σ(2(a·atanh(mean) + b))`) was no
  better than a = 1, b = 0 at 42 or 344 iterations, and on held-out games the raw map was within about a point (log loss
  0.4941, calibration error 1.0%). Every analysis plan has `win_chance`. The map is checked at 42 and 344 iterations; a far
  longer budget may need it measured again.
- **B4 (2026-12-07 to 08):** a results store of plain files (`runs/<id>/run.json` and `games.jsonl`), each game counted once,
  runs refused if repeated and marked stale on new card data, checked by playing them back; Bradley–Terry ratings on the
  Elo scale; the sim's `--store`, `--runs`, `--check-store` and `--ratings`. The first ladder (on the eight decks), against
  the reference at 0: IS-MCTS at 344 iterations +72 ± 27, at 8 −106 ± 28, flatmc −108 ± 28, planner −273 ± 36, greedy
  −490 ± 58, random −673 ± 95.

### C: Card content and the gauntlet

| | Goal | Depends on |
|---|---|---|
| C1 | Card text generator: rules text written from the effects files, checked locally against the real text. *Built as C3.3, for C3's review (2026-12-10)* | — |
| C2 | More coverage: the translator's top sentence shapes, then an LLM drafting pipeline (draft, compile, cross-check with the translator, a person's review), with a report of the primitives drafts keep needing. *Taken into C3 (2026-12-10): the drafting is C3's batches, done by Claude in sessions, and the report is C3's engine list. The translator's sentence shapes move to C7, where they complete new sets' cards on their own* | C1 helps check |
| C3 | Effects for every Standard card (62.3% at M3b) | C2 |
| C4 | A meta gauntlet: the archetypes people play now, each with variants, kept current; a decklist becomes playable cheaply | C2 |
| C5 | The card-text layer: our text by default, official text only when imported locally | C1 |
| C6 | The known approximations (M3b's sections): each fixed when a card needs it | ongoing |
| C7 | Set updates: find new sets on TCGdex, import them, report and draft the new cards, and report rotation. *Steps 1–3 and 5 ✅ 2026-12-16; step 4 is C3's drafting* | C2 for drafting |

Coverage is the lab's critical path: a deck with unsupported cards can't be tested. Gauntlet lists are entered by hand from public
results; any automated fetching waits until the source's terms are checked.

**C7 in more detail.** `data/cards/sets.json` is kept by hand today, and legality comes from TCGdex's `legal` field.
1. Ask TCGdex for its sets, compare them with `sets.json`, and propose the new entries to confirm.
2. Import them with `--refresh`, and run the translator.
3. Report, for the new cards, how many the translator completes, completes in part or misses, with the sentence shapes it couldn't
   read.
4. Send the missing cards through C2's drafting pipeline; C1 gives each finished card its text.
5. Report the cards that left Standard, and flag any deck, archetype or gauntlet list that still uses them.

Steps 1–3 and 5 need only the existing importer, so they can come before C2. New sets bring new mechanics, and a card that needs a
new primitive shows up in C2's report. An installed copy gets new effects files with a new installer version.

**C7's rules (2026-12-16, before any code), for steps 1–3 and 5.** Step 4 is C3's drafting, done in C3's batches, so it
isn't built here. As today, the user runs every command that reaches TCGdex; nothing is downloaded by Claude.
- **What the importer knows today:** a set code becomes a TCGdex set id through the series it reads (`sv`, `me`, cached in
  `data/cards/raw/series/` and `set-codes.json`). A printing is in the pool only while TCGdex marks it Standard-legal, or
  its set is in `corrections.json`'s `standard_sets`. Generated cards carry no legality of their own: the catalog and
  `write_pool` read it from the cached sets each time, so a deck's legality follows the cache.
- **Step 1, `pokebot-import --sets`:** downloads the series again (never their cached copies), and TCGdex's list of
  series. It prints:
  - every set of the known series that isn't in `sets.json`, with its id, its official code, its name, its release date,
    its card count and how many of them TCGdex marks Standard-legal, as the lines to add to `sets.json`, in release order;
  - a set with no official code, so the user gives it one (as `30C` was given);
  - any series newer than `me`, since its sets aren't searched until it's added to the series list;
  - every `standard_sets` entry whose cards TCGdex now marks legal itself, as a correction that can go.
  It changes no file: the user confirms the new entries, and they're added to `sets.json` by hand, as today. A new set
  TCGdex doesn't mark legal yet waits, or goes into `standard_sets` once it's legal by its official date, as Delta Reign
  did.
- **Step 2, the import:** `pokebot-import --standard` downloads a new set on its own, since it isn't cached. `--refresh`
  is needed once per update for the sets already there, so that legality and cards TCGdex added later are current. It
  writes the new printings to `generated/`, links reprints to the effects file they share, and writes an effects file for
  each new distinct card the translator completes (C3: effects are committed, one file per distinct card). Those files
  are checked like a C3 batch: they load, the stress run passes, and the user reviews a sample against C1's text.
- **Step 3, `--standard --new CODE,...`:** for the distinct cards whose first printing is in the named sets, it counts
  those with an effects file (reprints of known cards are counted apart), those the translator completes, completes in
  part and misses, and names the cards of each. It then lists the sentence shapes the translator couldn't read, most
  common first, with how many cards each would finish. The shapes are card text, so they go to the terminal only. The
  partial and missing cards go to C3's worklist, newest set first, and the engine list gets any that need an engine
  change.
- **Step 5, `--rotation`:** compares `generated/` with the refreshed sets. A card has left Standard when no printing of
  it is legal any more; a printing that left with a legal reprint hasn't. It lists those cards, then each deck in
  `data/decks/`, each archetype list and variant in `data/archetypes/`, and each list in any directory given after it,
  that uses one, with the cards and counts. The app's saved decks aren't scanned: the Deck screen already marks those
  cards not legal once the cache is refreshed. Rotated cards keep their `generated/` and effects files, since replays and
  the results store name them; nothing is deleted.
- **Tests:** with saved TCGdex answers and no network:
  - finding new sets, codeless sets, new series and corrections that can go;
  - the new-card counts;
  - rotation, with a reprint that keeps a card legal and a deck that's flagged.
  The functions that compare are pure, so they're tested apart from the client.
- **Done when:** the user has run `--sets` and `--rotation` on today's TCGdex, and each report has been read and acted on
  (new entries in `sets.json`, corrections dropped, decks fixed); and the new sets' cards are imported and reported by
  `--new`.
- **Built (2026-12-16), not yet checked:** [`set_updates`](tools/import/set_updates.md) holds the pure functions, and
  [`pokebot-import`](tools/import/main.md) has `--sets`, `--standard --new CODE,...` and `--rotation [DIRECTORY...]`.
  The TCGdex client gained `all_series`, `series`, `set_detail` and `set_cards_by_id`, and accepts a list as an answer
  (`/series` is one). `sentence_shape` moved from the command into `set_updates`. A set is new when TCGdex's series
  has it, `sets.json` doesn't, and it's no older than the newest set there, and its cards are counted. A card is new when every printing of it is in the named sets. Tests:
  `test_set_updates.cpp` (5) and one more in `test_tcgdex.cpp`, 749 in all.
- **First run (2026-12-16), all tests passing:** `--rotation` found nothing that has left Standard (3,398 printings, 8
  legal through a reprint, none of 111 decklists flagged). `--sets` found no new set, but showed two faults, both fixed:
  - TCGdex marks every set `legal.standard: false`, the 21 legal ones included, so a new set would never have been
    counted. The set's flag isn't read any more; the cards' flags are.
  - The filter used the oldest set in `sets.json`, the 2023 promos, so the rotated G sets, `mfb` and `30th-c` were
    listed as "not marked legal". It now uses the newest (DLR, 2026-11-06).

  It also found that TCGdex now marks 140 of DLR's 141 cards legal; the one it doesn't is Growing Grass Energy
  (DLR-133). So `standard_sets` can lose `me06` only once that card has its own correction setting `legal`, and the
  report now names such cards.
- **The tests after the fix:** 748 of 749 passed. B2's session test failed checking that the default 0.5 s analysis runs
  more than 42 iterations: under the full debug run's load (620 s) it ran 40. That's how fast the machine was, not the
  budget, which `seconds >= 0.5` already checks, so the test now asks only for at least one iteration.
- **Checked (2026-12-16):** all 749 tests pass. `--sets` on today's TCGdex finds no new set, no new series and nothing
  outside `sets.json` worth listing; only `me06` in `standard_sets`, with Growing Grass Energy (DLR-133) still
  unmarked. `--rotation` finds nothing that has left Standard. `--new` waits for the next set. Left open: whether `me06`
  gives way to a card correction on DLR-133, or stays until TCGdex marks that card too.

**C3's rules (2026-12-10, before any code).** The first real deck built in the app (2026-12-09) needed an import, a
correction for a set TCGdex doesn't mark legal yet, two effects files from text the user typed, and an engine change, before
53 of its 60 cards were ready. The goal is that a deck of Standard cards is ready as soon as it's pasted: every Standard card
has its effects in a committed file, and every Standard card is already imported. C3 comes before D4, takes in C2's
drafting, and builds C1 for its review.
- **The pool:** every distinct card in the catalog (2,201 with Delta Reign, by the Deck screen's count on 2026-12-10), each
  printing of it included. "Done" means [`readiness_gaps`](src/cards/db/card_db.md#readiness_gapsconst-carddef) finds
  nothing for any of them, except the cards named on two lists: those waiting for their text, and those waiting for an
  engine change.
- **Effects live in `data/cards/effects/`,** committed, one file for each distinct card, on its first printing; the other
  printings use it through `same_as`, as reprints do today. Effects files hold no card text, so nothing from The Pokémon
  Company enters git. The translator stays, for new sets (C7) and as a check, but a card in the pool no longer depends on it
  at import time.
- **Everything is imported:** `pokebot-import` writes every printing in the pool to `generated/` from the cached sets, not
  only the decks' cards, so a fresh clone gets the whole pool with one command, an effects file never lacks its card, and
  the app's Import is only needed for printings outside the Standard sets (older printings of reprints).
- **Drafting:** Claude writes the effects of the cards still missing, in batches of 30 to 50 grouped by what they do, from
  a worklist of the cards' text kept out of git. Each batch is checked by loading it (the compiler rejects anything
  malformed), by the translator where it reads part of a card, and by the stress run below; the user reviews a sample of
  each batch against a review sheet, also kept out of git, showing each card's text beside the text [C1](#c-card-content-and-the-gauntlet)
  writes from its effects. C1 also flags each card whose written text differs from the real text in a way that changes
  what it does (a number, a target, a condition), before the user looks. A batch the user finds wrong in is fixed and its
  whole batch looked at again.
- **Cards that need the engine:** a card whose text the effect language can't say goes on the engine list with what it
  needs, and is built in an engine slice of its own, rules first, as Legendary Pyroduct's two halves were. Cards that need
  the same thing are done together.
- **Cards without text:** TCGdex has no text for some cards (Delta Reign's Trainers). They go on the text list; the user
  gives their text in chat, or a source is chosen once its terms are checked. Their text is used for drafting and never
  committed.
- **Order:** cards in the user's decks and the archetype library first, then the rest by set, newest first, since new
  sets are what players build with.
- **Approximations:** where an effect can only be close (as with Crispin's two Energy not checked to differ), the
  effects file says so in a `"note"` field, and the review sheet shows it. The known ones stay in M3b's sections.
- **Checks:** every test passes, and the references repeat exactly after each slice, since the decks' cards keep the same
  effects (a translated card's committed file is its translation); a stress run plays random legal decks drawn from the
  pool's complete cards, with every invariant checked, after each batch; each batch reports the count done, the lists
  and how long `CardDB::load` takes for the whole pool.
- **Slices:**
  - **C3.1 The whole pool imported:** `pokebot-import` writes every printing in the pool, reprints linked and
    translations stored; the coverage report counts the pool. Measured: the load time and the app's start.
  - **C3.2 The translations committed:** each card complete by translation gets an effects file with its translation, so
    the count of complete cards doesn't change, but it no longer depends on the translator.
  - **C3.3 C1, the card text generator:** rules text written from any effects file, for every op, condition, filter and
    passive the effect language has, checked against the real text of the cards complete today (hand-written and
    translated), with a measure of how often it matches. Its own rules come first, and it may take several slices.
  - **C3.4 The worklist, the review sheet and the stress run:** the cards missing, with their text and what the
    translator read; the sheet for a batch, built on C1; random legal decks from the pool for `pokebot-sim`.
  - **C3.5 onward, the batches,** with engine slices between them as the engine list needs, until the pool is done.
- **C3.1 (2026-12-10):** [`write_pool`](tools/import/standard.md#the-pool), run by `pokebot-import --standard` after its
  report: every Standard printing not already in `generated/` is written, those already there are kept (so the decks'
  cards, written from TCGdex's single cards, don't change), then reprints are linked, translations stored, and every
  card loaded and timed. 1 test. Run on the cached sets: 3,243 printings written, 144 kept, 3 not written (Delta Reign's
  Special Energies, which TCGdex gives no `energyType`), 182 printings linked to a reprint, and all 3,392 cards load in
  0.55 s. All 599 tests pass.
- **C3.2 (2026-12-10):** [`commit_translations`](tools/import/standard.md#committed-translations), run by
  `pokebot-import --standard --commit-translations`: each card complete by translation gets an effects file with
  `"source": "translator"`, exactly its stored translation, so nothing plays differently. The loader skips such a file
  whose card isn't imported; the translator's checks compare only hand-written files; the report still counts committed
  ones as translated. Delta Reign's three Special Energies get `energyType` in `corrections.json`, and a Special Energy
  with no text isn't ready, as a Trainer isn't. 1 test, and checks added to two. Run on the cached sets: the three
  Energies written, 950 translations committed (a second run commits none), 550 printings linked to a reprint, and all
  3,395 cards load in 0.59 s. All 600 tests pass.

**C3.3's rules: C1, the card text generator (2026-12-10, before any code).**
- **What it does:** writes a card's rules text from its effects alone: each attack's text, each Ability's, and a
  Trainer's or Special Energy's card text, in the wording of the current sets ("Search your deck for up to 2 Basic
  {R} Energy cards, reveal them, and put them into your hand. Then, shuffle your deck."), with Energy as `{R}` as
  TCGdex writes it. It reads only the effects (the JSON of an effects file, a translation, or a `CardDef`'s), never
  the card's real text, so what it writes is ours and can be shown or committed.
- **Where:** `src/cards/text/`, in `pokebot_lib`, since C5 will show it in the app. One function gives a card's parts,
  each with its label as `missing_effects` writes it (`TWM-130 Dragapult ex: attack Phantom Dive`) and its text.
- **Everything is written:** every op, count, filter field, condition, passive modifier and its fields, trigger,
  requirement, `provides_when`, `custom` name and lasting effect the language has. A test goes through the compiler's
  own lists of names, so a new op can't be added without its text; until then a part it can't write says so, as
  `[no text for op x]`, and is counted.
- **Checked three ways,** on the real cards, in a test that skips itself without `generated/`, and in a command:
  - **Round trip:** the [translator](tools/import/translate.md) reads the written text back, and what it reads must
    load the same as the effects it was written from (the same check `--check-translations` uses). Every part of the
    950 committed translations must come back the same: they're effects the translator can say, so it must read
    what C1 says for them. For hand-written effects it's reported, since the translator doesn't read every card.
  - **Facts:** each number in the real text (damage, counts, HP, Prize cards) is in the written text, and the other
    way round, and the side (yours or your opponent's) and the place (Active, Bench, hand, deck, discard pile) of
    each sentence agree. A part where they don't is a disagreement, listed with both texts.
  - **Wording:** how many parts match the real text exactly, once case, spacing, punctuation and accents are set
    aside. Reported, with no threshold: wording is for people, and the two checks above are for correctness.
- **The command:** `pokebot-import --card-text [ID...]` prints, for the cards named (or every card in `generated/`),
  each part's real and written text side by side with its disagreements, then the three measures. It prints card text
  to the terminal only; nothing with real text is written into the repository.
- **Sub-slices:**
  - **C3.3.1:** attacks and Trainers: the ops, counts, filters, conditions, `may`, `if`, `choose_one` and lasting
    effects, with tests on made-up cards; the command with the round trip.
  - **C3.3.2:** Abilities and everything always on: passives, triggers, once-per-turn and costs, requirements,
    `provides_when`, `custom`, `rules`, `two_halves`; the test over the compiler's lists.
  - **C3.3.3:** the facts check and the wording measure; then the sign-off: the round trip is complete on the
    committed translations, every disagreement on the cards of the project's decks and archetype lists is fixed or
    explained, and the measures are recorded here.
- **Before C3.3 (2026-12-10):** the coverage report counts a card complete by `readiness_gaps`, as C3's rules say, not
  `missing_effects`: the run above counted Delta Reign's three Special Energies, which have no text, as complete.
- **C3.3.1 (2026-12-10):** [`write_card_text`](src/cards/text/card_text.md) in `src/cards/text/` writes attacks and
  Trainers from their effects: every op, count, filter, condition and lasting effect, in the translator's words, with
  `[no text for …]` for Abilities, always-on effects, triggers, `two_halves` and Special Energy (C3.3.2).
  [`check_card_text`](tools/import/text_check.md) reads it back; `pokebot-import --card-text [ID...]` prints both texts
  and counts the results by where each card's effects come from. 4 tests, one of them that every committed
  translation's attacks and Trainer text read back the same. Run (`--card-text`): committed translations 1,074 same,
  0 different, 0 not read, 64 not written; hand-written 68 same, 4 not read (Wally's Compassion, Solrock, Kieran,
  Ogerpon), 57 not written; stored translations 492 same, 229 not written.
- **C3.3.2 (2026-12-10):** the writer covers the rest of the language. Abilities (once a turn or as often as you like,
  Active-only, discard costs, triggers, one-per-name), every always-on effect on Abilities, Tools, Stadiums and Special
  Energy, Special Energy's `provides` and `provides_when`, Stadium triggers, `two_halves`, `custom`, and every filter
  field and count; `write_rule_box` writes the rule box. Solrock's damage inside an `if` is "This attack does nothing
  unless …", and Ogerpon's longer `may` is followed by "If you do, …". `language_names()` lists every name the
  compiler knows, and the compiler checks against it; the new test has an example of each, written in full.
  `check_card_text` clears an Ability's and a card's always-on fields before reading back. 7 tests. The first
  run found 3 committed Abilities that didn't read back: an Ability's steps after the first are now their own sentences
  (Vivillon, Samurott), and "your NOUN in play have no Retreat Cost" is used for Abilities too (Altaria).
- **C3.3.3 (2026-12-10):** the facts check and the wording measure,
  [`fact_differences` and `same_wording`](tools/import/text_check.md#facts-and-wording), run on every written part
  with real text. Numbers are compared over the whole part; sides and places sentence by sentence when the two texts
  have as many sentences, otherwise over the whole part; reminder text is left out. `--card-text` prints each part's
  disagreements and a second table (compared, facts agree, same words); `--card-text --decks` lists only the
  disagreements on the cards of `data/decks` and `data/archetypes`, for the sign-off. The writer now matches the
  printed wording in four more places: an Ability's discard cost ("you may discard … in order to use this Ability."),
  "(both yours and your opponent's)", "if your Active Pokémon has the … Ability", and a Special Energy's attach trigger.
  8 tests.
- **C3.3 signed off (2026-12-10):** the first `--card-text --decks` run listed 39 parts. The writer misstated 11 of
  them, now fixed, with a test of each shape (9 tests):
  - Alakazam's damage counters went on "the new Active Pokémon": now "your opponent's Active Pokémon".
  - Pecharunt ex's Poison after its switch went on "this Pokémon": now "The new Active Pokémon is now Poisoned."
  - Special Red Card's draw followed "If you attached Energy to a Pokémon in this way": now "If they put any cards on
    the bottom of their deck in this way, they draw 3 cards."
  - Wally's Compassion dropped its Mega Evolution Pokémon ex and put the Energy into "its owner's hand": now both as
    printed.
  - A Tool's or Special Energy's filter on its Pokémon was dropped: Growing Grass and Rocky Fighting Energy's {G} and
    {F}, Lillie's Pearl's Lillie's Pokémon, and Brave Bangle's "doesn't have a Rule Box".
  - Battle Cage was "each Pokémon in play": now the Benched Pokémon of both players, as the engine applies it.
  - Festival Grounds left out that Pokémon recover from Special Conditions, which the engine does.
  - Lunatone's "any Solrock" is now "Solrock".

  The rest are explained:
  - **Effects simpler than the card, known:** Crispin's two Energy not checked to differ (M3b), and Area Zero
    Underdepths' discards when a player has no Tera Pokémon left or the Stadium leaves (nothing in our decks makes a
    Bench shrink).
  - **The same effect told another way:**
    - Festival Lead (Seaking, Dipplin, Goldeen) as "can use 2 attacks during each of your turns".
    - Kieran's "Active Pokémon V", which Standard has none of.
    - Ignition Energy's sentences in another order.
    - N's Zoroark ex's discard cost in Lunatone's form.
    - Munkidori's "any of your Pokémon have damage counters on them", which the card leaves unsaid.
    - Solrock's "This attack does nothing unless Lunatone is on your Bench".
    - Genesect's "As long as" for "If".
    - Rabsca's damage and effects as two sentences.
    - Team Rocket's Watchtower, Shaymin, Flutter Mane, Meganium, Forest of Vitality, Rare Candy, Transformation
      Tome, Gladion's Final Battle and Cornerstone Mask Ogerpon ex with small wording differences.
  - **Wording the translator has no form for,** so these hand-written cards don't read back even where the written
    text is the printed text: Premium Power Pro, Gravity Mountain, Thwackey, Telepathic Psychic and Enriching Energy,
    Mist Energy and the rest above. The translator is C3.4's to grow; C1 isn't held to it.

  Measured before the fixes:

  | | Same | Different | Not read | Not written | Compared | Facts agree | Same words |
  |---|---|---|---|---|---|---|---|
  | Committed translations | 1,138 | 0 | 0 | 0 | 1,138 | 1,137 | 972 |
  | Hand-written | 90 | 0 | 35 | 4 | 122 | 108 | 68 |
  | Stored translations | 499 | 0 | 0 | 222 | 499 | 498 | 443 |

  The decks' and archetypes' cards: 16 committed parts and 13 reprints, all with facts that agree, and the 122
  hand-written ones above. The round trip is complete on the committed translations.

  After the fixes, on the decks' and archetypes' cards: hand-written 89 same, 33 not read, 4 not written; facts agree on
  113 of 122 (108 before), the same words on 72 (68 before). Wally's Compassion, Lunatone and Growing Grass Energy now
  read word for word as printed. All 609 tests pass.

**C3.4's rules: the worklist, the review sheet and the stress run (2026-12-10, before any code).** These are the tools
the batches (C3.5 on) are drafted, reviewed and tested with. No card's effects change in C3.4, so the references repeat
exactly.
- **The two lists,** committed, since they hold no card text: `data/cards/engine-list.json` maps a card's id to what
  the engine needs for it ("a Pokémon put back into the deck from play"), and `data/cards/text-list.json` lists the cards
  waiting for their text. A card on either list isn't drafted. The loader checks both: every id is a card in the pool,
  and no card is on both.
- **The worklist:** `pokebot-import --worklist` writes `data/cards/work/worklist.json` (the `work/` folder is ignored by
  git, since it holds card text) and prints a summary. It works from `generated/` and the effects files, without the
  network.
  - **Which cards:** every distinct card in the pool that `readiness_gaps` finds anything for and that isn't on either
    list, with reprints as one card under the printing the effects file would be named for.
  - **In C3's order:** the cards of `data/decks` and `data/archetypes` first, then by set, newest first, then by number.
  - **Each card:** its id, name, kind (a Pokémon, or a Trainer's or Energy's kind), the missing parts as
    `readiness_gaps` labels them, each missing part's real text (with an attack's cost and damage), and what the
    translator read of it: the effects it read and the sentences it couldn't.
  - **A group,** so a batch can be cards that do the same thing: what the card is (attack, Ability, Item, Supporter,
    Tool, Stadium, Special Energy) and the ops the translator read, or "nothing read".
  - **The summary:** the count of cards to draft, by kind and by group (the 20 largest), and the counts on the two
    lists.
- **Batches:** a batch is a committed list of ids, `data/cards/batches/NNN.txt`, one card a line, so a batch found wrong
  can be looked at again as a whole. An effects file may have a `"note"`: an approximation said in our own words ("the
  two Energy aren't checked to be of different types"). The loader ignores it.
- **The review sheet:** `pokebot-import --review data/cards/batches/NNN.txt` writes
  `data/cards/work/review-NNN.md`, for reading in the editor:
  - **At the top:** the batch's counts (cards, parts, round trip and facts results), then the cards the user should
    look at: every card whose facts disagree or that has a note, then others chosen at random (seeded by the batch
    number) up to 10 cards or a fifth of the batch, whichever is more.
  - **Each card:** each part's real text beside the text C1 writes from its effects, the round trip's result, the
    facts disagreements, and the note.
  - **A card of the batch that doesn't load** (a missing card, an effects file the compiler rejects) is listed first,
    and the command exits with 1.
- **The stress run:** `pokebot-sim --random-decks N` plays N games, each between two decks built at random from the
  pool's complete cards, with every invariant checked (as `--check-replays` does).
  - **A random deck is legal and can play:** it passes the deck validator; it has 1 or 2 Pokémon types; each Evolution
    Pokémon comes with what it evolves from (a Stage 2 with its Stage 1, or with Rare Candy); it has 12 to 20 Pokémon,
    25 to 35 Trainers and at least 8 Basic Energy of the types its attacks need, with Special Energy among them at
    random. Cards are drawn with equal chance from the complete ones that fit, so a run covers the pool, not only the
    strong cards.
  - **Agents:** `biased` by default, or `random`. The agents that model the opponent's deck need an archetype, so
    they're refused.
  - **The report:** the games played and how they ended, how long they took, and the share of the pool's complete
    cards that were played at least once (from hand or as an attack or Ability), so a run shows how much it covered.
  - **A game that breaks an invariant or throws** is saved to `replays/` as a replay, which holds both decks, and the
    run exits with 1. `--seed S` makes a run repeat exactly.
- **Sub-slices:**
  - **C3.4.1:** the two lists and the worklist.
  - **C3.4.2:** batches, `note` and the review sheet.
  - **C3.4.3:** the stress run.
- **C3.4.1 (2026-12-10):** the two lists, committed empty, and
  [`load_card_lists`](src/cards/db/card_db.md#load_card_lists), which checks them; `data/cards/work/` ignored by git;
  [`pokebot-import --worklist`](tools/import/worklist.md), which writes the worklist and prints its counts. To show what
  the translator read of a part it can't read whole, the translator gained `read_what_it_can`, which goes on past a
  sentence it can't read; `translate_attack` and `translate_text` read as before. The sets come newest first as
  `sets.json` lists them from the bottom up, so the promo sets come first. 3 tests (the lists, the committed lists
  against the pool, the worklist). Run on the pool: 835 cards to draft (674 Pokémon, 49 Items, 45 Supporters, 32 Tools,
  23 Stadiums, 12 Special Energy), none of them in the decks, in 72 groups; the largest are "attack: nothing read"
  (349), "Ability: nothing read" (167) and "attack: shuffle_deck" (39).
- **C3.4.2 (2026-12-10):** [`pokebot-import --review`](tools/import/review.md) and `"note"`, which `merge_effects` now
  leaves out. The loader's merge for one card became [`card_with_effects`](src/cards/db/card_db.md), so the sheet loads a
  batch's cards one at a time and one bad card doesn't hide the rest; a card with no effects file of its own counts as
  not loading, since a batch is of drafted cards. One addition to the rules: a card that `readiness_gaps` still finds
  parts missing on is also one to look at. `data/cards/batches/` is made with the first batch (C3.5). 2 tests, and a
  check in `[card_db]`. All 614 tests pass.
- **C3.4.3 (2026-12-10):** [`random_deck`](src/harness/random_deck.md) and
  [`pokebot-sim --random-decks N`](tools/sim/main.md#random-decks). Decisions within the rules: a Stage 2 always
  comes with its Stage 1 (Rare Candy is added as well, not instead); the decks are drawn from one `Rng` seeded with
  `--seed`; a game that reaches the action limit is saved and fails the run, as it does in the plain run; the run goes
  on past a failure, so one run finds them all. `CardDB::ids()` added for the pool. 3 tests. All 617 tests pass.
- **C3.4 signed off (2026-12-10):** all 617 tests pass, and both references repeat exactly (150–170, 18.6 turns, 145.7
  actions, 283/23/14, playout actions 22,362.33 and 22,583.99; 303–337, 18.6 turns, 184.9 actions, 524/87/29, 20,697.90 and
  20,992.41). The first stress run, `--random-decks 1000 --seed 1` (biased, invariants checked): 0 failures in 1.6 s
  (630.6 games/s), 39.9 turns and 98.3 actions a game, ended by Prize cards 262, no Pokémon left 465, deck-out 270, draw 3,
  action limit 0. 1,310 of the 1,370 complete cards (95.6%) were played at least once. The random decks are weak (more
  games end with no Pokémon left or a deck-out than by Prize cards), which is what a run that covers the pool, not the
  strong cards, looks like. This is the baseline C3.5's batches are run against: each batch's cards join the pool, and
  the run must stay at 0 failures.

**C3.5's rules: the batches (2026-12-10, before any batch).** How C3's drafting runs, batch by batch, with the tools C3.4
built, until the worklist is empty except for the two lists. 835 cards are to draft: 674 Pokémon, 49 Items, 45
Supporters, 32 Tools, 23 Stadiums and 12 Special Energy.
- **What a batch is:** 30 to 50 cards of one kind, taken in the worklist's order: Supporters, Items, Tools, Stadiums and
  Special Energy, or Pokémon (a Pokémon's whole card is one entry, every missing attack and Ability). A kind is what
  C3's "grouped by what they do" means here: the worklist's groups by op are mostly "nothing read" (536 of the 674
  Pokémon), so they don't make batches; within a batch, the cards of a group are drafted the same way.
- **Pokémon batches are 80 (decided 2026-12-10, after batch 006):** to finish sooner, the user doubled the Pokémon
  batches from batch 007 on, so the 634 Pokémon left take 8 batches (007–014) instead of 16. The checks don't change;
  the sheet's random sample and the engine-list entries to read double with it.
- **The order of the kinds:** the Trainers and Special Energy first, 161 cards in about 4 batches (Supporters; Items;
  Tools; Stadiums with Special Energy), since every deck plays 25 to 35 Trainers and a deck with one missing isn't ready.
  Then the Pokémon, 40 a batch in the worklist's order (newest sets first), about 17 batches. The decks' cards are all
  complete, so the decks-first rule takes nothing.
- **Numbering:** batch `NNN` is C3.5.N (batch 001 is C3.5.1), its ids in `data/cards/batches/NNN.txt`. An engine slice
  between batches takes the next number with "engine" in its name, and its rules come first, as every slice's do.
- **Drafting a batch (Claude):**
  - From `data/cards/work/worklist.json`, which the user writes with `pokebot-import --worklist`; it's read locally and
    nothing from it is committed or quoted outside the terminal.
  - One effects file per card, named for the printing the worklist lists, in the effect language as it is, using the
    forms the translator reads where there's a choice, so the round trip reads it back. The file holds effects only, no
    text: no card text enters git.
  - An effect that can only be close gets a `"note"` in our own words saying how it differs.
  - A card whose effect the language can't say leaves the batch and goes on `engine-list.json` with what the engine
    needs; a card with no text, or text that's plainly wrong, goes on `text-list.json`. The user gives such text in
    chat, or it waits.
  - The batch file is written last, holding the cards that have an effects file.
- **Checking a batch (the user):**
  1. Build, and every test passes.
  2. `pokebot-import --standard --offline`: links the batch's reprints to its new files, drops their stored
     translations, and reports the complete count and the load time.
  3. `pokebot-import --review data/cards/batches/NNN.txt`: every card loads (exit 0), and the user reads the sheet's
     cards to look at in `data/cards/work/review-NNN.md`.
  4. `pokebot-sim --random-decks 1000 --seed 1`: 0 failures. A failure's replay is looked at before anything else.
  5. Both references, which must repeat exactly: a batch changes no deck card.
- **A card found wrong:** fixed, and its whole batch looked at again, from a fresh review sheet, before the batch is
  signed off. A drafting mistake that recurs becomes a rule here for the batches after it.
- **Each batch's entry in this roadmap:** the cards drafted, those moved to each list, the notes, the review's counts
  (facts agree, same words), what the user found, the complete count and percentage of the pool, the load time, and the
  stress run's failures and coverage.
- **Done:** the worklist is empty but for the two lists, every test passes, and the references repeat. Then the engine
  slices take the engine list, and the text list waits for its text.
- **What a draft must have (decided reviewing batch 001):** every effect, requirement and restriction the card prints,
  bonuses and "instead"s included. A card missing any of them goes on the engine list, however small the missing part.
  A note may only name a difference no player could act on (the order of steps that come to the same choices). This
  replaces the first rule, written while drafting the batch, which let a draft leave out a bonus with a note: the user's
  review found all six such cards wrong.
- **What an engine-list entry says (decided reviewing batch 001):** the whole card, not only the piece the engine
  lacks, so an engine slice can build and draft it from the entry alone: its requirements and costs (`Requires:`,
  `Cost:`), every effect with its numbers, targets, choices and who makes them (`Effect:`, `Lasting:`), then what the
  engine needs (`Needs:`), noting the parts that already exist. It's a spec in our own words and structure, never the
  printed sentences; card names and the game's standard terms are fine.
- **C3.5.1, batch 001, the Supporters (2026-12-10, signed off):** of the 45, 15 drafted, 25 on the engine
  list and 5 on the text list at first; after the user's review, 9 drafted and 31 on the engine list (below).
  - **Drafted exactly:** Jacinthe, Emcee's Hype (DRI), Billy & O'Nare, Brock's Scouting, Clemont's Quick Wit,
    Cassiopeia, Hassel and Lucian (whose coins are flipped only if a card went to the bottom of a deck, as printed).
  - **Drafted with a note (7):** Gwynn (the two discards are one at a time, before any draw), AZ's Tranquility (no heal
    of 80), Naveen (the discard is the whole hand or none of it), Team Rocket's Ariana (no draw to 8), Grimsley's Move
    (the rest go to the bottom unshuffled; usable on the second player's first turn), Pokémon Center Lady (no recovery
    from Special Conditions) and Caretaker (not shuffled back with Community Center).
  - **The engine list (25), by what they need:** draw with `for_each` (Jett, Morty's Conviction, and Emma with a look
    at the opponent's hand); lasting effects from a Trainer on Pokémon or prizes (Roxie's Performance, Jasmine's Gaze,
    Acerola's Mischief, Anthea & Concordia, Briar); looking at the top cards in new ways (Waitress, Explorer's Guidance,
    Drayton); the opponent's hand (Eri, Xerosic's Machinations); hand to deck (Kofu, Perrin); and one each for ending
    the turn (Misty's Vitality), the opponent's choice (Lt. Surge's Bargain), Energy from Bench to Active (N's Plan), a
    chosen Pokémon's Tool (Ruffian), an end-of-turn effect (Amarys), a guess (Tyme), a filtered Knock Out last turn
    (Team Rocket's Archer), a filter on the opponent's Bench (Lisia's Appeal), HP remaining (Bianca's Devotion) and
    evolving from the deck (Salvatore).
  - **The text list (5):** Delta Reign's Aarune, Emcee's Hype, Grisham, Tate & Liza's Training and Zinnia's Trust, which
    TCGdex gives no text. Delta Reign's Emcee's Hype may be a reprint of Destined Rivals', drafted here; the user can say.
  - **The checks (2026-12-10):** 616 of 617 tests passed. The one that failed pinned the hand-written parts the
    translator can't read, and every batch card is one of those, so the batches' cards are now left out of that pin (they
    still must load the same where the translator reads them); the review sheet is their check. `--standard --offline`:
    1,379 of 2,201 distinct cards complete (62.7%), 570 printings linked to a reprint, the pool loads in 1.19 s. The
    review: 15 cards, all load; 6 round trips the same, 7 not read and 2 not written; the facts agree on 8 of 13, and
    every disagreement is a noted approximation or the writer. The stress run: 0 failures, 1,320 of 1,385 complete cards
    played (95.3%).
  - **What the sheet showed about the tools, not the drafts:** C1 writes Lucian's "if any cards went to the bottom" as
    "if you attached Energy" (its "in this way" phrase doesn't know `hand_to_deck_bottom` for each player), has no words
    for `look_at_top` to the Bench with a filter or with `"rest": "shuffle"` and `up_to` (Grimsley's Move, Hassel), and
    the translator can't read back several of C1's sentences ("Heal 150 damage from 1 of your {P} Pokémon").
  - **The user's review of the engine list:** the needs were right, but the entries left out the rest of each card (Morty's
    Conviction's discard to play it, Misty's Vitality's search and attach, Jasmine's Gaze's 30, Acerola's Mischief's
    Prize requirement, the six N's Pokémon and the 3 Prizes, Briar's exactly 2, Archer's draws, Waitress's 6 and shuffle,
    Lt. Surge's two outcomes, N's Plan's 2, Ruffian's either-or-both). All 25 were rewritten to the rule above. The user then found the rest of the list right.
  - **C1 fixed before sign-off:** each player's hand to the bottom and the "either player … in this way" phrase are
    written (and read by the translator), and `look_at_top` is written with a filter, to the Bench, and with the rest
    shuffled back. 1 test in `[card_text]`; all 618 tests pass. The fresh sheet: 6 round trips the same and 9 not read, none not written; the facts agree on 10 of 15 (8 of 13 before) and the words are the same on 3 (Hassel now word for word). What's left to disagree is the noted approximations and Lucian's "that player", which C1 writes as "you" and "your opponent". The translator's other gaps stay; the round trip counts them as not read, and the facts check still compares.
  - **The user's review of the drafts:** Brock's Scouting and Cassiopeia right. Wrong, each for a part its note left
    out: AZ's Tranquility (the heal of 80), Naveen (the discard of any number), Team Rocket's Ariana (the 8), Grimsley's
    Move (not on your first turn, going second included), Pokémon Center Lady (the Special Conditions) and Caretaker
    (Community Center). All six moved to the engine list, in full, and their files taken out; the rule above changed.
    Gwynn was right in effect but playable with no Pokémon to discard: it now needs a Pokémon without a Rule Box in the
    hand and the first discard is made, so 1 discard draws 3 and 2 draw 6, with no note. Lucian was right but hard to
    read: C1 now writes a flip's `if` with both branches as "If heads, … If tails, …", and the clauses after "in this
    way" as their own sentences when they flip coins ("… flip a coin. If heads, draw 6 cards. If tails, draw 3 cards.
    Flip a coin. …"), in the same `[card_text]` test.
  - **Batch 001 now:** 9 drafted (Gwynn, Jacinthe, Emcee's Hype, Billy & O'Nare, Brock's Scouting, Clemont's Quick Wit,
    Cassiopeia, Hassel, Lucian), 31 on the engine list, 5 on the text list. Both references repeated exactly (150–170
    and 303–337, every count the same). Still to do: the tests, a fresh review sheet read as a whole, as the rules say
    for a batch found wrong, and the stress run.
  - **The checks after the review:** `--standard --offline` relinked the reprints (1,373 of 2,201 complete), all 618
    tests pass, and the sheet has 9 cards, 0 that don't load. The stress run (`--random-decks 1000 --seed 1`) failed 1
    game of 1000: game 872 left a Stage 1 Cinccino on the Bench with no Basic under it. Not a batch 001 card: Bombirdier
    (PBL-71)'s Challenging Delivery searches for "a Pokémon" onto the Bench, and the interpreter took the filter as
    written. A card that puts a Pokémon onto the Bench means a Basic one, so the interpreter now offers only Basic
    Pokémon for a step `to` the Bench, whatever its filter; 1 test in `[trainers]`, 619 in all. The other 1,317 cards
    played were fine (1,318 of 1,379, 95.6%).
  - **After the fix:** all 619 tests pass, and the stress run has 0 failures (1,318 of 1,379 played, 95.6%).
  - **The fresh sheet, read whole:** the user found Gwynn right (its first discard is written as the condition to play
    it, as C1 writes a cost) and Lucian right in effect; the sheet they read was made before the rebuild, and the new
    build writes Lucian's flips as "If heads, … If tails, …", as the `[card_text]` test checks.
  - **Signed off (2026-12-10):** 9 drafted, 31 on the engine list, 5 on the text list; all checks pass.
- **C3.5.2, batch 002, the Items (2026-12-10, signed off):** of the 49, 11 drafted, 35 on the engine list
  and 3 on the text list, under the rules batch 001 settled (every printed part, or the engine list; specs in full).
  - **Drafted (11), with no notes:** Great Haul Net (each half an "up to 3", which covers "choose 1 or both"), Energy
    Recycler, Mega Signal, Team Rocket's Transceiver, Pokégear 3.0, Arven's Sandwich (100 instead of 30 on an Arven's
    Active), Team Rocket's Venture Bomb, TM Machine, Roto-Stick, Brilliant Blender and Dragon Elixir.
  - **The engine list (35), by what they need:** the seven Antique Fossils (an Item played as a Pokémon, discarded from
    play at will); Tools and Special Energy on chosen Pokémon (Tool Scrapper, Blowtorch, Megaton Blower); the
    opponent's hand (Energy Swatter, Team Rocket's Bother-Bot with face-up Prizes); going second on the first turn
    (Call Bell, Chill Teaser Toy); Trainer lasting effects on Pokémon (Iron Defender); the deck's top or bottom in new
    ways (Deduction Kit, Dusk Ball, Redeemable Ticket, Accompanying Flute); draw with `for_each` (Awakening Drum,
    Meddling Memo); ending the turn (Boxed Order); hand sizes (Hand Trimmer); filters for Ancient, Future and names in
    play (Awakening Drum, Reboot Pod, Love Ball); and one each for both Actives Confused (Dark Bell), the Active's
    Energy count (Jumbo Ice Cream), removing a Special Condition (Lumiose Galette), devolving (Strange Timepiece),
    Energy off the healed Pokémon (Super Potion), swapping with the discard pile (Ogre's Mask), a Pokémon to the hand
    (Scoop Up Cyclone), different types (Energy Search Pro), Energy after a switch (Scramble Switch) and a card that
    can't leave the discard pile (Poké Vital A).
  - **The text list (3):** Tasty Rice Ball and Pokémon Catcher (DLR) and Ultra Ball (30C), which have no text yet.
  - **C1 for the batch:** a revealed `look_at_top` and a Trainer named by part of its name are written (Pokégear 3.0,
    Roto-Stick, Team Rocket's Transceiver, TM Machine); 1 test in `[card_text]`, 620 in all.
  - **The first checks:** `--standard --offline` 1,384 of 2,201 complete (62.9%); the stress run 0 failures, 1,319 of
    1,390 played (94.9%). The tests and the sheet ran on a debug build from before C1's change, so the sheet showed
    four cards not written; it also showed three real gaps, fixed in the same test: cards shuffled from the discard
    pile into the deck (Great Haul Net, Energy Recycler), a search that discards (Brilliant Blender), and "your Active
    Pokémon" for your own side (Venture Bomb, written as "the new Active Pokémon"). The references don't need running:
    C1 only writes text, and no deck card changed.
  - **A heal needs damage where it heals (asked for by the user reviewing the sheet):** `has_damaged` asked only for
    any damaged Pokémon, so Arven's Sandwich and Dragon Elixir could be played with an undamaged Active, and Jacinthe
    (batch 001), Clemont's Quick Wit and MEG-132 with no damaged Pokémon of their kind. New: `{"active_damaged": true}`
    and `has_damaged` with a filter; those five files use them. C1 leaves a requirement a heal implies unsaid (the
    printed cards do), and writes a filtered heal on the Active ("your Active {N} Pokémon"). Tests: 1 in `[trainers]`,
    more checks in `[card_text]` and `[effects]`; 621 in all. Not changed: the translator still adds
    `{"has_damaged": true}` for every heal it reads, and TWM-147, a translated heal on the Active, still has no
    requirement.
  - **The fresh sheet, read whole:** all 621 tests pass and nothing is unwritten. The user found every draft right;
    Great Haul Net reads a little off (its requirement, any {W} Pokémon or Basic {W} Energy in the discard pile, is
    written out, and "choose 1 or both" is two "up to 3" sentences) but does what the card does.
  - **Two tests fixed:** the decks' MEG-132 text test still had the old `{"has_damaged": true}`, and the batch 002 test
    had "Pokémon" in its name, which ctest's filter can't match on Windows, so it never ran. Both now pass; all 621.
  - **Signed off (2026-12-10):** the user found the 35 engine-list entries right, the Fossils' setup ruling included.
    11 drafted, 35 on the engine list, 3 on the text list; all checks pass.
- **C3.5.3, batch 003, the Tools (2026-12-10, signed off):** of the 32, 4 drafted, 26 on the engine list
  and 2 on the text list. Tools can only have passives today: no Tool has a trigger, and the engine runs triggers only
  for Abilities, Special Energy and Stadiums. So most Tools wait for that one need.
  - **Drafted (4), with no notes:** Cynthia's Power Weight (+70 HP on a Cynthia's Pokémon), Light Ball (+50 to an
    opponent's Active Pokémon ex, on Pikachu ex), Maximum Belt (the same on any Pokémon) and Gravity Gemstone (both
    Actives retreat for {C} more while the holder is Active).
  - **The engine list (26), by what they need:** Tools with triggers (17): the bombs and helmets that answer being
    damaged while Active (Tremendous Bomb, Deluxe Bomb, Punk Helmet, Lucky Helmet, Team Rocket's Hypnotizer, Adversity
    Policy, Handheld Fan), the six Berries (a one-time -60 against one type, then discarded), the Knock Out ones
    (Amulet of Hope, Heavy Baton), Survival Brace and Powerglass; attack cost reductions (Counter Gain, Hop's Choice
    Band, Sparkling Crystal); a takes-less passive against an attacker filter (Thick Scale, Sacred Charm); attacks
    printed on Tools (Core Memory, Technical Machine: Fluorite); and one each for re-flipping coins (Backtrack Badge)
    and a Retreat Cost that depends on HP left (Rescue Board).
  - **The text list (2):** Custom Vest and Mega Rayquaza Cap (DLR), which have no text yet.
  - **C1 for the batch:** "both Active Pokémon" for a passive on both Actives (Gravity Gemstone); 1 test in
    `[card_text]`, 622 in all.
  - **The checks:** all 622 tests pass; `--standard --offline` 1,388 of 2,201 complete (63.1%); the sheet has 4 cards, 0
    that don't load, and all 4 written word for word as printed (the translator reads none of them back); the stress
    run 0 failures, 1,334 of 1,394 played (95.7%). The references weren't run: only C1 changed.
  - **Signed off (2026-12-10):** the user found the 4 drafts and the 26 engine-list entries right. 4 drafted, 26 on the
    engine list, 2 on the text list.
- **C3.5.4, batch 004, the Stadiums (2026-12-10, signed off):** of the 23, 5 drafted, 16 on the engine
  list and 2 on the text list.
  - **Drafted (5), with no notes:** Paradise Resort (each Psyduck retreats for {C} less), Lively Stadium (+30 HP on each
    Basic Pokémon), Postwick (+30 from each Hop's Pokémon to the opponent's Active), and two Stadium actions: Spikemuth
    Gym (a Marnie's Pokémon from the deck) and Prism Tower (discard 2 to draw 1, needing 2 cards to discard).
  - **The engine list (16), by what they need:** ending the turn (Celebratory Fanfare, Lumiose City); a condition on
    the Supporter played this turn (Community Center, Team Rocket's Factory); a takes-less passive limited to the
    opponent's attacks, as `damage_taken` also cuts damage from a player's own attacks (Full Metal Lab, Granite Cave);
    and one each for the Fossils as Pokémon (Fossil Quarry), replacing a named Stadium (Ange Floette), draw-until a
    counted size (Mystery Garden), attack costs (Nighttime Mine), switching off Tools (Jamming Tower), Confusion kept
    through evolving (Dizzying Valley), evolving from the deck (Grand Tree), a hand card to the deck's top (Academy at
    Night), a card that can't leave the discard pile (Neutralization Zone) and extra Poison (Perilous Jungle).
  - **The text list (2):** Legendary Summit and Legendary Trench (DLR), which have no text yet.
  - **The checks:** `--standard --offline` 1,393 of 2,201 complete (63.3%); the stress run 0 failures, 1,331 of 1,399
    played (95.1%). The sheet: 5 cards, 0 that don't load, Paradise Resort and Lively Stadium word for word; three C1
    gaps. Prism Tower's discard was written as a cost to play it ("You can use this card only if you discard 2 other
    cards"), Spikemuth Gym's shuffle was joined on with "and", and Postwick said "your opponent's Active" on a Stadium
    for both sides. C1 now writes a Stadium's first discard as "discard 2 cards from their hand in order to …", its
    shuffle as "Then, that player shuffles their deck.", and a `damage_dealt` on `all` as "Hop's Pokémon (both yours
    and your opponent's) … the opponent's Active Pokémon"; 1 test in `[card_text]`, 623 in all.
  - **A round trip broke and was fixed:** a Stadium's search to the Bench (in `[card_text]`) no longer read back, as the
    translator didn't know the shuffle on its own; it now reads "Then, that player shuffles their deck." as
    `shuffle_deck`, the printed Stadiums' own words.
  - **After the fixes:** all 623 tests pass, and the fresh sheet has all 5 Stadiums word for word as printed.
  - **Signed off (2026-12-10):** the user found the 5 drafts and the 16 engine-list entries right. 5 drafted, 16 on the
    engine list, 2 on the text list.
- **C3.5.5, batch 005, the Special Energy (2026-12-10, signed off):** of the 12, 4 drafted, 5 on the engine
  list and 3 on the text list. The last batch of Trainers and Special Energy; Pokémon come next, 40 at a time.
  - **Drafted (4), with no notes:** Shadowy Darkness Energy (no attack damage to its {D} holder on the Bench), Voltaic
    Lightning Energy (+20 from its {L} holder to the opponent's Active), Bubbly Water Energy (its {W} holder recovers
    from and can't get Special Conditions) and Magnetic Metal Energy (its {M} holder has no Retreat Cost).
  - **The engine list (5):** Special Energy that answers its holder's attack discarding it (Nitro Fire, Boomerang),
    being damaged while Active (Spiky Energy), an attach restriction with two-type units (Team Rocket's Energy) and a
    once-per-game Prize reduction (Legacy Energy).
  - **The text list (3):** Bubbly Water, Growing Grass and Nitro Fire Energy (DLR), which have no text yet.
  - **C1 for the batch:** a `prevent_damage` on the Bench names its holder and then says "it"; 1 test in `[card_text]`,
    624 in all.
  - **The checks:** all 624 tests pass; `--standard --offline` 1,397 of 2,201 complete (63.5%; Energy 20 of 28); the
    sheet has 4 cards, 0 that don't load, all 4 word for word as printed; the stress run 0 failures, 1,340 of 1,403
    played (95.5%). The references weren't run: only C1 changed.
  - **Signed off (2026-12-10):** the user found the 4 drafts and the 5 engine-list entries right. 4 drafted, 5 on the
    engine list, 3 on the text list. With it, every Trainer and Special Energy in the worklist is drafted or listed.
- **C3.5.6, batch 006, the first 40 Pokémon (2026-12-10, signed off):** the worklist's first 40 Pokémon
  (MEP, then SVP), 16 drafted and 24 on the engine list. A Pokémon's effects file replaces its stored translation, so
  each draft carries the parts the translator already read (Hydro Pump, Regal Command, Fire Spin and the rest) as well
  as the new ones.
  - **Drafted (16), with no notes:** Drifloon, Psyduck, Golduck, Mega Charizard X ex, Oricorio ex, Meloetta, Mega
    Gardevoir ex, Serperior, Barbaracle, Delphox, Crobat, Slowbro, Moltres, Articuno, Zapdos and Pikachu with Grey Felt
    Hat. Psyduck's and Golduck's Damp is `no_effect`: no Ability that works on its own Pokémon's Knock Out is drafted
    yet (Flygon's and Miraidon's wait on the engine list), so Damp changes nothing until they're built, and it must be
    built with them.
  - **The engine list (24), by what they need:** Abilities triggered by a Knock Out (Flygon, Miraidon); passives with a
    condition (Tyrantrum's Special Energy, Alolan Exeggutor's Energy count, Ampharos's hand sizes); conditions on HP
    left, hand or discard counts with a filter, or Energy on the Bench (Weavile, Ceruledge, Dhelmise, Zarude); Knock
    Outs by an effect (Inteleon, Mega Darkrai ex); and one each for counters on the Pokémon just attached to
    (Toxtricity), revealing hand cards (Doublade), a coin per opponent's Pokémon (Mega Zygarde ex), Ability-effect
    prevention and an up-to hand discard (Mega Clefable ex), a typed Prize reduction (Mega Gengar ex), answering a
    retreat (Goodra), an attacker Energy-count filter (Bastiodon), one Special Condition's immunity (Slowpoke),
    counting Energy types (Sylveon ex), swapping with the deck (Ditto), attaching past 6 (Pikachu ex), an Ability's
    damage bonus for this Pokémon (Feraligatr) and attaching from the top cards (Metang).
  - **C1 for the batch:** Energy from the hand to one of your Pokémon, and from the deck to each Benched Pokémon; 1
    test in `[card_text]`, 625 in all.
  - **The first checks:** all 625 tests pass; `--standard --offline` 1,413 of 2,201 complete (64.2%); the stress run 0
    failures, 1,346 of 1,419 played (94.9%). The sheet: 16 cards, 0 that don't load, the facts agreeing on 20 of 22
    parts, and five C1 gaps, fixed with more checks in the same test: Delphox's count of all Energy read "all of your
    Pokémon"; Crobat's search said "1 cards"; Slowbro's empty hand read "this is the last card in your hand"; Moltres,
    Articuno and Zapdos wrote each named Pokémon as its own "You can use this Ability only if" sentence, and Oricorio
    ex its one requirement outside "As often as you like". The translator now reads "Energy attached to all
    Pokémon", "you have no cards in your hand", "if you have A and B in play" and an as-often Ability's condition.
    Psyduck's and Golduck's Damp show as not written, as a `no_effect` Ability is.
  - **After the fixes:** all 625 tests pass; the fresh sheet has the facts agreeing on all 22 written parts, 13 round
    trips the same, and only Damp's two not written.
  - **Signed off (2026-12-10):** the user found the 16 drafts and the 24 engine-list entries right. 16 drafted, 24 on
    the engine list.
- **C3.5.7, batch 007, Pokémon 41–120 (2026-12-10, signed off):** the first batch of 80 (the rest of SVP,
  then DLR's first Pokémon), 16 drafted and 64 on the engine list, which now has 201 entries. As in batch 006, each
  draft carries the parts the translator already read.
  - **Drafted (16), with no notes:** Tatsugiri, Kingdra ex, Drifblim, Noctowl, Wooper, Iono's Kilowattrel, Iono's
    Bellibolt ex, Zacian ex, Thundurus (SVP), Team Rocket's Nidoking ex, Surskit, Cacturne, Heat Rotom ex, Pawmot,
    Ariados and Darkrai. Nidoking ex's and Ariados's stronger Poison use `special_condition`'s `count`, which C1
    already writes.
  - **The engine list (64), by what they need:** attack-cost changes (Crabominable, Bloodmoon Ursaluna ex and the four
    Incarnate Solidarity Pokémon); Ancient and Future filters (Koraidon, Miraidon, Iron Thorns, Iron Crown ex);
    attaching from the top cards (Lapras ex, Kommo-o, Mega Rayquaza ex); Bug Out's bottom-of-deck look (Masquerain,
    Combee, Spinarak); evolving from the deck (Reuniclus, Sandshrew); Stadium-name conditions (Kyogre, Groudon);
    attack restrictions from Abilities (Team Rocket's Mewtwo ex, Mega Golurk ex); passives that don't stack
    (Bouffalant, Hop's Snorlax); one-of-each-type attaches (Infernape, Magmortar); revealing the opponent's hand
    (Yanma, Lillie's Ribombee); and one each for the rest: a Checkup trigger, play only by another Ability, a holder
    ignoring defender effects, stronger Poison from a passive, HP left, a lock until it leaves the Active Spot, an
    answer to being damaged, Knocking itself Out, removing Special Conditions, a filtered moved-card count, heads-
    counted attaches, first-turn rules both ways, healing the attached-to Pokémon, a delayed end-of-turn effect,
    shuffling an opponent's Pokémon into the deck, evolution timing, Eevee ex's evolutions, devolving, taking a Prize,
    a search counted by Pokémon, moving all counters with a filter, a Bench count, move_energy from this Pokémon, the
    opponent's shuffle-and-draw, using an attack from the opponent's deck, a conditional Retreat Cost, a damaged
    filter, one hand card to the bottom, evolving this turn, a same-name lock, full HP, benching from the opponent's
    deck, shuffling the rest before the bottom (Delibird), counting revealed types, and an Ability used from the hand.
  - **The first checks:** `--standard --offline` 1,431 of 2,201 complete (65.0%); the stress run 0 failures, 1,366 of
    1,437 played (95.1%). The sheet: 16 cards, 0 that don't load, the facts agreeing on 14 of 17 written parts, 6
    parts not written. All were C1's: searches that attach to this Pokémon (Thundurus, Zacian ex, Darkrai), the
    Bench from the discard pile (Kingdra ex), Drifblim's damage to its own line, Tatsugiri's revealed look, the
    order of the stronger-Poison sentence (Nidoking ex, Ariados), Iono's Kilowattrel's Energy cost, Noctowl's
    requirement inside its trigger, Rewarm's shuffle back and Cacturne's Ability count. C1 now writes each; 1 test in
    `[card_text]`, 626 in all. Iono's Bellibolt ex keeps "you may use this Ability." after "As often as you like",
    which says the same.
  - **After the fixes:** two tests needed updating (Rewarm's rule had to run before the general shuffle-back, and
    batch 002's unwritten look became a 2-card one); then all 626 pass. The fresh sheet has every part written and
    the facts agreeing on all 23; 15 aren't read back, since the translator doesn't know batch 007's wordings yet.
  - **Signed off (2026-12-10):** the user found the 16 drafts and the 64 engine-list entries right.
- **C3.5.8, batch 008, Pokémon 121–200 (2026-12-10, signed off):** 30C's Pokémon, PBL's first and CRI's
  first, 27 drafted and 53 on the engine list, which now has 254 entries.
  - **Drafted (28), with no notes:** 30C's Moltres, Articuno and Zapdos and CRI's Delphox take the effects of their
    MEP printings (signed off in batch 006), whose rules say the same in older words. The others: Reshiram, Zekrom,
    Palkia (its opponent's switch only if it switched itself, so wrapped in `has_benched`), Pikachu (Pika Chain and
    Lightning Crash), Miraidon, Mewtwo ex (Pokémon ex as `rule_box`, the only Rule Box Pokémon in Standard), Koraidon,
    Scraggy, Zoroark, Dialga, Salamence ex, Lugia, Tropius, Mega Delphox ex, Palafin (exactly 1 Prize left as at
    most 1, the same while the game goes on), Vikavolt, Malamar, Silvally, Beedrill ex, Quilladin,
    Chesnaught and Ho-Oh.
  - **The engine list (53), by what they need:** Hide 'n' Sneak's effect prevention (Poltchageist, Sinistcha,
    Shuppet, Banette) and its discard counts (Sinistcha, Spiritomb); Retreat Cost counts and conditions (Mega
    Chandelure ex, Marshadow, Carnivine); Knock Out triggers and answers (Gengar ex, Miraidon, Annihilape); damage
    answered by a lasting effect (Mega Slowbro ex) or by another Wishiwashi (Wishiwashi); delayed end-of-turn effects
    (Jynx); prevention or reduction from Burned or Evolution attackers (Heatran, Manectric, Bronzong); revealing the
    opponent's hand (Pikachu, Eevee); devolving (Espeon); Bench counts with filters (Igglybuff, Relicanth,
    Armarouge); up-to hand discards (Slowpoke, Skarmory); Bug Out (Sizzlipede); and one each for the rest.
  - **C1:** nothing new yet; the sheet will show what the drafts need.
  - **The first checks:** Mabosstiff's draft didn't load (`takes_more` lasts only on the Defending Pokémon, not on
    this one), which failed every test that loads the pool; it moved to the engine list. The sheet, written for the
    other 27, had the facts agreeing on 38 of 39 parts. C1 now fixes Mewtwo ex's dropped "ex" (it read as every
    Pokémon), Lightning Crash's sentence, Mega Delphox ex's "any number", Zoroark's "your Active Pokémon's Retreat
    Cost", Chesnaught's "the Attacking Pokémon" and Silvally's empty hand; 1 test in `[card_text]`, 627 in all.
  - **After the fixes:** all 627 tests pass; `--standard --offline` 1,456 of 2,201 complete (66.2%); the stress run 0
    failures, 1,391 of 1,462 played (95.1%). The fresh sheet: 27 cards, all load, the facts agreeing on all 39 parts.
  - **Signed off (2026-12-10):** the user found the 27 drafts and the 53 engine-list entries right.
- **C3.5.9, batch 009, Pokémon 201–280 (2026-12-10, signed off):** the rest of CRI, POR's first and ASC's
  first, 14 drafted and 66 on the engine list, which now has 320 entries.
  - **Drafted (14), with no notes:** Deoxys (Genome Charge), Xerneas, Sudowoodo, Turtonator, Haunter, Mega Skarmory
    ex, Erika's Victreebel, Team Rocket's Spidops, Ethan's Ho-Oh ex, Camerupt, Golduck, Regice ex, Regirock ex and
    Registeel ex. ASC's Golduck has a different Damp from MEP's: it takes away Abilities that Knock Out their own
    Pokémon, and none is drafted yet (Magneton's waits on the engine list), so it's `no_effect` with that reason and
    must be built with them.
  - **The engine list (66), by what they need:** using an opponent's attack (Clefable, Team Rocket's Mimikyu);
    locking a chosen attack (Klefki, Team Rocket's Murkrow); a Supporter played this turn (Espurr, Hippowdon,
    Heliolisk); Knock Out triggers and answers (Gengar, Togekiss, Pecharunt, Pikachu ex, Mega Hawlucha ex); Knocking
    Out by an effect (Yveltal ex, Team Rocket's Exeggutor); moving Energy (Meowstic, Dewgong, Frosmoth, Azumarill
    ex); counts of counters on filtered Benched Pokémon (Raticate, Cynthia's Spiritomb); deck searches counted by
    heads (Snorlax); names containing a word (Tauros, Rotom); devolving and multiplying counters (Claydol, N's
    Vanilluxe); exact hand counts (Medicham); attack-cost changes (Decidueye ex); and one each for the rest. Mega
    Floette ex waits on healing both sides' Pokémon, and Mega Eelektross ex on an optional discard that needs its
    full count.
  - **C1 so far:** `from_discard` to this Pokémon (the three Regis, Spidops), checked in the batch 008 test.
  - **The first checks:** all 627 tests pass; `--standard --offline` 1,470 of 2,201 complete (66.8%); the stress run 0
    failures, 1,413 of 1,476 played (95.7%). The sheet: 14 cards, all load, the facts agreeing on all 23 written
    parts. C1 now says "the Attacking Pokémon" for Turtonator's Energy discard and joins Mega Skarmory ex's shuffle
    and damage in one sentence (2 more checks in the batch 008 test). Sudowoodo's "2 Transformation Tome" stays
    without "cards": a plural Trainer name would change how committed translations read back.
  - **Reminders (decided 2026-12-10, from the user's read of Mega Skarmory ex):** the Weakness and Resistance reminder
    matters and must be the same on every Pokémon, so C1 now ends every attack whose damage can reach a Benched
    Pokémon with "(Don't apply Weakness and Resistance for Benched Pokémon.)", and every attack with a switch the
    opponent chooses with "(Your opponent chooses the new Active Pokémon.)". The rule itself was already the
    engine's for every card (damage to a Benched Pokémon ignores both); only the written text left it out. 5 checks
    updated in `[card_text]`.
  - **After the fixes:** all tests pass; the fresh sheet has the facts agreeing on all 23 written parts and the words
    the same on 19, Mega Skarmory ex's reminder included.
  - **Signed off (2026-12-10):** the user found the 14 drafts and the 66 engine-list entries right.
- **C3.5.10, batch 010, Pokémon 281–360 (2026-12-10, signed off):** the rest of ASC, PFL, MEG's first and
  BLK's first, 19 drafted and 61 on the engine list, which now has 381 entries.
  - **Drafted (19), with no notes:** Dragonair, Ludicolo, Mega Charizard X ex (PFL, the effects of its MEP printing),
    Pawmot, Cresselia, Brambleghast, Empoleon ex, Bronzong, Ambipom, Exeggcute, Kyogre, Garganacl, Dialga, Serperior
    ex, Volcarona, Alomomola, Munna, Musharna and Landorus. Empoleon ex's Emperor's Stance is `prevent_effects`,
    which the engine limits to the opponent's attacks, as the card does; Hide 'n' Sneak, which also covers
    Abilities, stays on the engine list. Serperior ex's and Garganacl's damage passives stack, as they don't say
    otherwise.
  - **The engine list (61), by what they need:** Energy-in-play count conditions (Suicune, Raikou); being healed this
    turn (Vileplume, Maractus); being promoted this turn (Rayquaza, Mega Lopunny ex); moving random hand cards to the
    deck (Team Rocket's Meowth, Aipom, Houndstone); the opponent's own discard (Sandile, Krokorok); Abilities usable
    only from the Bench (Larry's Komala, Linoone); attaches counted by heads (Mega Audino ex, Smeargle); Knock Out
    answers (Shedinja, Crustle) and lasting shields after a Knock Out (Marshadow); and one each for the rest.
  - **C1 so far:** a `tools_in_play` count for both players (Bronzong), checked in the batch 008 test.
  - **The first checks:** all tests pass; `--standard --offline` 1,489 of 2,201 complete (67.7%); the stress run 0
    failures, 1,419 of 1,495 played (94.9%). The sheet: 19 cards, all load, the facts agreeing on 23 of 25 parts.
    C1 wrote "you may" before a statement (Pawmot's "You may this Pokémon also does…", Brambleghast's "you may your
    opponent's Active Pokémon is now Confused"); a `may` now writes its steps as things to do ("have this Pokémon also
    do…", "make … Confused", "have this attack do … more damage"), drops the shuffle after Energy shuffled into the
    deck (Dialga), and ends with "Then, shuffle your deck." after a search (Musharna, Serperior ex). Also: "has any
    Energy attached" for 1 (Dragonair); "attacks used by your … Pokémon" for a damage passive on yours (Garganacl,
    Serperior ex); and an Energy discard then damage to a chosen Pokémon joined with ", and" for any count
    (Ambipom). Alomomola's `bench_not_full` came out of its draft: the card doesn't print it, and with a full Bench
    the Ability puts nothing there. 6 checks in the batch 008 test. Volcarona keeps the "Once during your turn, you
    may discard … in order to use this Ability." form, the one Delphox prints; its own "You must discard" form says
    the same.
    The new `may` form first broke 3 committed translations (Dondozo ex, Gurdurr, Poliwrath), whose optional bonus
    comes first and are printed "You may do N more damage. If you do, …"; a `may` that starts with its bonus keeps
    that form.
  - **After the fixes:** all 627 tests pass; the fresh sheet has the facts agreeing on 24 of 25 parts (Volcarona's
    cost form, above) and the words the same on 16.
  - **Signed off (2026-12-10):** the user found the 19 drafts and the 61 engine-list entries right.
- **C3.5.11, batch 011, Pokémon 361–440 (2026-12-10, signed off 2026-12-11):** the rest of BLK, WHT, DRI's first and
  JTG's first, 14 drafted and 66 on the engine list, which now has 447 entries.
  - **Drafted (14), with no notes:** Leavanny, Emboar, Sawk, Scrafty, Cynthia's Roserade, Ethan's Quilava, Ethan's
    Typhlosion, Manectric, Zeraora, Team Rocket's Raticate, Team Rocket's Porygon2, Team Rocket's Porygon-Z, Arven's
    Greedent and Lilligant. Sawk's "isn't a Pokémon ex" is `opponent_active_is` `rule_box`, as with Mewtwo ex.
  - **The engine list (66), by what they need:** names containing a word (Team Rocket's Nidoqueen, Koffing, Weezing);
    evolving from the deck (Dwebble, Team Rocket's Pupitar, Team Rocket's Nidorina); using an opponent's attack
    (Zoroark, Ethan's Sudowoodo); reordering the opponent's top cards (Gothorita, Team Rocket's Dottler); healing by
    the damage done (Virizion, Paras); the opponent's own discard (Krookodile, Team Rocket's Porygon); moving Energy
    (Yanmega ex, Team Rocket's Zapdos, Forretress); damage to both Benches (Hippowdon); and one each for the rest.
  - **C1 so far:** damage to one of your own Benched Pokémon (Manectric) and a filtered target (Zeraora's "Benched
    Pokémon ex"), checked in the batch 008 test.
  - **The first checks:** all tests pass; `--standard --offline` 1,503 of 2,201 complete (68.3%); the stress run 0
    failures, 1,428 of 1,509 played (94.6%). The sheet: 14 cards, all load, the facts agreeing on 13 of 16 parts.
    Fixed in C1, with 8 checks: Sawk's "If your opponent's Active Pokémon isn't a Pokémon ex, this attack does
    nothing." before its Weakness sentence; "for each {D} Pokémon you have in play" (Scrafty); "If both of them are
    tails" after 2 coins (Team Rocket's Raticate); a named Trainer is "… card" (Ethan's Adventure, Arven's Sandwich);
    "2 cards", not "2 other cards", for an Ability's discard (Team Rocket's Porygon-Z); an as-often Ability with no
    cost is one sentence, "As often as you like during your turn, you may attach…" (Emboar), which the translator now
    reads too; the Energy discard joined with ", and" for `discard_all_attached_energy` (Zeraora); and "your {G}
    Pokémon and {R} Pokémon" (Lilligant). The Porygon2 and Porygon-Z drafts count Supporters named "Team Rocket", not
    "Team Rocket's", as printed. Porygon-Z keeps the "Once during your turn, you may discard…" form: the Scarlet &
    Violet sets print "You must discard…" first and the Mega Evolution sets don't, and an effects file can't tell them
    apart.
  - **After the fixes:** all tests pass; the fresh sheet has the facts agreeing on 15 of 16 parts (Porygon-Z's cost
    form, above) and the words the same on 15.
  - **Signed off (2026-12-11):** the user found the 14 drafts and the 66 engine-list entries right.
- **C3.5.12, batch 012, Pokémon 441–520 (2026-12-11, signed off):** the rest of JTG, PRE's and SSP's
  first, 10 drafted and 70 on the engine list, which now has 517 entries.
  - **Drafted (10), with no notes:** Articuno, Bronzong, Regigigas, Duskull, Shiinotic, Zarude, Paldean Tauros (Fire),
    Victini, Skeledirge and Black Kyurem ex.
  - **The engine list (70), by what they need:** moving this Pokémon's Energy to the Bench (Volcanion ex, Iron Thorns
    ex, Shaymin, Castform Sunny Form, Kilowattrel); the opponent's Energy to their hand (Octillery, Slowking, Paldean
    Tauros (Water)); Knocking Out by an effect (Iono's Electrode, Glaceon ex, Dusclops, Dusknoir); evolving from the
    deck (Exeggcute, Vivillon); a deck-size condition (Rabsca, Wo-Chien); a Retreat Cost count (Grimmsnarl, Iron
    Bundle); a Bench condition naming two Pokémon (Metagross, Mesprit); a condition on last turn's attack (Weezing,
    Miltank); and one each for the rest.
  - **C1 so far:** "All of your Pokémon take N less damage from attacks from your opponent's Pokémon" for a
    `damage_taken` passive on yours (Bronzong), checked in the batch 008 test.
  - **The first checks:** all tests pass; `--standard --offline` 1,513 of 2,201 complete (68.7%); the stress run 0
    failures, 1,439 of 1,519 played (94.7%). The sheet: 10 cards, all load, the facts agreeing on all 14 parts and
    the words the same on 10. Fixed in C1, with 4 checks: a once-a-turn Ability that starts with a Special Condition
    is "you may make your opponent's Active Pokémon Asleep" (Shiinotic); a condition on the opponent's Active then a
    Special Condition is "it is now Paralyzed" (Black Kyurem ex); Energy put into the hand for a bonus is "… into your
    hand to have this attack do …" (Zarude); and a `prevent_effects` passive ends with the reminder "(Damage is not an
    effect.)" (Skeledirge, and Empoleon ex from batch 010), which the translator now strips like the others.
  - **After the fixes:** all tests pass; the fresh sheet has the facts agreeing on all 14 parts and the words the same
    on all 14, the first batch with every written part matching its card.
  - **Signed off (2026-12-11):** the user found the 10 drafts and the 70 engine-list entries right.
- **C3.5.13, batch 013, Pokémon 521–600 (2026-12-11, signed off):** the rest of SSP, SCR, SFA and TWM's
  first, 8 drafted and 72 on the engine list, which now has 589 entries.
  - **Drafted (8):** Landorus, Passimian, Turtonator, Maushold, Charjabug, Diancie, Zoroark and Bewear.
    The `in_play` and `energy_in_play` counts apply their filters on either side, which Passimian, Zoroark and
    Diancie use.
  - **Flygon ex moved to the engine list:** its first draft didn't load. Sonic Peridot has no base damage, and the
    ignore steps count as changing damage, which needs a `damage` step; even with one, the ignore applies to the main
    hit, not to `damage_to`. The first checks ran with it failing to load; they need running again.
  - **Orthworm ex moved to the engine list:** the sheet wrote "if this Pokémon is in the Active Spot and is damaged",
    and the engine's `damaged_by_attack` trigger does fire only for the Active Pokémon; the card answers damage on
    the Bench too.
  - **C1 from the sheet:** "Discard an Energy from your opponent's Active Pokémon ex." (Turtonator), with a check.
    Zoroark's count says "Pokémon ex" where the card says "Pokémon ex and Pokémon V"; with no V in Standard, it's left.
  - **The checks:** a first `ctest` ran while the drafts were being removed and failed on Flygon ex; a second ran before
    `--standard` had cleared the reprints' `same_as` links to the removed drafts (SCR-162 to Orthworm ex, SSP-222 to
    Flygon ex) and failed 9 tests. After `--standard`: all tests pass; 1,521 of 2,201 complete (69.1%); the stress run
    0 failures, 1,444 of 1,527 played (94.6%). The sheet: 8 cards, all load, the facts agreeing on all 10 parts and the
    words the same on 9 (Zoroark, above). When a draft is removed, `--standard` runs before `ctest`.
  - **Signed off (2026-12-11):** the user found the 8 drafts and the 72 engine-list entries right.
- **C3.5.14, batch 014, Pokémon 601–674 (2026-12-11, signed off):** the rest of TWM and TEF, the last of
  the worklist's Pokémon, 11 drafted and 63 on the engine list, which now has 652 entries.
  - **Drafted (11), with no notes:** Froakie, Girafarig, Farigiraf, Slurpuff, Varoom, Chansey, Torterra ex, Shaymin,
    Grubbin, Centiskorch and Cinccino. Shaymin's "Benched Pokémon ex or Benched Pokémon V" is `rule_box`, as with
    Zeraora.
  - **The engine list (63), by what they need:** revealing the opponent's hand (Shinx, Luxray ex, Hoothoot,
    Lickitung); shuffling a Pokémon into its deck (Illumise, Chimecho, Shiftry); moving random hand cards to the deck
    (Snorunt, Ambipom); attack cost changes (Conkeldurr, Incineroar ex); a first-turn-only attack (Illumise, Scream
    Tail ex); a Stadium condition (Chi-Yu, Ting-Lu); healing by the damage done (Trevenant); and one each for the
    rest.
  - **The first checks:** all tests pass; the stress run 0 failures, 1,457 of 1,538 played (94.7%). The sheet: 11
    cards, all load, the facts agreeing on all 15 parts and the words the same on 12. Fixed in C1, with 2 checks:
    "If your opponent's Active Pokémon isn't Burned, this attack does nothing." (Centiskorch) and "Special Energy card
    attached to this Pokémon" (Cinccino). Shaymin's "or Benched Pokémon V" is left, as with Zoroark, and Slurpuff's
    printed text has a double space.
  - **After the fixes:** all tests pass; the fresh sheet has the facts agreeing on all 15 parts and the words the same
    on 14 (Shaymin, above; the facts check ignores Slurpuff's double space).
  - **Signed off (2026-12-11):** the user found the 11 drafts and the 63 engine-list entries right. Every Pokémon on
    the worklist now has an effects file or an engine-list entry.
- **A dead-file sweep (2026-12-11),** before the engine slices. Every source file is built and every header included;
  every doc has its source or topic; every data file is read by code, tests or the docs (archetype variants by
  folder, the weight files as the evaluation lab's set); every effects file is a card in the pool. The only dead files
  were two effects files copied onto a reprint with the same rules: `POR-81` (Poké Pad, as `ASC-198`) and `DLR-95`
  (Legendary Pyroduct, as `DLR-94`). They were kept: removing them gains little, and the branch is merged to main
  instead to keep its diff small. The branch's size is the card data: 1,122 effects files and the batch files.
- **C3.6, the first engine slice: evolving from the deck (2026-12-11).** The engine list's most common need, with
  Knocking Out by an effect: "search your deck for a card that evolves from this Pokémon and put it onto this Pokémon
  to evolve it. Then, shuffle your deck." The rules, before any code:
  - **One op, `evolve_from_deck`:** `"on": "self"` evolves the Pokémon using it; otherwise its targets are chosen as
    `damage_to`'s are, from your own Pokémon (`each`, `on`, `targets`, `up_to`, `target`). For each target, you may
    take 1 card from your deck that evolves from it and put it on it; then the deck is shuffled (`"shuffle": false`
    leaves that to a later step).
  - **The evolving rules hold:** only a card the target could evolve into from the hand is offered: not on the
    first turns, not on a Pokémon put into play or evolved this turn, and the card must name the target's top card
    as what it evolves from. A card that prints an exception (Exeggcute's first turn, TEF-160's "played this turn")
    needs more, and stays on the engine list.
  - **It's an evolution, not a play from the hand:** the Pokémon keeps its cards and damage, loses its Special
    Conditions and the effects on it, and counts as evolved this turn; but no "when you play this Pokémon from your
    hand to evolve" Ability answers it, as none should.
  - **Searching shows the deck to you,** as any search does; the evolved Pokémon is in play, so both players see it.
  - **The cards it unblocks:** the five Ascension attacks (DLR-49, ASC-85, DRI-11, DRI-95, TWM-135), BLK-38's one
    chosen Pokémon, SSP-7's and SVP-212's whole Bench, and DRI-115's as many as 2 Darkness Pokémon. Exeggcute,
    Pidove's Ability (an HP condition), TEF-160 and SCR-136 need more and stay listed.
  - **Signed off. Done, built and tested (all tests pass; review sheet 11/11 facts and words; sim 0 failures, 1,456/1,547 played; 70.0% complete):** `evolve_from_deck` in the compiler (`Zone::Self` for the Pokémon
    using it, `Zone::TargetEvolution` for evolving the target), the interpreter (only cards `can_evolve_into` the
    target are offered; the evolving is Rare Candy's without the `Evolved` event), C1's wordings for self, 1 of your
    Pokémon, each Benched Pokémon and "choose up to N", 2 engine tests and 4 wording checks. The 9 cards are batch
    015 (SVP-212's Evo-Lariat drafted with them), off the engine list, which now has 643 entries.
  - **The engine list (70), by what they need:** revealing the opponent's hand (Espurr, Drowzee); Knocking Out by an
    effect (Annihilape, Alolan Exeggutor ex, Haxorus); an attack cost change (Grapploct, Veluza, Kyurem); a condition
    on last turn's attack (Koraidon, Falinks); a condition on a Supporter played this turn (Crobat, Malamar); an
    Energy-count comparison (Flamigo ex, Swalot); counters up to a remaining HP (Palossand ex, Medicham ex);
    prevention of Trainer effects (Rhyperior, Fraxure); healing by the damage done (Iron Moth); and one each for the
    rest.
- **C3.7, the second engine slice: Knocking Out by an effect (2026-12-11).** Cards that Knock Out a Pokémon with no
  damage: "Both Active Pokémon are Knocked Out", "Knock Out 1 of your opponent's Pokémon", "If you use this Ability,
  this Pokémon is Knocked Out." The rules, before any code:
  - **One op, `knock_out`:** its targets are chosen as `damage_to`'s are (`on`, `player`, `targets`, `up_to`, `each`,
    `target`; your opponent's unless said), or `"on": "self"` for the Pokémon using it, or `"on": "both_active"` for
    your opponent's Active Pokémon and this one. Attacks and Abilities may use it.
  - **A Knock Out by an effect is a Knock Out:** the Pokémon is marked, and the engine's usual Knock Out step after the
    attack, Ability or Trainer discards it with its cards, gives up its Prize cards, asks for a new Active Pokémon and
    checks for a winner, as it does for damage. Its HP and damage counters don't matter; a Pokémon whose HP is raised
    later in the same effect is still Knocked Out.
  - **It is an effect of the attack,** not damage: a Pokémon protected from the effects of attacks can't be chosen and
    isn't Knocked Out; protection from damage doesn't stop it. A Knock Out during an attack counts as one by the
    attack, as damage counters placed by an attack already do.
  - **Your own Pokémon Knocked Out gives your opponent Prize cards,** as the rules say, even by your own Ability.
  - **"Affected by a Special Condition":** `opponent_active_has` also takes `"any"`, for Mega Darkrai ex.
  - **The cards it unblocks:** Annihilape (SSP-100), Haxorus (BLK-70), Iono's Electrode (JTG-48), Team Rocket's
    Exeggutor (ASC-78), Dusclops and Dusknoir (PRE-36, PRE-37), Magneton (SVP-153) and Mega Darkrai ex (MEP-90).
    Cards that also need a test on a Pokémon's state stay listed: Haxorus SFA-46 (Special Energy attached), Yveltal ex
    POR-53 (HP left), Glaceon ex PRE-26 and Mega Absol ex MEG-86 (exactly 6 damage counters), Hydrapple DRI-18 (a
    discard of 6 it must make), Inteleon MEP-2 (the lowest HP left), Gengar ex 30C-90 (a Knock Out trigger) and
    Alolan Exeggutor ex SSP-133 (attaching any number from the hand).
  - **Signed off. Done, built and tested (all tests pass; review sheet 13/13 facts and words; sim 0 failures, 1,462/1,555 played; 70.4% complete):** `knock_out` in the compiler (`Op::KnockOutTargets`; `"on": "self"`
    shares `evolve_from_deck`'s `Zone::Self` choice), a `knocked_out` mark on `PokemonInPlay` that the Knock Out check
    reads beside HP (and the planner's state hash), `opponent_active_has: "any"`, C1's wordings (with "This Pokémon does
    N damage to itself" for an attack that does no damage, and "If all of them are heads"), 2 engine tests and 6 wording
    checks. The 8 cards are batch 016, off the engine list, which now has 635 entries.
- **C3.8, the third engine slice: revealing the opponent's hand (2026-12-11).** "Your opponent reveals their hand",
  alone or followed by something done with what's found there. The rules, before any code:
  - **`reveal_hand`:** your opponent's hand is shown to you. Nothing moves; you now know where each of those cards is
    (the knowledge the observation already reads), until one is shuffled into a deck, as any card you've seen.
  - **`from_opponent_hand`:** reveals the hand, then you choose cards from it matching `filter`, `count` of them (1),
    `up_to` that many, `any` number, or `all` of them, and they go `to` the owner's discard pile (`"discard"`), the
    bottom of their deck (`"deck_bottom"`; you know where they are) or their Bench (`"bench"`,
    Basic Pokémon only, as many as fit there; they're put into play this turn). A "choose" with nothing that matches
    does nothing; the hand is still revealed.
  - **Counting what's there:** the `hand` count takes a `filter` and `"player": "opponent"` ("for each Energy card you
    find there", "for each card in your opponent's hand"), and `draw` takes `for_each` ("draw a card for each …").
  - **No shield:** protection from the effects of attacks guards Pokémon, not a hand, so it stops none of this.
  - **The cards it unblocks (20):** the reveal-only attacks (SVP-185, 30C-26, BLK-71, SSP-84, SFA-16, TWM-66, TEF-126);
    discarding (PRE-136 Eri, TWM-68, SSP-61), the bottom of the deck (POR-73 Energy Swatter, 30C-116, JTG-96) and the
    Bench (TEF-124, WHT-64, SVP-183); counting (CRI-77 Emma, ASC-13, WHT-5, JTG-58). Revealing your own hand (MEP-67,
    DLR-83), one card per heads shuffled into their deck (CRI-71), the opponent's own discard and hand-size conditions
    (BLK-59, SCR-84) and Mega Absol ex (MEG-86, a state test) stay listed.
  - **Signed off. Done, built and tested (all tests pass; sim 0 failures, 1,504/1,575 played; 71.3% complete):** `reveal_hand` and `from_opponent_hand` in the compiler
    (`Op::RevealHand`, `Zone::OpponentHand`, `Zone::DeckBottom`), the interpreter (revealing shows each card to you; a
    Basic Pokémon moved to the Bench goes onto its owner's Bench, within their Bench space), `draw` with `for_each`, the
    `hand` count's filter, C1's wordings, 3 engine tests and 8 wording checks. Review sheet: facts 25/25, words 18;
    Mandibuzz's once-a-turn reveal now reads "you may use this Ability. Your opponent reveals…". The other 6 print the
    same effect in other words ("Your opponent reveals their hand. Discard…" against "…, and you discard…"). The 20 cards are batch 017,
    off the engine list, which now has 615 entries.
- **C3.9, the fourth engine slice: attack cost changes (2026-12-11).** "Attacks used by this Pokémon cost {C} less for
  each …", "ignore all Colorless Energy in the costs of attacks", "this Pokémon can use the Double-Edge attack for
  {P}". The rules, before any code:
  - **One modifier, `attack_cost`,** in a passive (an Ability, a Tool, a Stadium) or on an attack itself
    (`cost_change`, for "this attack can be used for {D}"). It may name one `attack`, and it may hold conditions
    (`if`) that must all hold for the holder's owner, with the holder as "this Pokémon".
  - **What it does to the printed cost:** `add` Colorless (more, or less down to none of them), or `per` Colorless for
    each of a count (`for_each`), `less_any` Energy of any type, `ignore` `"colorless"` or `"all"`, or a whole new
    `cost`. A new cost is taken first, then ignoring, then the Colorless and any-type changes. A cost never goes below
    nothing, and only Colorless symbols are taken off by a Colorless reduction.
  - **Where it counts:** every check of whether an attack can be paid for goes through the one cost the rules give
    (`rules::attack_cost`), so the legal moves, the agents and the engine all see the changed cost. What the attack
    does doesn't change; "extra Energy beyond this attack's cost" still reads the printed cost.
  - **New conditions:** `opponent_discard_has` (a filter), `opponent_hand_exactly` (N), `hands_equal`, and
    `self_affected` (this Pokémon has a Special Condition).
  - **The cards it unblocks (19):** Food Prep (SVP-134, SCR-45), Seasoned Skill (SVP-177), Hustle Play (TEF-34), the
    four Incarnate Solidarity Pokémon (DLR-35, DLR-48, DLR-54, DLR-85), Sniper's Eye (POR-12), Tuning Echo (JTG-128),
    Glistening Bubbles (SSP-74), Plasma Bane (SFA-47), Counter Gain (ASC-186), Hop's Choice Band (JTG-148), Sparkling
    Crystal (PRE-129), Nighttime Mine (ASC-197), and the attacks Cutting Riposte (MEG-85), Raging Tentacles (SSP-113)
    and Gutsy Swing (TWM-105).
  - **Signed off. Done, built and tested (all tests pass; sim 0 failures, 1,489/1,594 played):** `Modifies::AttackCost` with its fields on `Modifier` (`attack`,
    `conditions`, `per` and `count`, `less_any`, `ignore`, `cost`), an attack's `cost_change` (loaded, written back and
    compiled as passives on its own Pokémon; an attack with only that isn't missing effects), `rules::attack_cost`
    applying them (conditions and counts through the interpreter's `holds_for` and `count_for`), the four conditions,
    C1's wordings, 1 engine test and 1 wording test (Hop's Choice Band's cost and damage joined in one sentence, as
    printed). Review sheet: facts 32/32, words 29 (Decidueye ex's "{C} Energy", Kyurem's two sentences, Enamorus's
    markup). The 19 cards are batch 018, off the engine list, which now has 596
    entries.
- **C3.10, the fifth engine slice: conditions and counts (2026-12-11).** Small additions that each unblock a few
  cards. The rules, before any code:
  - **The Supporter played this turn:** the turn remembers which Supporter its player played from their hand. The
    condition `supporter_played` (a filter, `{}` for any) holds when there is one and it matches. A Supporter's effect
    used some other way doesn't count, as the cards say "from your hand".
  - **Retreat Cost:** the count `retreat_cost` is that player's Active Pokémon's Retreat Cost as the rules give it,
    changes included (`"player": "opponent"` for theirs); the conditions `opponent_retreat_at_least` and
    `opponent_retreat_at_most` (N) test it.
  - **Conditions on every passive:** a passive may hold `if` conditions, for any thing it modifies. They hold for the
    card's owner, with the Pokémon the passive applies to as "this Pokémon" (so a passive on all your Pokémon tests
    each one). New conditions: `opponent_in_play_has` (a filter), `self_no_energy`, and `self_hp_at_most` (N, the HP
    left).
  - **Your opponent's Active Pokémon's Retreat Cost is {C} more** (`retreat_cost` on `opponents` with `target_active`)
    is already in the engine; its words are added.
  - **The cards it unblocks (20):** Team Rocket's Factory (ASC-203), Community Center (TWM-146), Espurr (CRI-36),
    Hippowdon (POR-40), Heliolisk (ASC-64), Team Rocket's Kangaskhan ex (ASC-162), Crobat (SFA-29); Marshadow (PBL-40),
    Grimmsnarl (JTG-73), Throh (BLK-50), Iron Bundle (SSP-55), Mega Chandelure ex (PBL-38), Ariados (TWM-5); Carnivine
    (CRI-4), Talonflame (SCR-123); Wimpod (DLR-10), Ethan's Magcargo (ASC-24), Charmander (PFL-11), Rescue Board
    (PRE-126) and Archaludon (PRE-70). Ancient and Future Supporters (PRE-55, TEF-80), Malamar's gust that needs the
    Supporter (SFA-34), Roxie's Performance (CRI-81), Goodra (MEP-77) and Palafin (TWM-60) stay listed.
  - **Signed off. Done, built and tested (all tests pass; sim 0 failures, 1,501/1,614 played):** `TurnFlags::supporter` (set by playing a Supporter, in the planner's
    state hash), the `retreat_cost` count, the six conditions, `if` compiled for every passive and tested in
    `applies` on the Pokémon each one applies to (C3.9's cost changes now read "this Pokémon" the same way), C1's
    wordings, 2 engine tests and 10 wording checks. The 20 cards are batch 019 (Crobat's Poison Fang drafted with it),
    off the engine list, which now has 576 entries.
  - **Sim fix:** the first sim failed 1 game ("FixedVector is full"). Precious Trolley put 4 Basic Pokémon on the Bench
    under Risky Ruins, and each one queued a trigger, past the stack of 4 running effects. The stack now holds
    `kMaxBenchSize + 4`, with a test (Trolley filling the Bench under the Stadium). This was an old limit, not part of
    this slice.
  - **Review sheet (first run):** facts 27/27, words 23. The Abilities and Stadiums print "from your hand this turn"
    without "during", as the attacks do; C1 now writes it that way for a requirement. Heliolisk prints "you may use
    this Ability." before its search; ours joins them, with the same facts.
    Re-run: facts 27/27, words 26 (Heliolisk the one left).
- **C3.11, the sixth engine slice: filters and counts (2026-12-12).** The rules, before any code:
  - **Ancient and Future:** a label printed on the card, which TCGdex doesn't give and the text never says. The
    corrections file lists the TCGdex ids under `tags`; the importer writes `"tags": ["ancient"]` (or `"future"`)
    into our card format, and updates the tags of cards already written. The filters `ancient` and `future` match it.
    The list has every printing of the Paradox Pokémon in the pool (Great Tusk to Raging Bolt, Iron Treads to Iron
    Crown), Koraidon SVP-91 and TEF-119, Miraidon SVP-92 and TEF-121, Awakening Drum, Explorer's Guidance and Reboot
    Pod. **Left off until checked:** the other Koraidon and Miraidon printings (ex included), Hand Trimmer and Heavy
    Baton.
  - **A word in the name:** the filter `name_has` matches a name with that text anywhere ("Team Rocket's Koffing" has
    "Koffing").
  - **The Benched count takes a filter** ("for each Stage 2 Pokémon on your Bench", "of your Benched Charjabug").
  - **The cards it unblocks (13):** Awakening Drum (TEF-141), Koraidon (SVP-91), Miraidon (SVP-92), Roaring Moon
    (PRE-65), Slither Wing (SFA-26), Scream Tail (TEF-77), Great Tusk (PRE-55), Rotom (ASC-92), Team Rocket's
    Nidoqueen (DRI-116), Team Rocket's Koffing (DRI-125), Team Rocket's Weezing (DRI-126), Mamoswine ex (JTG-79) and
    Vikavolt (TEF-56). Reboot Pod, Iron Thorns, Iron Crown ex, Flutter Mane, Iron Moth, the Bug Out cards, Igglybuff,
    Relicanth and the Tauros stay listed for what else they need.
  - **Signed off. Done, built and tested (all tests pass; sim 0 failures, 1,533/1,627 played):** `CardDef::ancient` and `future` with the `tags` key, the corrections
    `tags` list, the two filters and `name_has`, the Benched count's filter, C1's wordings, 2 tests (filters and tags;
    the Benched count) and 7 wording checks. The 13 cards are batch 020, off the engine list, which now has 563
    entries.
  - **First run:** two tests failed. The Benched-count test benched a Stage 2 on its own (fixed in the test), and the
    import read a test's placeholder file as a card (it now skips a file it can't read). Then all tests passed; the
    import tagged 79 cards; sim 0 failures, 1,533/1,627 played. Review sheet: facts 16/17, words 15. Great Tusk's
    second discard reads "discard 3 more cards in this way", as printed (the facts check had counted it as different),
    and a damaged-by-attack Ability with several steps keeps "Then, shuffle your deck." apart (Team Rocket's Koffing),
    with a wording check.
    Re-run: all tests pass; facts 17/17, words 17/17.
- **C3.12, the seventh engine slice: Knock Out reactions (2026-12-12).** The rules, before any code:
  - **When it's decided:** a Pokémon is "Knocked Out by damage from an attack" at the moment the attack's damage
    leaves it with no HP left, having had some before. The reactions happen then, while the attack goes on, and the
    usual Knock Out step after the attack discards it and gives up its Prize cards. The same goes for damage from
    `damage_to`, on the Active Pokémon or the Bench.
  - **Not Knocked Out** (`"modify": "survive_knock_out"`, a passive): if it would be Knocked Out that way, its
    remaining HP becomes 10 instead. `if_full_hp` needs it to have had no damage counters before the damage;
    `flip` needs heads; `from_opponent` needs the attack to be the opponent's; `discard` discards the Tool it's on
    afterwards (Survival Brace). Only the first such passive that applies is used.
  - **Reactions to a Knock Out** (the trigger `knocked_out_by_attack`): when one of the opponent's attacks Knocks
    Out a Pokémon that way, its Abilities with this trigger run (an Active-only one only if it was Active), then the
    Tool attached to it, if that Tool has this trigger. They run for the Pokémon's owner, with "the Attacking
    Pokémon" as the opponent's Active Pokémon, before the Knock Out step. No new event is raised.
  - **The cards it unblocks (8):** Pikachu ex (ASC-57), Crustle (BLK-52), Annihilape (PBL-41), Mega Hawlucha ex
    (ASC-116), Survival Brace (TWM-164), Maractus (JTG-8), Amulet of Hope (SSP-162) and Gengar ex (30C-90). The
    Miraidon (Energy to the Bench), Flygon, Huntail, Togekiss, Gengar (to the hand), Shedinja, Munkidori ex,
    Pecharunt and Heavy Baton stay listed for what else they need.
  - **Signed off. Done, built and tested (all tests pass; sim 0 failures, 1,530/1,635 played):** `Modifies::SurviveKnockOut` with its four fields,
    `rules::knock_out_survival`, `Trigger::KnockedOutByAttack` for Abilities and Tools (a Tool with a trigger now
    compiles its effects), `detail::take_attack_damage` for the `Damage` step and `damage_to`, C1's wordings ("the
    Attacking Pokémon" in a reaction), 3 engine tests, a wording test and the language examples. The 8 cards are
    batch 021, off the engine list, which now has 555 entries.
  - **First run:** 94 tests failed: the old check that a passive has "add" or "set" stopped `survive_knock_out`
    loading (as with `attack_cost` in C3.9); it's exempt now. Then all tests passed; sim 0 failures, 1,530/1,635
    played. Review sheet: facts 14/14, words 11. Mega Hawlucha ex's discard now reads "Then, discard that Stadium."
    after the Stadium condition, with a wording check. Annihilape and Gengar ex print "Place … damage counters",
    where the other sets' "put" is kept.
    Re-run: all tests pass; facts 14/14, words 12 (the two "Place" printings).
- **C3.13, the eighth engine slice: HP left (2026-12-12).** The rules, before any code:
  - **Filters on a Pokémon's state:** `hp_left_at_most` (N: its remaining HP, changes included, is N or less),
    `damage_counters` (exactly N on it) and `has_special_energy` (a Special Energy attached). A card in a deck or a
    hand has no state, so they match only Pokémon in play: wherever effects choose, count or test Pokémon in play,
    the engine now matches the Pokémon, not only its card.
  - **Damage counters until an HP left** (`counters_to` with `until_hp`): each target gets as many counters as
    leave it N HP, and none if it has N or less already.
  - **The cards it unblocks (11):** Bianca's Devotion (TEF-142), Weavile (MEP-21), Ledian (SVP-133), Yveltal ex
    (POR-53), Glaceon ex (PRE-26), Mega Absol ex (MEG-86), Haxorus (SFA-46), Hisuian Zoroark (30C-123), Palossand
    ex (SSP-91), Medicham ex (SCR-80) and Scolipede (TWM-117). Inteleon (the least HP in play), Toxtricity,
    Hydrapple and Alolan Exeggutor ex stay listed for what else they need.
  - **Signed off. Done, built and tested (all tests pass; sim 0 failures, 1,537/1,646 played):** the three state filters, `detail::matches_pokemon` used for every
    Pokémon in play the interpreter chooses, counts or tests, `counters_to`'s `until_hp`, C1's wordings, an engine
    test, 3 wording checks and the language examples. The 11 cards are batch 022, off the engine list, which now has
    544 entries.
  - **First run:** all tests pass; the import counts 1,640 complete cards (74.5%); sim 0 failures, 1,537/1,646
    played. Review sheet: facts 17/17, words 15, and Ledian's switch wasn't written: "switch in 1 of your opponent's
    Benched Pokémon that has 90 HP or less remaining" now is, with a wording check. Mega Absol ex prints "that
    Pokémon is Knocked Out" where Haxorus prints "it is"; Hisuian Zoroark prints "Place".
    Re-run: all tests pass; facts 18/18, words 16 (those two printings).
- **C3.14, the ninth engine slice: small turn additions (2026-12-12).** The rules, before any code:
  - **Your turn ends** (`end_turn`): once the card or Ability that says so has finished (the Trainer discarded),
    the turn goes on to its end as after an attack, with no attack. Only on the player's own turn, from the main
    phase.
  - **Evolved this turn** (`self_evolved_from`, a name): this Pokémon became what it is this turn by evolving from
    a Pokémon of that name, the card just under it. Rare Candy from a Basic doesn't count as from the Stage 1.
  - **Bench-only Abilities** (`bench_only`): offered only while the Pokémon is on the Bench, as `active_only` is
    only in the Active Spot.
  - **Energy to a Benched Pokémon** (`move_attached_energy` with `"to": "bench"`): choose that many Energy attached
    to this Pokémon and 1 of your Benched Pokémon, and move them there. With no Benched Pokémon, nothing moves.
  - **The cards it unblocks (14):** Misty's Vitality (PBL-80), Boxed Order (TEF-143), Lumiose City (POR-77),
    Kilowattrel (DLR-41), Magnezone (MEG-47), Misty's Starmie (DRI-47), Gholdengo (SSP-131), Solgaleo (30C-105),
    Larry's Komala (ASC-175), Linoone (PFL-82), Meowscarada (JTG-18), Volcanion ex (JTG-31), Shaymin (PRE-87) and
    Castform Sunny Form (SSP-20), if their other parts are already in the engine. Celebratory Fanfare (the end only
    if it healed), Salazzle (the opponent's own discard), Misty's Psyduck, Kilowattrel SSP-67 (in any way you like),
    Iron Thorns ex and Iron Treads stay listed.
  - **Signed off. Done, built and tested (all tests pass; sim 0 failures, 1,558/1,660 played):** `end_turn` (a turn flag; the turn ends when a Trainer or Ability
    has finished from the main phase), `self_evolved_from`, `bench_only`, and `move_attached_energy` to the Bench (a
    destination step limited to your other Benched Pokémon), with C1's wordings. Tests: Bench only and the Energy
    move in `[abilities]`, ending the turn and evolved-from in `[custom]`, 2 wording checks. The 14 cards are batch
    023, off the engine list, which now has 530 entries.
  - **First run:** all tests pass; the import counts 1,654 complete cards (75.1%); sim 0 failures, 1,558/1,660
    played. Review sheet: facts 20/21, words 19. Larry's Komala attached to any of your Pokémon behind an "Active is
    Larry's" requirement; now its `attach_to` is `on` the Active with a Larry's `target` and no requirement, written
    "to your Active Larry's Pokémon", with a wording check. Solgaleo's "Metal" for {M} is the printing's own.
    Re-run: all tests pass; facts 21/21, words 20 (Solgaleo).
- **C3.15, the tenth engine slice: attack follow-ups (2026-12-13).** The rules, before any code:
  - **Healing by the damage done** (`heal_self` with `"same_as_damage": true`): heal from this Pokémon as much damage
    as this attack's damage step put on the opponent's Active, after Weakness, Resistance and prevention. None was
    done, none is healed.
  - **The opponent's own discard** (`opponent_discards`, `count`): your opponent chooses that many cards from their
    hand and discards them, or all of them if they have fewer. You don't see their hand.
  - **The bottom of the deck** (`look_at_top` with `"bottom": true`): the same look, at the bottom cards; the rest
    are shuffled back.
  - **The opponent's Energy** (`move_energy` with `"player": "opponent"`, `on`, `"to": "bench"`): you choose 1 of
    their Pokémon with Energy (or their Active), one of its Energy, and another of their Pokémon (or 1 of their
    Benched Pokémon) to move it to.
  - **A hand-size condition** (`opponent_hand_at_most`) for Krookodile.
  - **The cards it unblocks (13):** Dusk Ball (SSP-175), Virizion (WHT-10), Paras (JTG-4), Volcarona (SSP-25),
    Trevenant (TWM-13), Sandile (BLK-57), Krokorok (BLK-58), Krookodile (BLK-59), Team Rocket's Porygon (DRI-153),
    Salazzle (ASC-35), Meowstic (CRI-37), Elgyem (BLK-40) and Team Rocket's Zapdos (DRI-70). Bug Out (4 cards),
    Jellicent, Iron Moth (damage from Ancient Pokémon) and Gengar ex (its trigger) stay listed.
  - **Signed off. Done, built and tested (all tests pass):** `deal_attack_damage` returns what it did, kept as the run's
    `dealt`; `heal_self`'s `same_as_damage`; `opponent_discards` (a card choice the opponent makes);
    `look_at_top`'s `bottom`; `move_energy` for the opponent's Pokémon (the destination step follows the
    `player`); `opponent_hand_at_most`; C1's wordings. Tests: 4 in `[damage_effects]`, 3 wording checks, the
    language examples. The 13 cards are batch 024, off the engine list, which now has 517 entries.
  - **First run:** 2 of the new tests failed. `move_energy` `on` the Active asked to choose the one Active; it now
    takes it with no choice, as other effects on the Active do. The discard test counted the hand after the
    opponent's next draw; it now counts the discard pile.
  - **Second run:** all tests pass. Review sheet: facts 17/18, words 16. Salazzle's "2 more cards" was written "2
    cards from their hand", a place the printing doesn't have; a discard of the opponent's after one is now "N more
    cards", with a wording check. Virizion's "can't use attacks" is the printing's own words for `cant_attack`.
    Re-run: all tests pass; facts 18/18, words 17 (Virizion); no failed sim game saved.
- **C3.16, the eleventh engine slice: a larger batch of small pieces (2026-12-13).** From here slices take many small
  groups at once, to get through the 517 cards left faster. The rules, before any code:
  - **Conditions:** `count_at_least` (any count, at least N: Energy in play, Energy cards in the discard pile);
    `energy_vs_opponent_active` (`"same"` or `"more"` Energy attached than the opponent's Active);
    `opponent_active_affected` (it has any Special Condition); `self_healed` (this Pokémon was healed this turn: any
    effect that took damage counters off it); `self_used_last_turn` (this Pokémon used the named attack during your
    last turn); `other_used_last_turn` (another of your Pokémon matching a filter attacked during your last turn);
    `stadium_in_play` can name a filter for the Stadium.
  - **A filter and a count:** `damaged` (has any damage counters); `benched_damage_counters` (the counters on your
    Benched Pokémon matching a filter).
  - **Ops:** `recover` (this Pokémon, or the Pokémon the effect chose, recovers from all Special Conditions);
    `opponent_energy_to_hand` (Energy attached to the opponent's chosen Pokémon goes to their hand);
    `discard_random` `"to": "deck"` (the random cards are revealed and shuffled into their deck); `look_at_top`
    `"rest": "top"` (the cards not taken stay where they were); `discard_from_hand` `up_to`; `search_deck`
    `for_each` (up to that many); `damage_to` `"player": "each"` (both Benches, the opponent's first).
  - **A passive:** `special_condition_immune` can name one `condition` ("This Pokémon can't be Confused").
  - **The cards it unblocks (51):** Tornadus (SVP-210), Keldeo (CRI-19), Frosmoth (ASC-53), Entei (ASC-25), Suicune
    (PFL-26), Raikou (MEG-48), Chandelure (WHT-18), Medicham (DRI-100), Flamigo ex (SSP-160), Swalot (SCR-92),
    Skarmory (PBL-60), Mawile (POR-32), Team Rocket's Honchkrow (ASC-127), Pikachu (30C-42), Snorlax (POR-63),
    Gholdengo (MEG-99), Meowscarada ex (DLR-14), Excadrill ex (BLK-46), Hippowdon (DRI-106), Gloom (PFL-2), Emolga
    (TWM-69), Amoonguss (BLK-11), Mismagius (ASC-86), Pikachu (30C-46), Pokémon Center Lady (MEG-123), Slowpoke
    (MEP-86), Hoothoot (PRE-77), Octillery (JTG-34), Slowking (PRE-19), Paldean Tauros (SSP-39), Unfezant (TEF-135),
    Team Rocket's Meowth (ASC-161), Aipom (PFL-78), Rotom (DRI-77), Snorunt (TWM-51), Houndstone (MEG-66), Ambipom
    (TWM-138), Litwick (WHT-16), Rockruff (JTG-84), Morpeko (TWM-72), Lurantis ex (PBL-4), Vileplume (PFL-3),
    Maractus (BLK-8), Weezing (JTG-92), Falinks (SCR-88), Koraidon (SSP-116), Raticate (POR-61), Cynthia's
    Spiritomb (ASC-133), Gigalith (WHT-48), Kyogre (DLR-26) and Groudon (DLR-53), where their other parts are
    already in the engine; any that aren't stay listed.
  - **Signed off. Done, built and tested (all tests pass):** the six conditions and the Stadium filter, `damaged`,
    `benched_damage_counters`, `recover`, `opponent_energy_to_hand`, the new options on `discard_random`,
    `look_at_top`, `discard_from_hand`, `search_deck` and `damage_to`, one-condition immunity (a Pokémon's
    `healed_turn` records healing), C1's wordings. Tests: 5 in `[damage_effects]`, 2 in `[custom]`, 5 wording checks
    and the language examples. All 51 cards are batch 025, off the engine list, which now has 466 entries.
  - **First run:** 99 tests failed, from one load error: `look_at_top`'s `"rest": "top"` was refused by the check
    for the other two values. Fixed; and a wording check now expects the Bench reminder the writer adds.
  - **Second run:** all tests pass. Review sheet: facts 66/68, words 56. Fixed: Frosmoth's "each player draws a
    card" (it had a number the printing doesn't, and the Ability now reads "you may use this Ability"); Cynthia's
    Spiritomb's sentences in printed order (its Weakness step after the damage formula); Team Rocket's Honchkrow's
    Supporters "that have "Team Rocket" in their name"; "Basic {L} Energy", not "Energy card", for the searches by
    heads. The rest are joining words ("and" or a new sentence), "place" for "put", and the HTML around reminders.
    Re-run: all tests pass; facts 69/69, words 59; no failed sim game saved.
- **C3.17, the twelfth engine slice: protection and Tools (2026-12-13). Signed off. Done, built and tested (668 tests, batch 026: facts 41/41).** The rules, before any code:
  - **Tools that answer damage:** a Tool's card-level `"trigger": "damaged_by_attack"` runs as the Ability trigger
    does: its Pokémon is Active and was damaged by the opponent's attack, even if Knocked Out; its `requires` are
    checked on that Pokémon. `discard_this_card` discards the Tool afterwards (Deluxe Bomb).
  - **Damage passives:** `damage_taken` takes `from` (only attackers matching it, as `prevent_damage` does) and
    `from_opponent` (only the opponent's attacks, for Stadiums on both sides). With `discard` (a Berry), when it
    applies to an attack that does damage, the Tool is discarded after the damage. `prevent_damage` with `flip` flips
    a coin each time an attack would damage the Pokémon, and heads prevents it. `prevent_effects` with
    `abilities` also stops the effects of the opponent's Abilities on it.
  - **Lasting effects:** `retaliate` on this Pokémon for the opponent's next turn: when the opponent's attack damages
    it (even if Knocked Out), put `amount` damage counters on the Attacking Pokémon, or as many as the damage done with
    no amount. `weakness` on the Defending Pokémon changes its Weakness type to `type` (multiplier kept), and lasts
    `"until": "end_of_your_next_turn"` (through the opponent's turn and yours). `extra_prizes` on the Defending
    Pokémon: if it's Knocked Out during your next turn, its Prize cards are `amount` more.
  - **Ops:** `extra_prizes` (this attack's Knock Outs of the opponent's Pokémon give `amount` more Prize cards);
    `lock_attack` (choose 1 of the opponent's Active Pokémon's attacks; it can't use it during their next turn).
  - **The cards it unblocks (32):** Lucky Helmet (TWM-158), Punk Helmet (PFL-92), Team Rocket's Hypnotizer (ASC-206),
    Handheld Fan (TWM-150), Deluxe Bomb (SCR-134), Haban, Babiri, Colbur, Passho, Occa and Payapa Berry (PRE-111,
    SSP-163, SSP-168, SSP-184, SCR-140, SCR-141), Thick Scale (ASC-211), Sacred Charm (PFL-93), Granite Cave
    (DRI-166), Full Metal Lab (TEF-148), Iron Boulder ex (SVP-147), Mega Slowbro ex (PBL-31), Bouffalant (SSP-151),
    Zamazenta (DRI-146), Pikachu (30C-40), Oranguru (SSP-156), Poltchageist (PBL-5), Shuppet (PBL-33), Banette
    (PBL-34), Sinistcha (PBL-6), Kecleon (SSP-150), Fezandipiti (PRE-45), Unown (30C-72), Ribombee (TEF-76), Klefki
    (POR-59), Team Rocket's Murkrow (ASC-126) and Miraidon (PBL-28). Staying listed: Tremendous Bomb, Adversity
    Policy, Powerglass, Heavy Baton, Togekiss, Hydreigon ex, Gengar, Pecharunt, Huntail, the Trainer-prevention
    Pokémon, and the two Knock Out history cards.
  - **Results.** First run: the build stopped on the old trigger tests' `take_attack_damage` calls (`base` now defaults to
    0) and a shadowed `from` in the writer; then two failures: Ribombee's extra Prize cards were lost because a Knock Out
    ended the Pokémon's effects before counting Prize cards (it counts first now), and Team Rocket's Murkrow's Deceit
    and Fezandipiti's Energy Feather were set to the translator's reading. Re-run: all 668 tests pass; review 026: 32
    cards, 0 that don't load, facts 41/41, words 30 (place/put, "it" for "this Pokémon", Oranguru's sentence order,
    Handheld Fan's "their", Deluxe Bomb's "if you placed any"); no failed sim game saved.
- **C3.18, the thirteenth engine slice: lasting effects (2026-12-13). Signed off. Done, built and tested (673 tests, batch 027: facts 31/31).** The rules, before any code:
  - **Filters:** `prevent_damage` and `takes_less` on this Pokémon take `from`, a filter on the Attacking Pokémon as it is
    in play (Burned counts: the filter `burned`). `takes_less` on the player (`"on": "player"`, a Trainer's "all of your
    Pokémon") takes `target`, a filter on your Pokémon it covers; it covers Pokémon that come into play later too, and
    only damage from the opponent's attacks. The effect keeps where it came from (`LastingEffect::source` and `step`) and
    reads its filter there.
  - **Where effects go:** `takes_more` may be on this Pokémon; `cant_attack` may be on the player (your next turn: none of
    your Pokémon can attack, new ones included); `damage_bonus` on this Pokémon with `this_attack` counts only for the
    attack that made it ("this Pokémon's Tornado Rush attack does 100 more").
  - **New lasting effects:** `no_weakness` on this Pokémon; `no_evolving` on the opponent (they can't play Pokémon from
    their hand to evolve, Rare Candy included); `no_energy_from_hand` on the Defending Pokémon (no Energy attached to it
    from the hand); `attack_flip` takes `coins` (2: either tails stops the attack); `end_of_turn_counters` and
    `end_of_turn_knock_out` on the Defending Pokémon, for the opponent's next turn: at the end of that turn, before
    Pokémon Checkup, put `amount` worth of damage counters on it, or Knock it Out (not by an attack). Like every effect
    on the Defending Pokémon, these end if it leaves the Active Spot.
  - **Condition:** `opponent_active_knocked_out`: the opponent's Active Pokémon has damage equal to or more than its HP
    (an attack's "if your opponent's Pokémon is Knocked Out by damage from this attack", read after its damage).
  - **The cards it unblocks (22):** Heatran (PBL-7), Manectric (PBL-24), Bronzong (PBL-64), Deoxys (CRI-33), Iron Moth
    (SFA-9), Mabosstiff (PBL-58), Pecharunt (ASC-143), Lucario ex (PRE-51), Metagross (TEF-115), Golisopod (CRI-26),
    Marshadow (MEG-80), Glaceon (SVP-171), Pinsir (TWM-3), Jasmine's Gaze (SSP-178), Iron Defender (PBL-110),
    Electivire (SCR-47), Bronzong (TEF-69), Glimmora (SSP-115), Paldean Tauros (SSP-101), Pangoro (JTG-99), Archaludon
    ex (SSP-130) and Octillery (CRI-17).
  - **Results.** First run: one test counted 18 attacks on its test Pokémon where it has 17. Review 027: 22 cards, 0
    that don't load, facts 29/31: Octillery's 2 coins weren't written (the attack-flip clause now says them) and Paldean
    Tauros read "your opponent's Active Pokémon" (it now has its own wording); words 27/31 (Boundless Power's "can't use
    attacks", Glimmora's "Energy cards" and "that Pokémon").
    Re-run: all 673 tests pass; facts 31/31, words 29; no failed sim game saved.
- **C3.19, the final engine slice: the rest of the engine list (2026-12-13). First part (156 cards) signed off. Second part (79 cards) signed off. Third part (113 cards) signed off. Fourth part (14 cards) signed off. Fifth part (47 cards, 2026-12-14) signed off. Built and tested (728 tests, batch 028: 409 cards, facts 586/592). Sixth part (3 cards, 2026-12-14): built and tested (731 tests, batch 028: 412 cards, facts 590/596). The engine list is empty. Seventh and eighth parts (the text list: 6 reprints linked by name, 9 new DLR cards from text given in chat): drafted; the first run found a triggered Ability queued after another one won the game (two Gengar ex, Gnawing Curse), so an effect no longer starts once the game is over. Second run: 736 tests passed; review 421 cards, facts 591/597. A Tool whose only playable part is its attack (Mega Rayquaza Cap) no longer counts as having no text to play it by, and Aarune's search filter takes the reader's shape. Third run: 736 tests passed; round trip 161 same, 3 different (Archer, Hop's Trevenant, Ethan's Pinsir, as before), nothing still missing. Signed off 2026-12-15. Then the C3 scaffolding went: `data/cards/batches/`, `engine-list.json` and `text-list.json` (with `load_card_lists` and the worklist's use of it), and the translator test's list of known unread texts, which needed the batches to tell C3's cards apart; `--review` takes any file of ids. `corrections.json` stays (every import reads it). 734 tests. `data/calibration/` went too (the chosen map is in the code). Then the card data went into a folder per set: `generated/DRI/DRI-15.json`, `effects/DRI/DRI-15.json`, `raw/cards/MEG/me01-001.json`, through `card_file` and `card_files`, which the loader, the importer and the tests use; a file outside its set's folder is an error. The effects files moved with `git mv`. Built and tested: 735 tests passed, and the import wrote nothing outside the set folders. New decks (beedrill, crustle, cynthias-garchomp first): their import found Spiky Energy (JTG-159, and JTG-190 through it) providing no Energy, now `colorless`, and review notes the linked reprint already answered, now dropped by `finish` (a Special Energy's by `provides` or `provides_when`). The decklist parser reads TCG Live's `PR-SV` promo code as `SVP`. 26 decks, every list 60 cards from the pool. 737 tests. Tera from the user's TCG Live list: the 105 Tera printings in the pool resolve to 33 effects files with `"rules": ["ex", "tera"]`, and every other non-Mega Pokémon ex's file says `["ex"]` (184 files, 4 of them new for vanilla cards). Ancient and Future checked against the user's lists: 7 printings were missing their tag in `corrections.json` (Koraidon SSP-116 and Koraidon ex TEF-120 Ancient; Miraidon SSP-69, Miraidon ex TEF-122 and Ciphermaniac's Codebreaking TEF-145, TEF-198 and PRE-104 Future), none tagged wrongly. The coverage test counts `from_opponent_hand` as revealing, since it always reveals the hand. The first run with all 26 decks lost cards in Marnie's Grimmsnarl games: two Froslass Knock Out the Active at Pokémon Checkup, and each later Knock Out check asked again for a new Active, so the second answer replaced the first Pokémon promoted. `handle_knockouts` now asks a player once. The other failures were a choice asked twice: an attack's follow-up ended the turn, a Checkup Ability with "may" started and asked, and the effect loop ran that step again; the second question was left with no effect (the crash, `Rng::below(0)`, and "an effect's decision is pending"). The loop now stops when a finished effect's follow-up leaves an effect's choice pending. The coverage test records a Tool's or borrowed attack under the card it comes from (`action.card`), not the Active Pokémon, whose attack list can be shorter. With real archetype variants, the deck-model test asks for the opponent's archetype ranked first with its list known, and found in at least 85% of games with its list left out (about 95% today), instead of every game. `docs/research/` (the Standard scan and the M3b audit sheet) and `data/weights/` (the hand, prizes-only, M10 and A2 weights files) were removed: the weights the agents use are in the code, and the tests write a temporary file. The runs above that name a weights file can be repeated with it from git history. 738 tests. A Checkup Ability that asked a question left the game with nothing to decide once answered (nothing carried the turn on); `apply` now calls `continue_game` when an answer leaves no effect and no decision. The coverage test lists four deck attacks whose Energy the deck can't pay (Hop's Zacian ex's Brave Slash, the Duskull and Dusclops attacks) and two it pays too rarely for random games (Dusknoir's Shadow Bind, Empoleon ex's Iron Feathers). `--standard` counts a textless Trainer or Special Energy through one of the same name with effects (the import's name link) and drops "Trainer with no rules text" (readiness says if nothing plays it). The text list is empty.** Every card left on the engine list, in one
  batch (028), group by group; a card is drafted only if it does exactly what it says, and the ones that need something
  large and one-off stay on the list with their reasons. The rules, before any code:
  - **Requirements on attacks:** an attack takes `requires`, like a Trainer: it is offered only while every condition
    holds ("You can use this attack only if…"). An attack with only `requires` counts as written.
  - **New counts:** `deck`, `prizes_left`, `special_conditions` (on the opponent's Active Pokémon), `damage_counters_in_play`,
    `discarded` (the cards that matched among those `discard_deck_top` just discarded), `energy_types` (different types
    of the matching Energy on all your Pokémon), `prizes_taken_last_turn`, `damage_taken_last_turn` (the damage this
    Pokémon took from attacks during the opponent's last turn) and `hand_above` (cards in a hand above `size`).
  - **New conditions:** `count_in` (a count between `at_least` and `at_most`), `self_affected_by` (any of the named
    Special Conditions), `own_stadium_in_play`, `all_benched` and `all_in_play` (every one matches a filter),
    `promoted_this_turn` (this Pokémon moved from the Bench to the Active Spot this turn, by a retreat, a switch or a
    promotion), `knocked_out_last_turn` and `knocked_out_by_attack_last_turn` with a filter (one of yours that matched),
    `not_used_last_turn` (none of your Pokémon used the named attack during your last turn), `second_players_first_turn`
    and `not_first_turn`.
  - **New filters:** `has_tool`, `has_energy` (an attached Energy matching a filter; a type is what it provides),
    `resistance`, `energy_at_least` and `energy_at_most` (attached Energy cards).
  - **What turns remember:** each turn keeps the Prize cards each player took and every Knock Out (the Pokémon's card,
    whose it was, by an attack or not); each Pokémon keeps the turn it was promoted and the damage it took from attacks
    and when.
  - **Damage and counters:** `damage_to` for `each` player hits every matching Pokémon on both sides, and takes
    `except_self`; `flip_each` flips a coin for each target and damages only the heads. `counters_to` works for each
    player too. `move_counters` takes `all`, `source` (a filter) and `source_bench`.
  - **New ops:** `shuffle_into_deck` (chosen Pokémon and their cards into their owners' decks; an Active that leaves
    is replaced as after a Knock Out), `return_to_hand` (chosen Pokémon of yours and their cards into your hand),
    `devolve` (the highest Stage card on each chosen evolved Pokémon goes to the owner's hand, or shuffled into their
    deck: Special Conditions and effects on it end, and it can't evolve again that turn), `take_prizes`.
  - **Changes to ops:** `use_attack` from `opponent_active` or `opponent_in_play` (attacks that copy attacks aren't
    offered); `opponent_discards` and `discard_from_hand` take `until` (a hand size); `look_at_top` sends the rest to the
    `discard` or `shuffle_bottom` (shuffled, then on the bottom), and may attach to this Pokémon (`to`: `self`);
    `move_energy` goes `to` the `active` or `self` (from your other Pokémon); `switch_self` takes a filter;
    `special_condition` takes a `target` filter and `each` player; `discard_hand` counts what it discarded.
  - **New passives:** `evolve_early` (it can evolve during your first turn or the turn it was played), `no_play` (the
    opponent can't play matching `cards` from their hand) and `cant_attack`. `damage_dealt` takes `against`, a filter
    on the Defending Pokémon; the `from` filter on damage taken and prevented now sees the attacker as it is in play.
  - **The cards it unblocks so far (156):** listed in `data/cards/batches/028.txt`.
  - **Results, first part.** First run: no real card data loaded (81 tests), because Severe Squall and Sonic
    Peridot ignored Weakness without a `damage` step; both now have one. Re-run: all 685 tests pass; no failed sim
    game saved. Review 028: 156 cards, 0 that don't load, facts 190/203, 16 parts not written. The writer now says
    "that many cards", "that much more damage", "if N or fewer…, this attack does nothing", "can't use attacks
    unless…", "1 of them / at least N of them / all of them are heads" for 3 coins or more, a last-turn attack bar
    and "can't use this card during your first turn" at the end, and the opponent's side on `damage_taken`;
    `opponent_discards` takes `"player": "each"` (Hand Trimmer).
    Second run: all tests pass; facts 202/205 (the 3 left are sentence order only), 14 parts not written: the writer
    now words `count_at_least` of the hand, the Bench, this Pokémon's Energy and its damage counters, "if you can't
    discard N cards in this way, this attack does nothing", a Special Condition on both Active Pokémon, the new Active
    Pokémon after a gust, and an Energy count over two types.
    Third run: all tests pass; every part written; facts 216/219 (sentence order only: Vaporeon ex's and Flygon ex's
    "isn't affected by Weakness" comes first, and Sylveon ex's "their deck"), words 144; no failed sim game saved.
  - **Second part, the rules, before any code.** The same batch (028) takes the cards these unblock:
    - **Pokémon Checkup:** passives `poison_counters` and `burn_counters` add damage counters to what Poison and Burn
      put on (with the usual reach and filters); `special_condition` takes `counters` (Poisoned: that many instead of 1;
      Confused: that many instead of 3 when the coin stops the attack), kept on the Pokémon until the condition ends.
      A new trigger `checkup` runs an Ability once each Pokémon Checkup, after the Special Conditions (so "remains
      Asleep" sees the flip), for the Pokémon in play that has it (`active_only` where the card says so).
    - **Different types:** `search_deck`, `attach_spread` and `attach_from_hand` take `different_types`: no two cards
      taken are the same type of Energy (so "a {R}, a {F}, or 1 of each" is up to 2 of either, different types).
    - **Spreads that count:** `attach_spread` takes `from`: `deck_top` (look at the top `look` cards; the rest go
      where `rest` says), `for_each` with `per` instead of `count` (heads, a count in play), and `any` (as many as you
      like, stopping when you take none). `discard_deck_top`, `from_discard` and `discard_target_energy` count with
      `for_each` and `per`; a new count `tails`; `flip_coins` takes `"player": "opponent"` (they flip, for the words).
    - **Tools and Special Energy:** a new op `discard_attached` discards the Tools and Energy matching a filter from
      its targets: `each` of the opponent's Pokémon, the `active`, chosen `targets` (with `up_to`), or `self`.
    - **Passives:** `no_stack` (the same passive from several Pokémon counts once); `max_hp` and `damage_dealt` take
      `per` and `for_each`; `no_heal` (the Pokémon can't be healed); `prizes_given` takes `from` (the attacker).
    - **Moves:** new triggers `promoted` (this Pokémon moved from the Bench to the Active Spot during your turn),
      `to_bench` (it moved from the Active Spot to the Bench during your turn), `opponent_to_bench` (the opponent's
      Active moved to their Bench during their turn: by a retreat or a switch) and `other_promoted` (one of yours
      matching a filter moved to the Active Spot); `attached` (an Energy card attached from a player's hand to a
      Pokémon: `player` says whose, and the effect works on "that Pokémon"), and lasting `on_attach` effects.
    - **Revealing the deck:** `reveal_deck` (`count` from the top or `bottom`): the matching cards are counted (a new
      count `found`) and go `found_to` the discard pile or back into the deck; the rest go `rest_to` likewise.
    - **Leaving play:** a lasting `end_of_turn_discard` (at the end of the turn the Pokémon and its cards are
      discarded, with no Knock Out and no Prizes), `discard_from_play` (chosen Pokémon, or `self`, to the discard pile
      with their cards), `win_game`, and `heal_to` / `counters_to` on `that` (the Pokémon a trigger names, or the one
      the effect just attached Energy to).
    - **The cards it unblocks in the second part (79):** the last 79 lines of `data/cards/batches/028.txt`.
    - **Results.** First run: 3 tests failed, all in the tests. Two older event tests didn't expect the new `Promoted`
      after a Knock Out's promotion and after a retreat. The attach test built its action from a card in the hand, but
      the legal actions keep one of each identical card. The fixed tests check the new Active Pokémon. Second run: all
      695 tests pass. Review 028: 235 cards, all load; round trip 100 same, 3 different (Archer's, Hop's Trevenant's and
      Ethan's Pinsir's owner names, from the first part), 238 not read; facts 336/341, words 234. Of the 5, the first
      part's 3 sentence-order ones stay; the 2 new ones are fixed in the writer: Gorebyss's "Before doing damage, you
      may attach" now comes after the damage, and Team Rocket's Hypno's damage names "your opponent's Active Pokémon"
      before its Weakness sentence (its steps now set the damage before ignoring Weakness and Resistance).
      Rerun: both now word for word; facts 338/341 (only the first part's 3), words 236.
  - **Third part, the rules, before any code.** The same batch (028) takes the cards these unblock; 64 cards stay on
    the engine list with their reasons (Fossils, face-up Prize cards, copying attacks or Supporters, guessing games,
    dual types and other one-offs).
    - **Hand and deck:** a new op `hand_to_deck` puts chosen cards from a hand (`player`) into the deck (shuffled), on
      `top` or on the `bottom`, with `count`, `up_to`, a `filter`, `reveal`, and `swap` (the top card of the deck goes
      to the hand first). `reorder_top` looks at the top `count` cards of a deck and puts them back in any order
      (`or_bottom`: you may instead put them on the bottom in a random order). `draw` takes `bottom` (from the bottom
      of the deck) and `until_count` (until the hand has as many cards as a count); `discard_deck_top` takes `bottom`.
      `look_at_top` takes `player` (whose deck), `any` (any number of matching cards) and `different_kinds` (at most
      one card of each option in the filter). `shuffle_deck` takes `player`. `prizes_to_deck` shuffles the Prize cards
      onto the bottom of the deck and deals as many new Prize cards from the top. `shuffle_this_into_deck` (Trainers)
      shuffles the played card into the deck instead of the discard pile. `self_to_deck_top` discards the Pokémon's
      attached cards and puts the Pokémon on top of the deck. `from_opponent_hand` takes `"to": "deck"`.
    - **Energy:** `attach_spread` takes `"from": "your_pokemon"`: Energy already attached is moved, from a `source`
      (`any`, `bench`, `self`, `other` or `that`, the Pokémon a switch moved to the Bench) onto the destinations,
      never onto the Pokémon it came from; `all` moves every matching Energy, `per_type` caps each type taken.
      `move_attached_energy` takes `"to": "that"`. `discard_from_your_pokemon` discards attached Energy from your
      Pokémon (`source` `any` or `bench`).
    - **Damage counters:** `move_counters` takes `spread` (gather any number of the opponent's counters and put them
      back on their Pokémon in any way), `any` (move counters one at a time while you like) and `source_player`.
      `multiply_counters` multiplies the counters on its targets (or `self`) by `factor`. A new passive
      `no_counter_moves` stops every counter move.
    - **Evolving:** `evolve_from_deck` takes a `filter`, `early` (also on a Pokémon put down at setup or played this
      turn, and on the first turn), `"from": "hand"` and `"on": "that"`. `search_deck` takes `any_stage` (Evolution
      Pokémon onto the Bench), `opponent_names` and `self_energy_types`. A passive `evolve_any` lets this Pokémon
      evolve into any Pokémon matching `evolution` that evolves from the named Pokémon. A stadium passive
      `keep_confusion`: Confusion stays when a Pokémon evolves or devolves.
    - **Conditions:** `that_is`, `that_is_self`, `that_active` (the Pokémon a trigger names), `active_affected_by`,
      `opponent_stadium_in_play`, `weak_to_opponent_active`, `damage_taken_at_least` (the damage this attack did),
      `self_active`, `self_retreat_exactly`, `your_first_turn` and `healed_any`; `second_players_first_turn: false`
      is the opposite of `true`. Filters `poisoned`, `not_name_prefix` and `evolves_from`; a count of Energy in play
      takes `holder`.
    - **Lasting effects:** `attack_cost_more` and `retreat_cost_more` (on the Defending Pokémon), `base_damage` (this
      Pokémon's named attack does that base damage), `end_of_turn_discard_hand` (at the end of the turn, a hand of
      `amount` or more cards is discarded), `no_stadiums` (the player can't play Stadium cards), `cant_attack` and
      `cant_retreat` on a player's Pokémon matching a `target` filter, and `prevent_damage` on a chosen `target`
      (with `prevent_effects` and `only_ex`). `until: "leaves_active"` keeps `cant_use_attack` until the Pokémon
      leaves the Active Spot.
    - **Passives:** `prevent_damage` takes `at_least` (only damage that big); `prevent_effects` takes `from`,
      `only_abilities` (the opponent's Abilities, not their attacks; `abilities` keeps meaning both) and `trainers`
      (`items_supporters` or `supporters`: the effects of the opponent's Item and Supporter cards). New passives
      `weakness_times` (Weakness is that many times), `ignore_defender_effects` (this Pokémon's attack damage isn't
      changed by effects on the Defending Pokémon), `attack_first_turn` (it can attack on its owner's first turn) and
      a Stadium's `no_tools` (Tools have no effect). `damage_to` takes `ignore_effects` (no Weakness, no Resistance and
      no effects on the targets).
    - **Triggers:** `opponent_evolved` (the opponent played a Pokémon from their hand to evolve: "that Pokémon" is
      the evolved one) and `any_damaged_by_attack` (one of your Pokémon was damaged by an attack from the opponent's
      Pokémon: "that Pokémon" is the damaged one). An Ability with `no_stack` answers each event once however many
      copies are in play. Special Energy can trigger on `damaged_by_attack`. Tool triggers check that Tools work and
      read their requirements on the Pokémon they're attached to.
    - **Choices:** `special_condition` takes `choose` (you pick one of the listed conditions); `recover` takes `one`
      (one Special Condition of your choice is removed from your Active Pokémon); `choose_one` takes
      `"chooser": "opponent"`; `heal_to` takes `"player": "each"` and `discard_energy`; `damage_self` counts with
      `per` and `for_each`; `return_self_to_hand` takes `discard_attached`; `shuffle_into_deck` takes `others` (the
      opponent's Benched Pokémon not chosen); `take_prizes` takes `player`; `reveal_from_hand` reveals any number of
      matching cards (`count_types` counts their types).
    - **The cards it unblocks in the third part (113):** the last 113 lines of `data/cards/batches/028.txt`.
    - **Results.** The build first stopped at an older protection test still calling `effects_prevented` with a
      bool; it now names `EffectSource::Ability`. Then 9 tests failed, all in the tests: the new fixture's deck had
      10 copies of one Pokémon (over the limit of 4), and the coverage examples for the new conditions were in the
      list of counts. Then one real bug: `prizes_to_deck` forgot what was known about the old Prize cards but not
      about the new ones dealt from the top of the deck. After those, all 703 tests pass. Review 028: 348 cards, all
      load; facts 482/498, 3 parts not written. Fixed in the writer: a chosen Special Condition and a set base
      damage are written; the new counter-move wording had taken over the older "move all damage counters" cards
      (now only for the new shapes); `hand_to_deck`, `draw` until a hand size and counter moves among your Pokémon
      imply their requirements; "if any of them are heads"; attaching from the deck to this Pokémon. AZ's
      Tranquility and Scramble Switch use `switch_active` (your Active Pokémon). Left as they are: the first part's
      3 sentence-order cases, Meowstic's "You must discard" cost order and Fan Rotom's "during your turn".
      Rerun: all 703 tests pass; review 028: 348 cards, all load, facts 495/501, words 333. AZ's Tranquility's
      "If you moved a Pokémon ex to your Bench in this way" is now written too; the other 5 are the ones left above.
  - **Fourth part, the rules, before any code.** The last 64 cards, read one at a time. 14 can be done exactly with
    the pieces below and go in the same batch (028). The other 50 stay on the engine list with their reasons.
    - **Prize cards:** `extra_prizes` is a lasting effect `on` the `player` too, with a `target` filter on the
      attacking Pokémon: this turn, when the opponent's Active Pokémon is Knocked Out by damage from an attack by
      one of your Pokémon matching the filter, you take `amount` more Prize cards (Anthea & Concordia, Briar). A new
      condition `opponent_prizes_exactly`. A passive `knock_out_flip_prize`: when the opponent's Active Pokémon is
      Knocked Out (by anything), flip a coin, and on heads take 1 more Prize card; it doesn't stack (Togekiss).
    - **Types:** a passive `extra_type` makes the Pokémon also of `type` while the passive works. Every check of a
      Pokémon in play's type uses it: Weakness, Resistance, type filters and shared types (Carbink, Scovillain ex).
    - **Knock Outs:** a passive `to_hand_on_knock_out`: Knocked Out by damage from the opponent's attack, the
      Pokémon goes into its owner's hand instead of the discard pile and its attached cards are discarded; the
      opponent still takes Prize cards (Gengar).
    - **Coin flips:** a passive `retreat_flip` (with `applies_to`): when such a Pokémon retreats, its owner flips a
      coin, and on tails no Energy is discarded and nothing moves; the retreat is still used for the turn (Goodra).
      A lasting effect `trainer_flip` `on` a `player`: each time that player plays a Trainer card from their hand
      (an Item, a Supporter, a Tool or a Stadium), they flip a coin, and on tails the card goes to the discard pile
      unused; a Supporter or Stadium still counts as the one for the turn (Seismitoad). `damage_to` takes
      `flip_for_each`: after choosing, flip a coin for each of a count, and the damage is `per` for each heads (Tauros).
    - **Protection:** `prevent_damage` is a lasting effect `on` the `player` too, for their Pokémon matching a
      `target` filter (with `only_ex`); `while_active` ends it once the Pokémon that made it is no longer its
      owner's Active Pokémon (Miraidon).
    - **The discard pile:** a Trainer's `stays_in_discard`: no effect can choose the card from the discard pile to
      put it into a hand or deck (Poké Vital A).
    - **Tools:** a new op `discard_chosen_tools` chooses up to `count` Tools attached to any Pokémon in play (both
      players') and discards them (Tool Scrapper). `search_deck` with `"to": "self"` and a Tool filter attaches 1 Tool
      to this Pokémon if it has none (Farfetch'd). Magcargo ex discards each deck's top card in turn, each followed by
      its own count of Energy discarded.
    - **The cards it unblocks in the fourth part (14):** ASC-182, PRE-100, ASC-82, ASC-117, SSP-37, POR-50, MEP-77,
      30C-84, CRI-69, SSP-69, SFA-62, CRI-115, TWM-29 and TWM-132.
    - **Staying on the engine list (50), with their reasons:** the 7 Antique Fossils and Fossil Quarry (Items played
      as Pokémon); Tyme (guessing a hidden card's HP); face-up Prize cards (Team Rocket's Bother-Bot, Cresselia,
      Team Rocket's Blipbug); copying attacks or Supporters (Team Rocket's Persian ex, Mew ex, Ninetales, Slowking,
      Mr. Mime, Relicanth, Core Memory, Technical Machine: Fluorite); swapping a Pokémon in play while keeping its
      state (Ogre's Mask, Ditto, Palafin and Palafin ex); Abilities from the hand or during setup (Talonflame ex,
      Klinklang, Cinderace); Knock Out Abilities that choose or need Damp (Flygon, Huntail); choices across both
      players' Pokémon (Inteleon's least HP left, Ruffian, Blowtorch); and one-offs: Strange Timepiece (devolve any
      number), Backtrack Badge (re-flipping), Powerglass (an end-of-turn Tool trigger), Ange Floette (replacing one
      named Stadium), Neutralization Zone (names Pokémon V), the 4 Special Energy (attach limits, answering their own
      discard, once a game), Delibird (both players attach), Ferrothorn (discarded from the deck), Arboliva ex
      (repeated picks), Grafaiai (the opponent's Energy onto their Pokémon), Milotic (blocking returns to the hand),
      Rotom ex (2 Tools), Walking Wake (choosing how many counters), Swirlix (a second attack) and Iron Treads (a
      type tied to one Tool).
    - **Results.** All 714 tests pass. Review 028: 362 cards, all load; facts 514/521, words 352. Of the 14 new
      cards, 12 are written word for word. Fixed in the writer: Miraidon's protection on a player had been taken by
      the older "this Pokémon" wording, and Magcargo ex's two discards are now written as "the top card of each
      player's deck". The other 5 disagreements are the ones left from the earlier parts.
  - **Fifth part, the rules, before any code.** The last 50 cards go in groups; each group takes its cards off the
    engine list when it lands. The first group (14 cards) goes in the same batch (028).
    - **Same as an existing card:** Swirlix's Festival Lead is Dipplin's.
    - **Wording only:** Neutralization Zone is a Stadium passive `prevent_damage` (`applies_to` `all`, the
      Pokémon without a Rule Box, `from` the Pokémon with one) and `stays_in_discard`. A Rule Box in the pool is
      Pokémon ex: there are no Pokémon V.
    - **Stadiums:** a Stadium's `replaces` names the Stadium it can only replace: it can be played only while
      that Stadium is in play, even in the turn a Stadium was already played (Ange Floette over Prism Tower).
    - **Types:** the condition `self_has_tool` takes a filter on the Tool, and a passive's `if` can use it
      (Iron Treads with Future Booster Energy Capsule).
    - **Attached cards:** a new op `discard_from_target` chooses 1 of the opponent's Pokémon (a `target`
      filter) and then, for each filter in `cards`, 1 attached card matching it (its Tool or an Energy) to
      discard (Ruffian; Blowtorch with `choose_one` against `discard_stadium`).
    - **Knock Outs:** a new op `knock_out_least_hp` chooses among the Pokémon in play, both players', with the
      least HP left (`except_self`), and Knocks it Out unless effects on it are prevented (Inteleon).
    - **Devolving your own:** `devolve` with `"player": "you"` and `any_number`: after the first Evolution card
      comes off, you may take off the next, while the Pokémon is still evolved. A devolved Pokémon can't evolve
      that turn (it counts as put down this turn) (Strange Timepiece).
    - **Choosing an amount:** `counters_on_self` with `up_to` asks once per damage counter whether to place
      another; `moved` counts them (Walking Wake).
    - **Repeated choices:** `damage_to` with `repeat` chooses a target that many times (the same one may be
      chosen again); each Pokémon chosen takes `amount` times the times it was chosen, as one hit (Arboliva ex).
    - **Back to the hand:** a passive `no_return_to_hand` (with `applies_to`): those Pokémon in play and their
      attached cards can't be put into a hand; an effect that would do it does nothing to them, and a Pokémon
      that would go to the hand when Knocked Out goes to the discard pile (Milotic).
    - **Special Energy:** a Special Energy's `prize_cut_once`: when the Pokémon it's attached to is Knocked Out
      by damage from the opponent's attack, the opponent takes 1 fewer Prize card, once per game per player
      (Legacy Energy). A Special Energy's `returns` (`"to": "hand"`, with a `holder` filter, or `"to": "self"`):
      when an effect of an attack by the Pokémon it's attached to discards it, it goes to the hand, or back onto
      that Pokémon if it's still in play, after the attack (Nitro Fire Energy, Boomerang Energy).
    - **The first group's cards (14):** TWM-89, SFA-60, CRI-75, TEF-118, JTG-157, PFL-86, MEP-2, MEG-128, TWM-63,
      DRI-23, TWM-50, TWM-167, CRI-86 and TWM-166. Arboliva ex's damage is added up per Pokémon and done as one hit;
      that's our reading of "for each time you chose a Pokémon, do 20 damage to it".
    - **Still to come (36), in groups:** attacks from other cards (Mew ex, Relicanth, Core Memory, Technical
      Machine: Fluorite); swapping a Pokémon in play while keeping its state (Ogre's Mask, Ditto, Palafin, Palafin
      ex); using another card's attack or Supporter (Slowking, Team Rocket's Persian ex, Ninetales, Mr. Mime);
      Abilities from the hand or at setup (Talonflame ex, Klinklang, Cinderace); face-up and looked-at Prize cards
      (Team Rocket's Bother-Bot, Cresselia, Team Rocket's Blipbug); Fossils (the 7 Antique Fossils and Fossil
      Quarry); and the rest (Tyme, Flygon, Huntail, Ferrothorn, Delibird, Grafaiai, Powerglass, Backtrack Badge,
      Rotom ex, Team Rocket's Energy).
  - **Fifth part, second group: the rules, before any code.** The 33 cards left except the 3 with face-up or
    looked-at Prize cards (Team Rocket's Bother-Bot, Cresselia, Team Rocket's Blipbug), which wait until after the
    client work: they change what each player knows about hidden cards, which reaches into the search and its hashes.
    - **Attacks from other cards.** The Attack action names the card whose attack it is (`card`; none means the
      Active Pokémon's own). Besides its own attacks the Active Pokémon may use: the attacks printed on its Tool, if
      Tools work and the Tool's `attack_holder` filter matches it (Core Memory: Mega Zygarde ex; Technical Machine:
      Fluorite: any Pokémon); the attacks of its owner's Benched Pokémon, with the passive `bench_attacks` (Mew ex's
      Memory Helix); and the attacks of the cards under it, with the passive `earlier_attacks` (Relicanth's Memory
      Dive, for each of your evolved Pokémon). Each costs what it says, with the attacker's cost changes, paid with
      the attacker's Energy; its effects run with the attacker as "this Pokémon". The importer now keeps the attacks
      and Abilities printed on Trainer cards. `discard_at_end_of_turn` works for Tools too.
    - **Replacing a Pokémon in play.** A new op `swap_in` takes a card (from the deck or the discard pile, with a
      `filter`) and puts it in place of the top card of a Pokémon in play (this Pokémon, or one you choose with a
      `target` filter); attached cards, damage counters, Special Conditions, turns in play and lasting effects stay.
      The old top card goes to `old_to` (deck or discard pile); a deck is shuffled after (Ogre's Mask, Ditto,
      Palafin). A card with `only_swapped_in` (naming the Ability, "Palafin's Zero to Hero") can't be put into play any other way: it can't be played to evolve,
      and no effect can evolve into it or put it onto the Bench (Palafin ex's Hero's Spirit).
    - **Using another card's attack or Supporter.** `use_attack` can also be `from` `discard_top` (the top card of
      your discard pile, if it matches) and `opponent_deck_top` (the top `count` cards of the opponent's deck, which
      both players see and which are shuffled back after). A new op `use_supporter` (`from` `discard_top` or
      `opponent_hand`) runs a Supporter's effect as this attack's effect, if that Supporter's own conditions hold;
      the card stays where it is (Ninetales, Mr. Mime, with `reveal_hand` first).
    - **Abilities from the hand and at setup.** An Ability with `from_hand` can be used once in each of your turns
      while the card is in your hand, if its `requires` holds; its op `bench_self` puts that card onto your Bench.
      That isn't playing it, so "when you play this Pokémon" Abilities don't start (Talonflame ex, Klinklang). An
      Ability with `setup_active` lets its card be put face down as your Active Pokémon during setup; it doesn't
      count as a Basic Pokémon for mulligans (Cinderace).
    - **Fossils.** An Item's `as_pokemon` (`hp`, `type`): it's played, from the hand and during setup, as if it
      were a Basic Pokémon of that type and HP. Playing it counts as playing an Item (an Item lock stops it). In play
      it has no Weakness, Resistance, Retreat Cost or attacks; it can't retreat and can't be affected by Special
      Conditions; its printed Ability works like a Pokémon's. During their turn its owner may discard it from play (a
      new action, not an Ability: no Prize card, and Ability locks don't stop it). Pokémon evolve from it by its
      name. Everywhere else it is an Item. `search_deck` to the Bench takes such Items (Fossil Quarry, a Stadium
      that each player may use once a turn).
    - **Knock Outs.** An Ability with `also_on_knock_out` also starts when its Pokémon is Knocked Out in the Active
      Spot by damage from the opponent's attack (Flygon). The trigger `any_knocked_out_by_attack` starts when one of
      your Pokémon is Knocked Out that way (a `that_is` requirement narrows which), before its cards are discarded,
      with that Pokémon as "that Pokémon" (Huntail). The passive `no_knock_out_abilities` (Damp on Psyduck and
      Golduck from Mega Evolution Promos) stops every Ability that needs its own Pokémon to be Knocked Out: the
      `knocked_out_by_attack` trigger, `also_on_knock_out`, and `to_hand_on_knock_out`.
    - **Discarded from the deck.** The trigger `discarded_from_deck`: during the opponent's turn, when an effect of
      the opponent's attack, Ability, Item or Supporter discards this card from its owner's deck, its Ability's
      effects run for its owner (Ferrothorn).
    - **Attaching for the opponent.** `attach_spread` with `"player": "opponent"` from the opponent's discard pile:
      you choose the cards and where they go (Grafaiai). A new op `each_attach_from_hand`: your opponent, then you,
      may each attach up to `count` matching cards from their hand to their own Pokémon in any way they like
      (Delibird).
    - **Tools.** A Tool's trigger `end_of_turn` starts at the end of its owner's turn, after the attack and before
      Pokémon Checkup, if its `requires` holds (Powerglass). A Tool's `reflip` (a holder filter): once in each of
      your turns, after the holder's attack flips coins in one step, you may flip all of them again (Backtrack Badge).
      The passive `extra_tool` (`applies_to` with a filter): those Pokémon may have a second Tool; when one stops
      being allowed it, the second Tool goes to the discard pile (Rotom ex's Multi Adapter).
    - **Attach restrictions.** A Special Energy's `attach_only` filter: it can't be attached from the hand to
      another Pokémon, and if it's ever attached to one, it goes to the discard pile (checked after each action and
      each effect step). `provides_when` units can list several types, each unit being one of them (Team Rocket's
      Energy: 2 units, each Psychic or Darkness).
    - **Tyme.** A `custom` step: you choose a Pokémon in your hand and your opponent is shown it; they guess its HP
      from the HP printed on the cards of that name in the game; if they're right they draw 4 cards, if not you draw
      4; the card stays in your hand. Telling the name shows the card: in our pool
      a name almost always fixes the HP, so this is our reading.
    - **Drafted.** All 33 cards are written (batch 028 is now 409 cards), with Damp on Psyduck and Golduck from
      Mega Evolution Promos as the `no_knock_out_abilities` passive. 5 engine tests in
      `test_engine_final_sixth.cpp`; every new name has a coverage example.
    - **Results.** First run: 88 tests failed. The import keeps a generated file that already exists, so the Trainers
      that print an Ability or attack never got them (their generated files were removed and rebuilt from the cache;
      Mega Rayquaza Cap's waits with its card). lock_attack's choice offered "done" once `use_attack` could be
      optional (it now needs a choice), and the first group's repeated `damage_to` couldn't choose the same Pokémon
      again. Second run: Oil Salvo (Arboliva ex) didn't load: `ignore_weakness` and `ignore_resistance` are now
      allowed before `damage_to` in an attack with no `damage` step. The test card count now counts a second Tool.
      Third run: all 728 tests pass. Review 028: 409 cards, all load; round trip 158 same, 4 different; facts
      584/592, words 417. Fixed in the writer: the Fossils' "as long as this Pokémon is in the Active Spot" (and
      Protective Armor's damage `from_opponent`), Ditto's and Palafin's swap written as separate sentences, and
      Cetitan ex's "If you do, this attack does 140 more damage". Swirlix's Festival Lead keeps Dipplin's wording:
      the same rule in older words. The others are the earlier parts' known ones.
      Rerun: all 728 tests pass; round trip 159 same, 3 different (the first part's owner names); facts 586/592
      (Swirlix and the earlier parts' 5), words 421.
  - **Sixth part: Prize cards that are seen, the rules, before any code.** Every card with regulation mark H to J is
    Standard-legal, so the last 3 cards on the engine list go in batch 028 too (Team Rocket's Bother-Bot, Team
    Rocket's Blipbug, Cresselia).
    - **Face-up Prize cards.** A player's `face_up_prizes` lists their Prize cards turned face up. Both players see
      them for as long as they stay Prize cards (they're in the open, like the discard pile). A Prize card that leaves
      (taken, or put into the deck) is no longer face up; one that takes a face-up card's place by a switch is face up.
    - **Which Prize card.** Turning one face up, or looking at one, uses the face-down Prize card in the highest slot
      that the player doesn't already know. Face-down Prize cards are in random order, so any choice among them is
      the same; the slot is kept so the AI's sampled worlds put the card back where it was. Taking Prize cards is
      unchanged (from the last slot).
    - **Ops.** `prize_face_up` (`player` you or opponent): turns 1 face-down Prize card face up; it counts as moving
      1 card, so `if` `moved_at_least` 1 answers "If you do" (Cresselia's Crescent Purge, inside `may`).
      `look_at_prize` (`player` opponent): you look at 1 of their face-down Prize cards; only you know it (Team
      Rocket's Blipbug's Searching Eyes). `prize_hand_swap`: turns 1 of the opponent's face-down Prize cards face
      up, then a random card from their hand is revealed to both players, and you may have them switch the two
      (the hand card becomes the face-up Prize card) (Team Rocket's Bother-Bot).
    - **What each player knows.** An observation now has, for each player, the Prize cards the viewer knows, with
      their slots, and the face-up ones. The AI's sampled worlds deal those cards into the same slots and the rest
      at random. The invariant that nobody knows a Prize card becomes: a known Prize card is face up, or known only
      to the opponent of its owner.
    - **Results.** First run: all 731 tests pass. Review 028: 412 cards, all load; round trip 160 same, 3 different
      (the first part's owner names); facts 590/596 (Swirlix and the earlier parts' 5), words 425. All 3 new cards
      are written word for word.
  - **Seventh part: the text list.** `text-list.json` held 15 Standard cards TCGdex gave no text. 6 are reprints of
    Trainers and Special Energy we have (Ultra Ball, Pokémon Catcher, Emcee's Hype, Bubbly Water, Growing Grass and
    Nitro Fire Energy): `link_reprints` now links a Trainer or Special Energy with no text, attacks or Abilities to
    the card of the same kind and name with an effects file, since one name is one card under the rules. The other 9
    are new cards whose text has to come from somewhere other than TCGdex.
  - **Eighth part: the 9 new Delta Reign (DLR) cards, the rules, before any code.** Their text was given in chat
    (2026-12-14) and stays out of git, as for Legendary Pyroduct: each has an effects file and no stored text.
    - **Already in the language:** Aarune (`search_deck` up to 3, any of Supporter and Stadium, revealed), Grisham
      (`heal_to` each Pokémon of both players), Zinnia's Trust (`switch_active`, then `move_energy` `on` `that`, the
      Pokémon just moved to the Bench, `to` `active`: nothing moves if there was no switch), Legendary Summit
      (`prizes_given` −1 for `applies_to` `all` Colorless Pokémon; `two_halves`).
    - **A Tool's attack:** Mega Rayquaza Cap is an `attack_holder` for any Pokémon (as Technical Machine: Fluorite).
      Its Delta Gift is `attach_to` from the deck, `each` of your Pokémon matching a new filter field `tool_name`
      (a Pokémon Tool of that name is attached).
    - **Back to the hand:** a new op `this_to_hand` puts the Trainer being played into its player's hand instead of
      the discard pile (Tate & Liza's Training, after `draw` 2, if `drew_at_least` 1 and a Stadium with "Legendary"
      in its name is in play).
    - **Heals that count:** `heal_to` takes `per` with `for_each`, healed with the `amount` as one heal (Tasty Rice
      Ball: 30, and 30 more for each Tasty Rice Ball in your discard pile; the one being played isn't there yet).
    - **Doubled healing:** a new passive `heal_double` (`applies_to` `all`) doubles every amount healed from a
      Pokémon it reaches; healing all damage stays all (Legendary Trench, `two_halves`).
    - **Custom Vest:** `damage_taken` −60 on its holder, `from` Mega Evolution Pokémon ex, only while the holder
      isn't one (`filter` `mega` false).
    - The second half of each Legendary Stadium is linked to the first by its name (the import's name link above).

### D: The client and the deck lab

| | Goal | Depends on |
|---|---|---|
| D1 | The app shell: the window, the bridge between C++ and the UI, hot reload, the CMake build | B1 |
| D2 | Watch and replay: agent against agent, and a game review with the evaluation across the game and the turns where it fell most | D1 |
| D3 | Your deck: paste or build a list, check it's legal, and a readiness report ("57 of 60 supported; missing: …") | D1 |
| D4 | Play your deck against an agent: choose its deck, its strength and its time budget. *✅ 2026-12-17* | D2, D3, B2 |
| D5 | The assistant, like a chess engine: the best plans for the player to move, with win chances and how sure the search is | D4, B3 |
| D6 | Matchup reports: your deck against each gauntlet deck, win rates with intervals, by who went first | D3, B4 |
| D7 | Variant comparison: two versions of a list on the same seeds, and whether the difference is real | D6 |
| D8 | Deck insights from the replays: mulligans, opening odds, cards never played, Prize cards that hurt, turns to the first Knock Out | D6 |
| D9 | The model lab: ratings across agent versions, search and belief views | D1, B4 |
| D10 | Suggested changes: "−1 X, +1 Y", tested on the same games | D7, E4 |
| D11 | The installer: CPack (NSIS or WiX), WebView2, first-run setup | A4 |
| D12 | The style: the look locked down as a component kit and a folder structure, proven on the shell and the Replays screen | D4 |
| D13 | The table: the Play screen as a card table, played by dragging and clicking, in D12's style | D12 |
| D14 | The deck builder, polished: a card grid, filters, the list beside it, pop-ups | D12, D13 |
| D15 | The rest, polished: Watch on the table, replays played back on it, the review, the Developer screen | D13 |
| D16 | Card art, optional: official images fetched once and kept in the user folder, never in git | D13 |

- **Two opponent modes.** *Honest:* the agent infers your deck from what it sees, which needs E2 for lists outside its library.
  *Prepared:* the agent is told your list, like an opponent who has studied it. Prepared is an explicit choice, never the default
  once honest mode works. Until E2, an agent facing your deck believes it's one of the library's lists.
- **The assistant works from the player's own observation,** as every agent does, so it gives only advice a player could really
  use. It shows visit counts and ranges, not just one verdict, since the agents' strength against people isn't measured.

**D1's rules (2026-12-08, before any code):**
- **What it is:** `pokebot-app`, a window that shows the web UI and answers it through B1's `Session`, built by CMake with
  the rest. It plays no game and draws no card yet; D2 and D3 are the first screens that do. Nothing in the engine, the
  agents or the protocol changes.
- **Where it lives:** the shell in `src/app/` (its `main.cpp` and the bridge); the UI in `ui/` at the top of the repository,
  a Vite project in React, TypeScript and Tailwind, with its own `package.json` and lock file. `ui/node_modules` and
  `ui/dist` stay out of git.
- **The window:** the [webview](https://github.com/webview/webview) library (MIT), fetched by CMake at a pinned version, as
  nlohmann/json and Catch2 are; on Windows it uses WebView2, which Windows 11 already has. The first slice checks it builds
  with the MinGW presets; if it can't, the app builds with the MSVC preset only and the rest stays on MinGW.
- **The bridge:** the UI calls one bound function, `pokebot(request)`, which returns a promise of the reply. Requests go to
  one worker thread and are answered in order, since a `Session` handles one at a time, so the window never waits on a
  search. Messages the session sends on its own (events, `analysis`) are handed to the window's thread and delivered to
  `window.pokebot.receive`. A `stop` request skips the queue and calls the session's thread-safe `stop()`, so an analysis can
  be ended while it runs. Closing the window stops any search and waits for the worker.
- **The bridge is testable without a window:** the queue, the order of replies, messages reaching the UI, and `stop` ending a
  running `analyze` are tested in C++ with a stand-in for the window; the webview code around it stays as thin as it can.
- **Loading the UI:** in development the window opens Vite's dev server (`--dev`, `http://localhost:5173`), so a change to
  the UI shows at once (hot reload) and a change to C++ needs a rebuild. Otherwise it loads the built UI, `ui/dist`, found as
  the data folder is (the working folder, then next to the program and the folders above it). WebView2 maps the folder to a
  made-up host (`https://pokebot.example/`), since modules can't load from `file://`. The UI is built with npm, not by
  CMake, so a C++ build never needs Node; a missing `ui/dist` is an error that says how to build it.
- **The UI's first screen:** the engine's protocol version from `hello`, the decks from `decks` with where each is from,
  and a developer panel that sends any request as JSON and shows every reply and message. The protocol's messages get
  TypeScript types, written from [session.md](src/protocol/session.md), in one module that every later screen uses.
- **The UI's checks:** `npm run build` type-checks and builds; Vitest tests the protocol module (replies matched to requests
  by id, messages passed on, an error reply rejecting its promise).
- **Slices:** D1.1 the build: webview fetched, `pokebot-app` opening a window on a placeholder page, with the MinGW question
  settled; D1.2 the bridge, with tests; D1.3 the `ui/` project, its protocol module with tests, and the first screen; D1.4
  dev and built loading, and the docs (`docs/src/app`, `ui/README.md`, the README's build steps).
- **Checks:** every C++ and UI test passes; the references repeat exactly, since nothing they run changes; the app opens
  with `--dev` and a UI change shows without a restart, and opens from `ui/dist` with no dev server running.
- **D1.1 (2026-12-08):** [`pokebot-app`](src/app/main.md) opens a window on a placeholder page. CMake fetches webview
  0.12.0, used header-only with its MinGW compatibility header, both as system headers; the app is built on Windows only
  (`POKEBOT_BUILD_APP`), and CMake 3.25 is now the minimum, for `SYSTEM`. Checked: it builds with the MinGW presets, so the
  MSVC fallback isn't needed, and the window opens on the placeholder page; all 570 tests pass and both references
  repeat exactly.
- **D1.2 (2026-12-08):** the [bridge](src/app/bridge.md), with 5 tests: the window's calls go to the session one at a
  time on a thread of their own, `stop` is answered at once, and closing stops a running analysis and waits for it.
  `pokebot-app` now loads what `pokebot serve` does and its placeholder page asks the engine for `hello` and `decks`.
  Checked: all 575 tests pass, and the window shows the engine's replies.
- **D1.3 (2026-12-08):** the `ui/` project ([README](../ui/README.md)): React 19.3, TypeScript 7.0, Vite 8.4, Tailwind
  4.3 and Vitest 5.1, each pinned. Its [protocol module](ui/protocol.md) types every request, reply and message and
  sends them through `window.pokebot`, with 7 tests; the first screen shows the engine's version and the decks, beside
  a developer panel that sends any request and shows every reply and message. Checked: `npm install` finds no
  vulnerabilities, all 7 UI tests pass, and `npm run build` type-checks and builds (223 kB of script, 70 kB gzipped).
- **D1.4 (2026-12-08):** [`pokebot-app`](src/app/main.md) loads the UI: with `--dev` from Vite's dev server, with the
  developer tools on, and otherwise from `ui/dist`, found as the data folder is (`ui_dir()`, with 1 test) and served
  by WebView2 at `https://pokebot.example/`. The placeholder page is gone; the README, `ui/README.md` and the app's doc
  say how to run each. Checked: all 576 tests pass; the app opens the built UI, with the engine's version and the
  player's and data's decks, and with `--dev` a change to the UI shows in the window without a restart.
- **D1 is done (2026-12-08).** `pokebot-app` is one MinGW-built program: a webview window showing the React UI, which
  talks to the engine through the bridge, with a dev loop that reloads the UI as it changes. Closing the window waits
  for agents playing their turns, since only a search can be stopped; D2's watch mode should play agents in steps.

**D2's rules (2026-12-08, before any code):**
- **What it is:** in the app, two agents play a game you can follow (paused, stepped or at a chosen speed), and any
  finished game, watched or saved, can be reviewed: the board at any action, the evaluation across the game, and the
  turns where it fell most. Saved games are the [replays](src/harness/replay.md) the sim and the client already write.
- **Agents play in steps.** With no person playing, `new_game` no longer plays the whole game; a new request,
  `advance`, plays the next agent action (or `actions` of them, or to the end of the turn with `"turn": true`), sending
  each as an event as now, and answers with the game's state. The session checks its stop flag between actions, so
  `stop` ends an `advance` after the action under way, and closing the window waits for one agent decision at most.
  With a person playing, `new_game` and `act` play the agents' turns as now. This changes what `new_game` does, so the
  protocol becomes version 2.
- **Watching both sides.** With no person, the viewer may be `"both"`: each player's side is shown as that player
  sees it (their own hand in full, the other's as they know it), and each action as the player who took it saw it.
  Nothing either player couldn't see is shown: deck order and face-down Prize cards stay hidden. Views of one player
  stay as they are, and the no-leak test covers `"both"` too.
- **The evaluation:** e, from player 0's side, with the learned weights the agents use (A2's θ). Every feature is a
  count or a card in play, which both players can see, so e is sent beside any view without leaking a card. It's
  shown as e, from −1 to 1, not as a win chance: B3's map calibrates a search's mean, not e itself.
- **Review:** a new request, `review`, answers with the whole game so far for the current viewer: its seed, decks and
  players, then every action with its turn, player, text, the view after it and e. The UI works out, for each
  player, the turns where e fell most for them (from the start of a turn to the start of the next), lists the three
  biggest with the actions taken, and draws e across the game with Observable Plot, the turns marked.
- **Replays in the app:** `save_replay` writes the current game to `replays/` in the user folder under a name (the
  same rules as a deck's name, and never over an existing file); `replays` lists them; `open_replay` loads one as a
  finished game, with the viewer `"both"` unless asked, for `review`. A replay that no longer plays back (the cards or
  the engine changed) is refused with the replay's own error.
- **The UI:** a bar to move between the screens: Decks (D1's list), Watch, Replays and the developer panel. Watch picks
  both decks, both agents (an IS-MCTS agent's time a decision too), a seed if wanted, and the viewer, then shows the
  board, the actions as they come, and the controls: play and pause, one action, to the end of the turn, the speed,
  and stop. The board draws each side from its view (Prize cards left, deck and hand sizes, the hand as names or face
  down, discard, Active and Bench with HP, damage, Energy, Tool and Special Conditions, the Stadium); clicking a card
  shows its card view. When the game ends, or from Replays, the review shows the chart, the biggest falls (each a
  link to that turn), a slider through every action, and a button to save the game.
- **Slices:** D2.1 the protocol's `advance`, the stop between actions and the viewer `"both"`, with tests; D2.2
  `review` and the replay requests, with tests; D2.3 the UI's screens bar, board and Watch, with the protocol
  module's new types and tests; D2.4 the review and Replays screens, with the falls worked out in a tested function.
- **Checks:** every C++ and UI test passes; the references repeat exactly, since no agent or engine code changes; a
  watched IS-MCTS game can be paused, stepped and stopped, and closing the window mid-game is quick; a watched game
  saved and opened again reviews the same, and a replay saved by the sim opens in the app.
- **D2.1 (2026-12-08):** the [session](src/protocol/session.md)'s `advance`, which plays agents one action, a number of
  actions or a turn at a time and is stopped between actions, and the viewer `"both"`; protocol version 2, since a
  `new_game` with no person no longer plays the game. 3 new tests, and the 3 that played agent games in `new_game`
  now `advance` them. Checked: all 579 tests pass, and both references repeat exactly.
- **D2.2 (2026-12-08):** the [session](src/protocol/session.md#review-and-replays)'s `review` (the whole game so far,
  each action with its view and e from player 0's side), `save_replay`, `replays` and `open_replay`, in `replays/` in
  the user folder for the app and `pokebot serve`. An opened replay can be reviewed but not played on. 3 tests.
  Checked: all 582 tests pass, and both references repeat exactly.
- **D2.3 (2026-12-08):** the UI's screens bar (Decks, [Watch](ui/watch.md), Replays to come, Developer), the board
  and card view, and Watch's setup and controls, with their logic in `watcher.ts`; the protocol module's version 2
  types. 6 UI tests. Checked: all 13 UI tests pass, and the Watch screen works in the app.
- **D2.4 (2026-12-08):** the [review](ui/review.md): e drawn across the game with Observable Plot 0.6.19 (the UI's
  first chart dependency), a slider through every action, each player's three biggest falls linking to their turns,
  and saving; and the Replays screen, opening a saved game into its review. The falls are worked out in `falls.ts`.
  5 UI tests. Checked: all 18 UI tests pass, and a game saved from its review and opened from Replays reviews the same.
- **D2 is done (2026-12-08).** The app watches two agents play, a step, a turn or a game at a time, stops a search
  between actions, and reviews any game, watched or saved, with e across it and each player's biggest falls. Games are
  saved to and opened from `replays/` in the user folder, the same format the sim writes.

**D3's rules (2026-12-08, before any code):**
- **What it is:** a Deck screen where you paste a list, edit it, or build one from scratch by searching cards; it checks the
  list as you go, says how ready it is to play, imports the cards the app doesn't have yet, and saves it to `decks/` in the
  user folder, where Watch (and later D4 and D6) find it. Nothing in the engine or the agents changes.
- **The catalog:** every Standard-legal printing in the cached whole sets (`data/cards/raw/bulk/`, the ones `pokebot-import
  --standard` reads), grouped into distinct cards as [`standard_coverage`](tools/import/standard.md) groups them, each with
  its printings and whether it's complete (hand-written effects, or every text read by the translator). The app builds it
  at start from the cache only. With no cache yet, the Deck screen offers to download the Standard sets (about 25 requests
  to TCGdex), and does so only when asked.
- **Search** looks up the catalog by name (any part of it, case and accents ignored), and can keep one kind (Pokémon,
  Trainer, Energy). Each result shows its printings and whether it's complete; adding one adds its newest printing, and any
  printing can be chosen instead.
- **Pasting and editing:** the list is TCG Live's export format, as [`parse_decklist`](src/core/decklist.md) reads it. The
  screen shows the text and the parsed list side by side; a count changed or a card added in the list rewrites the text,
  and text typed is parsed again. A line that doesn't parse is named with its line number, and the rest still checks.
- **The check** runs on every change and gives:
  - **Legality:** [`validate_deck`](src/cards/validator/deck_validator.md)'s rules (60 cards, at most 4 of a name but
    Basic Energy, a Basic Pokémon, one ACE SPEC), plus the format: a printing not marked Standard-legal is a problem. It
    uses the catalog's cards, so a list can be checked before its cards are imported. A printing that isn't in the catalog
    is named as unknown. *Added with D3.2 (2026-12-09):* an older printing with the same rules as a card in the catalog
    (a reprint) is legal, as the format allows; some of the project's lists use such printings, from SVI, PAL and PAF. While
    some sets aren't cached, printings outside the catalog aren't judged.
  - **Readiness:** how many of the cards the engine can play as printed ("57 of 60 ready"), how many by translation, and
    for each card that isn't, what it still needs (the [`missing_effects`](src/cards/db/card_db.md#missing_effects) lines).
    Cards not imported yet are counted from the catalog, and said to need importing.
- **Importing:** the importer's per-deck work (fetch, correct, convert, write to `generated/`, link reprints, store
  translations) moves from `pokebot-import`'s `main.cpp` into `pokebot_import_lib`, so the tool and the app run the same
  code, and `pokebot-import`'s output doesn't change. The app imports from the cache first, and asks TCGdex only for
  printings it hasn't cached, and only when Import is pressed. Only card ids go to TCGdex. Cards are written where
  `pokebot-import` writes them (`data/cards/` in the data folder); an installed copy's place for them is D11's to decide.
- **Swapping the cards:** a game's `CardTable` points into the card data, so after an import the session builds new card
  data, archetype library and deck model, and swaps them in as a whole. A game already open keeps the ones it started with
  until it's closed. An import that fails swaps nothing.
- **Saving:** to `decks/` in the user folder, under a deck's name rules, as text in the export format. A data deck can be
  opened and saved as a new user deck, never over itself. Saving over your own deck asks first. A deck may be saved
  illegal or not ready: the check is shown beside it, and Watch refuses to start a game with it, with the problems named.
- **The protocol, version 3:** `deck` (a deck's text, to edit), `check_deck` (the check of a text), `search`, `catalog`
  (whether it's loaded, and downloading the sets when asked), `import_cards` and `save_deck`. `decks` adds each deck's
  check (legal, ready count).
- **Slices:** D3.1 the import moved into `pokebot_import_lib`, with tests, `pokebot-import`'s output unchanged; D3.2 the
  catalog, search and the check, with `CardDB` built from a list of cards, with tests; D3.3 the session's requests and
  the cards swapped after an import, version 3, with tests; D3.4 the Deck screen, with the editing worked out in a tested
  module, and the decks list kept current after a save.
- **Checks:** every C++ and UI test passes; the references repeat exactly; `pokebot-import --offline data/decks
  data/archetypes` prints the same before and after D3.1; in the app, a list pasted with cards not imported yet is
  checked, imported, saved, and watched in a game; a list built from scratch by search is legal and ready.
- **D3.1 (2026-12-09):** [`DeckImporter`](tools/import/deck_import.md) in `pokebot_import_lib`: what `pokebot-import`
  did with decklists (import each card once, link reprints, store translations, and each deck's readiness), returned
  instead of printed. `pokebot-import` prints the same from it. 2 tests.
  Checked: all 584 tests pass, and `pokebot-import --offline data/decks data/archetypes` prints exactly the same
  before and after.
- **D3.2 (2026-12-09):** the [catalog](tools/import/catalog.md) of Standard cards, read from the cached sets in release
  order (a set not cached is named, and an online client downloads it), with search by any part of a name, case and
  accents ignored; and the [deck check](tools/import/deck_check.md): a list read a line at a time, legality with
  `validate_deck` on a [`CardDB::from`](src/cards/db/card_db.md) its cards, imported or from the catalog, plus the
  format, and readiness counted in copies with the printings still to import. `validate_deck` takes the hint for
  unknown cards. 5 tests.
  Checked: all 589 tests pass.
- **D3.3 (2026-12-09):** protocol version 3: the [session](src/protocol/session.md#decks)'s `deck`, `save_deck`,
  `check_deck`, `search`, `catalog` and `import_cards`, and `decks` with each deck's check. The card data, archetype
  library and deck model are held as one [`Cards`](src/protocol/lab.md) the session shares with each game, so an
  import swaps them for new games while an open game keeps its own. The deck requests go to a
  [`Lab`](src/protocol/lab.md#lab), [`DeckLab`](tools/import/deck_lab.md) in the app and `pokebot serve`.
  `new_game` refuses a deck that breaks the rules or has a card the engine can't play, naming the problems. curl
  starts with no console window on Windows. 6 tests.
  Checked: all 595 tests pass.
- **D3.4 (2026-12-09):** the [Deck screen](ui/decks.md): the decks with their checks, a list's text beside its
  cards with counts to change, search with Add, the check as the text changes, Import, Download the sets, and
  Save (asking before replacing a deck of yours); the decks listed again after a save or an import, so Watch has
  them at once. The editing is in `decklist.ts`. The UI's protocol types are version 3. 6 UI tests.
  Checked: all 24 UI tests pass, and the Deck screen works in the app.
- **Delta Reign (2026-12-09):** a set TCGdex doesn't mark Standard-legal yet can be made so by listing it in
  `corrections.json`'s new `standard_sets`, applied before legality is asked in the importer, the coverage report
  and the catalog. Delta Reign (`me06`) is listed: TCGdex still marks all 141 of its cards not legal, with no
  regulation marks. Its Pokémon convert, but TCGdex's whole-set data has no text for its 24 Trainers. 1 test.
- **Two fixes from the first real deck (2026-12-09):** TCGdex's single cards have no text for Delta Reign's Trainers
  either, and a Trainer with no text counted as ready, so it would have played as doing nothing:
  [`readiness_gaps`](src/cards/db/card_db.md#readiness_gapsconst-carddef) adds it as not ready for the deck check
  and `new_game`. And a printing outside the catalog (SVI's Ultra Ball) was named unknown but not offered for
  import; it's now in `to_import`, since TCGdex may have it, and once imported it's legal as a reprint. 1 test.
- **A Stadium in two halves (2026-12-09, rules before code):** Legendary Pyroduct (DLR 94 and 95) is one Stadium
  printed on two cards. It's played only with both halves in the hand, both go into play together, and both leave
  play together (replaced by another Stadium, or discarded by an effect) to their owner's discard pile. Its
  effects file sets `"two_halves": true`; the other half is a card of the same name but another printing, so two
  copies of one half don't make it. In the engine, a player's `stadium_half` holds the second card beside
  `stadium`, and the observation shows it to both players, as the card is face up. Nothing changes for a Stadium
  of one card, and no project deck uses one in two halves, so the references repeat. Its effect: no Evolution
  Pokémon in play, either player's, has its Abilities. Built the same day: `two_halves` on the card,
  `rules::other_half`, `stadium_half` in the state, its observation, views, invariants and the agents' worlds and
  hashes (added to a hash only when there is one, so other games hash as before). 1 test.

**Tera, Ancient and Future (2026-12-16, rules before code):** with every Pokémon ex's Tera recorded and Ancient and Future
tagged, the Tera rules are checked on the real cards, and the client shows all three marks. Ancient and Future do nothing by
themselves (cards ask about them), but a player needs to see them to know what such a card will find.
- **The Tera rules, as the engine has them:** a Tera Pokémon on the Bench is prevented all damage from attacks, both players';
  damage counters an attack places still land, as does damage from anything but an attack, and in the Active Spot it takes
  damage as usual. Whether a Pokémon is Tera is its top card's. Area Zero Underdepths gives each player with a Tera Pokémon in
  play 8 Bench spaces; when a player no longer has one (Knocked Out or gone any other way) or the Stadium leaves play, they
  discard Benched Pokémon down to 5. The limit is checked after each attack, Trainer, Ability and Knock Out.
- **Checked on the real cards** (`tests/test_tera.cpp`, skipped without card data): both players have one list of Hop's Zacian
  ex (JTG 186), Wellspring Mask Ogerpon ex (TWM 64, a reprint whose Tera mark comes from PRE 27's effects), Latias ex (SSP 76),
  Area Zero Underdepths (SCR 131) and Psychic Energy, with the Pokémon taken out of the Prize cards so every test finds them.
  - Insta-Strike (30 to the Active and 30 to 1 Benched Pokémon) puts 3 damage counters on an Active Ogerpon, none on a Benched
    one, and 3 on a Benched Latias.
  - With Area Zero in play, the player with Ogerpon has 8 spaces and the one without has 5. With 7 Benched and Ogerpon Active,
    Insta-Strike Knocks Ogerpon Out: that player is asked to discard Benched Pokémon, promotes, and ends with at most 5 and 5
    spaces. The engine asks for the discard before the new Active (2 discarded, 4 left); if the ruling is to promote first, it
    would be 1 discarded and 5 left. The test holds either way, and the order is an open question until the ruling is checked.
  - The data: every Tera card in the pool is a Pokémon ex and not a Mega; no card is both Ancient and Future, and no Energy
    is either (Trainers can be: Explorer's Guidance and Awakening Drum are Ancient, Ciphermaniac's Codebreaking and Reboot
    Pod Future, and the card panel shows their badges too); a reprint (`same_as`) has the same Tera, Ancient and Future as the card it links to. Ancient and Future
    come from `corrections.json` by TCGdex id, so a reprint missing its tag is a gap the test names.
- **The protocol** stays at version 3, since it only gains fields: a card's view gains `tags` (`"ancient"`, `"future"`, or
  none), and a Pokémon in play gains `marks`, its top card's `"tera"`, `"ancient"` and `"future"` in that order. Both are on
  cards face up in play, so nothing hidden gets out.
- **The UI:** the board shows a badge for each mark after a Pokémon's name (Tera, Ancient, Future), and the card panel shows
  them under the card's name. The labels come from one tested function in `marks.ts`.
- **Checks:** every C++ and UI test passes; the references repeat exactly, since no engine or agent code changes; in the app, a
  watched mew-box game shows the badges.
- **Built (2026-12-16), not yet checked:** [`test_tera.cpp`](../tests/test_tera.cpp) (4 tests) and a views test (1);
  [`views`](src/protocol/views.md)' `tags` and `marks`; the UI's [`marks.ts`](ui/watch.md#marks) (3 UI tests) and
  `MarkBadges` on the board and in the card panel. The first run failed 2 of 743: the views test's list had 8 copies of a
  card, which `new_game` refuses (now 4, with the Prize cards swapped for Energy by the shared `test::prizes_of_energy`), and
  the data test wrongly expected only Pokémon to be Ancient or Future (now: no Energy). The second run crashed the views
  test: Pokémon a test puts in play directly aren't known to the viewer until `detail::note_visible` runs, so the view
  had no Active; the test now calls it.

**D4's rules (2026-12-16, before any code):**
- **What it is:** a Play screen where you play one of your decks against an agent: you pick your deck, its deck, how
  strong it is, how long it thinks, and whether it knows your list. The session already lets a person play (`new_game`
  with a person, `act`); D4 adds prepared mode, makes an agent's turn stoppable, and builds the screen. Nothing in the
  engine changes, and the agents play as now unless prepared.
- **Two opponent modes, prepared first.** *Prepared:* the agent is told your list exactly. An IS-MCTS player takes
  `"prepared": true`, and its deck model is then a library of one list, its opponent's deck as it was dealt, so every
  world it deals the opponent's unseen cards from is your real list. *Library* (as now): it guesses your list from the
  archetype library, which suits a deck from `data/decks` (each has its archetype folder) and misleads it for your own
  lists until E2. Honest mode, inferring a list outside the library, is E2's and isn't in D4. Until then the Play
  screen has prepared on by default and says, either way, what the agent knows. `prepared` on any other agent is
  refused, since only IS-MCTS deals worlds. A prepared game's `review` names it (`"prepared": true` on that player),
  and its replay plays back as any other, since a replay records actions, not searches.
- **Strength:** the screen offers four levels, each an agent the session has, with its measured Elo from B4's ladder
  beside it (the reference, IS-MCTS at 42 iterations, at 0; measured agent against agent on the eight decks, so a
  guide, not a measure against people):
  - *Beginner:* greedy (−490);
  - *Casual:* planner (−273);
  - *Strong:* IS-MCTS, 0.5 s a decision (+72, as 344 iterations);
  - *Custom:* any agent the session has, and for IS-MCTS its seconds a decision (0.1 to 10).

  The levels and their numbers are in one tested module, so they're changed in one place when B4's ladder is run on
  the 26 decks.
- **Your seat:** random by default (the player who goes first is the engine's coin flip either way), or player 0 or 1.
  A seed can be given, so a game can be played again with the same shuffle and coin flips.
- **Playing:** the board is D2's, drawn from your view only, so it shows nothing you couldn't see. When it's your
  decision, the decision's text and your legal actions are shown as buttons, grouped by kind in the engine's order (an
  action is chosen by its place, as `act` takes it); there's no dragging or clicking on cards in D4. Analysis isn't
  offered while you play: that's D5.
- **The agent's turn:** with a person, `act` plays the agents until you decide or the game ends, and each action comes
  as an event while it does. The screen shows the events one at a time at a chosen pace (at once, 0.5 s or 1 s each),
  in a log beside the board, so you can follow its turn, and your next choice waits until the last one is shown.
- **Stopping:** `stop()` now also ends the agents' play inside `new_game` and `act`, after the action under way, as it
  does `advance`; the reply is then the game's state with the agent still to decide. In a person's game, `advance` is
  allowed whenever it isn't the person's decision, and with `"turn": true` or no count it plays the agents until the
  person decides or the game ends. So closing the window during the agent's turn waits for one decision at most, and a
  client that stopped can carry on. This changes when `act` answers, so the protocol becomes version 4.
- **The end:** the result, then D2's review of the game from your side (your view only, with e across it and your
  biggest falls) and saving it as a replay. *Play again* starts the same setup with a new seed, *Rematch* with the same
  seed.
- **Which decks:** your deck is any deck `decks` lists; one that isn't legal or ready is shown but can't be picked, with
  its check's reason. The agent's deck is any deck too, or *a random data deck*.
- **Tests:** in C++, a prepared IS-MCTS agent's model holds exactly the opponent's list, `prepared` on another agent is
  refused, and `review` names it; `stop()` from another thread ends an `act` during an agent's turn, and `advance`
  then carries on to the person's decision, with the game the same as one played without stopping; the existing
  person-game tests hold. In the UI: the strength levels, the event pacing and the grouping of actions, as tested
  functions.
- **Slices:** D4.1 the protocol (prepared, stopping `act`, `advance` in a person's game, version 4), with tests; D4.2
  the Play screen's setup and the levels module; D4.3 playing: the board, the actions, the paced log; D4.4 the end:
  the review, saving, play again and rematch.
- **Checks:** every C++ and UI test passes; the references repeat exactly, since no agent changes unless prepared; a
  whole game played in the app against each level, prepared and not; closing the window during the agent's turn is
  quick.
- **D4.1 (2026-12-16), built, not yet checked:** the [session](src/protocol/session.md)'s `"prepared": true` for an
  IS-MCTS player (its own deck model over `prepared_library`, a library of the opponent's one list, kept by the game;
  refused on anyone else; named in `review`); `stop()` ending the agents inside `new_game` and `act` after the action
  under way; `advance` in a person's game playing the agents to the person's decision (or `actions` of them). Protocol
  version 4, in C++ and the UI's types (`Player.prepared`, `ReviewPlayer`). 2 tests: the stop is sent from the event
  callback after the agent's first action, so it lands at the same place every run. 751 in all.
- **D4.1 checked (2026-12-16):** all 751 tests pass, and the UI's tests and build.
- **D4.2 (2026-12-16), built, not yet checked:** the [Play screen](ui/play.md)'s setup, first in the screens bar and
  where the app opens: your deck and its deck (unplayable ones greyed out with the reason; its deck can be a random
  playable data deck), the four levels with their Elo and what it means, Custom's agent and seconds, prepared (on, for
  IS-MCTS only) with what the agent knows, your seat and a seed. Starting shows the board where you first decide. The
  logic is in `play.ts` (8 UI tests); the component is `PlayScreen.tsx`, since `Play.tsx` and `play.ts` would both
  resolve as `./play` on Windows. The type-check passes.
- **D4.2 checked (2026-12-16):** in the app, a game against Strong from a random data deck starts with the person in a
  random seat and stops at their first decision (choose who goes first), the board from their side only.
- **D4.3 (2026-12-16), built, not yet checked:** playing, in [`playing.ts`](ui/play.md#playingts): your legal actions
  as buttons grouped by kind (taken only once every action before is shown), the agent's actions shown one at a time
  at a pace (at once, 0.5 s or 1 s; yours at once) in a *You*/*It* log with the board following them, *Show the rest*,
  *Stop its turn* and *Let it carry on*, and the result at the end. 7 UI tests with a fake engine and sleep. The
  type-check passes.
- **D4.3 checked (2026-12-16):** all tests pass, and a game was played in the app (where the fault below was found).
- **D4.4 (2026-12-16), checked 2026-12-17:** the end of a game on the Play screen: the result from the person's
  side, D2's review from their view (chart, slider, falls, saving), *Play again* (same setup, new seed) and *Rematch*
  (same seed). In `playing.ts`: `playAgain`, `rematch` and `over`, with 1 more UI test (8). The type-check passes.
- **D4 is done (2026-12-17).** The Play screen plays your deck against an agent at one of four levels, prepared or
  guessing your list from the library, in either seat: your choices as grouped buttons, the agent's turn shown at a
  pace and stoppable, and at the end the result, the review from your side, saving, *Play again* and *Rematch*. Playing
  it found three faults, all fixed: 12 Delta Reign evolutions listed as Basic, Crispin attaching a second Energy of the
  same type, and (brought out by Crispin's fix) a world's stand-ins for cards the opponent chooses from their own hand.
- **Crispin, found playing D4 (2026-12-17), rules before code:** Crispin says to search for up to 2 Basic Energy of
  different types, put 1 into your hand and attach the other to 1 of your Pokémon, then shuffle. Its effects searched
  1 Basic Energy into the hand, then attached any 1 Basic Energy from the deck, so both could be the same type: the
  attach step's `different_types` couldn't help, since it compares only cards chosen in one step, and the chosen cards
  are cleared after each move.
  - **The engine:** an effect run remembers the types of the Energy it has moved (`moved_types`, a bit for each type of
    each Energy card any step moved, by the first type it provides). A choice step with `"other_types": true` offers
    only Energy whose type isn't among them, and nothing at all if the effect hasn't moved an Energy yet ("the other"
    needs a first). `attach_to` and `search_deck` take it. The state and info-set hashes add
    `moved_types` only when it isn't 0, so every other game hashes as before.
  - **Crispin** (SCR 133, and its reprints through `same_as`): put up to 1 Basic Energy into the hand (the search
    already allowed finding none), then attach up to 1 Basic Energy of another type (`"up_to": true, "other_types":
    true`), then shuffle. Every outcome the card allows is reachable, and no other: the one put into the hand is chosen
    first, then the other; finding none attaches none. With only one type of Basic Energy in the deck, the one found
    goes into the hand and nothing is attached, which is what the card says ("put 1 of them into your hand").
  - **The card's text** (C1) says "of a different type" for `other_types`.
  - **Tests:** with a deck of two types, the attach offers only the other type; with one type, the Energy goes to the
    hand and nothing is attached; with nothing put into the hand, nothing is attached.
  - **Built (2026-12-17), not yet checked:** `EffectRun::moved_types`, `Step::other_types` (read by `attach_to` and
    `search_deck`), the filter in the interpreter's `choosable`, both hashes (only when not 0; `state_hash.cpp` edited
    by hand), the text's "of a different type", and Crispin's effects file. `test_crispin.cpp`, 3 tests (755 in all).
    The game the user saved may no longer play back if Crispin attached the same type in it, since the replay's
    actions would now be illegal; the app then names the replay's error.
  - **A world bug it brought out:** the next run failed 1 of 755, the real-deck world test (mega-absol against
    basic-box, which plays Crispin, so the games changed): "no hidden card to stand in for one an effect chose". A
    world fills in a hidden card an effect chose from the dealt cards of the zone it's chosen from, but it always used
    the acting player's own hand or deck. When an effect has the opponent choose from their own hand (Xerosic's
    Machinations, `opponent_discards`), the cards are the opponent's, and late in a game the acting player's deck can
    be empty. It now uses the opponent's hand for those, and the error names the card and the step. 1 test (756).
  - **Checked (2026-12-17):** all 756 tests pass.
- **A data fault found playing D4.3 (2026-12-16):** the app offered Talonflame ex (DLR 88) as a Basic in setup.
  TCGdex lists 12 Delta Reign printings of evolutions as Basic with nothing to evolve from: Talonflame ex (88, 124)
  and Meowscarada ex (14), Stage 2 from Fletchinder and Floragato; Mega Golisopod ex (11, 118, 135), Mega Golurk ex
  (47, 122, 137), Mega Malamar ex (69, 123) and Zoroark ex (67), Stage 1 from Wimpod, Golett, Inkay and Zorua.
  `corrections.json` now gives each its stage and pre-evolution, and their files in `generated/` were patched the same
  way (an import keeps the files already there; each patched file is exactly what an import writes). Talonflame ex
  still reaches the Bench from the hand through Excited Dive (`bench_self` doesn't ask for a Basic). Mega Floette ex
  (CRI) is listed as Basic and is one, as the user confirmed. A new test, `test_pool_stages.cpp`, fails on any Basic
  whose species is also an evolution's, with Mega Floette ex the one checked exception. Decks with these cards
  (talonflame-dusknoir, mega-rayquaza and some archetype lists) play differently now, so any reference run with them
  changes; they were already due a new baseline on the 26 decks.

**The polished app, D12–D16: rules (2026-12-17, before any code).** With all of Standard playable and D4 done, the app gets a
proper look and the Play screen is played the way a card table is, before D6. One section at a time: first the style (D12),
locked down away from the two core screens, then the Play screen (D13), the deck builder (D14) and the rest (D15). Every
screen made later uses the same style. D5–D10 wait until D15 is done.
- **D12, the style first:** the look and the way components are built are settled before the core screens, on a
  smaller screen, then applied to every screen after it.
  - **The folder structure:** the UI's files in folders by unit, as the C++ side and `tools/import` are, by common
    practice: the app shell, the protocol, the styles, shared building blocks, card drawing, and a folder for each screen
    that owns its components and logic. Tests sit beside what they test, and `docs/ui/` follows the same folders. The
    exact folders grow with the work rather than being fixed here.
  - **Component rules:**
    - One component a file, named for it; small and single-purpose, a big one split into parts in its feature's folder.
    - Logic in plain `.ts` modules with vitest tests; components draw state and report events through props
      (`onChoose`, `onClose`), and hold only their own view state (open, hovered).
    - A component is shared only once two screens use it, or when it's one of the kit's basic blocks (button, pop-up,
      menu, drawer); otherwise it stays in its screen's folder.
    - No colour, font or size hard-coded in a component: only the theme tokens, through Tailwind classes. Variants (a
      primary or quiet button) are props, not copied class strings.
    - Imports go one way: screens use the shared folders; shared building blocks use nothing game-specific; no screen
      imports another screen.
    - Accessible by default: real buttons and labels, focus visible, Escape closes pop-ups, keyboard paths for every
      action the mouse has.
  - **The proving ground:** the shell (header, navigation, the gear menu) and the Replays screen, small and not core, are
    the first to use the kit. A **Style** page under Developer shows every kit block and card face in each state: the living
    reference the later screens are checked against.
  - **Steps:**
    1. **D12.1, the move:** the files into folders, with every import fixed; nothing looks different, every test passes.
    2. **D12.2, the tokens and the kit:** the theme in `styles/`, the fonts, the kit's blocks, and the Style page.
    3. **D12.3, the card faces:** the full and compact faces, on the Style page.
    4. **D12.4, the proof:** the shell and the Replays screen rebuilt with the kit; what doesn't fit the style is fixed in
       the kit, not around it.
  - **D12.1 (2026-12-17), built, not yet checked:** `ui/src/` in folders: `app/` (`main.tsx`, `App.tsx`), `protocol/`,
    `styles/`, `lib/` (`wait`, moved out of the watcher so the Play screen no longer imports the Watch screen's file),
    `cards/` (the card panel and marks), `board/`, `review/` (shared by Play, Watch and Replays), and `features/` with
    `play/`, `decks/`, `watch/`, `replays/` and `dev/`. Imports, `index.html`, `ui/README.md` and the `docs/ui/` links
    follow. No code changed but the imports; `tsc` passes.
- **D13, the Play screen, uses D12's kit and cards;** its steps below drop what D12 already built.
- **The look, chosen by the user:** four colours: Space Indigo `#283044` (the table and the chrome), Steel Blue `#78A1BB`
  (zones, outlines, what you can act on), Mint Cream `#EBF5EE` (cards, pop-ups, text on dark) and Khaki Beige `#BFA89E`
  (warm accents: the opponent's side, highlights). Each Energy type also has its own colour, used only for type pips and
  type marks. Fonts are the ones Windows has (Bahnschrift for headings, numbers and the HUD; Segoe UI for text), so nothing
  is downloaded. The colours, fonts and spacing are Tailwind theme tokens in the UI's styles, so no screen hard-codes a
  colour.
- **Inspiration, not a copy:** TCG Live's layout and its way of playing, by drag and click, are the model. Its art, card
  backs, Poké Ball and branding aren't used; the table, card backs and buttons are pokebot's own.
- **The cards:** no art yet (D16). A card is drawn from its data, with a place kept for art later. The full face shows
  everything: name, stage and what it evolves from, type, HP, abilities, attacks with costs and damage, weakness, resistance,
  retreat, rule marks (ex, Mega, Tera, ACE SPEC, Ancient and Future), and a Trainer's or Energy's text. A compact face on the
  table shows the name, HP and damage, type, attached Energy and Tool, and conditions; hovering or holding a card shows its
  full face. The faces come from the engine's `card` replies, cached in the UI.
- **The stage:** the table is laid out once at 16:9 (1920 by 1080) and scaled to fit the window, letterboxed if needed, so
  zones never move and drop targets stay where you expect.
- **The table's layout, as TCG Live's:** the opponent at the top, you at the bottom; the Active Pokémon facing each other at
  the centre, each Bench in a row behind its Active; Prize cards on the left and deck and discard pile on the right of each
  side, each with its count; your hand spread along the bottom; the opponent's hand as card backs at the top with its count;
  the Stadium between the Actives; on the right, the turn button (End turn) and each side's Prize count. A gear button opens
  the menu (stop the game, the pace of its turn, the log, save, leave).
- **Playing by gesture, not buttons.** Every move is one of the engine's legal actions, shown as a gesture:
  - **Drag from your hand:** a Basic Pokémon to the Bench (or the Active spot in setup); an Evolution onto the Pokémon it
    evolves; an Energy or a Tool onto a Pokémon; an Item, Supporter or Stadium onto the table to play it.
  - **Drag your Active onto a Benched Pokémon** to retreat to it.
  - **Click a Pokémon in play** for a pop-up of what it can do: its Abilities and attacks, with the ones usable now lit and
    the rest dimmed with why (cost, once a turn). Click the Stadium to use it.
  - **While dragging,** the legal targets light up and everything else dims; a drop on anything else springs back, so no
    illegal move can be sent. Only cards with a legal move can be picked up.
  - **End turn** is the one button on the table.
- **Choices an effect asks for** come as pop-ups or on the table, never as a list of sentences: cards to choose (a search,
  a discard, Energy to move) as a grid of full faces in a pop-up, with how many to pick and Done; a Pokémon to choose
  (a switch, a target, a new Active) by clicking it on the table under a banner saying what for; yes or no, coin flips and
  the first player as small pop-ups. A pop-up can be shrunk to look at the table and opened again.
- **The protocol, version 5:** each legal action also says its gesture: the card it moves (by its place in the hand), where
  it comes from, where it goes (the side and slot), and which Ability or attack. The sentence stays, for the log and for
  screen readers. Nothing else in the protocol changes, and the engine's actions don't change.
- **Pop-ups and drawers give the table room:** the game setup (decks, strength, seat, seed) is a pop-up before the game;
  the log is a drawer from the side; a zone (discard pile, Lost Zone, Prize cards once known) opens in a pop-up; the end of
  the game is a pop-up with the result, Play again, Rematch and the review.
- **Motion, at the key moments:** cards slide to where they go, damage numbers rise and fade, a Knock Out fades the card
  out, a banner shows whose turn it is, and the agent's moves play out at the pace chosen. Drag and hover feedback is
  instant. Motion is off when Windows asks for reduced motion.
- **Code:** our own pointer-event drag and drop (no new dependency), in `ui/src/table/`. The rules stay in the engine; the
  UI only matches gestures to the legal actions it's given. D13's table lives in the Play screen's folder. Pure logic (gesture matching, layout, the stage's scale) gets
  vitest tests; the protocol change gets C++ tests.
- **D13's steps, each checked by the user in the app before the next:**
  1. **D13.1, the protocol:** version 5's gestures on each legal action, with tests; `protocol.ts` and its doc.
  2. **D13.2, the stage:** the 16:9 stage and its scaling (the look and the card faces come from D12).
  3. **D13.3, the table:** the layout above, showing a game (it plays with the old buttons until D13.4).
  4. **D13.4, the gestures:** drag and drop, the Pokémon pop-up, End turn; the action buttons go.
  5. **D13.5, the choices:** the card-grid pop-up, choosing on the table, the small pop-ups, the zone viewer.
  6. **D13.6, around the game:** the setup pop-up, the menu, the log drawer, the end-of-game pop-up.
  7. **D13.7, motion:** the key moments above.
- **D14–D16** get their own rules when they start. D15 puts Watch and Replays on the same table.

### E: Model research

| | Goal | Depends on |
|---|---|---|
| E1 | A held-out-list benchmark: how the agents and the belief do on lists they were never tuned on, starting with the 24 existing lists | — |
| E2 | Opponent inference for lists outside the library (the lab's honest mode) | E1 |
| E3 | A policy prior for IS-MCTS: the and-tree's score as the baseline, then a learned model | A3 |
| E4 | Model 4, the deck-building GA: an archetype's flexible slots first, then the whole pool | A3, C4 |

- **E2:** while the opponent's list is always in the library, today's Bayes belief is already close to the right posterior from the
  cards seen. A user's list is usually not in the library, which is where the gain is. Measure the belief first (log loss,
  accuracy of the true archetype after N cards), from saved games. The tests that the opponent's list never leaks must still hold.
- **E3:** the and-tree already scores every macro-action, so a prior from that score is almost free. A learned prior has to beat
  it. Training targets from 42-iteration visit counts are noisy, and selection runs constantly, so the prior must stay cheap.
- **E4:** fitness 1 / (1 + W·H(D) + L(D)) against a gauntlet. With cheap agents, fitness rewards decks that exploit weak play,
  engine approximations and wrong translations, so what it finds is also a bug report. In the lab it becomes D10's suggestions.

### Phases

1. **Foundation:** A1, then A2, A3, A4 and B1.
2. **A first app:** D1, D2 and D3.
3. **Coverage (moved up, 2026-12-10):** C3, with C2's drafting and C1 built inside it, so a pasted Standard deck is ready
   at once; then B2, with C7's steps 1–3 and 5.
4. **The lab's core:** D4 (prepared mode first), B4, D6 and D7, then B3 and D5. (B2, B3 and B4 were done early, 2026-12-07
   to 08.)
5. **The gauntlet:** C4 and the rest of C7 (with the translator's sentence shapes from C2); E1 and E2 (honest mode); D8.
6. **Depth and release:** D9, E3, E4 and D10, then D11.

Tracks C and D can run side by side from phase 2. The engine stays the only place the rules live.

### Where it stands (2026-12-16)

- **Done:** A1–A4; B1–B4 (the protocol and `Session`, time budgets and streamed analysis, the shown win chance, the results
  store and ratings); D1–D4 (the app: shell, watch and review, the Deck screen, playing your deck against an agent); C1 (the text
  writer, built as C3.3) and C3: every Standard card (H–J regulation marks, Delta Reign included) has effects, the engine list
  and text list are empty, and C3's scaffolding is gone. The card data is in a folder per set (`generated/<SET>/`,
  `effects/<SET>/`, `raw/cards/<SET>/`). Every non-Mega Pokémon ex has its Tera check recorded (`rules`), and Ancient and Future
  are tagged in `corrections.json`. The Tera rules have tests on the real cards, and the app shows Tera, Ancient and Future. C7's
  set updates (steps 1–3 and 5): `pokebot-import --sets`, `--standard --new` and `--rotation`, first run 2026-12-16.
- **Started:** C4. 26 real decks in `data/decks/` and 85 archetype lists (at least three a deck), entered by hand; the first runs
  with them found and fixed three engine bugs (a second request for a new Active, a question asked twice, a game left with
  nothing to decide after a Checkup Ability's question).
- **Next:** the polished app first (rules written 2026-12-17): D12, the style, starting with D12.1 (the folder move);
  then D13, the Play screen as a card table played by gesture; D14, the deck builder; D15, the rest. After that, the rest of
  phase 4: D6, D7, then D5. The 26 decks change every deck-against-deck number measured on the eight (the A1
  baseline, A2's fit, B2's 0.5 s measurement, B3's map, B4's ladder): a new baseline comes first wherever one is compared
  against.

## Known gaps and notes

- **TCGdex has no rule-box data.** Tera can't be detected automatically. Each non-Mega Pokémon ex
  is checked by hand and recorded in its effects file (all of them as of 2026-12-16, from TCG Live's list); the importer
  reminds you about any that aren't recorded yet (see [Recording Tera](data/cards/README.md#recording-tera)).
- **Ancient and Future** come from `tags` in `corrections.json`, by TCGdex id, since TCGdex doesn't give them. A new
  printing of an Ancient or Future card needs its tag added there.
- **No test for `CurlProcessClient`**, by design: it needs the network. Everything that uses it is
  tested through a fake client.
- **`CardDB::load` fails if `data/cards/generated/` doesn't exist.** Run `pokebot-import` first
  after cloning.
