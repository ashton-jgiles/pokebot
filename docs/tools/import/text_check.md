# `tools/import/text_check` — reading written card text back

**Files:** [`tools/import/text_check.hpp`](../../../tools/import/text_check.hpp), [`tools/import/text_check.cpp`](../../../tools/import/text_check.cpp)
**Library:** `pokebot_import_lib` · **Namespace:** `pokebot::import`

The round trip of C3.3's rules: the text [`write_card_text`](../../src/cards/text/card_text.md) writes from a card's
effects is read back by the [translator](translate.md), and what it reads must load the same as the effects it was
written from.

```cpp
for (const TextCheck& check : check_card_text(db.at("TWM-130"))) {
    // check.label, check.real, check.written, check.result, check.why
}
```

`check_card_text(card)` takes a card as the database loaded it. It writes each part, puts the written text in place
of the real text on a copy with those parts' effects taken away, translates the copy, merges what it read, and
compares the two with [`translation_differences`](translate.md), the comparison `--check-translations` uses. So "the
same" means the same compiled steps, conditions and modifiers, not the same JSON.

| `result` | Means |
|---|---|
| `same` | Read back as the same effects |
| `different` | Read back, but as other effects |
| `not read` | The translator couldn't read it; `why` names the sentence |
| `doesn't load` | What was read doesn't load; `why` says why |
| `not written` | The writer can't write this part yet (`[no text for …]`) |

`real` is the card's own text, for showing beside the written one; nothing here writes it anywhere.

## Tests

[`tests/test_card_text.cpp`](../../../tests/test_card_text.cpp), tag `[card_text]`.
