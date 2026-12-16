# `tools/sim/main.cpp` — the `pokebot-sim` command

**File:** [`tools/sim/main.cpp`](../../../tools/sim/main.cpp) · **Executable:** `pokebot-sim`

Plays many games on the real decks: one kind of agent against itself, to stress-test the engine
and measure its speed; one agent against another (`--agents A,B`), to measure win rates through
the [match harness](../../src/harness/arena.md); or one game narrated move by move. It also saves
and prints [replays](../../src/harness/replay.md).

## Usage

It reads `cards/generated`, `cards/effects`, `archetypes` and every `decks/*.txt` (or the decks
`--decks` names) from the [data folder](../../src/core/paths.md): `data` in the working folder, or
next to the program or above it, so a build finds the repository's from anywhere. Run
`pokebot-import` first. It never reads the player's own decks. Files it writes on its own (in
`replays/`) and paths given to it are relative to the working folder.

```bash
./build/debug/tools/sim/pokebot-sim.exe [--games N] [--agent random|biased|greedy|planner|flatmc|ismcts|endgame] [--seed S] [--no-check] [--decks D,E,...]
                                        [--print [--save-replay FILE]] [--replay FILE] [--as 0|1|all]
                                        [--agents A,B [--threads N] [--save-replays K] [--save-games FILE] [--store DIR [--label-a L] [--label-b L]]]
                                        [--runs DIR] [--check-store DIR] [--ratings DIR]
                                        [--check-games FILE] [--evaluate FILE,FILE,... [--threads N] [--save-weights DIR] [--reference NAME]
                                         [--score-weights FILE,FILE,...]]
                                        [--calibrate FILE,FILE,... [--threads N] [--calibration A,B]]
                                        [--planner-samples M] [--planner-or-budget N] [--planner-and-budget N]
                                        [--mc-plans K] [--mc-playouts N] [--mc-depth R] [--mc-policy P] [--mc-greedy-worlds W] [--mc-greedy-choices]
                                        [--mcts-iterations N] [--mcts-iterations-a N] [--mcts-iterations-b N]
                                        [--mcts-c C] [--mcts-c-a C] [--mcts-c-b C] [--mcts-depth R] [--mcts-plans K]
                                        [--mcts-opponent-budget B] [--mcts-opponent-plans K] [--mcts-fresh-worlds] [--mcts-final-mean [--mcts-min-visits N]]
                                        [--seconds S] [--seconds-a S] [--seconds-b S]
                                        [--weights FILE] [--weights-a FILE] [--weights-b FILE]
                                        [--playout-weights-a FILE] [--playout-weights-b FILE]
                                        [--planner-lab N [--every K]] [--budget-lab N [--every K]]
                                        [--endgame-prizes P] [--endgame-worlds M] [--endgame-depth D] [--endgame-nodes N]
                                        [--endgame-min-depth D]
                                        [--endgame-lab N [--every K]]
                                        [--random-decks N [--agent random|biased] [--seed S] [--no-check]]
```

