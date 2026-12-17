# pokebot documentation

These docs mirror the repository: the documentation for `src/cards/card/card.cpp` lives at
`docs/src/cards/card.md`, and so on. Start with the [roadmap](roadmap.md) for where the project stands.

## How the pieces fit today

```
data/decks/*.txt ──► decklist parser ──► TcgdexClient ──► convert_card ──► data/cards/generated/*.json
                     (src/core)          (tools/import)   (tools/import)            │
                                              │                                      ▼
                                         data/cards/raw/            data/cards/effects/*.json
                                         (download cache)                    │
                                                                             ▼
                                                                CardDB::load ──► CardDef
                                                                (src/cards)         │
                                                                                    ▼
                          deck validator ──► CardTable ──► new_game / legal_actions / apply
                          (src/cards)        (src/engine)              │
                                                                       ▼
                       Agent::choose ◄── observe ◄──── play_game ──► replays, pokebot-sim, pokebot
                       (src/agents)    (src/engine)    (src/harness)  (src/harness, tools/sim, src/client)
```

Only `tools/import` talks to TCGdex. The engine only uses `CardDB` and `CardDef`. Agents never see
the game state: each decision they get an `Observation` of what their player could see, and the
legal actions.

## Index

| Area | Doc | Covers |
|---|---|---|
| Project | [roadmap.md](roadmap.md) | Milestones and current status |
| `src/core` | [decklist.md](src/core/decklist.md) | Decklist parser |
| `src/core` | [paths.md](src/core/paths.md) | Where data and user files are |
| `src/cards` | [card.md](src/cards/card/card.md) | `CardDef`, enums, card JSON |
| | [card_db.md](src/cards/db/card_db.md) | Card database, effects-file merging |
| | [program.md](src/cards/effects/program.md) | The effect language: building blocks, filters, steps |
| | [card_text.md](src/cards/text/card_text.md) | Card text written from effects (C1) |
| | [deck_validator.md](src/cards/validator/deck_validator.md) | Deck-building rules |
| `src/engine` | [README.md](src/engine/README.md) | **Start here for the engine:** how it works, decisions, turn phases |
| | [game_state.md](src/engine/game/game_state.md) | `GameState`, `CardTable`, Pokémon in play, decisions |
| | [action.md](src/engine/actions/action.md) | `Action` and every action kind |
| | [engine.md](src/engine/engine.md) | `new_game`, `legal_actions`, `apply`, shared helpers |
| | [setup.md](src/engine/setup/setup.md) | Opening hands, mulligans, setup decisions |
| | [turn.md](src/engine/actions/turn.md) | Turn flow, `continue_game`, Pokémon Checkup |
| | [main_actions.md](src/engine/actions/main_actions.md) | Bench, evolve, attach, retreat |
| | [combat.md](src/engine/actions/combat.md) | Attacks, damage, Knock Outs, Prize cards, winning |
| | [conditions.md](src/engine/actions/conditions.md) | Special Conditions and Pokémon Checkup |
| | [lasting.md](src/engine/actions/lasting.md) | Lasting effects ("during your next turn") |
| | [abilities.md](src/engine/actions/abilities.md) | Abilities you choose to use, Stadium actions |
| | [rules.md](src/engine/rules/rules.md) | The questions cards can change: HP, costs, damage, turn limits |
| | [events.md](src/engine/events/events.md) | Moments cards react to, the event hook |
| | [interpreter.md](src/engine/effects/interpreter.md) | Running effects and their choices |
| | [custom.md](src/engine/effects/custom.md) | One-of-a-kind cards (Rare Candy, Transformation Tome) and the Bench limit |
| | [knowledge.md](src/engine/knowledge/knowledge.md) | What each player knows: seen cards, revealed cards, shuffled card numbers |
| | [observation.md](src/engine/observation/observation.md) | `Observation`: the game as one player sees it |
| | [invariants.md](src/engine/invariants/invariants.md) | Consistency checker |
| | [describe.md](src/engine/describe/describe.md) | States, observations and actions as text |
| | [fixed_vector.md](src/engine/shared/fixed_vector.md), [rng.md](src/engine/shared/rng.md) | Fixed-capacity list, seeded RNG |
| `src/agents` | [agent.md](src/agents/agent.md) | The `Agent` interface |
| | [random_agent.md](src/agents/random/random_agent.md) | Random and biased random agents |
| | [human_agent.md](src/agents/human_agent.md) | A person typing their choices |
| | [world.md](src/agents/world.md) | `World`: a game state consistent with an observation, to try actions on |
| | [evaluation.md](src/agents/evaluation/evaluation.md) | The evaluation function e: features, weights, utility |
| | [greedy_agent.md](src/agents/greedy/greedy_agent.md) | The greedy agent: one action ahead in a few worlds |
| | [action_class.md](src/agents/planner/action_class.md) | Det, Fin and the rest of Bnd: which actions the turn planner searches through |
| | [state_hash.md](src/agents/planner/state_hash.md) | State hashes and the turn planner's closed set |
| | [plan.md](src/agents/planner/plan.md) | Plans (macro-actions), δ*, plan values and follow-up choices |
| | [or_tree.md](src/agents/planner/or_tree.md) | The turn planner's or-tree mode: a line this turn that reaches a goal |
| | [and_tree.md](src/agents/planner/and_tree.md) | The turn planner's and-tree mode: the best plans this turn, by branch-and-bound |
| | [planner_agent.md](src/agents/planner/planner_agent.md) | The Planner agent: Model 1 playing a game |
| | [deck_model.md](src/agents/flat_mc/deck_model.md) | The archetype library: the decklists agents know, to guess the opponent's from |
| | [playout.md](src/agents/flat_mc/playout.md) | Playouts: playing a determinization on for r turns and scoring it |
| | [flat_mc_agent.md](src/agents/flat_mc/flat_mc_agent.md) | The flat MC agent: the turn planner's best plans, each played out in determinized worlds |
| | [info_set.md](src/agents/is_mcts/info_set.md) | IS-MCTS's information-set key: an observation hashed with cards by what they are |
| | [tree.md](src/agents/is_mcts/tree.md) | The IS-MCTS tree: nodes, UCB1 with availability counts, backpropagation |
| | [is_mcts.md](src/agents/is_mcts/is_mcts.md) | The IS-MCTS search: determinize, select or expand, play out, back up |
| | [is_mcts_agent.md](src/agents/is_mcts/is_mcts_agent.md) | The IS-MCTS agent: Model 2 playing a game |
| | [macro_actions.md](src/agents/is_mcts/macro_actions.md) | The moves at an IS-MCTS node: and-tree plans, cached for the searcher, or single actions |
| `src/harness` | [match.md](src/harness/match.md) | `play_game`, how games end |
| `src/protocol` | [views.md](src/protocol/views.md) | What the client is shown, as JSON (B1) |
| `src/protocol` | [session.md](src/protocol/session.md) | The session: the requests a client sends and what it gets back (B1) |
| `src/protocol` | [lab.md](src/protocol/lab.md) | The card data as one swappable piece, and the deck lab a session asks (D3) |
| | [replay.md](src/harness/replay.md) | Saving games and playing them back, as either player |
| | [random_deck.md](src/harness/random_deck.md) | Random legal decks from the pool's complete cards, for the stress run (C3.4) |
| | [arena.md](src/harness/arena.md) | The match harness: one agent against another, in parallel, with confidence intervals |
| | [budget_lab.md](src/harness/budget_lab.md) | Timing the and-tree at cheap budgets against the full one, for IS-MCTS's opponent nodes |
| | [planner_lab.md](src/harness/planner_lab.md) | Measuring the turn planner: wins found, and nodes with and without the closed set and f_bound |
| | [calibration.md](src/harness/calibration.md) | How well the search's mean predicts the result, and the map that turns it into a win chance (B3) |
| | [store.md](src/harness/store.md) | The results store: arena runs kept as files, checked, and each game counted once (B4) |
| | [ratings.md](src/harness/ratings.md) | Bradley–Terry ratings of the stored agents, on the Elo scale with 95% intervals (B4) |
| `src/client` | [main.md](src/client/main.md) | The `pokebot` command: `play`, `watch`, `replay` |
| `src/app` | [main.md](src/app/main.md) | The `pokebot-app` window: the deck lab's app (D1) |
| | [bridge.md](src/app/bridge.md) | Between the window and the session: requests in order on a thread of their own, `stop` at once |
| `ui` | [README.md](../ui/README.md) | The app's web UI: setting it up, testing and building it, and its files |
| | [protocol.md](ui/protocol.md) | The protocol's types and the `Engine` every screen talks through |
| | [play.md](ui/play.md) | The Play screen: your deck against an agent, its strength and what it knows |
| | [watch.md](ui/watch.md) | The Watch screen: starting a game, the controls, the board, and its tests |
| | [review.md](ui/review.md) | A game's review (the chart, the slider, the biggest falls, saving) and the Replays screen |
| | [decks.md](ui/decks.md) | The Deck screen: pasting, editing and searching, the check, importing and saving |
| `tools/import` | [main.md](tools/import/main.md) | The `pokebot-import` command |
| | [tcgdex.md](tools/import/tcgdex.md) | TCGdex lookup, cache, retries |
| | [convert.md](tools/import/convert.md) | TCGdex → our card format |
| | [http_client.md](tools/import/http_client.md) | HTTP requests via curl |
| | [standard.md](tools/import/standard.md) | Coverage of Standard: distinct cards and which have their effects |
| | [translate.md](tools/import/translate.md) | Card text to effects: the translator |
| | [text_check.md](tools/import/text_check.md) | Written card text read back by the translator: the round trip |
| | [worklist.md](tools/import/worklist.md) | The cards still to draft, with their text and what the translator read |
| | [review.md](tools/import/review.md) | The review sheet for a batch of drafted effects files |
| | [set_updates.md](tools/import/set_updates.md) | New sets, new cards and rotation (C7) |
| | [deck_import.md](tools/import/deck_import.md) | Importing a deck's cards and saying how ready it is, for the command and the app |
| | [catalog.md](tools/import/catalog.md) | The Standard cards from the cached sets, and searching them by name |
| | [deck_check.md](tools/import/deck_check.md) | Checking a list as it's written: legal in Standard, and how ready to play |
| | [deck_lab.md](tools/import/deck_lab.md) | The deck lab behind the session's deck requests: catalog, search, check, import |
| `tools/sim` | [main.md](tools/sim/main.md) | The `pokebot-sim` command: stress tests, speed, narrated games |
| `tests` | [README.md](tests/README.md) | Test suite and helpers |
| `data/cards` | [README.md](data/cards/README.md) | `sets.json`, card JSON format, effects files |
| `data/decks` | [README.md](data/decks/README.md) | Decklists |
| `data/archetypes` | [README.md](data/archetypes/README.md) | The archetype library: each deck's list and its variants |

## Libraries and executables

| Target | Kind | Contents |
|---|---|---|
| `pokebot_lib` | static library | `src/core`, `src/cards`, `src/engine`, `src/agents`, `src/harness`, `src/protocol`, `src/app/bridge.cpp` |
| `pokebot_import_lib` | static library | `tools/import` except `main.cpp`, so tests can use it |
| `pokebot` | executable | `src/client/main.cpp`, with `pokebot_import_lib` for the deck lab |
| `pokebot-app` | executable | `src/app/main.cpp`, built on Windows (`POKEBOT_BUILD_APP`), with `pokebot_import_lib` for the deck lab |
| `pokebot-import` | executable | `tools/import/main.cpp` |
| `pokebot-sim` | executable | `tools/sim/main.cpp` |
| `pokebot_tests` | executable | `tests/*.cpp` |

## Building, testing, formatting

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
```

The code style is defined in [`.clang-format`](../.clang-format): 4-space indents, indented
namespaces, braces on every `if` and loop. Format a file in VS Code with **Shift+Alt+F**.
