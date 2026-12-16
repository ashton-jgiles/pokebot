# `src/cards/db/card_db` — card database

**Files:** [`src/cards/db/card_db.hpp`](../../../../src/cards/db/card_db.hpp), [`src/cards/db/card_db.cpp`](../../../../src/cards/db/card_db.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot`

Loads every card the project knows about and looks cards up by id. When loading, it merges each
generated card with its hand-written effects file, so the engine sees one complete `CardDef`
per card.

```
data/cards/generated/TWM/TWM-130.json  ─┐
                                         ├─ merge_effects ─► CardDef "TWM-130"
data/cards/effects/TWM/TWM-130.json    ─┘   (if it exists)
```

## Functions

### `std::string card_id(const DeckEntry& entry)`

The id a decklist line refers to: `{set_code: "TWM", number: 130}` → `"TWM-130"`.

### Card files by set

```cpp
std::string set_code_of(std::string_view id);
std::filesystem::path card_file(const std::filesystem::path& dir, std::string_view id);
std::vector<std::filesystem::path> card_files(const std::filesystem::path& dir);
```

Card files sit in a folder per set. `set_code_of("DRI-15")` is `"DRI"` (the id up to its first `-`), and
`card_file(dir, "DRI-15")` is `dir/DRI/DRI-15.json`. `card_files(dir)` lists every `*.json` in `dir`'s set folders,
sorted, and nothing for a missing `dir`; it throws `CardDataError` for a `*.json` directly in `dir` or in another set's
folder, naming where it belongs. The loader, the importer and the tests all use these, so there's one layout.

### `nlohmann::json merge_effects(nlohmann::json generated, const nlohmann::json& overrides)`

Applies an effects file on top of a generated card, both as JSON:

| Key in the effects file | What happens |
|---|---|
| `"attacks"` | An object keyed by attack name. Each value is merged into the attack with that name, replacing keys it mentions (e.g. `effects`) and keeping the rest (e.g. `text`) |
| `"abilities"` | Same, for abilities |
| `"note"` | Ignored: an approximation said in our own words, for the [review sheet](../../../tools/import/review.md) |
| Any other key | Replaces the generated value entirely, e.g. `"rules": ["ex", "tera"]` |

Naming an attack or ability that doesn't exist throws `CardDataError`, so a typo in an effects
file is caught instead of silently ignored.

## `class CardDB`

| Member | Behavior |
|---|---|
| `static CardDB load(generated_dir, effects_dir)` | Reads every card file in `generated_dir`'s set folders, merges its file in `effects_dir` (`card_file(effects_dir, id)`) when it exists, or else the effects file of the card its `same_as` names (a [reprint](../../../tools/import/standard.md#reprints)), or else its stored `translation` (see [translations](../../../tools/import/standard.md#translations)), and parses the result into a `CardDef`. An effects file with no generated card throws `CardDataError`, unless it says `"source": "translator"` (a [committed translation](../../../tools/import/standard.md#committed-translations)) |
| `static CardDB from(std::vector<CardDef> cards)` | A database of just these cards, each added with `add`. The [deck check](../../../tools/import/deck_check.md) builds one from a list's cards, imported or not, to run `validate_deck` |
| `void add(CardDef card)` | Compiles each attack's effects into its `program`, an Item's or Supporter's effects into the card's `program`, `requirements` into `conditions`, and every `passive` list into `modifiers`, then adds or replaces the card. A bad effect throws `CardDataError` naming the card and attack. `load` uses it too |
| `const CardDef* find(std::string_view id) const` | The card, or `nullptr` |
| `const CardDef& at(std::string_view id) const` | The card; throws `CardDataError` if unknown |
| `std::size_t size() const` | Number of cards |
| `std::vector<std::string> missing_effects() const` | Everything with printed text but an empty `effects` list |

`load` throws `CardDataError` when:
- a file isn't valid JSON or isn't valid card data. The message starts with the file name;
- an effects file has **no matching generated card**, which almost always means a typo in its file name;
- a card's `same_as` names a card with no effects file. Run `pokebot-import` again to relink.

If `generated_dir` doesn't exist, `load` fails with the standard library's filesystem error.
Run `pokebot-import` first.

### `ids()`

Every card's id, sorted: how the [random deck pool](../../harness/random_deck.md) goes through the cards.

### `missing_effects()`

A card, Ability or attack counts as written when it has `effects` or a `passive` list.
The free function `missing_effects(const CardDef&)` gives the same lines for one card; the
[archetype library](../../agents/flat_mc/deck_model.md) uses it to reject lists with unwritten cards.

Returns lines like:

```
TWM-130 Dragapult ex: attack Phantom Dive
POR-62 Meowth ex: ability Last-Ditch Catch
MEG-131 Ultra Ball
```

It's the Milestone 3 to-do list, generated from the data. An attack with no printed text
(plain damage, like Dragapult ex's Jet Headbutt) needs no effects and isn't listed.

### `readiness_gaps(const CardDef&)`

`missing_effects`' lines, plus `<id> <name>: no text to play it by` for a Trainer or Special Energy with no text, no
`effects`, no `passive`, no `provides_when` and no attack of its own (a Tool like Mega Rayquaza Cap plays by its attack): one TCGdex gave no text for (Delta Reign's Trainers and Special
Energies, in December 2026), which would otherwise play as doing nothing. The [deck check](../../../tools/import/deck_check.md) and the session's `new_game` use it to say
whether a player's deck is ready; `missing_effects` doesn't include it, since the tests' made-up Trainers have no
text.

### `nlohmann::json card_with_effects(const std::filesystem::path& generated_file, const std::filesystem::path& effects_dir)`

One generated card with its effects merged, as `CardDB::load` does for each: its own effects file, else the one
`same_as` names, else its stored `translation`, else nothing. The [review sheet](../../../tools/import/review.md) uses it
to load a batch's cards one at a time.

Cards are stored in a `std::map` with `std::less<>`, so lookups work directly with a
`std::string_view` without building a temporary `std::string`.

## Tests

[`tests/test_card_db.cpp`](../../../../tests/test_card_db.cpp), tag `[card_db]`.
