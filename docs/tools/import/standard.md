# `tools/import/standard` — coverage of Standard

**Files:** [`tools/import/standard/standard.hpp`](../../../tools/import/standard/standard.hpp), [`tools/import/standard/standard.cpp`](../../../tools/import/standard/standard.cpp)
**Library:** `pokebot_import_lib` · **Namespace:** `pokebot::import`

Sorts every card of every set into distinct Standard cards and says which have all their effects. It's how M3b
measures its progress: `pokebot-import --standard` prints the result (see [the command](main.md#--standard-the-coverage-report)).

```cpp
const Coverage coverage = standard_coverage({{"TWM", tcgdex.set_cards("TWM")}}, corrections, "data/cards/effects");
```

## What counts

- **Standard-legal** means TCGdex marks the printing `legal.standard`, after [corrections](../../data/cards/README.md#correctionsjson):
  Delta Reign isn't marked yet, so `corrections.json` lists its set in `standard_sets`. The classic reprints of 30th Celebration
  and old promos are left out and counted in `not_legal`.
- **One card, many printings:** printings with the same name, kind, stage, HP, card text, Abilities and attacks (name, damage
  and text) are one card. HTML tags and spacing in the text don't count, so `Draw a <em>card</em>.` is `Draw a card.`
- **A printing needs a number:** its id is the set code and its number, as decklists write it (`TWM-130`, `MEE-7`). A card with
  a local id that isn't a number (30th Celebration's three Mew, `B`, `G` and `R`) is counted in `unnumbered` and left out.
- **Complete** means no problems and nothing in [`missing_effects`](../../src/cards/db/card_db.md#missing_effects). The effects
  come from the first of the card's printings that has an [effects file](../../data/cards/README.md#effectsidjson--hand-written-effects),
  so effects written for one printing count for its reprints. When no printing has one, the effects are what the
  [translator](translate.md) reads of the card, and `translated` is set.
- **A problem** is data that keeps the card from being played as printed:
  - the card can't be converted (an unknown stage, an unreadable number);
  - an evolution that doesn't say what it evolves from, or a Trainer with no text (`Conversion::problems`);
  - a Basic that shares its name with an evolution, which is how TCGdex's wrong stages showed up;
  - effects that don't compile, hand-written or translated.
  [`corrections.json`](../../data/cards/README.md#correctionsjson) is applied first, so a correction makes a problem go away.
- **Tera not checked:** a non-Mega Pokémon ex whose effects file doesn't set `rules`. It doesn't stop the card counting as
  complete, since TCGdex can't say whether it's Tera.

## Types and functions

| Name | What it is |
|---|---|
| `StandardCard` | One distinct card: its `CardDef` (with effects merged), its `printings`, `problems`, `missing` effects, the printing its effects came from (`effects_from`), `tera_unchecked`, and whether its effects are `translated` |
| `Coverage` | `printings` read, `unnumbered`, `not_legal` (by set code), and the `cards` in the order first seen |
| `standard_legal(tcgdex)` | Whether TCGdex marks the printing `legal.standard` |
| `expand_energy_symbols(name)` | `"Telepathic {P} Energy"` → `"Telepathic Psychic Energy"`, for comparing a decklist's names with TCGdex's |
| `link_reprints(generated_dir, effects_dir)` | [Links reprints](#reprints) in `generated/` and returns them, printing → card |
| `StoredTranslations` | The ids of the `cards` given a translation, how many of them are `complete` (every text read), and `problems`: translations that didn't load |
| `translate_generated(generated_dir, effects_dir)` | [Stores translations](#translations) in `generated/` |
| `printing_id(set_code, local_id)` | `"TWM"`, `"130"` → `"TWM-130"`; `""` if the local id isn't a positive number |
| `card_signature(card)` | The text that decides which printings are one card |
| `standard_coverage(sets, corrections, effects_dir)` | Converts every legal, numbered printing of the sets (pairs of set code and TCGdex card list), groups them, and checks each card |
| `PoolWrite` | How many printings were `written`, how many were already there and `kept`, and those `failed` (`<id> <name>: <why>`) |
| `commit_translations(coverage, generated_dir, effects_dir)` | [Commits](#committed-translations) each card complete by translation as an effects file; returns how many it wrote |
| `write_pool(sets, corrections, generated_dir)` | [Writes the pool](#the-pool): every legal, numbered printing of the sets not already in `generated/` |

Problems are found before effects are checked; a card with a problem has no `missing` list. `missing` is what
[`readiness_gaps`](../../src/cards/db/card_db.md#readiness_gapsconst-carddef) finds, so a Special Energy with no text
and no effects isn't complete.

## The pool

`write_pool` writes every printing `standard_coverage` counts (Standard-legal after corrections, with a number) to
`generated/<set>/<id>.json`, as the importer writes a decklist's cards, so every Standard card is imported (C3.1). A printing
already there is kept as it is: the decks' cards were written from TCGdex's single cards, and keeping them keeps the
games they play the same. A printing that can't be converted is named and the rest are still written. Reprints are
linked and translations stored afterwards, as for decklists.

## Committed translations

`commit_translations` takes each card of a coverage that is complete by translation (`translated`, nothing missing,
no problem) and has no effects file in any printing. It translates its first printing's card in `generated/` again,
without its stored `translation` or `same_as`, and if every text is read and the card loads, writes the overlay to
`effects/<set>/<first printing>.json` with `"source": "translator"` (C3.2). The other printings then use it through
[`same_as`](#reprints). A committed file is exactly the stored translation, so a card plays as it did. A card that
already has an effects file is left alone, so running it again writes nothing.

`standard_coverage` marks a card whose effects file says `"source": "translator"` as `translated`, so the report's
count of cards complete by translation, and `--audit`, still include it. `--check-translations` and the translator's
test compare only the files without it, the hand-written ones.

## Reprints

`link_reprints` reads every card in `generated/`. For each one without its own effects file, it looks for a card with
the same [signature](#what-counts) that has one, and writes its id as `same_as`, or takes `same_as` away when there's
none any more. A Trainer or Special Energy that TCGdex gave no text at all (and no attacks or Abilities) is linked by
its name instead, to a card of the same kind and name with an effects file: Trainers and Energy with one name are one
card under the rules (Ultra Ball, Pokémon Catcher, Emcee's Hype and three Special Energy reprinted in DLR). [`CardDB::load`](../../src/cards/db/card_db.md) then uses that card's effects file. Nothing is copied,
so fixing an effects file fixes every printing. A card with its own effects file keeps it. Running it again changes
nothing.

## Translations

`translate_generated` runs after `link_reprints`. For each card in `generated/` with neither its own effects file nor
`same_as`, it [translates](translate.md) the card and, if anything is read, writes it as `"translation"`: an overlay in
the effects file's format. [`CardDB::load`](../../src/cards/db/card_db.md) merges it only for a card with neither, so a
hand-written file or a reprint's always wins, and the old decks, whose every card has one, can't change. A card that is
only partly read keeps what was read and is still listed as missing the rest. A translation that doesn't load is left
out and reported. A card that has gained an effects file or `same_as`, or whose text no longer reads, loses its
translation, and a file is only rewritten when its translation changes, so running it again changes nothing.

## Tests

[`tests/test_standard.cpp`](../../../tests/test_standard.cpp), tag `[standard]`, with made-up cards and a temporary effects folder:
printing ids; reprints grouped whatever their tags and spacing, and printings that aren't legal or numbered left out; effects
from another printing, missing effects listed, and Tera not checked; and missing or contradictory data found, then fixed by
corrections; Energy symbols in names; reprints linked, used by `CardDB::load`, and unlinked when the effects file goes;
translated cards counted complete; and translations stored, loaded, left out when not read, and taken away once the card
has its own effects file.
