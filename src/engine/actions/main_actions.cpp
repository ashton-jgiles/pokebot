#include <algorithm>
#include <stdexcept>
#include <utility>
#include <vector>

#include "engine/internal.hpp"

namespace pokebot {

    namespace detail {

        namespace {

            // Copies of a card are interchangeable: a choice already offered for the same card and slot isn't offered again.
            bool first_time(const GameState& game, const std::vector<Action>& out, ActionKind kind, CardIndex card, Slot slot) {
                const CardDef* def = &game.def(card);
                for (const Action& action : out) {
                    if (action.kind == kind && action.target == slot && &game.def(action.card) == def) {
                        return false;
                    }
                }
                return true;
            }

            bool is_energy(const GameState& game, CardIndex card) {
                return game.def(card).kind == CardKind::Energy;
            }

            std::size_t retreat_cost(const GameState& game, const PokemonInPlay& pokemon) {
                return static_cast<std::size_t>(rules::retreat_cost(game, pokemon));
            }

            void add_play_basic_actions(const GameState& game, int player, std::vector<Action>& out) {
                const PlayerState& p = game.player(player);
                if (p.bench.size() >= rules::bench_size(game, player)) {
                    return;
                }
                for (const CardIndex card : p.hand) {
                    if (game.def(card).is_fossil() && (!rules::can_play_item(game, player) || !rules::can_play_from_hand(game, player, card))) {
                        continue;
                    }
                    if (is_basic_pokemon(game, card) && first_time(game, out, ActionKind::PlayBasic, card, kActiveSlot)) {
                        out.push_back(Action{ActionKind::PlayBasic, card, kActiveSlot, 0});
                    }
                }
            }

            void add_evolve_actions(const GameState& game, int player, std::vector<Action>& out) {
                if (!rules::can_evolve_from_hand(game, player)) {
                    return;
                }
                const PlayerState& p = game.player(player);
                for (const Slot slot : in_play_slots(p)) {
                    const PokemonInPlay& pokemon = pokemon_at(p, slot);
                    for (const CardIndex card : p.hand) {
                        if (rules::can_evolve_into(game, pokemon, card) && first_time(game, out, ActionKind::Evolve, card, slot)) {
                            out.push_back(Action{ActionKind::Evolve, card, slot, 0});
                        }
                    }
                }
            }

            void add_attach_actions(const GameState& game, int player, std::vector<Action>& out) {
                if (!rules::can_attach_energy(game, player)) {
                    return;
                }
                const PlayerState& p = game.player(player);
                for (const CardIndex card : p.hand) {
                    if (!is_energy(game, card)) {
                        continue;
                    }
                    const auto& only = game.def(card).attach_filter;
                    for (const Slot slot : in_play_slots(p)) {
                        if (only && !matches_pokemon(game, *only, pokemon_at(p, slot))) {
                            continue;
                        }
                        if (rules::can_attach_from_hand(game, pokemon_at(p, slot)) && first_time(game, out, ActionKind::AttachEnergy, card, slot)) {
                            out.push_back(Action{ActionKind::AttachEnergy, card, slot, 0});
                        }
                    }
                }
            }

            void add_retreat_actions(const GameState& game, int player, std::vector<Action>& out) {
                const PlayerState& p = game.player(player);
                if (!rules::can_retreat(game, player)) {
                    return;
                }
                if (rules::energy_units(game, *p.active) < retreat_cost(game, *p.active)) {
                    return;
                }
                for (std::size_t i = 0; i < p.bench.size(); ++i) {
                    out.push_back(Action{ActionKind::Retreat, kNoCard, bench_slot(i), 0});
                }
            }

            void discard_attatched_energy(PlayerState& player, CardIndex card) {
                player.active->energy.remove(card);
                player.discard.push_back(card);
            }

