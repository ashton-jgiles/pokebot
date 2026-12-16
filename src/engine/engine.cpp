#include "engine/engine.hpp"

#include <algorithm>
#include <stdexcept>

#include "engine/internal.hpp"

namespace pokebot {

    namespace detail {

        bool is_basic_pokemon(const GameState& game, CardIndex card) {
            const CardDef& def = game.def(card);
            return (def.kind == CardKind::Pokemon && def.stage == Stage::Basic && def.only_swapped_in.empty()) || def.is_fossil();
        }

        int draw_cards(GameState& game, int player, int count) {
            PlayerState& p = game.player(player);
            int drawn = 0;
            while (drawn < count && !p.deck.empty()) {
                p.hand.push_back(p.deck.pop_back());
                ++drawn;
            }
            return drawn;
        }

        void set_winner(GameState& game, int player) {
            game.result = player == 0 ? GameResult::Player0Wins : GameResult::Player1Wins;
            game.pending.clear();
            game.effects.clear();
        }

        PokemonInPlay new_pokemon(CardIndex card, std::uint16_t turn) {
            PokemonInPlay pokemon;
            pokemon.stack.push_back(card);
            pokemon.turn_played = turn;
            return pokemon;
        }

        PokemonInPlay& pokemon_at(PlayerState& player, Slot slot) {
            if (slot == kActiveSlot) {
                return *player.active;
            }
            return player.bench[static_cast<std::size_t>(slot) - 1];
        }

        const PokemonInPlay& pokemon_at(const PlayerState& player, Slot slot) {
            if (slot == kActiveSlot) {
                return *player.active;
            }
            return player.bench[static_cast<std::size_t>(slot) - 1];
        }

        bool matches_pokemon(const GameState& game, const CardFilter& filter, const PokemonInPlay& pokemon) {
            if (!matches(filter, game.def(pokemon.top()))) {
                if (!filter.type) {
                    return false;
                }
                CardFilter untyped = filter;
                untyped.type.reset();
                if (!matches(untyped, game.def(pokemon.top())) || !rules::types(game, pokemon).contains(*filter.type)) {
                    return false;
                }
            }
            if (filter.hp_left_at_most > 0 && rules::remaining_hp(game, pokemon) > filter.hp_left_at_most) {
                return false;
            }
            if (filter.damage_counters && pokemon.damage_counters != *filter.damage_counters) {
                return false;
            }
            if (filter.damaged && (pokemon.damage_counters > 0) != *filter.damaged) {
                return false;
            }
            if (filter.burned && pokemon.special.burned != *filter.burned) {
                return false;
            }
            if (filter.poisoned && (pokemon.special.poison > 0) != *filter.poisoned) {
                return false;
            }
            if (filter.has_tool && (pokemon.tool != kNoCard) != *filter.has_tool) {
                return false;
            }
            if (!filter.tool_name.empty() && (pokemon.tool == kNoCard || game.def(pokemon.tool).name != filter.tool_name) &&
                (pokemon.tool2 == kNoCard || game.def(pokemon.tool2).name != filter.tool_name)) {
                return false;
            }
            if (filter.energy_at_least > 0 && static_cast<int>(pokemon.energy.size()) < filter.energy_at_least) {
                return false;
            }
            if (filter.energy_at_most >= 0 && static_cast<int>(pokemon.energy.size()) > filter.energy_at_most) {
                return false;
            }
            if (!filter.has_energy.empty()) {
                const CardFilter& wanted = filter.has_energy.front();
                CardFilter untyped = wanted;
                untyped.type.reset();
                const bool found = std::any_of(pokemon.energy.begin(), pokemon.energy.end(), [&](CardIndex card) {
                    const CardDef& energy = game.def(card);
                    return matches(untyped, energy) && (!wanted.type || std::find(energy.provides.begin(), energy.provides.end(), *wanted.type) != energy.provides.end());
                });
                if (!found) {
                    return false;
                }
            }
            if (filter.has_special_energy) {
                const bool special = std::any_of(pokemon.energy.begin(), pokemon.energy.end(),
                                                 [&](CardIndex card) { return game.def(card).energy_kind == EnergyKind::Special; });
                if (special != *filter.has_special_energy) {
                    return false;
                }
            }
            return true;
        }

