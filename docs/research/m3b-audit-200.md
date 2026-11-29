# M3b sign-off audit: 200 translated texts

`pokebot-import --offline --audit 200 --seed 38` (2026-11-29): 200 of the 1,344 translated texts of Standard cards that have
no effects file, chosen at random. There are 186 attacks, 9 Abilities and 5 Trainers. The numbers below are the audit's own
numbering.

Each was checked against its effects and what the compiler adds:
- an attack's printed damage is placed first unless a `damage`, `set_damage` or `damage_to` step is written;
- `if` and `may` wrap the steps after them;
- searches can always stop early.

**Claude's verdict: 0 wrong**, so within the rule of at most 4, and no fresh sample is needed. **The user reviewed the sheet and agreed (2026-11-29).**

## Look at these first: judgment calls

| # | Card | Reading | Why it's judged right |
|---|---|---|---|
| 55 | TWM-140 Swanna, Fighting Wings | "a Pokémon ex or Pokémon V" as `opponent_active_is: {rule_box: true}` | In Standard today every Pokémon with a Rule Box is a Pokémon ex, so the two are the same. A Radiant or V card would change that, but none is Standard-legal |
| 5, 67, 84, 93, 98, 185 | Call for Family, Pluck Off and others | "a Basic" and "up to 2" both as `search_deck` with a `count` and no `up_to` | A search may always end early ("choosing nothing ends the search"), as the rules allow when searching a hidden zone, so `up_to` adds nothing there |
| 37, 66, 73, 161 | Rotom, Dewott, Raging Bolt, Alakazam | "for each Energy attached" counts the attached Energy | No Standard card provides more than one Energy unit and is attached with these, so counting cards or units gives the same number |
| 165 | TEF-9 Roserade, Poison Point | the Attacking Pokémon is Poisoned through `special_condition` with no player | The trigger runs on the opponent's turn and `special_condition` targets the opponent's Active, which is the Attacking Pokémon |
| 184 | JTG-68 Lillie's Comfey, Inviting Flowers | "any number" as `count: 60` inside a `may` | 60 is the deck size, so it never limits, and the Bench limit stops the search |

## Everything else, by shape

Each line is one reading, and every text listed reads that way exactly.

- **Damage to itself** (`damage_self` N): 3, 21, 30, 41, 64, 137, 174, 181, 191, 198.
- **Healing this Pokémon** (`heal_self`): 2, 53, 139, 151. **Each of yours** (`heal_to`, `each`): 42, 80. **One of yours**: 109.
- **Special Conditions on the opponent's Active**: 18, 46, 70, 72, 75, 89, 99, 102, 120, 127, 138, 147, 162, 176, 179, 186.
  **On this Pokémon**: 71.
- **Flip, then a Special Condition**: 4, 17, 83.
- **Flip, more damage on heads**: 13, 32, 45, 58, 100, 111, 121, 133, 187, 194. **With healing**: 164. **Tails does nothing**: 56, 85.
- **Coins for each heads** (`set_damage`): 19, 49, 65, 116, 124, 146, 152, 155. **Until tails**, `set_damage`: 47, 76, 189;
  `add_damage`: 31, 86.
- **Counts:**
  - damage counters on this Pokémon: 39 (`set_damage`), 51 and 118 (`add_damage`);
  - Prize cards taken: 12;
  - cards in hand: 82;
  - Benched Pokémon: 104;
  - Energy cards in your discard pile: 130;
  - {D} Energy on this Pokémon: 38;
  - damage counters on the opponent's Active: 131;
  - Energy on the opponent's Active: 37 (`set_damage`), 161 (`add_damage`);
  - Energy on this Pokémon: 66.
- **Conditions:**
  - opponent's Active Burned: 6;
  - {M} on your Bench: 27;
  - Illumise on your Bench: 182;
  - damaged Bench: 94, 157;
  - more Prize cards left: 105, 196;
  - opponent's Active {P}: 122;
  - opponent's Active damaged: 175;
  - opponent's Active an Evolution: 166;
  - Pokémon ex: 55.
- **Lasting effects:**
  - takes less: 7, 62, 91, 173, 200;
  - prevent damage and effects on heads: 23, 29, 34, 95;
  - prevent damage on heads: 117;
  - from Basic Pokémon: 28, 87;
  - can't attack next turn: 43, 57, 115, 148, 192;
  - can't use this attack: 132, 135;
  - Defending can't attack: 10;
  - Defending can't retreat: 107;
  - Defending does less: 81;
  - damage bonus next turn: 11;
  - no Items: 24;
  - "you may do 100 more, if you do can't attack": 190.
- **Energy:**
  - discard from this Pokémon: 15, 25, 61, 134, 156, 167;
  - discard all: 22, 52, 60, 97;
  - discard from the opponent's Active: 9, 142, 197;
  - discard a Special Energy: 103, 106;
  - discard an {R}: 171;
  - for each heads: 79, 140;
  - on heads: 88;
  - Ability, on heads, Active only: 54;
  - up to 2, then 120 for each: 50, 128;
  - discard 2 and damage a Pokémon: 110, 168.
- **Energy from elsewhere:**
  - discard pile to hand: 1, 113;
  - discard pile to one Pokémon: 14 (Ability, with its requirement), 16, 68;
  - deck to one Pokémon: 108, 144;
  - deck to the Bench in any way you like: 96;
  - move between your Pokémon, as often as you like: 20.
- **Searches:**
  - Basic to the Bench: 5, 67, 93, 98, 185, and 184 with `may`;
  - revealed to hand: 84, 119, 126, 129, 143, 154;
  - Larry's Skill, after discarding the hand: 90.
- **Damage to other Pokémon:**
  - 1 Benched: 101, 160, 188;
  - 1 of any: 112, and 73 for each Energy;
  - each of the opponent's: 145;
  - 2 of the opponent's: 195.
- **The opponent's deck and hand:** top card discarded: 35, 78, 159, 193; top 2: 44; top 3: 158; for each heads: 169. Random card
  from hand: 40.
- **Switching:**
  - this Pokémon: 8, 26, 36, and 141 with `may`;
  - the opponent's, they choose: 48, 92, and 170 (Repel, with its requirement);
  - gust: 199.
- **Drawing:** 59, 63, 74, 77, 123, 150, 153, 178, 183; Ability once per turn: 172; on evolving, with `may`: 149; discard and draw 6:
  136; discard one, if you do draw 3: 177; Lacey: 163.
- **Others:**
  - Shred, not affected by effects: 33, 180;
  - discard a Stadium: 125;
  - return to hand: 69;
  - a passive, takes 20 less: 114;
  - an Ability answering damage, Poisoning the Attacking Pokémon: 165.
