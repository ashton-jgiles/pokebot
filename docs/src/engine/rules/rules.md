# `src/engine/rules` — the questions cards can change

**Files:** [`rules.hpp`](../../../../src/engine/rules/rules.hpp), [`rules.cpp`](../../../../src/engine/rules/rules.cpp) · **Namespace:** `pokebot::rules`

The engine never reads a rule straight off a card definition (`def.hp`, `def.retreat`,
`attack.cost`…). It **asks a question** here instead. Today each answer is the rulebook default.
In Milestone 3, Stadiums, Tools, Special Energy, passive Abilities and lasting effects will change
the answers here, without the rest of the engine knowing. That was the lesson from Forest of
Vitality: a rule a card can bend must not be hard-coded where it's used.

The [Standard scan](../../../research/standard-scan.md) lists the 25 rules cards in Standard
bend; this file is where they live.

## Questions

| Question | Rulebook answer | Cards that will change it (examples) |
|---|---|---|
| `max_hp(game, pokemon)` | Printed HP of the top card, plus [always-on](#always-on-effects) `max_hp` changes | Hero's Cape, Lively Stadium |
| `remaining_hp`, `is_knocked_out` | Max HP − 10 per damage counter; Knocked Out at 0 or less, or when an effect marked it `knocked_out` | Survival Brace |
| `types(game, pokemon)` | Printed types | Carbink, Scovillain ex |
| `weakness`, `resistance` | Printed; `weakness_type` changes the Weakness type | Lillie's Clefairy ex, Illumise |
| `retreat_cost(game, pokemon)` | Printed Retreat Cost, plus `retreat_cost` changes; a `set` wins; never below 0 | Air Balloon, N's Castle, Latias ex |
| `attack_text(game, attack_ref)` | The attack printed on `attack_ref.text_from` | (copy attacks pass another card) |
| `attack_cost(game, pokemon, attack)` | Printed cost, changed by every `attack_cost` passive in play that applies and the attack's own `cost_change` | Counter Gain, Kyurem, Food Prep |
| `energy_provided(game, pokemon, energy)` | The card's `provides`, as units (`EnergyUnits`); a Special Energy's [`provides_when`](../../cards/effects/program.md#special-energy) for a matching holder | Neo Upper, Ignition, Prism Energy, Meganium's Wild Growth |
| `energy_units(game, pokemon)` | Total units attached: what pays attack costs and Retreat Cost | |
| `is_active(game, pokemon)` | Whether it's in its owner's Active Spot | |
| `can_get_special_condition(game, pokemon, condition)` | Only the Active Pokémon, and not one a `special_condition_immune` passive covers (`special_conditions_immune`); such a Pokémon also loses its Special Conditions at Pokémon Checkup and when an Energy is attached to it from the hand | Festival Grounds, Hoothoot, Slowpoke |
| `poison_counters(game, pokemon)` | What Poisoned it said (usually 1) | Perilous Jungle |
| `burn_counters(game, pokemon)` | 2 | |
| `prize_value(game, pokemon, by_attack)` | 1, 2 for ex, 3 for Mega ex, plus `prizes_given` passives when Knocked Out by an attack, never below 0 | Lillie's Pearl, Legacy Energy |
| `bench_size(game, player)` | 5; a `bench_size` passive's `set` instead (Area Zero Underdepths: 8 with a Tera Pokémon in play), at most `kMaxBenchSize` | Area Zero Underdepths |
| `is_first_turn(game)` | Turns 1 and 2 | (used by other questions) |
| `can_attach_energy(game, player)` | Not yet this turn | Emboar, Iono's Bellibolt ex |
| `can_retreat(game, player)` | Not yet this turn, with a Benched Pokémon to switch in, the Active isn't Asleep or Paralyzed, and no [lasting](../actions/lasting.md) "can't retreat" | Clutch, Sob |
| `can_attack(game, player)` | Not on turn 1, only with an Active, not while it's Asleep or Paralyzed, and no lasting "can't attack" | Eon Blade, Prism Edge |
| `has_abilities(game, pokemon)` | Yes, unless a `no_abilities` passive applies to it. A Pokémon without Abilities offers none, triggers none, and its Abilities' passives stop | Team Rocket's Watchtower, Flutter Mane (Ability locks) |
| `can_play_ace_spec(game, player)` | Yes, unless the opponent has a `no_ace_spec` passive in play (with its Tool, if it says so) | Genesect's ACE Nullifier |
| `can_use_attack(game, pokemon, attack)` | Yes, unless a lasting "can't use this attack" is on it | Impact Blow |
| `can_play_item(game, player)` | Yes, unless a lasting Item lock is on the player | Budew, Tyranitar (Item locks) |
| `can_play_supporter(game, player)` | Not yet this turn, and not on turn 1 | |
| `can_play_stadium(game, player, card)` | Not yet this turn, and not the same name as the one in play | Copperajah |
| `can_attach_tool(game, pokemon)` | It has no Tool | Rotom ex's Multi Adapter |
| `can_attach_from_hand(game, pokemon)` | Yes, unless a lasting `NoEnergyFromHand` is on it (the turn's attachment from the hand can't go there) | Glimmora |
| `can_evolve_from_hand(game, player)` | Yes, unless a lasting `NoEvolving` is on the player: no evolving from the hand, Rare Candy included | Bronzong (Evolution Jammer) |
| `attack_flip_coins(game, attacker)`, `attack_needs_flip` | How many coins a lasting `attack_flip` makes the attack flip (0 for none); any tails and it doesn't happen | Octillery, Daze |
| `stadium_in_play(game)` | Whichever player's Stadium is in play, or `kNoCard` | |
| `attacks_per_turn(game, pokemon)` | 1, or an `attacks_per_turn` passive's `set` | Dipplin, Goldeen, Seaking (Festival Lead with Festival Grounds) |
| `can_evolve(game, pokemon)` | Not on either player's first turn, not on the turn it was played, stack not full | |
| `can_evolve_into(game, pokemon, card)` | `can_evolve` and `evolves_into`, or on the turn it was played with an `evolve_same_turn` passive that matches both | Forest of Vitality |
| `bench_counters_prevented(game)` | A `prevent_bench_counters` passive is in play: the opponent's attacks and Abilities can't choose a Benched Pokémon for damage counters | Battle Cage |
| `evolves_into(game, pokemon, card)` | The card's "evolves from" names the top card | Rare Candy, Eevee ex |
| `damage_prevented(game, attacker, defender)` | A Benched Tera Pokémon takes no damage from attacks | Mist Energy, Battle Cage |
| `can_attack(game, player, first_turn_allowed)`, `can_play_supporter(game, player, first_turn_allowed)` | Not on the first player's first turn, unless the attack or Supporter has `first_turn` | |
| `attack_damage(game, attacker, defender, base)` | See below. `base` is the attack's damage after its own formula | Maximum Belt, Full Metal Lab |

`EnergyList` is a `FixedVector<EnergyType, 8>`: answers come back by value with no heap use,
because a card effect may build a different list than the printed one.

## The damage pipeline

`attack_damage` runs the stages in rulebook order (p. 20). Each is a separate function so effects
can hook the right one:

```
base (printed damage, after the attack's formula) → attacker-side effects → × Weakness → − Resistance → defender-side effects → never below 0
```

Prevented damage is 0. **Weakness and Resistance apply only when the defender is Active**; damage to
a Benched Pokémon skips them, as the rulebook says.

The attacker-side stage adds lasting damage bonuses (Black Belt's Training) and always-on
`damage_dealt` bonuses (Binding Mochi) when the defender is Active, and takes away `DealsLess`. The defender-side
stage adds `damage_taken` passives and `TakesLess` / `TakesMore`, then makes the damage 0 if it's prevented: a
`PreventDamage` lasting effect (all of it, only up to its amount, or only from a Basic attacker) or a `prevent_damage`
passive that matches the attacker. Prevention applies only to the opponent's attacks. An attack with no damage does none.

`effects_prevented(game, pokemon)` is whether the effects of attacks on that Pokémon are prevented (a `PreventDamage`
lasting effect with `prevent_effects`, or a `prevent_effects` passive). The interpreter asks it for the opponent's
Pokémon during an attack: such a Pokémon can't be chosen for an effect other than damage, gets no Special Condition,
and gets no lasting effect. Being switched isn't counted as an effect yet, a known approximation, and nor is damage
done to itself, which stays damage counters.

`attack_damage(…, options)` takes `DamageOptions`. `ignore_defender_effects` is for Shred: it uses the defender's
**printed** Weakness and Resistance and skips the defender-side stage for an Active defender. `ignore_weakness` and `ignore_resistance` skip
that stage ("this attack's damage isn't affected by Weakness or Resistance").

## Always-on effects

Tools, Stadiums and passive Abilities carry [`Modifier`s](../../cards/effects/program.md#always-on-effects-passive).
Two private helpers in `rules.cpp` connect them to the questions:

- `each_modifier(game, visit)` visits every modifier in play: the Stadium's, then each Tool's and
  each Ability's for every Pokémon in play, with its owner and the Pokémon holding it.
- `applies(game, modifier, owner, holder, target)` decides whether a modifier reaches a Pokémon,
  from `applies_to`, the filter, `if_poisoned`, and `if_active` / `if_benched` (where the holder is).

A modifier's `from` filter (damage taken and prevented) is matched against the Attacking Pokémon as it
is in play, so it can ask about attached Energy and Tools; `against` on `damage_dealt` is matched against
the Defending Pokémon. `can_play_from_hand(game, player, card)` answers `no_play` (Item, Tool and
Stadium locks); `can_use_attack` answers `cant_attack`; `can_evolve_into` lets an `evolve_early`
Pokémon evolve on the first turn or the turn it was played.

`poison_counters` and `burn_counters` add the `poison_counters` and `burn_counters` passives to what a
Pokémon takes at Checkup; `can_heal` answers `no_heal`; `can_play_supporter` answers a lasting
`no_supporters`. A passive with `no_stack` counts once however many Pokémon have it (copies are the same
modifier); `max_hp` and `damage_dealt` add `per` for each of their `for_each`; `prizes_given` takes a `from`
filter on the Attacking Pokémon and a `set` (0: no Prize cards for it).

`effects_prevented(game, pokemon, source, attacker)` asks by `EffectSource` (an attack, an Ability, an
Item, a Supporter): `prevent_effects` covers attacks (matching `from` against the attacker), `abilities`
attacks and Abilities, `only_abilities` Abilities, and `trainers` the opponent's Items and Supporters.
`prevent_damage` with `at_least` stops only damage that big. `counter_moves_blocked` answers
`no_counter_moves`, `ignores_defender_effects` the attacker's `ignore_defender_effects`,
`attacks_first_turn` `attack_first_turn`, `tools_work` a Stadium's `no_tools` (a Tool's passives and
triggers then do nothing) and `keeps_confusion` `keep_confusion`. `apply_weakness` uses
`weakness_times`; `retreat_cost` and `attack_cost` add the lasting `retreat_cost_more` and
`attack_cost_more`; `can_play_stadium` answers `no_stadiums`; `evolves_into` lets an `evolve_any` Pokémon
take a Stage 1 matching its `evolution`. `types` adds an `extra_type` passive's types, and every type check of
a Pokémon in play (Weakness, Resistance, type filters, shared types) goes through it. `has_modifier_on`
answers whether a passive of a kind reaches a Pokémon (`to_hand_on_knock_out`, `retreat_flip`);
`flips_for_prize` answers `knock_out_flip_prize` for a player; `trainer_flips` answers a lasting
`trainer_flip`. `prize_value` adds a player-wide `extra_prizes` whose `target` matches the attacker, for the
opponent's Active Pokémon only. `can_play_stadium` lets a Stadium with `replaces` be played only over that
Stadium, and then even after another Stadium this turn. `has_modifier_on` also answers `no_return_to_hand`, which
the effects check before putting a Pokémon in play, or a card attached to it, into a hand.
`borrowed_attacks` lists the attacks a Pokémon may use from other cards: a Tool's (its `attack_holder`
matches, while Tools work), the Bench's (`bench_attacks`) and the cards below its top (`earlier_attacks`);
`attack_cost` and `can_use_attack` take an `AttackRef`, the card the attack is written on and its index.
`knock_out_abilities_lost` answers Damp; `can_have_second_tool` answers `extra_tool`, and
`can_attach_tool` then allows a second Tool (`tool2`). `evolves_into` is false for a card that comes into play
only by `swap_in`. A Fossil can't retreat and can't be affected by Special Conditions.

Nothing is cached: each question looks through what's in play when it's asked, so a Tool or Stadium
works the moment it's played and stops the moment it leaves.

## Speed

These are ordinary function calls in their own file. Without inlining across files they cost
about 15% of simulator speed, so the release preset turns on link-time optimization
(`CMAKE_INTERPROCEDURAL_OPTIMIZATION`), which brings it back to the old speed.

`attack_damage` looks through the passives in play once per call, for `damage_dealt`, `damage_taken` and
`prevent_damage` together, and only when they can matter. The [`CardTable`](../game/game_state.md#cardtable) knows which
kinds of passive its cards have (`has_modifier`) and whether any Special Energy has one, so the Ability lock, Energy that
provides more, Prize changes, attacking twice and Energy passives cost nothing in a game without them. For the damage passives: `damage_dealt` when the defender is Active and
some card has one, the other two when the game's [`CardTable`](../game/game_state.md#cardtable) has a damage passive at all.
Effects prevention checks the same flag before looking. `max_hp`, `weakness`, `retreat_cost` and `bench_size` don't look at
all when no card has a passive of their kind. These are the hottest calls in a search (in 16 IS-MCTS games, `attack_damage`
260 million times, `max_hp` 224 million, `weakness` 170 million, mostly from the evaluation), so a walk that can find nothing
is worth skipping.

When a game's cards include an Ability lock (Team Rocket's Watchtower, Flutter Mane), every walk over the passives in play
must skip the Abilities of locked Pokémon. Each walk first collects the `no_abilities` passives actually in play (usually
none), then checks each Pokémon against only those, instead of walking every passive again for each Pokémon. Before A3 it did
the latter, which took 53% of all the time in 8-deck IS-MCTS games. More than 32 locks in play falls back to the full check,
so the answer never changes.

**Asking many questions about one position.** `passives_in_play(game)` collects the passives in play once, Ability locks
already applied, into a `Passives` list, and `max_hp`, `remaining_hp`, `weakness` and `attack_damage` each have a version that
takes it instead of walking. The list keeps the walk's order, so each answers exactly as without it; with more than 64 passives
in play it's marked incomplete and those versions walk as usual. It's empty, without a walk, when no card in the game has a
passive of a kind those four read. The list points into the game, so it's only good while that game doesn't change. The
[evaluation](../../agents/evaluation/evaluation.md) builds one for each position it scores: it asks about 15 `attack_damage`s
a position, and in A3's 8-deck profile walking the passives again for each took about half of all the time.

## Tests

[`tests/test_rules.cpp`](../../../../tests/test_rules.cpp), tag `[rules]`: HP and Knock Outs, the
printed type, costs, Energy and Prize cards, turn limits, and evolution timing. Every older engine
test passes unchanged, and seeded simulator runs give identical results before and after this
layer was added.
