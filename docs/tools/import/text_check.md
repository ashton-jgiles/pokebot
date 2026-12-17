# `tools/import/text_check` — reading written card text back

**Files:** [`tools/import/checks/text_check.hpp`](../../../tools/import/checks/text_check.hpp), [`tools/import/checks/text_check.cpp`](../../../tools/import/checks/text_check.cpp)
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

A written Ability takes away its effects, always-on effects and requirements and resets its flags (once a turn,
not one-per-name, not Active-only, no trigger), so all of that has to come back from the text. A written card text
does the same for the card's effects, requirements, always-on effects, trigger, `first_turn`, `provides_when` and
`discard_at_end_of_turn`, and a Special Energy's `provides`.

`real` is the card's own text, for showing beside the written one; nothing here writes it anywhere.

## Facts and wording

For a part that's written and whose card has real text, two more measures, set beside the round trip:

- **`facts`**, from `fact_differences(real, written)`: what one text says that the other doesn't, each a line. Every
  number is compared over the whole part (damage, counts, HP, Prize cards, the 1 in "1 of your Pokémon"). The side
  (yours, your opponent's) and the place (Active, Bench, hand, deck, discard pile) are compared sentence by sentence
  when both texts have as many sentences, and over the whole part when they don't. Reminder text in parentheses is
  left out of both. Empty means the facts agree.
- **`same_wording`**, from `same_wording(real, written)`: whether the two texts have the same words, setting aside
  case, spacing, punctuation, apostrophes and accents ("Pokémon" is "pokemon"). Reminder text counts, so a card that
  prints it never matches; the measure is for people, with no threshold.

## Tests

[`tests/test_card_text.cpp`](../../../tests/test_card_text.cpp), tag `[card_text]`.