            void finish_retreat(GameState& game, int player, Slot target) {
                PlayerState& p = game.player(player);
                const CardIndex retreated = p.active->id();
                std::swap(*p.active, pokemon_at(p, target));
                p.active->promoted_turn = game.turn;
                clear_special_conditions(pokemon_at(p, target));
                end_effects_on(game, pokemon_at(p, target).id());
                const auto owner = static_cast<std::uint8_t>(player);
                raise(game, Event{EventKind::Retreated, owner, retreated, kNoCard});
                raise(game, Event{EventKind::MovedToBench, owner, retreated, kNoCard});
                raise(game, Event{EventKind::Promoted, owner, p.active->id(), kNoCard});
            }

            bool discard_choice_matters(const GameState& game, const PokemonInPlay& pokemon, std::size_t cost) {
                if (cost == 0 || cost == rules::energy_units(game, pokemon)) {
                    return false;
                }
                for (const CardIndex card : pokemon.energy) {
                    if (&game.def(card) != &game.def(pokemon.energy[0])) {
                        return true;
                    }
                }
                return false;
            }

            void start_retreat(GameState& game, int player, Slot target) {
                PlayerState& p = game.player(player);
                game.flags.retreated = true;
                if (rules::has_modifier_on(game, Modifies::RetreatFlip, *p.active) && !game.rng.coin_flip()) {
                    return;
                }
                const std::size_t cost = retreat_cost(game, *p.active);
                if (discard_choice_matters(game, *p.active, cost)) {
                    game.pending.push_back(Decision{DecisionKind::RetreatDiscard, static_cast<std::uint8_t>(player), static_cast<std::uint8_t>(cost), target});
                    return;
                }
                std::size_t paid = 0;
                while (paid < cost && !p.active->energy.empty()) {
                    const CardIndex card = p.active->energy.back();
                    paid += rules::energy_provided(game, *p.active, card).size();
                    discard_attatched_energy(p, card);
                }
                finish_retreat(game, player, target);
            }

            bool effects_written(const CardDef& def) {
                return def.text.empty() || !def.effects.empty();
            }

            bool can_play_trainer(const GameState& game, int player, CardIndex card) {
                const CardDef& def = game.def(card);
                if (def.rules.ace_spec && !rules::can_play_ace_spec(game, player)) {
                    return false;
                }
                switch (def.trainer_kind) {
                    case TrainerKind::Item:
                        return effects_written(def) && rules::can_play_item(game, player) && requirements_met(game, player, card);
                    case TrainerKind::Supporter:
                        return effects_written(def) && rules::can_play_supporter(game, player, def.first_turn) && requirements_met(game, player, card);
                    case TrainerKind::Stadium:
                        return rules::can_play_stadium(game, player, card);
                    default:
                        return false;
                }
            }

            void add_trainer_actions(const GameState& game, int player, std::vector<Action>& out) {
                const PlayerState& p = game.player(player);
                FixedVector<const CardDef*, kDeckSize> checked; // each card's requirements are checked once, not once per copy
                for (const CardIndex card : p.hand) {
                    const CardDef& def = game.def(card);
                    if (def.kind != CardKind::Trainer || checked.contains(&def)) {
                        continue;
                    }
                    checked.push_back(&def);
                    if (!rules::can_play_from_hand(game, player, card)) {
                        continue;
                    }
                    if (def.trainer_kind == TrainerKind::Tool) {
                        if (def.rules.ace_spec && !rules::can_play_ace_spec(game, player)) {
                            continue;
                        }
                        for (const Slot slot : in_play_slots(p)) {
                            if (rules::can_attach_tool(game, pokemon_at(p, slot))) {
                                out.push_back(Action{ActionKind::AttachTool, card, slot, 0});
                            }
                        }
                    } else if (can_play_trainer(game, player, card)) {
                        out.push_back(Action{ActionKind::PlayTrainer, card, kActiveSlot, 0});
                    }
                }
            }

