# `tools/import/main.cpp` — the `pokebot-import` command

**File:** [`tools/import/main.cpp`](../../../tools/import/main.cpp) · **Executable:** `pokebot-import`

Imports every card in one or more decklists: downloads them from TCGdex, converts them to our
format, and checks that the result loads.

## Usage

Run from the repository root; all paths are relative to it.

```bash
./build/debug/tools/import/pokebot-import.exe [--refresh] [--offline] <decklist.txt or directory>...
./build/debug/tools/import/pokebot-import.exe [--refresh] [--offline] --standard [--list-missing] [--commit-translations] [--new CODE,...]
./build/debug/tools/import/pokebot-import.exe [--offline] --sets
./build/debug/tools/import/pokebot-import.exe [--refresh] [--offline] --rotation [DIRECTORY...]
./build/debug/tools/import/pokebot-import.exe [--refresh] [--offline] --check-translations
./build/debug/tools/import/pokebot-import.exe [--refresh] [--offline] --audit N [--seed S] [--using WORD,...]
./build/debug/tools/import/pokebot-import.exe --card-text [--decks | ID...]
./build/debug/tools/import/pokebot-import.exe --worklist
./build/debug/tools/import/pokebot-import.exe --review FILE
```

A directory stands for every `.txt` decklist in it and its subdirectories, in sorted order (so `data/decks` includes
`data/decks/incoming`), so
`data/decks data/archetypes` imports and checks every deck and every [archetype list](../../data/archetypes/README.md).

