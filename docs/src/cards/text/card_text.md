# `src/cards/text/card_text` — card text written from effects

**Files:** [`src/cards/text/card_text.hpp`](../../../../src/cards/text/card_text.hpp), [`src/cards/text/card_text.cpp`](../../../../src/cards/text/card_text.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot`

C1 of the roadmap: writes a card's rules text from its effects alone, in the wording of the current sets, with Energy
as `{R}`. It never reads the card's real text, so what it writes is ours: it can be committed, shown in the app (C5),
and set beside the real text when people review effects (C3). It's the [translator](../../../tools/import/translate.md)
run backwards: each piece of the [effect language](../effects/program.md) is written in the words the translator reads,
so the translator can read the text back and [check](../../../tools/import/text_check.md) it gives the same effects.

```cpp
const std::string text = write_attack_text(card.attacks[0]);
// "Search your deck for up to 2 Basic {R} Energy cards, reveal them, and put them into your hand. Then, shuffle your deck."
```

## Functions

| Function | What it writes |
|---|---|
| `write_card_text(card)` | Every part of the card that has effects: each attack (`"<id> <name>: attack <attack>"`), each Ability (`": ability <ability>"`), and a Trainer's or Special Energy's card text (`"<id> <name>"`), labelled as [`missing_effects`](../db/card_db.md) labels them. A `WrittenPart` has the `label`, the `attack` or `ability` name (empty for the card text) and the `text` |
| `write_attack_text(attack)` | An attack's text from its `effects` and `first_turn` |
| `write_card_rules_text(card)` | A Trainer's text from its `requires`, `effects` and `first_turn`; a Stadium's `effects` as "Once during each player's turn, that player may …" |
| `write_effects_text(effects)` | Any list of effects, as a Trainer's would be written |
| `fully_written(text)` | Whether the text has no `[no text for …]` in it |

## How it writes

- **One clause for each step,** in order, each a sentence. Steps nested in `if`, `may` and `choose_one` are joined with
  "and" into one sentence, as the translator splits them.
- **The damage step:** where the compiler would put it anyway (first, or straight after the last step that changes the
  damage) it isn't written. A Tool discarded first is "Before doing damage, discard all Pokémon Tools from your
  opponent's Active Pokémon." Anywhere else it's written as `[no text for the damage at this point]`.
- **"Flip a coin. If tails, this attack does nothing."** An attack that ends in an `if` on heads, after a flip, whose
  `then` does the damage, is written that way, with two coins as "If either of them is tails" or "If both of them are
  tails".
- **Searches** say "a" for one card and "up to N" for more, end with "Then, shuffle your deck." unless `"shuffle":
  false`, and several one-card searches in a row that shuffle once are one sentence ("a Basic {R} Energy card and a
  Basic {L} Energy card").
- **Requirements** a Trainer's effects already imply (a card in the discard pile to take, a Benched Pokémon to switch
  with) aren't written, as cards don't print them; the rest are "You can use this card only if …", and a discard cost
  first is "You can use this card only if you discard 2 other cards from your hand."
- **"If you do"** comes before a step that follows a switch, as on Prime Catcher, unless the card's requirements show
  the step was meant to happen anyway. A Trainer that needs its Active Pokémon to be the kind it switches out says so in
  the switch: "Switch your Active Team Rocket's Pokémon with 1 of your Benched Team Rocket's Pokémon."
- **Special Conditions** in a row are one sentence: "Your opponent's Active Pokémon is now Burned and Confused."

## What it can't write yet

A part it can't write says so in its text, as `[no text for …]`, and the [check](../../../tools/import/text_check.md)
counts it as not written. In C3.3.1 that's every Ability, every always-on effect (`passive`), a Stadium's trigger,
`two_halves`, and Special Energy, which C3.3.2 adds, and the few shapes of a step the translator has no words for.

## Tests

[`tests/test_card_text.cpp`](../../../../tests/test_card_text.cpp), tag `[card_text]`.