            bool ability_ready(const GameState& game, int player, Slot slot, std::size_t index) {
                const PokemonInPlay& pokemon = pokemon_at(game.player(player), slot);
                const Ability& ability = game.def(pokemon.top()).abilities[index];
                if (ability.program.empty() || ability.trigger != Trigger::None || (ability.active_only && slot != kActiveSlot) || (ability.bench_only && slot == kActiveSlot)) {
                    return false;
                }
                return ability_allowed(game, player, pokemon, index);
            }

            bool hand_ability_ready(const GameState& game, int player, CardIndex card, std::size_t index) {
                const Ability& ability = game.def(card).abilities[index];
                if (!ability.from_hand || ability.program.empty()) {
                    return false;
                }
                for (const AbilityUse& use : game.flags.abilities_used) {
                    if (use.pokemon == card && use.card == card && use.index == index) {
                        return false;
                    }
                }
                const PlayerState& p = game.player(player);
                return p.bench.size() < rules::bench_size(game, player) && holds_for(game, player, kNoCard, ability.conditions);
            }

            void add_ability_actions(const GameState& game, int player, std::vector<Action>& out) {
                const PlayerState& p = game.player(player);
                for (const CardIndex card : p.hand) {
                    const CardDef& def = game.def(card);
                    for (std::size_t i = 0; i < def.abilities.size(); ++i) {
                        if (first_time(game, out, ActionKind::UseAbility, card, kHandSlot) && hand_ability_ready(game, player, card, i)) {
                            out.push_back(Action{ActionKind::UseAbility, card, kHandSlot, static_cast<std::uint8_t>(i)});
                        }
                    }
                }
                for (const Slot slot : in_play_slots(p)) {
                    const PokemonInPlay& pokemon = pokemon_at(p, slot);
                    const auto& abilities = game.def(pokemon.top()).abilities;
                    for (std::size_t i = 0; i < abilities.size(); ++i) {
                        if (ability_ready(game, player, slot, i)) {
                            out.push_back(Action{ActionKind::UseAbility, pokemon.top(), slot, static_cast<std::uint8_t>(i)});
                        }
                    }
                }
                const CardIndex stadium = rules::stadium_in_play(game);
                if (stadium != kNoCard && !game.def(stadium).program.empty() && game.def(stadium).trigger == Trigger::None && !game.flags.stadium_used &&
                    requirements_met(game, player, stadium)) {
                    out.push_back(Action{ActionKind::UseStadium, stadium, kActiveSlot, 0});
                }
            }

            void use_ability(GameState& game, std::uint8_t player, const Action& action) {
                if (action.target == kHandSlot) {
                    game.flags.abilities_used.push_back(AbilityUse{action.card, action.card, action.amount});
                    start_effect(game, EffectContext{player, kNoCard, action.card}, ProgramRef{action.card, ProgramKind::Ability, action.amount}, AfterEffect::FinishAbility);
                    return;
                }
                const PokemonInPlay& pokemon = pokemon_at(game.player(player), action.target);
                const EffectContext who{player, pokemon.id(), pokemon.top()};
                const Ability& ability = game.def(pokemon.top()).abilities[action.amount];
                if (ability.once_per_turn || ability.one_per_name) {
                    game.flags.abilities_used.push_back(AbilityUse{pokemon.id(), pokemon.top(), action.amount});
                }
                start_effect(game, who, ProgramRef{pokemon.top(), ProgramKind::Ability, action.amount}, AfterEffect::FinishAbility);
            }

            void play_stadium(GameState& game, std::uint8_t player, CardIndex card) {
                const CardIndex half = game.def(card).two_halves ? rules::other_half(game, player, card) : kNoCard;
                if (half != kNoCard) {
                    game.player(player).hand.remove(half);
                }
                int old_owner = player;
                for (int i = 0; i < kPlayers; ++i) {
                    PlayerState& owner = game.player(i);
                    if (owner.stadium != kNoCard) {
                        owner.discard.push_back(owner.stadium);
                        owner.stadium = kNoCard;
                        old_owner = i;
                    }
                    if (owner.stadium_half != kNoCard) {
                        owner.discard.push_back(owner.stadium_half);
                        owner.stadium_half = kNoCard;
                    }
                }
                game.player(player).stadium = card;
                game.player(player).stadium_half = half;
                game.flags.stadium_played = true;
                // "When this card leaves play, both players discard ... and the player who played this card discards first."
                enforce_bench_limits(game, old_owner);
            }

