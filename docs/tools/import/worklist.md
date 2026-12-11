# `tools/import/worklist` — the cards still to draft

**Files:** [`tools/import/worklist.hpp`](../../../tools/import/worklist.hpp), [`tools/import/worklist.cpp`](../../../tools/import/worklist.cpp)
**Library:** `pokebot_import_lib` · **Namespace:** `pokebot::import`

C3.4's worklist: every card in the pool that still needs effects, in the order C3 drafts them, with each missing
part's text and what the [translator](translate.md) read of it. `pokebot-import --worklist`
([the command](main.md#--worklist-the-cards-still-to-draft)) writes it to `data/cards/work/worklist.json`, which git
ignores, since it holds card text.

```cpp
const std::vector<WorkCard> cards = build_worklist(generated_dir, effects_dir, db, lists, sets_newest_first, deck_ids);
std::ofstream(file) << worklist_json(cards).dump(2);
```

## Which cards, and in what order

`build_worklist` goes through every card in `generated/` that the database loaded, puts printings with the same
[signature](standard.md#reprints) together as one card, and keeps the ones that:

- have no printing on the [engine list or the text list](../../src/cards/db/card_db.md#load_card_lists), and
- have something [`readiness_gaps`](../../src/cards/db/card_db.md#readiness_gapsconst-carddef) finds missing.

A card is listed under one printing, the one its effects file would be named for: a printing that already has an
effects file (a hand-written file that leaves a part out), else one in the decks, else the first in the order below.

The order: the cards with a printing in `data/decks` or `data/archetypes` first, then by the set of the printing
listed, newest first, then by number. "Newest first" is `sets.json` read from the bottom up, so the sets listed last
come first.

## Each card

| Field | What it is |
|---|---|
| `id`, `name` | The printing listed |
| `kind` | `pokemon`, `item`, `supporter`, `stadium`, `tool`, `special energy` (or `basic energy`) |
| `group` | What the missing parts are (`attack`, `Ability`, `Item`, `Supporter`, `Stadium`, `Tool`, `Special Energy`, joined with "and"), then the ops the translator read in them, sorted, or `nothing read`: `attack: discard_energy, draw` |
| `in_decks` | Whether a printing is in the decks |
| `printings` | Every printing, in the order above |
| `missing` | `readiness_gaps`' lines |
| `parts` | One for each missing part |

Each part has its `part` (`attack Hit`, `ability Quick Draw`, or `card` for a Trainer's or Special Energy's own
text), its `text`, an attack's `cost` (its types, `fire colorless`) and `damage` (`30+`), what was `read`, what was
`unread`, and `why`: the translator's reason for not reading the part, or `no text to play it by`.

`read` and `unread` come from [`read_what_it_can`](translate.md#types-and-functions), which reads each sentence and
goes on past the ones it can't, so a part with one strange sentence still shows the rest. The ops in a group are
every `op` in `read`, however deep, except the translator's own (those starting with `_`).

## Types and functions

| Name | What it is |
|---|---|
| `WorkPart` | One missing part, as above |
| `WorkCard` | One card, as above |
| `build_worklist(generated_dir, effects_dir, db, lists, sets_newest_first, deck_ids)` | The cards, in order |
| `worklist_json(cards)` | `{"cards": [...]}`, with an empty `cost`, `damage` or `why` left out |

## Tests

[`tests/test_standard.cpp`](../../../tests/test_standard.cpp), tag `[standard]`: reprints listed once under the deck's
printing, the decks' cards first and then the newest sets, a card on the text list left out, a card complete by
translation left out, and the group and what was read of a part with one sentence the translator can't read.
