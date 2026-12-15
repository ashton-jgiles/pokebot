#pragma once

#include <cstddef>
#include <optional>

#include "engine/game/game_state.hpp"

// Every rule a card can change is asked here, never read straight from a CardDef.
// Each function starts from the rulebook answer; card effects will modify it later.
namespace pokebot::rules {

    using EnergyList = FixedVector<EnergyType, 8>;
    using EnergyUnits = FixedVector<EnergyMask, 4>;

    struct Passive {
        const Modifier* modifier = nullptr;
        int owner = 0;
        const PokemonInPlay* holder = nullptr;
    };

    struct Passives {
        FixedVector<Passive, 64> found;
        bool complete = true;
    };

    // Pokemon in play
    int max_hp(const GameState& game, const PokemonInPlay& pokemon);
    int remaining_hp(const GameState& game, const PokemonInPlay& pokemon);
    bool is_knocked_out(const GameState& game, const PokemonInPlay& pokemon);
    EnergyList types(const GameState& game, const PokemonInPlay& pokemon);
    bool has_modifier_on(const GameState& game, Modifies what, const PokemonInPlay& pokemon); // a passive of that kind reaches the Pokemon
    bool flips_for_prize(const GameState& game, int player);
    bool trainer_flips(const GameState& game, int player); // a lasting TrainerFlip is on the player this turn                                 // the player has a working KnockOutFlipPrize passive
    std::optional<Weakness> weakness(const GameState& game, const PokemonInPlay& pokemon);
    std::optional<Resistance> resistance(const GameState& game, const PokemonInPlay& pokemon);
    int retreat_cost(const GameState& game, const PokemonInPlay& pokemon);
    const Attack& attack_text(const GameState& game, AttackRef attack);
    EnergyList attack_cost(const GameState& game, const PokemonInPlay& pokemon, std::size_t attack);
    EnergyList attack_cost(const GameState& game, const PokemonInPlay& pokemon, AttackRef attack);
    // The attacks the Pokemon can use besides its own: its Tools', its Bench's (bench_attacks), the cards under it (earlier_attacks).
    FixedVector<AttackRef, 32> borrowed_attacks(const GameState& game, const PokemonInPlay& pokemon);
    // What one attached Energy card provides, as units (see EnergyMask). Most provide one unit of one type.
    EnergyUnits energy_provided(const GameState& game, const PokemonInPlay& pokemon, CardIndex energy);
    // The total Energy units attached to the Pokemon: what pays its attack costs and Retreat Cost.
    std::size_t energy_units(const GameState& game, const PokemonInPlay& pokemon);
    int prize_value(const GameState& game, const PokemonInPlay& pokemon, bool by_attack = true);
    bool is_active(const GameState& game, const PokemonInPlay& pokemon);
    bool can_get_special_condition(const GameState& game, const PokemonInPlay& pokemon, SpecialCondition condition);
    int poison_counters(const GameState& game, const PokemonInPlay& pokemon);
    int burn_counters(const GameState& game, const PokemonInPlay& pokemon);
    bool can_heal(const GameState& game, const PokemonInPlay& pokemon);

    // What a player may do this turn. Turn 1 is the first player's first turn, turn 2 the second player's
    bool is_first_turn(const GameState& game);
    std::size_t bench_size(const GameState& game, int player);
    bool can_attach_energy(const GameState& game, int player);
    bool can_retreat(const GameState& game, int player);
    bool can_attack(const GameState& game, int player, bool first_turn_allowed = false);
    bool has_abilities(const GameState& game, const PokemonInPlay& pokemon);
    bool can_use_attack(const GameState& game, const PokemonInPlay& pokemon, std::size_t attack);
    bool can_use_attack(const GameState& game, const PokemonInPlay& pokemon, AttackRef attack);
    bool knock_out_abilities_lost(const GameState& game); // a no_knock_out_abilities passive (Damp) is working
    bool can_have_second_tool(const GameState& game, const PokemonInPlay& pokemon);
    bool can_play_item(const GameState& game, int player);
    bool can_play_supporter(const GameState& game, int player, bool first_turn_allowed = false);
    bool can_play_stadium(const GameState& game, int player, CardIndex stadium);
    CardIndex other_half(const GameState& game, int player, CardIndex stadium);
    bool can_attach_tool(const GameState& game, const PokemonInPlay& pokemon);
    CardIndex stadium_in_play(const GameState& game);
    int attacks_per_turn(const GameState& game, const PokemonInPlay& pokemon);
    bool can_evolve(const GameState& game, const PokemonInPlay& pokemon);
    bool evolves_into(const GameState& game, const PokemonInPlay& pokemon, CardIndex evolution);

    // base damage -> attacker effects -> Weakness -> Resistance -> defender effects
    bool damage_prevented(const GameState& game, const PokemonInPlay& attacker, const PokemonInPlay& defender);
    enum class EffectSource : std::uint8_t {
        Attack,
        Ability,
        Item,
        Supporter,
        Other,
    };

    bool effects_prevented(const GameState& game, const PokemonInPlay& pokemon, EffectSource source = EffectSource::Attack, const PokemonInPlay* attacker = nullptr);
    bool counter_moves_blocked(const GameState& game);
    bool ignores_defender_effects(const GameState& game, const PokemonInPlay& attacker);
    bool attacks_first_turn(const GameState& game, const PokemonInPlay& pokemon);
    bool tools_work(const GameState& game);
    bool keeps_confusion(const GameState& game);
    bool damage_prevented_on_heads(const GameState& game, const PokemonInPlay& pokemon);
    int attack_flip_coins(const GameState& game, const PokemonInPlay& attacker);
    bool can_attach_from_hand(const GameState& game, const PokemonInPlay& pokemon);
    bool can_evolve_from_hand(const GameState& game, int player);
    bool effects_prevention_in_play(const GameState& game);
    bool bench_counters_prevented(const GameState& game);
    bool special_conditions_immune(const GameState& game, const PokemonInPlay& pokemon);
    bool can_play_ace_spec(const GameState& game, int player);
    bool can_play_from_hand(const GameState& game, int player, CardIndex card);
    bool can_evolve_into(const GameState& game, const PokemonInPlay& pokemon, CardIndex evolution);
    bool attack_needs_flip(const GameState& game, const PokemonInPlay& attacker);
    // ignore_defender_effects: "this attack's damage isn't affected by any effects on your opponent's Active Pokemon"
    struct DamageOptions {
        bool ignore_defender_effects = false;
        bool ignore_weakness = false;
        bool ignore_resistance = false;
        bool on_every_target = false; // ignore_defender_effects reaches Benched targets too
    };

    int attack_damage(const GameState& game, const PokemonInPlay& attacker, const PokemonInPlay& defender, int base, DamageOptions options = {});

    struct Survival {
        bool flip = false;
        CardIndex discard = kNoCard;
    };
    std::optional<Survival> knock_out_survival(const GameState& game, const PokemonInPlay& pokemon, bool from_opponent, bool had_full_hp);

    Passives passives_in_play(const GameState& game);
    int max_hp(const GameState& game, const Passives& passives, const PokemonInPlay& pokemon);
    int remaining_hp(const GameState& game, const Passives& passives, const PokemonInPlay& pokemon);
    std::optional<Weakness> weakness(const GameState& game, const Passives& passives, const PokemonInPlay& pokemon);
    int attack_damage(const GameState& game, const Passives& passives, const PokemonInPlay& attacker, const PokemonInPlay& defender, int base,
                      DamageOptions options = {});

} // namespace pokebot::rules