            bool hp_may_have_fallen(const GameState& game, const Action& action) {
                switch (action.kind) {
                    case ActionKind::Evolve:
                        return true;
                    case ActionKind::AttachTool:
                    case ActionKind::Retreat:
                        return game.cards->has_modifier(Modifies::MaxHp);
                    case ActionKind::PlayTrainer:
                        return game.def(action.card).trainer_kind == TrainerKind::Stadium && game.cards->has_modifier(Modifies::MaxHp);
                    default:
                        return false;
                }
            }

            void knock_out_after_action(GameState& game) {
                if (game.effects.empty() && !game.is_over() && !game.pending.empty() && game.pending.back().kind == DecisionKind::MainPhase) {
                    handle_knockouts(game);
                }
            }

            bool flipped_away(GameState& game, std::uint8_t player, CardIndex card) {
                if (!rules::trainer_flips(game, player) || game.rng.coin_flip()) {
                    return false;
                }
                PlayerState& p = game.player(player);
                p.hand.remove(card);
                p.discard.push_back(card);
                const TrainerKind kind = game.def(card).trainer_kind;
                if (kind == TrainerKind::Supporter) {
                    game.flags.supporter_played = true;
                } else if (kind == TrainerKind::Stadium) {
                    game.flags.stadium_played = true;
                }
                return true;
            }

            void play_trainer(GameState& game, std::uint8_t player, CardIndex card) {
                PlayerState& p = game.player(player);
                if (flipped_away(game, player, card)) {
                    return;
                }
                p.hand.remove(card);
                raise(game, Event{EventKind::TrainerPlayed, player, kNoCard, card});
                if (game.def(card).trainer_kind == TrainerKind::Stadium) {
                    play_stadium(game, player, card);
                    return;
                }
                if (game.def(card).trainer_kind == TrainerKind::Supporter) {
                    game.flags.supporter_played = true;
                    game.flags.supporter = card;
                }
                p.resolving.push_back(card);
                start_effect(game, EffectContext{player, kNoCard, card}, ProgramRef{card, ProgramKind::Trainer, 0}, AfterEffect::DiscardTrainer);
            }

        } // namespace

        void add_main_phase_actions(const GameState& game, std::vector<Action>& out) {
            const int player = game.current_player;
            add_play_basic_actions(game, player, out);
            add_evolve_actions(game, player, out);
            add_attach_actions(game, player, out);
            add_retreat_actions(game, player, out);
            add_trainer_actions(game, player, out);
            add_ability_actions(game, player, out);
            const PlayerState& p = game.player(player);
            for (const Slot slot : in_play_slots(p)) {
                const CardIndex top = pokemon_at(p, slot).top();
                if (game.def(top).is_fossil()) {
                    out.push_back(Action{ActionKind::DiscardFromPlay, top, slot, 0});
                }
            }
            add_attack_actions(game, out);
            out.push_back(Action{ActionKind::EndTurn, kNoCard, kActiveSlot, 0});
        }

