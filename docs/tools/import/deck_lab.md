# `tools/import/deck_lab` — the deck lab the app's session asks

**Files:** [`tools/import/labs/deck_lab.hpp`](../../../tools/import/labs/deck_lab.hpp), [`tools/import/labs/deck_lab.cpp`](../../../tools/import/labs/deck_lab.cpp)
**Library:** `pokebot_import_lib` · **Namespace:** `pokebot::import`

The real [`protocol::Lab`](../../src/protocol/lab.md): the [catalog](catalog.md), the
[deck check](deck_check.md) and the [importer](deck_import.md) behind the session's D3 requests, for the app and
`pokebot serve`.

```cpp
DeckLab(HttpClient& http, std::filesystem::path data, TcgdexOptions options = {});
```

`data` is the data folder: the cache is `cards/raw`, the sets `cards/sets.json`, the corrections
`cards/corrections.json`, and cards are written to `cards/generated` beside `cards/effects`, as
`pokebot-import` writes them. `options` gives the rest of the [TCGdex client](tcgdex.md)'s settings.

- **`catalog(download)`:** the catalog is built the first time it's needed, from the cache alone, so nothing goes
  to TCGdex unasked. With `download`, it's built again with the network, which reads each whole set not cached.
  Answers `loaded`, `complete`, `missing_sets`, `cards` (how many distinct cards), and `network_requests` after a
  download.
- **`search(text, kind, limit)`:** `cards`, each with its `name`, `kind` (`pokemon`, `trainer` or `energy`),
  `printings` (oldest first), `newest`, `complete`, `translated`, `missing` and `problems`. An empty `kind`
  keeps every kind.
- **`check(text, db)`:** the deck check of the text against the cards the session has, as JSON: `legal`,
  `unreadable`, `problems`, `format_checked`, `cards`, `ready`, `translated`, `to_import`, `needs`, and `entries`
  (each line read: `count`, `name`, `set`, `number`).
- **`import_cards(ids, report)`:** imports the printings named (`TST-4`) with a `DeckImporter`, from the cache
  first, asking TCGdex for the rest; only the ids go to TCGdex. Then it links reprints and stores translations,
  as `pokebot-import` does, and loads the card data again with
  [`load_cards`](../../src/protocol/lab.md#cards). `report` gets `imported` (`id`, `name`), `failed` (`id`,
  `error`, including ids that aren't card ids) and `network_requests`. If any card failed, it gives nothing,
  so the session swaps nothing; the cards that were fetched stay written, and are loaded with the next import or
  start.

## Tests

[`tests/test_deck_lab.cpp`](../../../tests/test_deck_lab.cpp), tag `[deck_lab]`, with a data folder in a
temporary place and a fake TCGdex: the catalog, a search and a check from the cache with no request; and an
import with a printing not in its set and an id that isn't one giving nothing, then one that works giving card
data with the cards and the archetype library loaded, a cached card not fetched again.
