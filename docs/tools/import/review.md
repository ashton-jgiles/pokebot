# `tools/import/review` — the review sheet for a batch

**Files:** [`tools/import/review.hpp`](../../../tools/import/review.hpp), [`tools/import/review.cpp`](../../../tools/import/review.cpp)
**Library:** `pokebot_import_lib` · **Namespace:** `pokebot::import`

C3.4's review sheet: what a batch of drafted effects files says, beside the cards' real text, for the user to read in
the editor. `pokebot-import --review data/cards/batches/NNN.txt` ([the command](main.md#--review-the-review-sheet-for-a-batch))
writes it to `data/cards/work/review-NNN.md`, which git ignores, since it holds card text.

```cpp
const Review review = build_review("001", read_batch("data/cards/batches/001.txt"), generated_dir, effects_dir);
std::ofstream(file) << review_markdown(review);
```

## A batch

`data/cards/batches/NNN.txt`: card ids, one a line, committed, so a batch found wrong can be looked at again as a
whole. `read_batch` reads it, skipping blank lines and spaces, and throws for an id there twice or a file with no ids.
The file's name (`001`) is the batch's name, and as a number the seed of the random choice.

## Each card

`build_review` loads each card of the batch on its own, through
[`card_with_effects`](../../src/cards/db/card_db.md#nlohmannjson-card_with_effectsconst-stdfilesystempath-generated_file-const-stdfilesystempath-effects_dir)
and a database of one card, so one bad card doesn't stop the rest. A card **doesn't load** when it isn't in
`generated/`, has no effects file of its own (a batch is of drafted cards), or its effects don't parse or compile.

A card that loads gets [`check_card_text`](text_check.md): for each part, the text C1 writes, the round trip and the
facts that disagree. It's one **to look at** when:

- the facts disagree on any part,
- its effects file has a `"note"` (an approximation, in our own words), or
- [`readiness_gaps`](../../src/cards/db/card_db.md#readiness_gapsconst-carddef) still finds parts missing.

Then others are chosen at random, by the engine's `Rng` seeded with the batch's number, until there are 10 to look at
or a fifth of the batch, whichever is more. Each card's `reasons` say why it's there: `the facts disagree`,
`it has a note`, `parts are still missing` or `chosen at random`.

## The sheet

`review_markdown` writes:

1. `# Batch NNN`, then the counts: the cards, those that don't load, the parts, the round trip's results, and of the
   parts beside their real text, how many have the facts agreeing and the same words.
2. **Cards that don't load**, each with why (only when there are some).
3. **To look at**, then **The rest**, in the batch's order. Each card has its reasons, its note, what's still
   missing, and for each part: the round trip's result, the real text, the written text, each facts disagreement,
   and "Wording: the same" when the words match.

## Types and functions

| Name | What it is |
|---|---|
| `ReviewCard` | `id`, `name`, `error` (why it doesn't load), `note`, `missing`, `checks`, `reasons` |
| `Review` | `batch`, and the cards in three lists: `failed`, `to_look_at`, `rest` |
| `read_batch(file)` | The batch's ids |
| `build_review(batch, ids, generated_dir, effects_dir)` | The cards, checked and sorted into the three lists |
| `review_markdown(review)` | The sheet |

## Tests

[`tests/test_review.cpp`](../../../tests/test_review.cpp), tag `[review]`: a batch file read with blank lines, spaces
and CRLF, and refused with an id twice, no ids or no file; and a sheet with a card not in the pool, one with no effects
file and one that doesn't compile listed first, a noted card to look at, the random choice filling up to 10 and the same
each time, and the sheet's headings and text.