| Option | Meaning |
|---|---|
| `--refresh` | Download every card again, ignoring the cache |
| `--offline` | Use only cached files; never touch the network |
| `--standard` | Instead of decklists: [the coverage report](#--standard-the-coverage-report) |
| `--list-missing` | With `--standard`: list every effect still missing |
| `--commit-translations` | With `--standard`: [commit](standard.md#committed-translations) each card complete by translation as an effects file, after writing the pool |
| `--new CODE,...` | With `--standard`: [report the new cards](#--new-the-new-cards) first printed in these sets of `sets.json` |
| `--sets` | Instead of decklists: [list new sets](#--sets-new-sets-and-corrections), new series and corrections that can go |
| `--rotation [DIRECTORY...]` | Instead of decklists: [list the cards that left Standard](#--rotation-cards-that-left-standard) and the decklists that use them |
| `--check-translations` | Instead of decklists: [check the translator](#--check-translations) |
| `--card-text [ID...]` | Instead of decklists: [write card text and read it back](#--card-text-written-text-read-back), for these cards or all |
| `--decks` | With `--card-text`, instead of ids: the cards of `data/decks` and `data/archetypes`, printing only their parts with a disagreement |
| `--worklist` | Instead of decklists: [write the worklist](#--worklist-the-cards-still-to-draft) of the cards still to draft |
| `--review FILE` | Instead of decklists: [write the review sheet](#--review-the-review-sheet-for-a-batch) for a batch |
| `--audit N` | Instead of decklists: [print N translated texts](#--audit-a-sample-of-translations), chosen at random |
| `--seed S` | With `--audit`: the seed of the choice (default 1) |
| `--using WORD,...` | With `--audit`: [only texts whose effects use one of the words](#--audit-a-sample-of-translations) |

Examples:

```bash
./build/debug/tools/import/pokebot-import.exe data/decks/dragapult.txt data/decks/ns-zoroark.txt
./build/debug/tools/import/pokebot-import.exe --offline data/decks/dragapult.txt
./build/debug/tools/import/pokebot-import.exe --offline data/decks data/archetypes
```

## What it does

The work with decklists is done by a [`DeckImporter`](deck_import.md), which the app uses too; this command
prints what it returns. For each decklist, for each card not already handled in this run (cards shared between decks
are processed once):

1. Fetch the card through [`TcgdexClient`](tcgdex.md) (from the cache when possible).
2. Compare TCGdex's name with the decklist's name and warn if they differ. That usually means a
   wrong set code or number. Energy symbols count as their names, so "Telepathic {P} Energy" matches
   "Telepathic Psychic Energy", and basic Energy is skipped, since decklists write it as `Basic {D} Energy`.
   A set code that isn't in `sets.json`, such as `PAF` for an older printing, is
   [found through TCGdex's series](tcgdex.md#set-codes).
3. Apply [`corrections.json`](../../data/cards/README.md#correctionsjson), convert it with [`convert_card`](convert.md) and write `data/cards/generated/<set>/<id>.json`.
4. Collect any review notes.

Then it prints the review notes and a summary, and [links reprints](standard.md#reprints): every card in
`generated/` without its own effects file gets `same_as` naming a card with the same rules that has one, so an
older printing such as Ultra Ball (PAF 91) plays with Ultra Ball (MEG 131)'s effects. Then it
[stores translations](standard.md#translations): every card in `generated/` with neither an effects file nor `same_as`
gets what the [translator](translate.md) reads of it. It loads everything through
[`CardDB::load`](../../src/cards/db/card_db.md), exactly as the engine will. That checks
that every generated file and every effects file is valid, and counts what still needs effects. Then it
reports each decklist: how many of its cards are ready and how many of those by translation, which cards are translated,
what each one that isn't still needs, older printings
and the card whose effects they use, printings TCGdex doesn't mark Standard-legal, and, for a deck in
`data/decks/`, a missing archetype folder. Finally it checks each decklist with the [deck validator](../../src/cards/validator/deck_validator.md) and
prints `legal`, or `ILLEGAL` followed by every problem.

## Output

```
data/decks/dragapult.txt
  ok    TWM 128  Dreepy
  ok    TWM 130  Dragapult ex
  ...
Needs review:
  XYZ-12 Newmon ex: Pokemon ex: check whether it's Tera, then add its rules to effects/XYZ/XYZ-12.json
  ...

80 distinct cards, 0 network requests, 0 failures, 0 name mismatches
2 printings use the effects of a reprint with the same rules
14 cards without effects have a translation, 9 of them with every text read
80 cards load cleanly; 0 attacks/abilities/cards still need effects

Decks:
  data/decks/alakazam.txt: 12 of 24 cards ready, 3 of them by translation
    translated: MEG-55 Kadabra
    needs effects: MEG-56 Alakazam: attack Mind Ruler
    ...
    older printing: SVI-191 Rare Candy, the same card as MEG-125
  ...

Deck legality:
  legal    data/decks/basic-box.txt
  legal    data/decks/dragapult.txt
  ...
```

A card that fails is shown as `FAIL` with the reason, and the import continues with the next card.

What still needs effects is listed under each deck that uses it. A translation that doesn't load (which would mean a
translator bug) is printed under the translations line and not stored. A Special Energy's review note
is left out once its effects file sets `provides`, and a Tera note once it sets `rules`.

## `--standard`: the coverage report

Downloads every card of every set in `sets.json`, a set at a time with
[`set_cards`](tcgdex.md#whole-sets), and prints what [`standard_coverage`](standard.md) finds. Then it writes
[the pool](standard.md#the-pool), every Standard printing not already in `generated/`, links reprints, stores
translations, and loads every card to time it:

```
  30C  30th  191 cards
  ...
21 sets, 3594 printings, 25 network requests
Left out, not marked Standard-legal by TCGdex: 30C 30 DLR 141 ...
Left out, no card number: 3

2109 distinct Standard cards
            complete   missing  problems   total
Pokemon          ...
Trainer          ...
Energy           ...
All              ...
Complete: ...% of distinct cards
Complete by translation, committed or not: ...
Pokemon ex whose Tera isn't checked yet: ...

Problems:
  ...
```

A card with no effects file in any printing is checked with what the [translator](translate.md) reads of it, so
**complete** counts translated cards; the second line says how many of them. The pool it writes after the report leaves
every card already in `generated/` as it was, so the decks' cards are untouched; it ends with

```
The pool: ... printings written to data/cards/generated, ... already there and kept
... translations committed to data/cards/effects              (with --commit-translations)
... printings use the effects of a reprint with the same rules
... cards without effects have a translation, ... of them with every text read
... cards load in ... s
```

With `--offline` it uses the cached sets only. It exits with 1 if a printing couldn't be written, and 0 otherwise.

## `--sets`: new sets and corrections

C7's step 1. Downloads TCGdex's series list (`/series`) and each searched series (`sv`, `me`) again, never from the
cache, then each set's detail: from the cache for the sets in `sets.json`, fresh for the others. For each set not in
`sets.json` released on or after the newest one there, it downloads its cards to count those TCGdex marks
Standard-legal (they stay cached for the import); a set's own `legal` flag is `false` for every set, so it isn't read. It also downloads, fresh, the cards of every set
in `corrections.json`'s `standard_sets`. [`compare_sets`](set_updates.md#new-sets) sorts what it found:

```
24 sets in the series searched, 21 in data/cards/sets.json, 31 network requests

To add to sets.json, in release order:
  "XYZ": "me07",  New Set, 2027-01-29, 190 cards, 180 Standard-legal (series me)

With Standard-legal cards but no official code; each needs a code chosen:
  ...
Not marked Standard-legal by TCGdex, released since 2026-11-06; a set legal by its official date goes into corrections.json's standard_sets:
  ...
Series TCGdex lists after the newest one searched; their sets aren't searched until it's added:
  ...
standard_sets corrections TCGdex no longer needs, since it marks the set's cards legal itself:
  me06  140 of 141 cards marked legal
    still unmarked, each needing its own correction ("legal") before this one goes:
      me06-133 Growing Grass Energy
```

or `Nothing new.` It changes no file: the new entries are added to `sets.json` by hand once confirmed. `--refresh` isn't
allowed with it (it always downloads what it compares); with `--offline` it compares the cache. It exits with 0.

After adding a set, import it with `--standard` (a new set isn't cached, so it's downloaded); `--refresh` once per
update brings the sets already there up to date (legality, and cards TCGdex added later).

## `--new`: the new cards

C7's step 3, with `--standard`: after the coverage table, [`new_cards`](set_updates.md#new-cards) reports the distinct
cards first printed in the named sets (each must be in `sets.json`):

```
New cards, first printed in XYZ: 150 distinct cards, and 40 reprints of cards printed before
  20 with an effects file
  70 complete by the translator
  35 completed in part
  25 missed by the translator
  0 with problems

Complete by the translator:
  XYZ-3 ...
...
Sentences not read, by shape: the cards with it, and those it alone keeps from complete:
     9     6  ...
```

The shapes are card text: they go to the terminal only. Cards completed in part or missed are drafted as
[C3's batches](../../roadmap.md) from the [worklist](#--worklist-the-cards-still-to-draft).

## `--rotation`: cards that left Standard

C7's step 5. Reads the sets of `sets.json` as `--standard` does (run `--standard --refresh` first, so legality is
current), then [`find_rotation`](set_updates.md#rotation) compares every card in `generated/` with them:

```
2412 imported printings: 12 of cards no longer Standard-legal, 80 legal through a reprint
  OLD-2 ...

Decklists that use them, of 64:
  data/decks/some-deck.txt
    2 ... OLD 2
```

The decklists are those in `data/decks/`, `data/archetypes/` (every list and variant) and each directory given. The
app's saved decks aren't scanned: the Deck screen marks rotated cards not legal once the cache is refreshed. Nothing is
deleted, since replays and the results store name rotated cards. It exits with 1 if a card in `generated/` can't be
read, and 0 otherwise.

## `--check-translations`

Checks the [translator](translate.md) in two ways:

1. **Against what we wrote by hand.** For every card with an effects file that isn't a committed translation, it translates every attack, Ability and card
   text, loads the card with what it read, and compares it with the hand-written card, part by part: `same`,
   `DIFFERENT` (with what it translated) or `not read` (with the first sentence it couldn't read).
2. **On all of Standard.** It translates every distinct Standard card, from the [whole sets](tcgdex.md#whole-sets)
   (downloaded or cached), and prints how many have every text read, how many texts of each kind it reads, and the 30
   sentence shapes, numbers written as `#`, that it most often can't.
3. **What would complete the most cards.** For each card with no effects file and exactly one text not read, it takes
   that text's first unread sentence, and prints the 40 commonest shapes. Each count is the most cards reading that
   sentence could complete; fewer if a later sentence of the same text can't be read either.

```
Hand-written cards, each attack, Ability and card text:
  same       30C-21 Greninja ex: attack Stealthy Slash
  ...
... hand-written texts: ... the same, 0 different, ... not read

Standard: 2097 distinct cards, ... with every text read (...%, counting cards with no text)
  ability    ... of   ... texts read (...%)
  attack     ...
The sentences most often not read, by shape:
    ...

... cards without an effects file have exactly one text not read. The sentence that stops each, by shape:
    ...
```

It writes nothing, and exits with 1 if any hand-written text comes out different.

## `--card-text`: written text read back

Writes each card's text from its effects with [`write_card_text`](../../src/cards/text/card_text.md) and
[reads it back](text_check.md), from `generated/` and `effects/` alone, with no network. With ids
(`--card-text TWM-130 DLR-90`) it prints every part of those cards:

```
TWM-130 Dragapult ex: attack Phantom Dive  [hand-written]
  real:       ...
  written:    ...
  round trip: same
  facts:      the real text has the number 30, the written one doesn't
  wording:    the same
```

A `facts:` line is each [disagreement in the facts](text_check.md#facts-and-wording); `wording:` shows only when the
words match.

With no ids it goes through every card with its own effects (a hand-written file, a committed translation or a stored
one; reprints and cards with none are left out) and prints only the parts that don't come back the same and aren't
just not written yet. It ends with the count of parts by where the card's effects come from and by result (`same`,
`different`, `not read`, `doesn't load`, `not written`), then a second table of the written parts that have real text
beside them: how many were `compared`, how many have `facts agree`, and how many have the `same words`. The real text
goes to the terminal only. It always exits with 0.

With `--decks` it takes the cards of every decklist in `data/decks` and `data/archetypes` and prints only the parts
that don't come back the same or whose facts disagree: the list C3.3's sign-off works through.

## `--worklist`: the cards still to draft

Loads `generated/` and `effects/` and writes [the worklist](worklist.md) to `data/cards/work/worklist.json`: every
card still missing effects, the cards of `data/decks` and `data/archetypes` first, each with its missing parts' text
and what the translator read of them. It uses no network. Then it prints the counts:

```
1234 cards to draft, 12 of them in the decks, written to data/cards/work/worklist.json

By kind:
  item                 ...
  pokemon              ...

The 20 largest groups, of ...:
   ...  attack: nothing read
   ...  attack: draw
   ...
```

It exits with 0, or with 1 if the cards don't load.

## `--review`: the review sheet for a batch

Reads the batch's ids and writes [its review sheet](review.md) to `data/cards/work/review-NNN.md`, named after the
batch file, from `generated/` and `effects/` alone. Then it prints:

```
Batch 001: 40 cards, 0 that don't load, 10 to look at, written to data/cards/work/review-001.md
```

and a line for each card that doesn't load. It exits with 1 if any card doesn't load or the batch can't be read, and
with 0 otherwise.

## `--audit`: a sample of translations

Reads the Standard sets as `--standard` does, collects every translated text of the cards complete or not that no printing
has a hand-written effects file for (each attack, Ability and card text on its own), and prints `N` of them, chosen without repeats
by the engine's `Rng` seeded with `S`, so the same seed on the same data gives the same sample. Each one is its card and
part, its text as printed, and the effects it reads as.

`--using` keeps only the texts whose effects use one of a comma-separated list of words. The words of an effects list
are every op (`heal_to`), every key (`opponent_active_is`, `each`), every key with its value (`each:true`, `on:active`,
`of:in_play`), and `damage_inside_if` for an `if` whose `then` does the attack's damage ("if tails, this attack does
nothing"). The words are matched whole, so `each` doesn't match `for_each`.

```
Audit: 50 of ... translated texts of Standard cards without an effects file, seed 1

1. SVI-12 Testmon: attack Hit
   text:    Draw a card.
   effects: {"effects":[{"op":"draw"}]}
...
```

M3b's audits are run with it and checked by hand, each text against its effects. It writes nothing and exits with 0.

## Exit codes

| Code | Meaning |
|---|---|
| 0 | Every card imported and every deck is legal |
| 1 | A card failed, a deck is illegal, or loading the card database failed |
| 2 | Bad command-line arguments (usage is printed) |

## Files it reads and writes

| Path | Read / write | In git? |
|---|---|---|
| `data/decks/*.txt` | read | yes |
| `data/cards/sets.json` | read | yes |
| `data/cards/corrections.json` | read | yes |
| `data/cards/raw/bulk/` | read + write with `--standard` (cache) | no |
| `data/cards/raw/series/`, `data/cards/raw/set-codes.json` | read + write when a set code isn't in `sets.json` (cache); `--sets` rewrites the series | no |
| `data/cards/raw/series.json` | write with `--sets` (TCGdex's series list) | no |
| `data/archetypes/` | checked for a folder for each deck | yes |
| `data/cards/raw/` | read + write (cache) | no |
| `data/cards/generated/` | write (cards, `same_as` and `translation`); with `--standard`, every Standard printing | no |
| `data/cards/effects/` | read; with `--commit-translations`, write | yes |
| `data/cards/work/worklist.json` | write with `--worklist` | no |
| a file of card ids, one a line | read with `--review` | your choice |
| `data/cards/work/review-NNN.md` | write with `--review` | no |

See [`docs/data`](../../data/cards/README.md) for the formats.
