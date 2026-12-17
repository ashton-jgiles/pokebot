# `tools/import/catalog` — the Standard cards, to search

**Files:** [`tools/import/standard/catalog.hpp`](../../../tools/import/standard/catalog.hpp), [`tools/import/standard/catalog.cpp`](../../../tools/import/standard/catalog.cpp)
**Library:** `pokebot_import_lib` · **Namespace:** `pokebot::import`

Every Standard-legal printing in the whole sets of [`data/cards/sets.json`](../../../data/cards/sets.json), grouped
into distinct cards by [`standard_coverage`](standard.md), for the app's Deck screen (D3) to search and check lists
against before their cards are imported.

## API

```cpp
struct CatalogSets {
    std::vector<std::pair<std::string, nlohmann::json>> sets; // code and cards, in sets.json's order
    std::vector<std::string> missing;                         // codes that couldn't be read
};

CatalogSets read_catalog_sets(TcgdexClient& tcgdex, const std::filesystem::path& sets_file);
std::string fold_name(std::string_view text);

class Catalog {
    static Catalog build(TcgdexClient& tcgdex, const std::filesystem::path& sets_file,
                         const nlohmann::json& corrections, const std::filesystem::path& effects_dir);
    bool loaded() const;   // it has cards
    bool complete() const; // it has cards, and every set was read
    const std::vector<std::string>& missing_sets() const;
    const std::vector<StandardCard>& cards() const;
    const StandardCard* printing(std::string_view id) const;
    const StandardCard* same_card(const CardDef& card) const;
    std::vector<const StandardCard*> search(std::string_view text, std::optional<CardKind> kind = std::nullopt,
                                            std::size_t limit = 50) const;
};
```

- **`read_catalog_sets`** reads each set of `sets.json` through the [`TcgdexClient`](tcgdex.md) (`set_cards`), in the
  file's order, which is the order the sets came out. A set it can't read is named in `missing` and the rest are still
  read. An offline client reads only the cache (`data/cards/raw/bulk/`), so a set not cached yet is missing; one
  that's online downloads what isn't cached, which is how the app downloads the sets when asked.
- **`build`** runs `standard_coverage` on the sets read. Each card is a `StandardCard`: the card with its effects or
  translation merged, its printings in release order (the newest last), whether it was translated, and what it still
  misses.
- **`printing`** finds the card a printing id (`TST-4`) belongs to; **`same_card`** finds the card with the same rules
  as a card from outside the catalog (its [signature](standard.md#reprints)), which is how an older printing of a
  reprint is known to be legal.
- **`search`** keeps the cards whose name contains `text` (any part of it), with case and accents ignored by
  **`fold_name`** (`Flabébé` is `flabebe`, and a curly apostrophe is `'`), and only one kind if asked. Names that start
  with the text come first, then the rest by name; at most `limit` are given. Empty text keeps every card.

## Tests

[`tests/test_deck_check.cpp`](../../../tests/test_deck_check.cpp), tag `[deck_check]`, with sets written to a
temporary cache and an offline client: sets read in release order, a set not cached named, reprints' printings in
order, a printing not legal left out, translated and unfinished cards; and search by any part of a name, with case
and accents ignored, one kind kept, and a limit.
