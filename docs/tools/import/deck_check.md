# `tools/import/deck_check` — checking a list as it's written

**Files:** [`tools/import/checks/deck_check.hpp`](../../../tools/import/checks/deck_check.hpp), [`tools/import/checks/deck_check.cpp`](../../../tools/import/checks/deck_check.cpp)
**Library:** `pokebot_import_lib` · **Namespace:** `pokebot::import`

The check the app's Deck screen (D3) runs on every change to a list: whether it's legal in Standard, and how ready it
is to play. It works on cards not imported yet, from the [catalog](catalog.md).

## API

```cpp
struct DeckCheck {
    Decklist deck;                        // the lines that could be read
    std::vector<std::string> unreadable;  // "line 5: bad card number 'x'"
    std::vector<std::string> problems;    // the rules broken
    bool format_checked = false;          // whether printings were checked against Standard
    int cards = 0;                        // copies in the list
    int ready = 0;                        // copies the engine can play as printed
    int translated = 0;                   // of those, copies ready by translation
    std::vector<std::string> to_import;   // printings not imported yet
    std::vector<std::string> needs;       // what each card that isn't ready still needs
    bool legal() const;                   // no line unreadable and no problem
};

Decklist parse_deck_lines(std::string_view text, std::vector<std::string>& unreadable);
DeckCheck check_deck(std::string_view text, const Catalog& catalog, const CardDB& imported);
```

1. **Reading:** `parse_deck_lines` reads the text a line at a time with [`parse_decklist`](../../src/core/decklist.md),
   so a line that can't be read is named with its line number and the rest are still read. `Total Cards:` lines are
   left out: the 60-card rule says the same.
2. **The cards:** each printing is taken from the imported cards if it's there, or else from the catalog (with the
   printing's id). A printing in neither is unknown.
3. **Legality:** [`validate_deck`](../../src/cards/validator/deck_validator.md) runs on a
   [`CardDB::from`](../../src/cards/db/card_db.md) those cards, with unknown printings named as `not in the cached
   Standard sets or imported`. Then, if the catalog is complete, each printing must be in it, or be an older printing
   with the same rules as a card in it (a reprint, which the format allows): otherwise it's `not Standard-legal`. If
   some sets aren't cached, printings outside the catalog aren't judged, and `format_checked` is false.
4. **Readiness** counts copies: a card is ready when [`readiness_gaps`](../../src/cards/db/card_db.md#readiness_gapsconst-carddef)
   finds nothing (and, from the catalog, it could be read), and ready by translation when the catalog says it was
   translated. Each printing not imported is listed in `to_import`, unknown ones too, since TCGdex may have them
   (an older printing such as SVI's Ultra Ball, legal once imported as a reprint). `needs` lists the
   `readiness_gaps` lines and any problem the catalog had reading a card.

## Tests

[`tests/test_deck_check.cpp`](../../../tests/test_deck_check.cpp), tag `[deck_check]`: a list of catalog cards checked
before any is imported, legal, with its ready, translated and to-import counts; a list with a line that can't be read,
an unknown printing, too many copies of a name, an older printing of a reprint allowed and a printing not legal named;
and printings outside the catalog not judged when a set isn't cached.
