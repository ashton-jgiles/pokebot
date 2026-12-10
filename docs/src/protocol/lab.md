# `src/protocol/lab` — the card data as one piece, and the deck lab a session asks

**Files:** [`src/protocol/lab.hpp`](../../../src/protocol/lab.hpp), [`src/protocol/lab.cpp`](../../../src/protocol/lab.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot::protocol`

What D3 needs from the [session](session.md) to build decks: the card data held so it can be swapped after an
import, and a way to reach the Standard catalog, the deck check and the importer, which live in
`pokebot_import_lib` (that library is built on `pokebot_lib`, so the session can only see them through an
interface).

## `Cards`

```cpp
struct Cards {
    Cards(CardDB cards, const std::filesystem::path& archetypes);
    CardDB db;
    ArchetypeLibrary library;
    DeckModel model;
};

std::shared_ptr<const Cards> load_cards(const std::filesystem::path& data);
```

The card data, the [archetype library](../agents/flat_mc/deck_model.md) loaded against it and the deck model
built on that library, together: the library points into the cards and the model into the library, so they're
made, kept and swapped as one, and can't be copied. `load_cards` loads them from the data folder
(`cards/generated`, `cards/effects` and `archetypes`), as the app and `pokebot serve` do at start.

## `Lab`

```cpp
class Lab {
    virtual Json catalog(bool download) = 0;
    virtual Json search(const std::string& text, const std::string& kind, int limit) = 0;
    virtual Json check(const std::string& text, const CardDB& db) = 0;
    virtual std::shared_ptr<const Cards> import_cards(const std::vector<std::string>& ids, Json& report) = 0;
};
```

The session hands its `catalog`, `search` and `check_deck` requests to a lab, and its `decks` request uses
`check` for each deck. `import_cards` gives new `Cards` for the session to swap in, or nothing when the import
failed, with what happened written to `report`. The real lab is
[`import::DeckLab`](../../tools/import/deck_lab.md); the session's tests use a fake.

## Tests

Through the session: [`tests/test_protocol_lab.cpp`](../../../tests/test_protocol_lab.cpp), described in
[session.md](session.md#tests).
