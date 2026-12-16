# `src/protocol/views` — what the client is shown, as JSON

**Files:** [`src/protocol/views.hpp`](../../../src/protocol/views.hpp), [`src/protocol/views.cpp`](../../../src/protocol/views.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot::protocol`

The first part of B1 (see the [roadmap](../../roadmap.md#b-the-engine-as-a-service)): functions that turn
what a player can see into JSON for the client. The [`Session`](session.md) that answers the client's requests (B1.2)
sends these. JSON is `nlohmann::ordered_json` (`Json`), so keys come out in the order written.

```cpp
Json card_view(const CardDef& def, const CardTextSource& text);
Json observation_view(const Observation& observation);
Json actions_view(const Observation& observation, const std::vector<Action>& actions);
Json event_view(const GameState& before, const Action& action, const GameState& after, int viewer);
Json analysis_view(const Observation& observation, const std::vector<RootChoice>& choices);
```

## Nothing hidden gets out

Every view of a game is built from an [`Observation`](../engine/observation/observation.md), never from
the `GameState`, so it can show only what that player can see. `event_view` takes the states before and
after, but uses only [`describe`](../engine/describe/describe.md) as the viewer, which names only what
they saw.

A card is `{"id", "name"}`, from the observation's card definitions, or `null` when the viewer can't
see it (a face-down Pokémon in setup). The engine's own card numbers are never sent: the client doesn't
need them, since it answers with an action's place in the list, and a number could follow one copy of a
card through a shuffle.

## The views

**A card** (`card_view`): its id, name and kind; for a Pokémon its stage, what it evolves from, HP, types,
Weakness, Resistance, Retreat Cost, Abilities (name, text) and attacks (name, cost, damage, text); for a
Trainer its kind; for an Energy its kind and what it provides; for every card the rule flags (`ex`, `mega`,
`tera`, `ace_spec`), its `tags` (`"ancient"` or `"future"`, or none), its text and `text_source`.

The text comes from a `CardTextSource`, the one place card text comes from, so it can be swapped.
`ImportedText` gives the text imported locally from TCGdex (`text_source` `"imported"`), which stays out
of git; C1's own text will be another source.

**The game** (`observation_view`): the viewer, turn, current and first player, phase, result; the decision
(its kind, whose it is, and its text from `describe_decision`); what's been done this turn (Energy
attached, Supporter, Stadium, retreat); and each player's side: Prize cards (the count, and `known_prizes`: the ones the viewer knows, each with its slot and whether it's face up), deck size, hand size, the hand
cards the viewer knows (all of their own, the known ones of the opponent's), discard, Lost Zone, the cards
being played (a Trainer while its effect resolves), Active, Bench, Stadium and mulligans. A Pokémon in play has its card, its evolution stack, HP and max HP, damage
counters, Energy, Tool, Special Conditions and `marks`: its top card's `"tera"`, `"ancient"` and `"future"`, in that
order (none for a face-down Pokémon). Ancient and Future do nothing by themselves; they're shown because cards ask
about them. Both are on cards face up in play, so nothing hidden gets out.

**Legal actions** (`actions_view`): `[{"kind", "text"}]`, in the order the engine lists them. The client
answers with a place in this list.

**An event** (`event_view`): `{"type": "action", "player", "kind", "text"}`, the text being how `viewer`
saw the action.

**Analysis** (`analysis_view`): `{"plans": [{"actions": [text, ...], "visits", "mean", "win_chance"}]}`,
IS-MCTS's ranked plans with their visits, mean e and chance of winning: B3's
[chosen map](../harness/calibration.md#the-chosen-map) of the mean, null for a plan with no visits. Each action is
described from the current view, so a card the plan would first draw shows as "an unseen card".

Kinds are names in `snake_case` (`to_string` for `ActionKind`, `DecisionKind`, `TurnPhase` and
`GameResult` here; for `CardKind`, `Stage`, `TrainerKind` and `EnergyKind` in [`card`](../cards/card/card.md)).

## Tests

[`tests/test_protocol_views.cpp`](../../../tests/test_protocol_views.cpp), tag `[protocol]`: every kind
has a name; a Pokémon's and a Trainer's views have their facts and imported text; Tera, Ancient and Future show on
the real cards' views and on Pokémon in play, from either viewer; after 40 actions each
viewer sees their own hand in full and only the known part of the opponent's, with its size; and actions,
events and analysis carry the engine's own descriptions, and a plan's win chance is the chosen map's, null
without visits.
