#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "engine/internal.hpp"

namespace pokebot {

    namespace detail {

        bool ability_allowed(const GameState& game, int player, const PokemonInPlay& pokemon, std::size_t index, CardIndex subject) {
            const Ability& ability = game.def(pokemon.top()).abilities[index];
            if (!rules::has_abilities(game, pokemon)) {
                return false;
            }
            for (const AbilityUse& use : game.flags.abilities_used) {
                const bool same = use.pokemon == pokemon.id() && use.card == pokemon.top() && use.index == index;
                if ((ability.once_per_turn && same) || (ability.one_per_name && game.def(use.card).abilities[use.index].name == ability.name)) {
                    return false;
                }
            }
            if (ability.conditions.empty()) {
                return true;
            }
            EffectRun context;
            context.who = EffectContext{static_cast<std::uint8_t>(player), pokemon.id(), pokemon.top()};
            context.subject = subject;
            for (const Condition& condition : ability.conditions) {
                if (!condition_holds(game, player, condition, kNoCard, &context)) {
                    return false;
                }
            }
            return true;
        }

        namespace {

            // "When you play this Pokemon from your hand onto your Bench": its own Abilities with that trigger.
            void played_to_bench(GameState& game, const Event& event, Trigger trigger = Trigger::PlayedToBench) {
                const PokemonInPlay* pokemon = find_pokemon(game, event.pokemon);
                if (pokemon == nullptr) {
                    return;
                }
                const CardIndex top = pokemon->top();
                const CardIndex id = pokemon->id();
                const auto& abilities = game.def(top).abilities;
                for (std::size_t i = 0; i < abilities.size(); ++i) {
                    if (abilities[i].trigger != trigger || abilities[i].program.empty() ||
                        !ability_allowed(game, event.player, *pokemon, i)) {
                        continue;
                    }
                    if (abilities[i].once_per_turn || abilities[i].one_per_name) {
                        game.flags.abilities_used.push_back(AbilityUse{id, top, static_cast<std::uint8_t>(i)});
                    }
                    queue_effect(game, EffectContext{event.player, id, top}, ProgramRef{top, ProgramKind::Ability, static_cast<std::uint8_t>(i)},
                                 AfterEffect::FinishAbility);
                }
            }

            void fire_all(GameState& game, int owner, Trigger trigger, CardIndex subject, AfterEffect then = AfterEffect::FinishAbility);

            bool conditions_hold(const GameState& game, std::uint8_t player, CardIndex holder, CardIndex card) {
                EffectRun context;
                context.who = EffectContext{player, holder, card};
                for (const Condition& condition : game.def(card).conditions) {
                    if (!condition_holds(game, player, condition, kNoCard, &context)) {
                        return false;
                    }
                }
                return true;
            }

            void damaged_by_attack(GameState& game, const Event& event) {
                const PokemonInPlay* pokemon = find_pokemon(game, event.pokemon);
                const PlayerState& owner = game.player(event.player);
                if (pokemon != nullptr && event.card != kNoCard && owner_of(event.card) != event.player) {
                    fire_all(game, event.player, Trigger::AnyDamagedByAttack, event.pokemon, AfterEffect::Nothing);
                    pokemon = find_pokemon(game, event.pokemon);
                }
                if (pokemon == nullptr || !owner.active || owner.active->id() != pokemon->id() || event.card == kNoCard || owner_of(event.card) == event.player) {
                    return;
                }
                std::vector<CardIndex> energies;
                for (const CardIndex card : pokemon->energy) {
                    if (game.def(card).trigger == Trigger::DamagedByAttack && !game.def(card).program.empty()) {
                        energies.push_back(card);
                    }
                }
                for (const CardIndex card : energies) {
                    if (conditions_hold(game, event.player, pokemon->id(), card)) {
                        queue_effect(game, EffectContext{event.player, pokemon->id(), card}, ProgramRef{card, ProgramKind::Trainer, 0}, AfterEffect::Nothing);
                    }
                }
                const CardIndex top = pokemon->top();
                const auto& abilities = game.def(top).abilities;
                for (std::size_t i = 0; i < abilities.size() && rules::has_abilities(game, *pokemon); ++i) {
                    if (abilities[i].trigger == Trigger::DamagedByAttack && !abilities[i].program.empty()) {
                        queue_effect(game, EffectContext{event.player, pokemon->id(), top}, ProgramRef{top, ProgramKind::Ability, static_cast<std::uint8_t>(i)},
                                     AfterEffect::Nothing);
                    }
                }
                const CardIndex holder = pokemon->id();
                for (const CardIndex tool : {pokemon->tool, pokemon->tool2}) {
                    if (tool == kNoCard || game.def(tool).trigger != Trigger::DamagedByAttack || game.def(tool).program.empty() || !rules::tools_work(game) ||
                        !conditions_hold(game, event.player, holder, tool)) {
                        continue;
                    }
                    queue_effect(game, EffectContext{event.player, holder, tool}, ProgramRef{tool, ProgramKind::Trainer, 0}, AfterEffect::Nothing);
                }
            }