        void apply_main_phase_action(GameState& game, const Action& action) {
            const std::uint8_t player = game.current_player;
            PlayerState& p = game.player(player);
            switch (action.kind) {
                case ActionKind::PlayBasic:
                    if (game.def(action.card).is_fossil()) {
                        if (flipped_away(game, player, action.card)) {
                            break;
                        }
                        raise(game, Event{EventKind::TrainerPlayed, player, kNoCard, action.card});
                    }
                    p.hand.remove(action.card);
                    p.bench.push_back(new_pokemon(action.card, game.turn));
                    raise(game, Event{EventKind::PutOnBench, player, action.card, kNoCard});
                    raise(game, Event{EventKind::PlayedToBench, player, action.card, kNoCard});
                    break;
                case ActionKind::Evolve: {
                    p.hand.remove(action.card);
                    PokemonInPlay& pokemon = pokemon_at(p, action.target);
                    pokemon.stack.push_back(action.card);
                    pokemon.turn_played = game.turn;
                    clear_on_evolve(game, pokemon);
                    end_effects_on(game, pokemon.id());
                    raise(game, Event{EventKind::Evolved, player, pokemon.id(), action.card});
                    break;
                }
                case ActionKind::AttachEnergy: {
                    p.hand.remove(action.card);
                    PokemonInPlay& pokemon = pokemon_at(p, action.target);
                    pokemon.energy.push_back(action.card);
                    game.flags.energy_attached = true;
                    if (pokemon.special.any() && rules::special_conditions_immune(game, pokemon)) {
                        clear_special_conditions(pokemon);
                    }
                    raise(game, Event{EventKind::EnergyAttached, player, pokemon.id(), action.card});
                    break;
                }
                case ActionKind::Retreat:
                    start_retreat(game, game.current_player, action.target);
                    break;
                case ActionKind::PlayTrainer:
                    play_trainer(game, player, action.card);
                    break;
                case ActionKind::UseAbility:
                    use_ability(game, player, action);
                    break;
                case ActionKind::UseStadium:
                    game.flags.stadium_used = true;
                    start_effect(game, EffectContext{player, kNoCard, action.card}, ProgramRef{action.card, ProgramKind::Trainer, 0},
                                 AfterEffect::FinishAbility);
                    break;
                case ActionKind::AttachTool: {
                    if (flipped_away(game, player, action.card)) {
                        break;
                    }
                    p.hand.remove(action.card);
                    PokemonInPlay& pokemon = pokemon_at(p, action.target);
                    (pokemon.tool == kNoCard ? pokemon.tool : pokemon.tool2) = action.card;
                    raise(game, Event{EventKind::TrainerPlayed, player, pokemon.id(), action.card});
                    break;
                }
                case ActionKind::Attack:
                    apply_attack(game, action);
                    break;
                case ActionKind::EndTurn:
                    end_turn(game);
                    break;
                case ActionKind::DiscardFromPlay:
                    discard_from_play(game, pokemon_at(p, action.target).id());
                    handle_knockouts(game);
                    break;
                default:
                    throw std::logic_error("apply_main_phase_action: not a main-phase action");
            }
            if (hp_may_have_fallen(game, action)) {
                knock_out_after_action(game);
            }
        }

        void add_retreat_discard_actions(const GameState& game, std::vector<Action>& out) {
            const PokemonInPlay& active = *game.player(game.decision().player).active;
            for (const CardIndex card : active.energy) {
                if (first_time(game, out, ActionKind::DiscardEnergy, card, kActiveSlot)) {
                    out.push_back(Action{ActionKind::DiscardEnergy, card, kActiveSlot, 0});
                }
            }
        }

        void apply_retreat_discard(GameState& game, const Action& action) {
            Decision& decision = game.pending.back();
            PlayerState& p = game.player(decision.player);
            const std::size_t units = rules::energy_provided(game, *p.active, action.card).size();
            discard_attatched_energy(p, action.card);
            decision.amount = static_cast<std::uint8_t>(decision.amount > units ? decision.amount - units : 0);
            if (decision.amount == 0) {
                const Slot target = decision.target;
                const int player = decision.player;
                game.pending.pop_back();
                finish_retreat(game, player, target);
                if (game.cards->has_modifier(Modifies::MaxHp)) {
                    knock_out_after_action(game);
                }
            }
        }
    } // namespace detail

} // namespace pokebot
