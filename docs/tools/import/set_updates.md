# `tools/import/set_updates` — new sets, new cards and rotation

**Files:** [`tools/import/standard/set_updates.hpp`](../../../tools/import/standard/set_updates.hpp), [`tools/import/standard/set_updates.cpp`](../../../tools/import/standard/set_updates.cpp)
**Library:** `pokebot_import_lib` · **Namespace:** `pokebot::import`

C7's set updates, as pure functions over what TCGdex returned, so they're tested without the network. The
[`pokebot-import`](main.md) command fetches the answers and prints the reports:
[`--sets`](main.md#--sets-new-sets-and-corrections), [`--standard --new`](main.md#--new-the-new-cards) and
[`--rotation`](main.md#--rotation-cards-that-left-standard). Their rules are in the [roadmap](../../roadmap.md) (C7's rules,
2026-12-16).

## API

```cpp
struct SetFacts {
    std::string id, series, code, name, release_date; // code: abbreviation.official, or empty
    int cards = 0;                                    // cardCount.total
    int legal_cards = -1;                             // cards marked Standard-legal; -1 when not counted
};
SetFacts set_facts(const nlohmann::json& detail, const std::string& series);
int count_legal(const nlohmann::json& cards);
std::vector<std::string> unmarked_cards(const nlohmann::json& cards); // "id name" of each not marked legal
std::string newest_release(const nlohmann::json& sets_file, const std::vector<SetFacts>& sets);
bool worth_counting(const SetFacts& set, const nlohmann::json& sets_file, const std::string& newest);

struct CorrectionCheck { std::string set_id; int legal = 0; int cards = 0; std::vector<std::string> unmarked; };
struct SetUpdate {
    std::vector<SetFacts> to_add, without_code, not_standard;
    std::vector<std::pair<std::string, std::string>> new_series; // id, name
    std::vector<CorrectionCheck> corrections_to_drop;
};
SetUpdate compare_sets(const nlohmann::json& sets_file, const std::vector<std::string>& known_series,
                       const nlohmann::json& series_list, const std::vector<SetFacts>& sets,
                       const std::vector<CorrectionCheck>& corrections);

std::string sentence_shape(const std::string& sentence);

struct ShapeCount { std::string shape; int cards = 0; int alone = 0; };
struct NewCards {
    int reprints = 0;
    std::vector<std::string> with_effects, complete, partial, missing, problems; // "ID Name"
    std::vector<ShapeCount> shapes;
};
NewCards new_cards(const Coverage& coverage, const std::set<std::string>& set_codes);

struct Rotation { std::map<std::string, std::string> left; int kept_by_reprint = 0; }; // left: id → name
Rotation find_rotation(const std::vector<CardDef>& generated, const Coverage& coverage);
std::vector<std::string> rotated_entries(const Decklist& deck, const Rotation& rotation);
```

## New sets

- **`set_facts`** reads a set's TCGdex detail (`/sets/<id>`).
- **`count_legal`** counts the cards of a set (from [`set_cards_by_id`](tcgdex.md#class-tcgdexclient)) that TCGdex marks
  Standard-legal, before any correction.
- **`unmarked_cards`** names the cards of a set TCGdex doesn't mark Standard-legal.
- **`newest_release`** is the latest release date of the sets in `sets.json`. Sets released before it are the past
  (rotated, such as `sv01`, or never Standard, such as `mfb` and `30th-c`), and are never proposed. It's the newest and
  not the oldest because the promos (`svp`) date from 2023, which would let every rotated set through.
- **`worth_counting`** says which sets need their cards downloaded to count the legal ones: those not in `sets.json`
  and released on or after the newest (or with no date). TCGdex's own `legal.standard` on a set is `false` for every
  set, the legal ones included (checked 2026-12-16), so it's not read: only the cards' flags count.
- **`compare_sets`** sorts the sets of the searched series by release date and, for each one not in `sets.json` and not
  older than the newest:
  - with Standard-legal cards and a code: **`to_add`**, the lines to add to `sets.json`;
  - with Standard-legal cards and no code: **`without_code`**, for a code to be chosen (as `30C` was);
  - with none: **`not_standard`**, a set TCGdex doesn't mark legal (yet), which goes into `corrections.json`'s
    `standard_sets` once it's legal by its official date, as Delta Reign did. A set with no release date is kept
    here too.

  **`new_series`** are the series TCGdex's `/series` list has after the last of the searched ones, whose sets aren't
  searched until the series is added to [`TcgdexOptions::series`](tcgdex.md#tcgdexoptions). **`corrections_to_drop`**
  are the `standard_sets` entries whose cards TCGdex now marks legal itself (at least one), each with the cards it still
  doesn't mark (`unmarked`): each of those needs a card correction setting `legal` before the set's entry can go.

## New cards

**`new_cards`** looks at the distinct cards of a [coverage](standard.md) that have a printing in the named sets. A card
with a printing elsewhere too is a reprint of a card printed before, and only counted. Each other card is, in this
order:

1. **problems**, if its conversion has any;
2. **with_effects**, if it has a hand-written effects file;
3. **complete**, if nothing is missing (a committed translation, a translation that reads everything, or a card with
   no text);
4. **partial**, if the translator read some of it;
5. **missing**, if it read none.

For partial and missing cards, each sentence the [translator](translate.md) couldn't read is reduced to its
**`sentence_shape`** (each run of digits becomes `#`). `shapes` counts, for each shape, the cards with it and the cards
it **alone** keeps from complete, most cards first. The shapes are card text, so the command prints them to the
terminal only.

## Rotation

**`find_rotation`** goes through the imported printings (`generated/`): a printing in the coverage is still legal; one
whose card has the same rules ([`card_signature`](standard.md)) as a legal card, or a Trainer or Energy with a legal one
of the same name, is **kept by a reprint**; any other has **left** Standard. **`rotated_entries`** gives the decklist
lines (`to_line`) that use a printing that left.

## Tests

[`tests/test_set_updates.cpp`](../../../tests/test_set_updates.cpp), tag `[set-updates]`: a set's facts, the legal
count and the unmarked cards; new sets, codeless sets, sets not marked legal, sets older than the newest left out, a new series and a correction that can go;
sentence shapes; the new-card counts with a reprint, an effects file, a card with no text, one read in part and one not
read, and their shared shape; rotation with a reprint that keeps a card and a deck that's flagged.
