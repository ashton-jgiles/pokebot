# `src/cards/text/card_text` — card text written from effects

**Files:** [`src/cards/text/card_text.hpp`](../../../../src/cards/text/card_text.hpp), [`src/cards/text/card_text.cpp`](../../../../src/cards/text/card_text.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot`

C1 of the roadmap: writes a card's rules text from its effects alone, in the wording of the current sets, with Energy
as `{R}`. It never reads the card's real text, so what it writes is ours: it can be committed, shown in the app (C5),
and set beside the real text when people review effects (C3). It's the [translator](../../../tools/import/translate.md)
run backwards: each piece of the [effect language](../effects/program.md) is written in the words the translator reads,
so the translator can read the text back and [check](../../../tools/import/text_check.md) it gives the same effects.

```cpp
const std::string text = write_attack_text(card.attacks[0]);
// "Search your deck for up to 2 Basic {R} Energy cards, reveal them, and put them into your hand. Then, shuffle your deck."
```

## Functions

| Function | What it writes |
|---|---|
| `write_card_text(card)` | Every part of the card that has effects: each attack (`"<id> <name>: attack <attack>"`), each Ability (`": ability <ability>"`), and a Trainer's or Special Energy's card text (`"<id> <name>"`), labelled as [`missing_effects`](../db/card_db.md) labels them. A `WrittenPart` has the `label`, the `attack` or `ability` name (empty for the card text) and the `text` |
| `write_attack_text(attack)` | An attack's text from its `effects` and `first_turn` |
| `write_card_rules_text(card)` | A Trainer's or Special Energy's text: its `requires`, `effects`, `first_turn`, `passive`, `trigger` and `two_halves`; a Stadium's `effects` as "Once during each player's turn, that player may …"; a Special Energy's `provides`, `provides_when` and `discard_at_end_of_turn` |
| `write_rule_box(card)` | The card's rule box from its `rules` (Pokémon ex, Mega Evolution, Tera, ACE SPEC), for showing on the card; not a part the round trip reads |
| `write_effects_text(effects)` | Any list of effects, as a Trainer's would be written |
| `fully_written(text)` | Whether the text has no `[no text for …]` in it |

## How it writes

- **One clause for each step,** in order, each a sentence. Steps nested in `if`, `may` and `choose_one` are joined with
  "and" into one sentence, as the translator splits them.
- **The damage step:** where the compiler would put it anyway (first, or straight after the last step that changes the
  damage) it isn't written. A Tool discarded first is "Before doing damage, discard all Pokémon Tools from your
  opponent's Active Pokémon." Anywhere else it's written as `[no text for the damage at this point]`.
- **"Flip a coin. If tails, this attack does nothing."** An attack that ends in an `if` on heads, after a flip, whose
  `then` does the damage, is written that way, with two coins as "If either of them is tails" or "If both of them are
  tails".
- **Searches** say "a" for one card and "up to N" for more, end with "Then, shuffle your deck." unless `"shuffle":
  false`, and several one-card searches in a row that shuffle once are one sentence ("a Basic {R} Energy card and a
  Basic {L} Energy card").
- **Requirements** a Trainer's effects already imply (a card in the discard pile to take, a Benched Pokémon to switch
  with) aren't written, as cards don't print them; the rest are "You can use this card only if …", and a discard cost
  first is "You can use this card only if you discard 2 other cards from your hand."
- **"If you do"** comes before a step that follows a switch, as on Prime Catcher, unless the card's requirements show
  the step was meant to happen anyway. A Trainer that needs its Active Pokémon to be the kind it switches out says so in
  the switch: "Switch your Active Team Rocket's Pokémon with 1 of your Benched Team Rocket's Pokémon."
- **Special Conditions** in a row are one sentence: "Your opponent's Active Pokémon is now Burned and Confused."
  Your own Pokémon's straight after a switch is "The new Active Pokémon is now Poisoned.", as on Pecharunt ex.
- **Damage counters on the Active Spot** go on "your opponent's Active Pokémon", as on Alakazam.
- **"In this way"** after a step says what that step did: "If you healed any damage in this way", "If you discarded a
  Pokémon Tool in this way", and after your opponent's hand goes to the bottom of their deck "If they put any cards on
  the bottom of their deck in this way, they draw 3 cards." Energy put back after a heal goes "into your hand".
- **A heal's `target`** is in the noun: "Heal all damage from 1 of your Mega Evolution Pokémon ex."
- **"This attack does nothing unless …"** is an attack whose damage sits inside an `if` with no `else`, as on Solrock;
  the `if`'s other steps follow as "If …, …".
- **Abilities** are "Once during your turn, [if this Pokémon is in the Active Spot,] [if COND,] you may …", or "As
  often as you like during your turn, you may use this Ability." followed by the steps, the first after "you may" and
  the rest as sentences of their own. A discard cost is "Once during your turn, [if COND,] you may discard … from your
  hand in order to use this Ability.", then the steps; on an Ability usable as often as you like it's "You must
  discard …". Triggers open with the moment ("When you play this
  Pokémon from your hand onto your Bench during your turn, you may …"; "If this Pokémon is in the Active Spot and is
  damaged by an attack from your opponent's Pokémon …, the Attacking Pokémon is now Poisoned"), and one-per-name is
  "You can't use more than 1 NAME Ability each turn."
- **Always-on effects** name what they're on: "this Pokémon" for an Ability, "the Pokémon this card is attached to"
  for a Tool or Special Energy, and for a Stadium the Pokémon `applies_to` and `filter` pick ("your Basic Pokémon in
  play have no Retreat Cost"). The translator's own forms are tried first, so those read back; the rest are written
  from each field: `if_active`, `if_benched`, `if_holder_tool`, `if_poisoned` and `if_stadium` as "As long as …",
  `target_active`, `target_benched`, `if_energy_attached` and `except` in the noun, `only_vs_ex` as "… Active Pokémon
  ex". A Tool's or Special Energy's `filter` is in the noun ("The {G} Pokémon this card is attached to gets +20
  HP."), and a `rule_box: false` filter is "If the Pokémon this card is attached to doesn't have a Rule Box, …".
  `prevent_bench_counters` is "Prevent all damage counters from being placed on Benched Pokémon (both yours and your
  opponent's) by effects of attacks and Abilities from the opponent's Pokémon.", as the engine applies it to both
  Benches, and `special_condition_immune` "recovers from all Special Conditions and can't be affected by any Special
  Conditions", as the engine clears them.
- **Special Energy** is "As long as this card is attached to a Pokémon, it provides {C} Energy.", then each
  `provides_when` as "If this card is attached to an Evolution Pokémon, it provides {C}{C} Energy instead.", then
  "discard it at the end of your turn", its always-on effects, and its trigger ("When you attach this card from your
  hand to a {P} Pokémon, …", each step its own sentence).
- **Both players' Pokémon** are "(both yours and your opponent's)", and a condition on the Active Pokémon's Ability is
  "if your Active Pokémon has the Festival Lead Ability". A named Pokémon in play is "if you have Solrock in play".
- **`custom`** steps (Rare Candy, Transformation Tome) are written in full, and their `custom` requirement isn't, as
  the step already says it.
- **Each player's hand to the bottom** (`hand_to_deck_bottom` for `each`) is "Each player shuffles their hand and puts
  it on the bottom of their deck.", and an `if` on `moved_at_least` 1 after it is "If either player put any cards on the
  bottom of their deck in this way, …"; the translator reads both.
- **A coin's two branches:** an `if` on `heads_at_least` 1 with both `then` and `else` is "If heads, …" and "If tails,
  …", and after an "in this way" phrase, a list that flips coins is written as its own sentences ("If either player put
  any cards on the bottom of their deck in this way, flip a coin. If heads, draw 6 cards. If tails, draw 3 cards.").
- **A revealed `look_at_top`** (to the hand, with a `filter` and `up_to`) is three sentences: "Look at the top 7 cards
  of your deck.", "You may reveal a Supporter card you find there and put it into your hand." ("any number of … them"
  when it may take every card it looks at), then where the rest go.
- **Cards shuffled back from the discard pile:** `from_discard` to the deck, followed by `shuffle_deck`, is "Shuffle up
  to 5 Basic Energy cards from your discard pile into your deck." (one sentence for each such step, the shuffle taken
  into them); without the shuffle after it, it isn't written. A `search_deck` to the discard pile is "Search your deck
  for up to 5 cards and discard them.", and a target `on` the Active for `you` is "your Active Pokémon".
- **A heal's requirement** goes unsaid when the heal implies it, as the printed cards leave it unsaid: `has_damaged`
  with the heal's `target` filter (or `true` with none) for a heal on any of your Pokémon, and `active_damaged` with
  `active_is` the `target` for one on the Active ("Heal 60 damage from your Active {N} Pokémon."). Otherwise
  `active_damaged` is "your Active Pokémon has damage counters on it" and a filtered `has_damaged` "any of your {P}
  Pokémon have damage counters on them".
- **A Stadium's action** is "Once during each player's turn, that player may …", with a first `discard_from_hand` (its
  `hand_besides` or `hand_has` implied) as "discard 2 cards from their hand in order to draw a card" rather than a
  cost to play it, and a closing shuffle as its own sentence, "Then, that player shuffles their deck.". A Stadium's
  `damage_dealt` on `all` is "Attacks used by Hop's Pokémon (both yours and your opponent's) do 30 more damage to the
  opponent's Active Pokémon".
- **A Special Energy's prevention on the Bench:** a `prevent_damage` with a `filter` and `if_benched` names the holder
  in the "as long as" and then says "it": "As long as the {D} Pokémon this card is attached to is on your Bench, prevent
  all damage done to it by attacks from your opponent's Pokémon."
- **`attach_to` from the hand** to one Pokémon is "Attach a Basic {R} Energy card from your hand to 1 of your Benched
  {R} Pokémon." (its `hand_has` implied), and from the deck to 5 Benched targets, with no target filter, "For each of
  your Benched Pokémon, search your deck for a Basic {P} Energy card and attach it to that Pokémon.".
- **An Ability's opening** takes its one requirement into the first sentence, for an Ability used as often as you like
  too ("As often as you like during your turn, if you have any … in play, you may use this Ability."), and several
  named Pokémon in play together ("Once during your turn, if you have Articuno and Zapdos in play, you may …"); the
  translator reads both back. In an attack, `hand_besides_at_most` 0 is "you have no cards in your hand", an
  `energy_in_play` count for `each` is "Energy attached to all Pokémon", and `search_to_top` for 1 is "search your
  deck for a card. Shuffle your deck, then put that card on top of it".
- **Batch 007's wordings:** a `search_deck` `to` self is "search your deck for … and attach it to this Pokémon";
  `from_discard` `to` the Bench is "put … from your discard pile onto your Bench"; Poison with a `count` is "During
  Pokémon Checkup, put N damage counters on that Pokémon instead of 1."; a `from_discard` of every card to the deck,
  after a count of the same cards in the discard pile, is "Then, shuffle those cards into your deck."; an `in_play`
  count of Pokémon with an Ability ends "in play that has an Ability"; an `any_of` of Pokémon names is joined with
  "and" in counts and `each` targets; a revealed `look_at_top` of 1 card that isn't `up_to` is "look at the top N
  cards of your deck, reveal … you find there, and put it into your hand"; an Ability whose first step discards one
  Energy from this Pokémon (its `self_has_energy` implied) opens "You must discard … from this Pokémon in order to use
  this Ability." before its once-a-turn sentence; and a played-to-Bench or evolved Ability with one requirement and a
  `may` is "Once during your turn, when you play this Pokémon …, if …, you may …". The translator doesn't read these
  back yet.
- **Batch 008's wordings:** an `each` target of the opponent's with a `target` filter names it ("each of your
  opponent's Pokémon ex"); discarding all of a type from this Pokémon then `damage_to`, in an attack with no damage
  of its own, is one sentence joined by ", and"; an `up_to` `look_at_top` that may take every card looked at is "and
  you may put any number of … you find there"; a `retreat_cost` passive on your Active from the Bench is "your Active
  Pokémon's Retreat Cost is … less"; a damage answer with `counters_to` for each is "put N damage counters on the
  Attacking Pokémon for each …"; and an Ability's `hand_besides_at_most` 0 is "you have no cards in your hand".
  Batch 009 adds `from_discard` `to` self: "attach … from your discard pile to this Pokémon". Batch 010 adds a
  `tools_in_play` count for `each`: "Pokémon Tool attached to all Pokémon". Batch 011 adds `damage_to` one of your
  own Pokémon ("1 of your Benched Pokémon") and a `target` filter on a chosen opponent's Pokémon ("1 of your
  opponent's Benched Pokémon ex").
- **Reminders:** an attack ends with the printed reminders its effects call for, wherever in its list they are: any
  `damage_to` not `on` the Active adds "(Don't apply Weakness and Resistance for Benched Pokémon.)", and a
  `switch_active` of the opponent's that the opponent chooses adds "(Your opponent chooses the new Active Pokémon.)".
  The engine already applies the first rule to every such attack; the reminder makes the text say so, as printed
  cards do. The translator still drops reminders before it reads.
- **Batch 011:** "If your opponent's Active Pokémon isn't a Pokémon ex, this attack does nothing." comes before the
  Weakness sentence; "flip a coin for each … you have in play"; "If both of them are tails" after 2 coins; a named
  Trainer is "… card"; an Ability's hand discard is "2 cards"; an as-often Ability with no cost is one sentence; and a
  damage passive on two kinds of your Pokémon joins them with "and".
- **Batch 012:** a `damage_taken` passive on all your Pokémon is "All of your Pokémon take N less damage from attacks
  from your opponent's Pokémon (after applying Weakness and Resistance)."
- **Batch 012, after the sheet:** a once-a-turn Ability that starts with a Special Condition makes it ("you may make
  … Asleep"); "it is now Paralyzed" after a condition on the opponent's Active; "into your hand to have this attack
  do …"; and "(Damage is not an effect.)" after a `prevent_effects` passive. A sentence that ends in a reminder gets no
  second period.
- **Batch 014:** "If your opponent's Active Pokémon isn't Burned, this attack does nothing." for an attack whose
  damage needs a Special Condition on the defender; a count of Special Energy on this Pokémon says "card".
- **May:** a `may` writes each step as something to do: "have this Pokémon also do N damage to itself", "make your
  opponent's Active Pokémon …", "have this attack do N more damage"; a shuffle right after Energy shuffled into the deck
  isn't repeated; and a trailing shuffle after a search is its own sentence, "Then, shuffle your deck." A damage
  passive on your own filtered Pokémon is "Attacks used by your … Pokémon do N more damage …".
- **Both Actives:** a passive on `all` with `target_active` and no filter is "both Active Pokémon" ("the Retreat Cost of
  both Active Pokémon is {C} more").
- **A Trainer named by part of its name** (`trainer` with `name_prefix`) is "Supporter card that has "Team Rocket" in
  its name", or "… that have … in their name".
- **`look_at_top`** with a `filter` is "put a {D} Pokémon you find there" (or "up to 3 … you find there"), to the Bench
  "onto your Bench", and with `"rest": "shuffle"` "Shuffle the other cards back into your deck.".
- **`evolve_from_deck`** is "search your deck for a card that evolves from this Pokémon (1 of your Pokémon, each of
  your Benched Pokémon, or "choose up to N of your … Pokémon. For each of those Pokémon, …") and put it onto that
  Pokémon to evolve it. Then, shuffle your deck."
- **`knock_out`** is "Knock Out 1 of your opponent's Pokémon", "your opponent's Active Pokémon is Knocked Out", "both
  Active Pokémon are Knocked Out", or "this Pokémon is Knocked Out", which in an Ability is a sentence of its own:
  "If you use this Ability, this Pokémon is Knocked Out." After a condition on the opponent's Active Pokémon it is
  "…, it is Knocked Out"; `opponent_active_has: "any"` is "is affected by a Special Condition". A flip of 3 or more
  with every one heads is "If all of them are heads", and `damage_self` in an attack that does no damage drops "also".
- **`reveal_hand`** is "Your opponent reveals their hand", and a count of their hand with a filter after it is "for
  each Energy card you find there". **`from_opponent_hand`** is "your opponent reveals their hand, and you discard up
  to 2 Item cards you find there" ("choose an Energy card you find there and put it on the bottom of their deck",
  "put … onto their Bench"); in a `may`, "have your opponent reveal their hand and you put …". A `draw` with
  `for_each` is "draw a card for each …", and after shuffling your hand into your deck, "Then, draw …".
- **`attack_cost`** is "attacks used by this Pokémon cost {C} less (for each …)", "Blood Moon used by this Pokémon
  costs …", "ignore all Colorless Energy in the costs of attacks used by …", "this Pokémon can use the Double-Edge
  attack for {P}", or "when the Tera Pokémon this card is attached to uses an attack, that attack costs 1 Energy
  less. (The Energy can be of any type.)"; its `if` conditions lead ("If you have Tornadus, Thundurus, Landorus, and
  Enamorus in play, …"). An attack's `cost_change` is "this attack can be used for {D}" or "ignore all Energy in this
  attack's cost".
- **A passive's `if`** leads its sentence ("If this Pokémon has no Energy attached, it has no Retreat Cost."; on a Tool,
  "that Pokémon"); Metal Bridge's form is "All of your Pokémon that have {M} Energy attached have no Retreat Cost."
  A Stadium's `supporter_played` requirement is "Once during each player's turn, if they played a Supporter card from
  their hand this turn, they may …" (an attack's condition keeps "during this turn"). The count `retreat_cost` is "for each {C} in your opponent's Active
  Pokémon's Retreat Cost", and the opponent's Active Retreat Cost passive is "Your opponent's Active Evolution
  Pokémon's Retreat Cost is {C} more."

## What it can't write yet

A part it can't write says so in its text, as `[no text for …]`, and the [check](../../../tools/import/text_check.md)
counts it as not written. Every name in [`language_names()`](../effects/program.md#functions) has words; what's left
is a few shapes of a step (an `if` whose `else` has more than one step, `look_at_top` to somewhere other than the
hand or the Bench, revealing without a filter and `up_to`, a heal on several Pokémon) and an Ability with no effects, whose `no_effect` says why it does nothing here.

## Tests

[`tests/test_card_text.cpp`](../../../../tests/test_card_text.cpp), tag `[card_text]`.
