# `src/engine/actions/lasting.cpp` — lasting effects

**File:** [`src/engine/actions/lasting.cpp`](../../../../src/engine/actions/lasting.cpp) · **Namespace:** `pokebot::detail`

Effects that outlast the attack or card that made them: "during your next turn, this Pokémon can't
attack", "during your opponent's next turn, the Defending Pokémon can't retreat", "during this turn,
your attacks do 40 more damage".

## Where they're stored

`GameState::lasting` holds up to 12 `LastingEffect`s (see [game_state](../game/game_state.md#lastingeffect)):

| Field | Meaning |
|---|---|
| `kind` | `CantAttack`, `CantUseAttack`, `CantRetreat`, `NoItems`, `DamageBonus`, `TakesLess`, `PreventDamage`, `DealsLess`, `TakesMore`, `AttackFlip`, `Retaliate`, `Weakness`, `ExtraPrizes`, `NoWeakness`, `NoEvolving`, `NoEnergyFromHand`, `EndOfTurnCounters` or `EndOfTurnKnockOut` |
| `player` | The player it affects |
| `pokemon` | The Pokémon it's on (an `id()`), or `kNoCard` for the whole player |
| `attack` | For `CantUseAttack`: the attack that can't be used (on the Defending Pokémon, the one `lock_attack` chose) |
| `amount`, `only_ex` | For `DamageBonus`: how much more, and whether only against Pokémon ex. For `TakesLess`, `DealsLess` and `TakesMore`: how much. For `PreventDamage`: the most damage it prevents, or 0 for all. For `Retaliate`: the damage counters' worth (80 is 8), or 0 for as much as the damage done. For `ExtraPrizes`: how many more Prize cards |
| `attacker_type` | For `Weakness`: the new Weakness type |
| `prevent_effects`, `from_basic` | For `PreventDamage`: it also prevents the effects of attacks; it prevents only damage from Basic Pokémon |
| `filtered`, `source`, `step` | The effect has a filter: step `step` of the program `source` holds it (an attacker filter on this Pokémon's protection, a target filter on a player's) |
| `turn` | The only turn it applies during |

## Timing

`until` in the effects file decides `turn`:

| `until` | Applies during |
|---|---|
| `this_turn` | This turn |
| `opponents_next_turn` | This turn + 1 |
| `your_next_turn` | This turn + 2 |
| `end_of_your_next_turn` | This turn + 1 and this turn + 2 (two entries) |
| `leaves_active` | Every turn (`kUntilLeavesActive`), until the effects on the Pokémon end; only `cant_use_attack` on itself |

Turns alternate, so "your next turn" is two turns ahead. An effect does nothing until its turn
comes, and `begin_turn` removes it once that turn has passed (`expire_lasting`).

**Effects on a Pokémon end early** when it moves to the Bench, evolves or leaves play (Knocked Out,
or Tuck Tail): `end_effects_on` is called in the same places that clear
[Special Conditions](conditions.md).
A Knock Out works out its Prize cards before its effects end, so `ExtraPrizes` still counts.

## What reads them

Each is a [rules](../rules/rules.md) question, so the rest of the engine just asks:

| Kind | Question |
|---|---|
| `CantAttack` | `rules::can_attack` |
| `CantUseAttack` | `rules::can_use_attack(game, pokemon, attack)`, checked per attack |
| `CantRetreat` | `rules::can_retreat` |
| `NoItems` | `rules::can_play_item` |
| `DamageBonus` | The attacker-side stage of the damage pipeline, when the defender is Active; on a player, or on one Pokémon ("attacks used by this Pokémon") |
| `DealsLess` | The attacker-side stage, for attacks by that Pokémon |
| `TakesLess`, `TakesMore` | The defender-side stage, for damage to that Pokémon |
| `PreventDamage` | The defender-side stage (damage from the opponent's attacks becomes 0), and `rules::effects_prevented` with `prevent_effects` |
| `AttackFlip` | `rules::attack_needs_flip`: before that Pokémon's attack, a coin; on tails the attack doesn't happen |
| `Retaliate` | `take_attack_damage`: when the opponent's attack damages that Pokémon, even if it's Knocked Out, damage counters go on the Attacking Pokémon |
| `Weakness` | `rules::weakness`: that Pokémon's Weakness type, the multiplier kept |
| `ExtraPrizes` | `rules::prize_value`: a Knock Out of that Pokémon gives `amount` more Prize cards |
| `NoWeakness` | `rules::weakness`: that Pokémon has none |
| `NoEvolving` | `rules::can_evolve_from_hand`: the evolve actions and Rare Candy |
| `NoEnergyFromHand` | `rules::can_attach_from_hand`: no attach action onto that Pokémon |
| `EndOfTurnCounters`, `EndOfTurnKnockOut` | `end_of_turn_effects`, at the end of the turn before Pokémon Checkup: `amount` worth of damage counters, or `knocked_out` (Knocked Out at Checkup, not by an attack) |
| `AttackCostMore`, `RetreatCostMore` | `rules::attack_cost` and `rules::retreat_cost`: `amount` more {C} for that Pokémon |
| `BaseDamage` | `make_run`: that Pokémon's named attack starts from `amount` damage |
| `EndOfTurnDiscardHand` | `end_of_turn_effects`: the player's hand is discarded if it has `amount` or more cards |
| `NoStadiums` | `rules::can_play_stadium` |
| `TrainerFlip` | `rules::trainer_flips`: playing a Trainer from the hand flips a coin; tails discards it unused |

A lasting effect on a player can have a `target` filter (`cant_attack`, `cant_retreat`, `takes_less`): only that
player's Pokémon matching it are affected, checked when the question is asked. `"on": "target"` puts the effect on
the Pokémon the step chose, here a Pokémon of yours for `prevent_damage` (with `only_ex`: only against Pokémon ex).
`extra_prizes` and `prevent_damage` also go on a player with a `target` filter: the first on the attacking Pokémon,
the second on the player's Pokémon being damaged. `while_active` stores the Pokémon that made the effect as its
`holder`; `end_effects_on` removes the effect once that Pokémon is no longer its owner's Active Pokémon.

A lasting effect put on the Defending Pokémon is itself an effect of an attack, so it isn't added when that Pokémon's
effects are prevented.

## Functions

| Function | Behavior |
|---|---|
| `add_lasting(game, run, step)` | Makes the effect from the step (the `AddLasting` op) |
| `end_effects_on(game, pokemon)` | Removes the effects on that Pokémon, and those it holds if it's no longer Active |
| `expire_lasting(game)` | Removes effects whose turn has passed |

## In effects files

```json
{ "op": "lasting", "effect": "cant_retreat", "on": "defending", "until": "opponents_next_turn" }
```

See [the effect language](../../cards/effects/program.md).

## Tests

[`tests/test_engine_lasting.cpp`](../../../../tests/test_engine_lasting.cpp), tag `[lasting]`.