        const PokemonInPlay* find_pokemon(const GameState& game, CardIndex id) {
            const PlayerState& p = game.player(owner_of(id));
            if (p.active && p.active->id() == id) {
                return &*p.active;
            }
            for (const PokemonInPlay& pokemon : p.bench) {
                if (pokemon.id() == id) {
                    return &pokemon;
                }
            }
            return nullptr;
        }

        PokemonInPlay* find_pokemon(GameState& game, CardIndex id) {
            return const_cast<PokemonInPlay*>(find_pokemon(static_cast<const GameState&>(game), id));
        }

        FixedVector<Slot, kMaxBenchSize + 1> in_play_slots(const PlayerState& player) {
            FixedVector<Slot, kMaxBenchSize + 1> slots;
            if (player.active) {
                slots.push_back(kActiveSlot);
            }
            for (std::size_t i = 0; i < player.bench.size(); ++i) {
                slots.push_back(bench_slot(i));
            }
            return slots;
        }

    } // namespace detail

    namespace {

        bool is_setup_decision(DecisionKind kind) {
            return kind == DecisionKind::ChooseTurnOrder || kind == DecisionKind::SetupActive ||
                   kind == DecisionKind::SetupBench || kind == DecisionKind::MulliganDraws;
        }

    } // namespace

    std::vector<Action> legal_actions(const GameState& game) {
        std::vector<Action> actions;
        if (game.is_over()) {
            return actions;
        }
        actions.reserve(32);

        const DecisionKind kind = game.decision().kind;
        if (is_setup_decision(kind)) {
            detail::add_setup_actions(game, game.decision(), actions);
        } else if (kind == DecisionKind::MainPhase) {
            detail::add_main_phase_actions(game, actions);
        } else if (kind == DecisionKind::RetreatDiscard) {
            detail::add_retreat_discard_actions(game, actions);
        } else if (kind == DecisionKind::PromoteActive) {
            detail::add_promote_actions(game, actions);
        } else if (kind == DecisionKind::DiscardBenched) {
            detail::add_discard_benched_actions(game, actions);
        } else if (kind == DecisionKind::ExtraAttack) {
            detail::add_extra_attack_actions(game, actions);
        } else if (detail::is_effect_decision(kind)) {
            detail::add_effect_choice_actions(game, actions);
        } else {
            throw std::logic_error("unknown decision");
        }
        return actions;
    }

    void apply(GameState& game, const Action& action) {
        if (game.is_over()) {
            throw std::logic_error("apply: the game is already over");
        }

        const auto legal = legal_actions(game);
        if (std::find(legal.begin(), legal.end(), action) == legal.end()) {
            throw std::invalid_argument("apply: that action isn't legal right now");
        }
        apply_legal(game, action);
    }

    void apply_legal(GameState& game, const Action& action) {
        const DecisionKind kind = game.decision().kind;
        if (is_setup_decision(kind)) {
            detail::apply_setup_action(game, action);
        } else if (kind == DecisionKind::MainPhase || kind == DecisionKind::ExtraAttack) {
            detail::apply_main_phase_action(game, action);
        } else if (kind == DecisionKind::RetreatDiscard) {
            detail::apply_retreat_discard(game, action);
        } else if (kind == DecisionKind::PromoteActive) {
            detail::apply_promote(game, action);
        } else if (kind == DecisionKind::DiscardBenched) {
            detail::apply_discard_benched(game, action);
        } else if (detail::is_effect_decision(kind)) {
            detail::apply_effect_choice(game, action);
            if (!game.is_over() && game.pending.empty() && game.effects.empty()) {
                detail::continue_game(game);
            }
        } else {
            throw std::logic_error("unknown decision");
        }
        if (game.cards->has_attach_rules() && !game.is_over()) {
            detail::enforce_attach_rules(game);
        }
        detail::note_visible(game);
    }

    bool can_pay_attack(const GameState& game, const PokemonInPlay& pokemon, std::size_t attack) {
        return detail::can_pay_cost(game, pokemon, rules::attack_cost(game, pokemon, attack));
    }

} // namespace pokebot