| Option | Default | Meaning |
|---|---|---|
| `--games N` | 1000 | Games to play |
| `--agent A` | `biased` | `random`, `biased` (see [random agents](../../src/agents/random/random_agent.md)) `greedy` ([greedy agent](../../src/agents/greedy/greedy_agent.md)), `planner` ([planner](../../src/agents/planner/planner_agent.md)), `flatmc` ([flat MC](../../src/agents/flat_mc/flat_mc_agent.md)), `ismcts` ([IS-MCTS](../../src/agents/is_mcts/is_mcts_agent.md)) or `endgame` ([IS-MCTS with the endgame solver](../../src/agents/endgame/endgame_agent.md)); both players get the same kind |
| `--seed S` | 1 | Game `i` uses seed `S + i`; agents are seeded from it too |
| `--no-check` | | Skip the invariant check after every action (about 2.5× faster) |
| `--decks D,E,...` | every deck in `data/decks` | Play only these decks, by name (`dragapult`, not the file). Agents that model the opponent's deck then know only these decks' [archetypes](../../data/archetypes/README.md), so a run on the first four decks plays exactly as it did before the other four were added |
| `--print` | | Play **one** game with seed `S` and print every action |
| `--save-replay FILE` | | With `--print`: also save that game as a replay |
| `--random-decks N` | | Instead of the decks: [play N games between random decks](#random-decks) from the pool's complete cards |
| `--check-replays` | | Save every game as replay text, load it and play it back, checking it ends in exactly the same state. A game that doesn't is saved to `replays/mismatch-seed-S.json`, and the run exits with 1 |
| `--replay FILE` | | Print a saved replay instead of playing |
| `--as 0\|1\|all` | `all` | With `--print` or `--replay`: show only what that player saw |
| `--agents A,B` | | Play agent `A` against agent `B` instead (see [below](#one-agent-against-another)). `--games` is then the number of games **per deck pairing** |
| `--threads N` | one per hardware thread | With `--agents`: games played at once |
| `--save-games FILE` | | With `--agents`: save every game to `FILE`, one [replay](../../src/harness/self_play.md) a line; `FILE` must not exist. Not with `--save-replays` |
| `--check-games FILE` | | Play back every game in `FILE` and count its [positions](../../src/harness/self_play.md) |
| `--store DIR` | | With `--agents`: keep the run and every game in the [results store](../../src/harness/store.md) `DIR` (B4), with each agent's settings as one line, the data's fingerprint, the program version and the time, and print its id. Not with `--save-replays` |
| `--label-a L`, `--label-b L` | the program version | With `--store`: the agents' labels, to tell apart an agent changed in code |
| `--runs DIR` | | List the runs in the store `DIR`: each one's agents, labels, settings, decks and scores, marking runs on older data, and how many different games it holds on the data now |
| `--check-store DIR` | | Play back every game in the store `DIR` and check each run's totals; exits 1 if any run fails |
| `--ratings DIR` | | [Rate](../../src/harness/ratings.md) the agents of the store `DIR`'s games on the data now: Bradley–Terry on the Elo scale with 95% intervals, the reference IS-MCTS (default settings, the learned weights) at 0 if it played, and the agents that can't be rated with their reasons |
| `--evaluate FILE,FILE,...` | | Measure how well the evaluation predicts the results of the [saved games](../../src/harness/self_play.md) in the files: the [evaluation lab](../../src/harness/evaluation_lab.md), with [fitted weights](../../src/harness/weight_fit.md) among its models. `--threads N` sets how many games and fits run at once |
| `--calibrate FILE,FILE,...` | | Search each [saved game](../../src/harness/self_play.md)'s positions with IS-MCTS (`--mcts-iterations` and the other `--mcts-*` settings) and measure how well its mean predicts the results, raw and through a fitted map: the [calibration lab](../../src/harness/calibration.md) (B3). `--threads N` sets how many games run at once. Not with `--seconds`, so a run repeats |
| `--calibration A,B` | | With `--calibrate`: also score the map with slope `A` and offset `B`, as it is |
| `--reference NAME` | `hand-scaled-terms` | With `--evaluate`: the [model](../../src/harness/evaluation_lab.md#in-the-sim) the others are compared with |
| `--score-weights FILE,FILE,...` | | With `--evaluate`: score the [weights in these files](../../src/harness/evaluation_lab.md#saved-weights) as they are, against the first, instead of the usual models. Not with `--reference` or `--save-weights` |
| `--save-weights DIR` | | With `--evaluate`: save each fitted model's weights, fitted on every seed in the files, to `DIR/NAME.txt`. Those files must not exist |
| `--save-replays K` | | With `--agents`: save every `K`th game to `replays/arena/` |
| `--planner-samples M` | 1 | The [planner](../../src/agents/planner/planner_agent.md)'s sampled worlds for a plan that ends in chance or hidden cards |
| `--planner-or-budget N` | 200 | The planner's node budget for its win search (the or-tree) |
| `--planner-and-budget N` | 300 | The planner's node budget for its best-plan search (the and-tree) |
| | | The three `--planner-*` settings apply to `flatmc`'s and `ismcts`'s searches too (for `ismcts`, the and-budget is the searcher's), so the agents compared search the same |
| `--mc-plans K` | 16 | [Flat MC](../../src/agents/flat_mc/flat_mc_agent.md)'s plans played out each decision: the and-tree's top K |
| `--mc-playouts N` | 64 | Flat MC's playouts each decision, split evenly over its plans |
| `--mc-depth R` | 2 | How far a [playout](../../src/agents/flat_mc/playout.md) runs: to the start of the searching player's R-th next turn (0 scores right after the plan) |
| `--mc-policy P` | `greedy` | Who plays the playouts: `greedy` or `biased` |
| `--mc-greedy-worlds W` | 1 | Worlds for each decision of a Greedy playout |
| `--mc-greedy-choices` | | Flat MC leaves its decisions outside the main phase to Greedy, as the Planner does. By default it plays them out like its plans |
| `--mcts-iterations N` | 42 | [IS-MCTS](../../src/agents/is_mcts/is_mcts_agent.md)'s iterations each decision |
| `--mcts-c C` | 0.7 | Its exploration constant |
| `--mcts-iterations-a N`, `--mcts-iterations-b N` | `--mcts-iterations`' | With `--agents A,B`: A's or B's IS-MCTS iterations, for `ismcts` and `endgame`; with `--seconds`, the cap. The header shows both when they differ (B4.4) |
| `--mcts-c-a C`, `--mcts-c-b C` | `--mcts-c`'s | With `--agents A,B`: A's or B's exploration constant, for `ismcts` and `endgame` |
| `--mcts-depth R` | 2 | How far its playouts run past a leaf, as `--mc-depth` |
| `--mcts-plans K` | 16 | Plans at the searcher's nodes |
| `--mcts-opponent-budget B` | 25 | Nodes for the opponent's and-tree at an opponent node (from the [budget lab](../../src/harness/budget_lab.md)) |
| `--mcts-opponent-plans K` | 4 | Plans at the opponent's nodes |
| `--mcts-fresh-worlds` | off | Deal every iteration a fresh world, instead of the [matched worlds](../../src/agents/is_mcts/is_mcts.md#matched-worlds-matched_worlds) the agent uses by default |
| `--mcts-final-mean` | off | Play the best mean among the root moves visited often enough, not the most visited |
| `--mcts-min-visits N` | 3 | With `--mcts-final-mean`: the visits a move needs (at least 1) |
| `--seconds S` | none | A time limit for each IS-MCTS search and endgame solve, of `ismcts` and `endgame` (B2). Iterations are then capped at `--mcts-iterations` if it's given, else 1,000,000. A timed run depends on the machine and its load, so it doesn't repeat; the header says so |
| `--seconds-a S`, `--seconds-b S` | `--seconds` | With `--agents A,B`: one side's time limit, so a timed agent can play an untimed one |
| `--weights FILE` | learned for `ismcts` and `endgame`, hand-set for the others | The [evaluation's weights](../../src/agents/evaluation/weights.md) for every agent, from a file `save_weights` wrote, such as a fit's. Not with the labs, which use the hand-set weights |
| `--weights-a FILE`, `--weights-b FILE` | `--weights` | With `--agents A,B`: one side's weights, so an agent can play itself on different ones |
| `--playout-weights-a FILE`, `--playout-weights-b FILE` | that side's weights | With `--agents A,B`: the weights one side's [playouts](../../src/agents/flat_mc/playout.md) are played with; their ends are still scored with the side's weights |
| `--planner-lab N` | | Play `N` Greedy-against-Greedy games and measure the planner's searches at one in every `K` main-phase decisions ([planner lab](../../src/harness/planner_lab.md)). Uses `--seed`, `--planner-samples` and `--planner-or-budget`, and prints its progress after each game to stderr |
| `--budget-lab N` | | Play `N` Greedy-against-Greedy games and, at one in every `K` main-phase decisions, time the and-tree at budgets 25, 50, 100 and 150 against `--planner-and-budget` and report what each gives up ([budget lab](../../src/harness/budget_lab.md)). Uses `--seed` and `--planner-samples` |
| `--endgame-lab N` | | Play `N` Greedy-against-Greedy games, count the hidden-card worlds at every main-phase decision and, at one in every `K` with at most `P` Prize cards left, time a two-segment search without pruning ([endgame lab](../../src/harness/endgame_lab.md)). Uses `--seed`, `--planner-and-budget`, `--planner-samples` and the `--mcts-*` plan settings, and loads the archetype library |
| `--endgame-prizes P` | 2 | The [endgame agent](../../src/agents/endgame/endgame_agent.md) solves when either player has at most `P` Prize cards left (1 to 6); with `--endgame-lab`, the most Prize cards left for a tree |
| `--endgame-worlds M` | 4 | The [endgame solver](../../src/agents/endgame/endgame_solver.md)'s worlds, for the agent and the lab |
| `--endgame-depth D` | 2 | The endgame solver's deepest depth, for the agent and the lab |
| `--endgame-min-depth D` | 2 | The endgame agent plays the solver's plan only if the solve reached depth `D`; otherwise IS-MCTS decides |
| `--endgame-nodes N` | 10000 | The endgame agent's node budget a solve, 0 for none (the lab always solves without one) |
| | | The endgame solver's plans follow `--mcts-plans` at `--planner-and-budget` at the root and `--mcts-opponent-plans` at `--mcts-opponent-budget` below; the agent's IS-MCTS takes every `--mcts-*` setting |
| `--every K` | 5 | With `--planner-lab`, `--budget-lab` or `--endgame-lab`: which decisions to measure |

With `flatmc` or `ismcts`, the [archetype library](../../data/archetypes/README.md) is loaded from
`data/archetypes/`, and a match prints a line with each one's settings. Their counters include the
time spent in playouts (and for `ismcts`, in each side's and-trees), so a run shows what a playout or
an iteration costs.

**Pairings:** decks are sorted by file name, whatever order `--decks` names them in. Game `i` plays deck `i mod n` against deck
`(i / n) mod n`, so every pairing, including mirrors, comes up equally often.

## One agent against another

`--agents A,B` runs [`run_arena`](../../src/harness/arena.md): `A` against `B` on every deck
pairing (A's deck, B's deck), 64 with the eight decks, each seed played once with `A` in each seat, on several threads.
`--games N` is per pairing, so `--games 1000` plays 64,000 games. `--no-check` makes it faster, as
for the stress test. It can't be combined with `--print` or `--check-replays`.

```
./build/release/tools/sim/pokebot-sim.exe --agents greedy,random --games 1000 --no-check
```

It prints the speed, A's score (wins, plus half the draws, per game) with its 95% confidence
interval, the same split by who went first and by deck pairing, how the games ended, and how A won
and lost: by Prize cards, by the loser having no Pokémon left, or by the loser's deck running out
(a loss by deck-out is A's own deck running out). With a planner on either side, the header also gives
its settings. For an agent that measures itself (the
[planner](../../src/agents/planner/planner_agent.md)) it then prints its counters per game. While it plays, it
prints a progress line about every 5% of the games to the error stream, with the time so far and an
estimate of the time left. Results
don't depend on `--threads`. With the same agent on both sides (`--agents random,random`) they're
labelled `random-A` and `random-B`. Replays saved with `--save-replays` are named
`NNNNN-seed-S-<player 0's agent>-<deck>-vs-<player 1's agent>-<deck>.json`; print one with `--replay`.

**Match speed** (Milestone 5 sign-off, release build, `--agents A,B --games 1000 --no-check`, 16,000
games; the reference machine has 16 hardware threads):

| Match | 16 threads | 1 thread (`--threads 1`, `--games 100`) |
|---|---|---|
| `random,random` | about 21,700 games/s, 4.5 million actions/s | |
| `greedy,random` after step 5.6b (Greedy scores each action as it stands) | about 2,810 games/s | |
| `greedy,random` at sign-off (Greedy also plays out its follow-up choices) | about 856 games/s; 840 with invariant checks | about 92 games/s |
| `greedy,biased` at sign-off | about 892 games/s | |
| `planner,greedy` at the Milestone 6 sign-off (1 sampled world, budgets 200 and 300) | about 33.9 games/s; 32.5 with invariant checks | about 3.5 games/s (`--games 10`) |
| `flatmc,planner` at step 7.5 (K = 4, N = 32, r = 1, Greedy playouts with 1 world; `--games 100`) | about 18.4 games/s | |
| `flatmc,planner` at the Milestone 7 sign-off (K = 16, N = 64, r = 2, choices played out; `--games 1000`) | about 5.3 games/s with invariant checks | |
| `ismcts,flatmc` at step 8.5 (64 iterations, C = 0.7, r = 1; `--games 100`) | about 2.6 games/s | |
| `ismcts,flatmc` in 8.6 (matched worlds, r = 2, 42 iterations; `--games 100`) | about 3.1 games/s | |
| `ismcts,flatmc` at the M8 sign-off (the defaults; `--games 1000`, 16,000 games) | about 2.8 games/s, 2.0 with invariant checks | |
| `endgame,ismcts` in 9.6 (only depth-2 solves played; `--games 100`) | about 2.0 games/s | |
| `endgame,ismcts` at the M9 sign-off (the defaults; `--games 1000`, 16,000 games) | about 1.4 games/s with invariant checks | |
| `ismcts,ismcts` in 10.5 (the defaults; `--games 400`, the run without stalls) | about 3.1 games/s | |
| `ismcts,ismcts` in 10.6's match (the defaults; `--games 400`, learned θ on both sides) | about 3.3 games/s | |
| `ismcts,ismcts` at the M10 sign-off (the defaults; `--games 1000`, 16,000 games, learned θ against hand θ) | about 3.1 games/s with invariant checks | |
| `endgame,ismcts` in 10.7 (the defaults; `--games 400`, learned θ on both sides) | about 1.2 games/s (the machine slowed during the run) | |
| `flatmc,flatmc` in 10.5 (the defaults; `--games 400`) | about 2.2 games/s | |
| `greedy,greedy` in 10.5 (`--games 1000`) | about 228 games/s | |
| `ismcts,ismcts` at A1 (the defaults, all eight decks; `--games 10`, 640 games) | about 0.5 games/s (the machine was slow that day) | |
| `ismcts,ismcts` after A3's Ability-lock fix (the same run) | about 2.6 games/s; back to back, 0.56× the time of the build before it | |
| `ismcts,ismcts` after A3's second fix, the passives once per evaluation (the same run) | about 3.6 games/s; back to back, 0.74× the time of the first fix | |
| `ismcts,ismcts` after A3's third fix, the Knock Out check (the same run) | about 3.9 games/s; back to back, 0.69× the time of the second fix | |

Greedy builds 3 worlds per decision and tries every action in each, so it costs about 9 ms per game
on one thread against Random. Playing out follow-up choices (step 5.6c) made it about 3.3 times
slower.

## Stress test output

```
Played 100000 games (biased vs biased) across 4 decks in 52.0 s
  1924.2 games/s, 0.3 million actions/s
  average 40.1 turns, 151.7 actions per game
Ended by:
  Prize cards        31067  (31.1%)
  no Pokemon left    18325  (18.3%)
  deck-out           50565  (50.6%)
  draw                  43  (0.0%)
  action limit           0  (0.0%)
Player who went first won 51.0% of decided games
Invariants checked after every action: no problems found
```

If an invariant breaks, it stops with the seed, the broken rules and the game state (see
[`play_game`](../../src/harness/match.md)), and saves the game to `replays/invariant-seed-S.json`. Play it
back with `--replay` to see every action up to the one that broke it.

With `--agents`, a game that fails for any reason, a broken invariant or an error inside an agent's
search, stops the match: the sim prints the game's seed, agents and decks and how many actions it got
through, and saves it to `replays/failed-seed-S.json`.

**Speed:** use the release build for real numbers. On the reference machine, `--games 20000
--agent biased --seed 7`:

| Version | `--no-check` | With checks |
|---|---|---|
| Milestone 2 (no effects) | about 10,000 games/s, 1.0 million actions/s | about 4,100 games/s |
| Step 3.4 (attack and Trainer effects, Special Conditions) | about 5,100 games/s, 0.7 million actions/s | about 1,700 games/s |
| Step 3.5a (damage formulas) | about 4,250 games/s, 0.6 million actions/s | about 1,650 games/s |
| Step 3.7a (lasting and always-on effects) | about 4,340 games/s, 0.6 million actions/s | |
| Step 3.7b (Abilities you use) | about 3,920 games/s, 0.6 million actions/s (games are 44.5 turns now: draw Abilities empty decks faster) | |
| Step 3.8a (Special Energy, exact cost matching) | about 3,720 games/s, 0.6 million actions/s | |
| Step 3.9 (one-of-a-kind cards, 8-space Bench) | about 3,130 games/s, 0.5 million actions/s | |
| Step 3.10 (`apply_legal`, no heap use when listing main-phase actions) | about 5,480 games/s, 0.8 million actions/s | about 1,920 games/s |
| Step 4.1 (each player's knowledge recorded after every action) | about 4,630 games/s, 0.7 million actions/s | |
| Step 4.3 (each agent is shown an observation, built at every decision) | about 2,860 games/s, 0.4 million actions/s | |
| Step 4.4 (every action recorded for replays) | about 2,860 games/s: no measurable cost | |
| Milestone 4 sign-off | about 2,860 games/s, 0.4 million actions/s | about 1,420 games/s; about 1,090 with `--check-replays` and no invariant checks |
| Milestone 5 sign-off (`Observation` carries the engine's stack) | about 2,880 games/s, 0.4 million actions/s: no measurable cost | |

Games are longer now (about 145 actions each, up from about 100), so compare actions/s between
versions. The release preset uses link-time optimization; without it the
[rules](../../src/engine/rules/rules.md) questions cost about 15%.

At the Milestone 3 sign-off, the main costs were:
- **`apply` built the legal action list a second time** to check the action. The harness now calls
  `apply_legal` with the list it already has.
- **Merging duplicate choices** used a heap-allocated list four times per main phase. It now looks
  through the actions already offered instead.
- **Trainer requirements were checked once per copy** in hand. Three Rare Candy meant three searches
  of every Stage 2 against every card in the game. Each card name is checked once now, and a
  requirement stops at the first pair it finds.

Together these took the simulator from about 3,130 to 5,480 games/s. Seeded runs end exactly as
before, so no game plays differently.

```bash
cmake --preset release
cmake --build --preset release
./build/release/tools/sim/pokebot-sim.exe --games 100000 --no-check
```

## Random decks

```bash
./build/release/tools/sim/pokebot-sim.exe --random-decks 1000 --seed 1
```

Plays N games, each between two decks built by [`random_deck`](../../src/harness/random_deck.md) from every complete
card in the pool, not only the decks' cards, with every invariant checked after every action (unless `--no-check`).
Game `i` uses seed `S + i`, and the decks are drawn one after another from one `Rng` seeded with `S`, so a run repeats
exactly. Only `random` and `biased` play: the agents that model the opponent's deck need its archetype, and a random
deck has none, so `--agent` with any other is refused, as are `--decks`, `--agents`, `--print` and the labs.

A game that throws, breaks an invariant or reaches the action limit is saved to `replays/random-seed-S.json`, with both
decks, the moves up to the failure and why in its `note`, so `--replay` shows it. The run goes on, and exits with 1.

```
Played 1000 games (biased vs biased) between random decks from 1234 complete cards in 40.0 s
  25.0 games/s; average 20.0 turns, 150.0 actions per finished game
Ended by:
  prize cards          ...
  ...
Failed: 0
Complete cards played at least once: 1100 of 1234 (89.1%)
Invariants checked after every action
```

A card counts as played when it's put into play from the hand (set up, put on the Bench, evolved, attached, or a
Trainer played), its Ability is used, it's used as a Stadium, or it attacks.

## Narrating a game

```bash
./build/debug/tools/sim/pokebot-sim.exe --print --seed 3
```

This plays the first two decks against each other and prints the board at the start of every turn,
then each action, using [`describe`](../../src/engine/describe/describe.md):

```
Turn 1, player 1's turn - waiting on player 1: main phase
...
  > player 1: attach Psychic Energy to Active Dreepy
  > player 1: retreat, bringing in Bench 1 Meowth ex
  > player 1: end the turn
```

It plays the game with [`play_game`](../../src/harness/match.md) and prints it with
[`print_replay`](../../src/harness/replay.md), so it's the same as printing a saved replay.

## Replays

```bash
./build/debug/tools/sim/pokebot-sim.exe --print --seed 7 --save-replay replays/game7.json
./build/debug/tools/sim/pokebot-sim.exe --replay replays/game7.json --as 1
```

The first saves the game it prints. The second prints it again as player 1 saw it: the opponent's
hand is a count, their setup is face down, and what a search that doesn't reveal found is hidden.

```
Game 7: basic-box.txt (player 0, biased) vs dragapult.txt (player 1, biased)
As player 1 saw it

Turn 0, player 0's turn - waiting on player 0: choose who goes first
...
  > player 0: go second
  > player 0: make a face-down Pokemon the Active Pokemon
  > player 0: put a face-down Pokemon on the Bench
  > player 0: finish setting up
  > player 1: make Fezandipiti ex the Active Pokemon
  > player 1: finish setting up
```

A replay that no longer plays back, because the cards or the engine changed, stops with the action
that failed.

`--check-replays` tests the whole round trip at scale: the Milestone 4 sign-off runs 10,000 games with it.

It ends with the final board and how the game ended. Narration includes hidden cards: it's a
debugging view, not a player's view.

## Exit codes

| Code | Meaning |
|---|---|
| 0 | Every game finished |
| 1 | A game hit the action limit, an invariant broke, a random-deck game failed, or loading data failed |
| 2 | Bad arguments (usage is printed) |