            void attached_from_hand(GameState& game, const Event& event) {
                const PokemonInPlay* pokemon = find_pokemon(game, event.pokemon);
                if (pokemon == nullptr || event.card == kNoCard) {
                    return;
                }
                const CardDef& energy = game.def(event.card);
                if (energy.trigger != Trigger::AttachedFromHand || energy.program.empty()) {
                    return;
                }
                EffectRun context;
                context.who = EffectContext{event.player, pokemon->id(), event.card};
                for (const Condition& condition : energy.conditions) {
                    if (!condition_holds(game, event.player, condition, kNoCard, &context)) {
                        return;
                    }
                }
                queue_effect(game, EffectContext{event.player, pokemon->id(), event.card}, ProgramRef{event.card, ProgramKind::Trainer, 0}, AfterEffect::FinishAbility);
            }

            void fire(GameState& game, int owner, CardIndex id, Trigger trigger, CardIndex subject, AfterEffect then = AfterEffect::FinishAbility,
                      std::vector<std::string>* fired = nullptr) {
                const PokemonInPlay* pokemon = find_pokemon(game, id);
                if (pokemon == nullptr) {
                    return;
                }
                const CardIndex top = pokemon->top();
                const bool active = rules::is_active(game, *pokemon);
                const auto& abilities = game.def(top).abilities;
                for (std::size_t i = 0; i < abilities.size(); ++i) {
                    if (abilities[i].trigger != trigger || abilities[i].program.empty() || (abilities[i].active_only && !active) ||
                        !ability_allowed(game, owner, *pokemon, i, subject)) {
                        continue;
                    }
                    if (abilities[i].no_stack && fired != nullptr) {
                        if (std::find(fired->begin(), fired->end(), abilities[i].name) != fired->end()) {
                            continue;
                        }
                        fired->push_back(abilities[i].name);
                    }
                    if (abilities[i].once_per_turn || abilities[i].one_per_name) {
                        game.flags.abilities_used.push_back(AbilityUse{id, top, static_cast<std::uint8_t>(i)});
                    }
                    queue_effect(game, EffectContext{static_cast<std::uint8_t>(owner), id, top}, ProgramRef{top, ProgramKind::Ability, static_cast<std::uint8_t>(i)}, then,
                                 subject);
                }
            }

            void fire_all(GameState& game, int owner, Trigger trigger, CardIndex subject, AfterEffect then) {
                std::vector<CardIndex> ids;
                const PlayerState& p = game.player(owner);
                for (const Slot slot : in_play_slots(p)) {
                    ids.push_back(pokemon_at(p, slot).id());
                }
                std::vector<std::string> fired;
                for (const CardIndex id : ids) {
                    fire(game, owner, id, trigger, subject, then, &fired);
                }
            }

            void promoted(GameState& game, const Event& event) {
                if (event.player != game.current_player) {
                    return;
                }
                fire(game, event.player, event.pokemon, Trigger::Promoted, event.pokemon);
                fire_all(game, event.player, Trigger::OtherPromoted, event.pokemon);
            }

            void moved_to_bench(GameState& game, const Event& event) {
                if (event.player != game.current_player) {
                    return;
                }
                fire(game, event.player, event.pokemon, Trigger::ToBench, event.pokemon);
                fire_all(game, opponent_of(event.player), Trigger::OpponentToBench, event.pokemon);
            }

            void energy_attached(GameState& game, const Event& event) {
                fire_all(game, event.player, Trigger::Attached, event.pokemon);
                fire_all(game, opponent_of(event.player), Trigger::OpponentAttached, event.pokemon);
                PokemonInPlay* pokemon = find_pokemon(game, event.pokemon);
                if (pokemon == nullptr) {
                    return;
                }
                bool ends = false;
                bool countered = false;
                for (const LastingEffect& effect : game.lasting) {
                    if (effect.turn != game.turn || effect.pokemon != pokemon->id()) {
                        continue;
                    }
                    if (effect.kind == LastingKind::AttachCounters) {
                        pokemon->damage_counters = static_cast<std::uint16_t>(pokemon->damage_counters + effect.amount);
                        countered = true;
                    } else if (effect.kind == LastingKind::AttachEndsTurn) {
                        ends = true;
                    }
                }
                if (countered) {
                    handle_knockouts(game);
                }
                if (ends && !game.is_over() && game.effects.empty() && !game.pending.empty() && game.pending.back().kind == DecisionKind::MainPhase &&
                    game.pending.back().player == game.current_player) {
                    end_turn(game);
                }
            }

            // "Whenever any player puts a Pokemon onto their Bench during their turn": the Stadium in play.
            void put_on_bench(GameState& game, const Event& event) {
                const CardIndex stadium = rules::stadium_in_play(game);
                if (stadium == kNoCard || game.def(stadium).trigger != Trigger::PutOnBench || event.player != game.current_player) {
                    return;
                }
                queue_effect(game, EffectContext{event.player, event.pokemon, stadium}, ProgramRef{stadium, ProgramKind::Trainer, 0},
                             AfterEffect::FinishAbility);
            }

        } // namespace

