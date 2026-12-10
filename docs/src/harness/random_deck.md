# `src/harness/random_deck` — random legal decks from the pool

**Files:** [`src/harness/random_deck.hpp`](../../../src/harness/random_deck.hpp), [`src/harness/random_deck.cpp`](../../../src/harness/random_deck.cpp)

C3.4's stress run plays games between decks built at random from the pool's complete cards, so the cards C3's
batches write get played, not only the decks' cards. [`pokebot-sim --random-decks N`](../../tools/sim/main.md#random-decks)
uses it.

```cpp
const RandomDeckPool pool = random_deck_pool(db);
Rng rng(seed);
const Decklist deck = random_deck(pool, db, rng);
```

## The pool

`random_deck_pool(db)` takes every card that [`readiness_gaps`](../cards/db/card_db.md#readiness_gapsconst-carddef)
finds nothing missing on, and puts printings with the same rules together as one card: the same name, kind, stage, HP,
text, Abilities, attacks (name, damage, text) and the Energy it provides. Each card is listed under its first printing
by id.

| Field | What it is |
|---|---|
| `cards` | One printing of each complete card |
| `card_of` | Every complete printing's id → its card's index in `cards`, so a game's cards can be counted as cards, not printings |
| `pokemon`, `trainers`, `special_energy` | The cards of each kind |
| `basic_energy` | An Energy type → its Basic Energy card |

## A deck

`random_deck(pool, db, rng)` builds a deck that is legal and can play, with every choice made by `rng`, so the same
seed gives the same decks:

1. **Its types:** 1 or 2 (even chances), from the types of the pool's Basic Pokémon. Every Pokémon in the deck has
   only these types.
2. **Its Pokémon:** a number from 12 to 20 is chosen, then Pokémon of the deck's types are drawn with equal chance
   until there are that many. Each one comes with what it evolves from (a Stage 2 with a Stage 1 and a Basic of the
   names it names), from 1 to 4 copies of the top and at least as many of each stage below, as far as the 4-copy rule
   allows. A Pokémon whose line isn't in the pool is passed over, and a line that would make more than 20 is cut to one
   of each or passed over.
3. **Its Trainers:** a number from 25 to 35 (and no more than leaves 8 cards for Energy). A deck with a Stage 2 gets
   1 to 4 Rare Candy first, if the pool has it. Then Trainers are drawn with equal chance, 1 to 4 copies each (one of
   an ACE SPEC, and only one ACE SPEC), until the number is reached.
4. **Its Energy:** the rest, at least 8. Half the decks get up to 4 Special Energy (no more than leaves 8 Basic). The
   rest is Basic Energy, shared evenly between the types its attacks' costs need (Colorless needs none), or its own
   types if they need none.
5. The [deck validator](../cards/validator/deck_validator.md) checks it.

A deck that can't be finished (no line fits, too few Trainers) is thrown away and another tried, up to 100 times; then
it throws `std::runtime_error`.

## Tests

[`tests/test_random_deck.cpp`](../../../tests/test_random_deck.cpp), tag `[random_deck]`: the pool on a made-up set
of cards (a reprint counted once, a card with nothing to play by left out), 30 decks checked for legality, types,
whole lines, Rare Candy with a Stage 2, a Pokémon whose line is missing left out and the counts in their ranges, the
same seed giving the same deck, and 4 games between random decks from the real pool with every invariant checked
(skipped without the real card data).
