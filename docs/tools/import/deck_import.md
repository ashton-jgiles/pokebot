# `tools/import/deck_import` — importing a deck's cards

**Files:** [`tools/import/tcg_dex/deck_import.hpp`](../../../tools/import/tcg_dex/deck_import.hpp), [`tools/import/tcg_dex/deck_import.cpp`](../../../tools/import/tcg_dex/deck_import.cpp)
**Library:** `pokebot_import_lib` · **Namespace:** `pokebot::import`

What [`pokebot-import`](main.md#what-it-does) does with decklists, as a library, so the command and the app (D3) run the
same code. It prints nothing: the command prints what it returns.

## API

```cpp
struct CardPlaces {
    std::filesystem::path generated; // where converted cards are written
    std::filesystem::path effects;   // the hand-written effects files
};

DeckImporter(TcgdexClient& tcgdex, nlohmann::json corrections, CardPlaces places);
std::vector<ImportedCard> add(const Decklist& deck);
void finish();
Readiness readiness(const Decklist& deck, const CardDB& db) const;
```

1. **`add`** imports each card of a deck not already imported by this importer (cards shared between decks are
   imported once): it fetches the card through the [`TcgdexClient`](tcgdex.md), applies the corrections, converts it
   and writes `<generated>/<id>.json`, and collects review notes. It gives back an `ImportedCard` for each card it tried:
   its `label` (`TST 4`), `id` (`TST-4`), the `name` TCGdex gives (empty if it couldn't be fetched), the
   `decklist_name` when the decklist names it differently, and the `error` if it failed. A card that fails doesn't stop
   the others.
2. **`finish`** links reprints and stores translations, over everything in `generated/`, as the command always has.
   Then it drops each review note the card's effects already answer, its own file's or else the linked reprint's: the
   Tera check once they give `rules`, a Special Energy's once they give `provides` or `provides_when`, and "Trainer with no rules text"
   once they give anything to play it by.
3. **`readiness`** says, for a deck, how many distinct cards it has, how many are ready to play and how many of those by
   translation, and a line for each card that needs a look: `not imported`, `translated`, `needs effects`, an older
   printing and the card whose effects it uses, or a printing TCGdex doesn't mark Standard-legal. It needs the cards
   loaded with [`CardDB::load`](../../src/cards/db/card_db.md) after `finish`.

`review()`, `distinct()`, `failures()`, `name_mismatches()`, `links()` and `translations()` give the rest of what the
command reports.

## Tests

[`tests/test_deck_import.cpp`](../../../tests/test_deck_import.cpp), tag `[deck_import]`, with a fake TCGdex and a
temporary folder: cards shared between decks imported once, written, a decklist name that differs noted, and each deck's
readiness with its translated and unfinished cards; and a card that can't be fetched failing alone, a Pokémon ex's Tera
note, and a printing not marked Standard-legal named; and a note the linked reprint's effects answer dropped by `finish`.