        void knocked_out_by_attack(GameState& game, std::uint8_t owner, CardIndex id) {
            const PokemonInPlay* pokemon = find_pokemon(game, id);
            if (pokemon == nullptr) {
                return;
            }
            const PlayerState& player = game.player(owner);
            const bool active = player.active && player.active->id() == id;
            const CardIndex top = pokemon->top();
            const auto& abilities = game.def(top).abilities;
            const bool lost = rules::knock_out_abilities_lost(game);
            for (std::size_t i = 0; i < abilities.size() && !lost; ++i) {
                const bool own = abilities[i].trigger == Trigger::KnockedOutByAttack && (active || !abilities[i].active_only);
                const bool also = abilities[i].also_on_knock_out && active;
                if ((own || also) && !abilities[i].program.empty() && ability_allowed(game, owner, *pokemon, i)) {
                    queue_effect(game, EffectContext{owner, id, top}, ProgramRef{top, ProgramKind::Ability, static_cast<std::uint8_t>(i)}, AfterEffect::Nothing);
                }
            }
            fire_all(game, owner, Trigger::AnyKnockedOutByAttack, id, AfterEffect::Nothing);
            pokemon = find_pokemon(game, id);
            if (pokemon == nullptr) {
                return;
            }
            for (const CardIndex tool : {pokemon->tool, pokemon->tool2}) {
                if (tool == kNoCard) {
                    continue;
                }
                const CardDef& def = game.def(tool);
                if (def.trigger != Trigger::KnockedOutByAttack || def.program.empty() || !rules::tools_work(game) || !conditions_hold(game, owner, id, tool)) {
                    continue;
                }
                queue_effect(game, EffectContext{owner, id, tool}, ProgramRef{tool, ProgramKind::Trainer, 0}, AfterEffect::Nothing);
            }
        }

        void discarded_from_deck(GameState& game, int by, CardIndex card) {
            const int owner = owner_of(card);
            if (owner == by || game.current_player != by) {
                return;
            }
            const auto& abilities = game.def(card).abilities;
            for (std::size_t i = 0; i < abilities.size(); ++i) {
                if (abilities[i].trigger == Trigger::DiscardedFromDeck && !abilities[i].program.empty()) {
                    queue_effect(game, EffectContext{static_cast<std::uint8_t>(owner), kNoCard, card}, ProgramRef{card, ProgramKind::Ability, static_cast<std::uint8_t>(i)},
                                 AfterEffect::Nothing);
                }
            }
        }

        bool end_of_turn_tools(GameState& game) {
            const int player = game.current_player;
            std::vector<std::pair<CardIndex, CardIndex>> found;
            const PlayerState& p = game.player(player);
            for (const Slot slot : in_play_slots(p)) {
                const PokemonInPlay& pokemon = pokemon_at(p, slot);
                for (const CardIndex tool : {pokemon.tool, pokemon.tool2}) {
                    if (tool != kNoCard && game.def(tool).trigger == Trigger::EndOfTurn && !game.def(tool).program.empty() && rules::tools_work(game) &&
                        conditions_hold(game, static_cast<std::uint8_t>(player), pokemon.id(), tool)) {
                        found.emplace_back(pokemon.id(), tool);
                    }
                }
            }
            for (const auto& [holder, tool] : found) {
                queue_effect(game, EffectContext{static_cast<std::uint8_t>(player), holder, tool}, ProgramRef{tool, ProgramKind::Trainer, 0}, AfterEffect::FinishAbility);
            }
            return !found.empty();
        }

        void checkup_triggers(GameState& game) {
            const int current = game.current_player;
            for (const int player : {current, opponent_of(current)}) {
                fire_all(game, player, Trigger::Checkup, kNoCard);
            }
        }

        void run_triggers(GameState& game, const Event& event) {
            switch (event.kind) {
                case EventKind::PlayedToBench:
                    played_to_bench(game, event);
                    break;
                case EventKind::PutOnBench:
                    put_on_bench(game, event);
                    break;
                case EventKind::Evolved:
                    played_to_bench(game, event, Trigger::Evolved);
                    if (event.player == game.current_player) {
                        fire_all(game, opponent_of(event.player), Trigger::OpponentEvolved, event.pokemon);
                    }
                    break;
                case EventKind::DamagedByAttack:
                    damaged_by_attack(game, event);
                    break;
                case EventKind::EnergyAttached:
                    attached_from_hand(game, event);
                    energy_attached(game, event);
                    break;
                case EventKind::Promoted:
                    promoted(game, event);
                    break;
                case EventKind::MovedToBench:
                    moved_to_bench(game, event);
                    break;
                default:
                    break;
            }
        }

    } // namespace detail

} // namespace pokebot
