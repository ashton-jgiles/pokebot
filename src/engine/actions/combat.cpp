#include <algorithm>
#include <array>
#include <cstddef>
#include <stdexcept>
#include <vector>

#include "engine/internal.hpp"
#include "engine/rules/rules.hpp"

namespace pokebot {

    namespace detail {

        namespace {

            bool has_pokemon_in_play(const PlayerState& player) {
                return player.active.has_value() || !player.bench.empty();
            }

            void discard_pokemon(GameState& game, const PokemonInPlay& pokemon) {
                auto discard = [&game](CardIndex card) {
                    game.player(owner_of(card)).discard.push_back(card);
                };
                for (const CardIndex card : pokemon.stack) {
                    discard(card);
                }
                for (const CardIndex card : pokemon.energy) {
                    discard(card);
                }
                if (pokemon.tool != kNoCard) {
                    discard(pokemon.tool);
                }
                if (pokemon.tool2 != kNoCard) {
                    discard(pokemon.tool2);
                }
            }

            int wins_for(const GameState& game, int player) {
                int wins = 0;
                if (game.player(player).prizes.empty()) {
                    ++wins;
                }
                if (!has_pokemon_in_play(game.player(opponent_of(player)))) {
                    ++wins;
                }
                return wins;
            }

            void check_for_winner(GameState& game) {
                const int wins0 = wins_for(game, 0);
                const int wins1 = wins_for(game, 1);
                if (wins0 == 0 && wins1 == 0) {
                    return;
                }

                if (wins0 > wins1) {
                    set_winner(game, 0);
                } else if (wins1 > wins0) {
                    set_winner(game, 1);
                } else {
                    game.result = GameResult::Draw;
                    game.pending.clear();
                    game.effects.clear();
                }
            }

            void knockout(GameState& game, int owner, const PokemonInPlay& pokemon, bool by_attack) {
                raise(game, Event{EventKind::KnockedOut, static_cast<std::uint8_t>(owner), pokemon.id(), kNoCard});
                ++game.history.this_turn().knocked_out[static_cast<std::size_t>(owner)];
                if (by_attack) {
                    ++game.history.this_turn().knocked_out_by_attack[static_cast<std::size_t>(owner)];
                }
                if (!game.history.this_turn().knock_outs.full()) {
                    game.history.this_turn().knock_outs.push_back(KnockOutRecord{pokemon.top(), static_cast<std::uint8_t>(owner), by_attack});
                }
                int prizes = rules::prize_value(game, pokemon, by_attack);
                PlayerState& legacy = game.player(owner);
                if (by_attack && owner != game.current_player && !legacy.prize_cut_used && prizes > 0 &&
                    std::any_of(pokemon.energy.begin(), pokemon.energy.end(), [&](CardIndex card) { return game.def(card).prize_cut_once; })) {
                    --prizes;
                    legacy.prize_cut_used = true;
                }
                const PlayerState& own = game.player(owner);
                if (own.active && own.active->id() == pokemon.id() && rules::flips_for_prize(game, opponent_of(owner)) && game.rng.coin_flip()) {
                    ++prizes;
                }
                const bool to_hand = by_attack && owner != game.current_player && rules::has_modifier_on(game, Modifies::ToHandOnKnockOut, pokemon) &&
                                     !rules::has_modifier_on(game, Modifies::NoReturnToHand, pokemon) && !rules::knock_out_abilities_lost(game);
                end_effects_on(game, pokemon.id());
                if (to_hand) {
                    PlayerState& p = game.player(owner);
                    for (const CardIndex card : pokemon.stack) {
                        p.hand.push_back(card);
                    }
                    for (const CardIndex card : pokemon.energy) {
                        p.discard.push_back(card);
                    }
                    if (pokemon.tool != kNoCard) {
                        p.discard.push_back(pokemon.tool);
                    }
                    if (pokemon.tool2 != kNoCard) {
                        p.discard.push_back(pokemon.tool2);
                    }
                } else {
                    discard_pokemon(game, pokemon);
                }
                take_prizes(game, opponent_of(owner), prizes);
            }

            bool any_knocked_out(const GameState& game) {
                const rules::Passives passives = rules::passives_in_play(game);
                for (int p = 0; p < kPlayers; ++p) {
                    const PlayerState& player = game.player(p);
                    if (player.active && (player.active->knocked_out || rules::remaining_hp(game, passives, *player.active) <= 0)) {
                        return true;
                    }
                    for (const PokemonInPlay& pokemon : player.bench) {
                        if (pokemon.knocked_out || rules::remaining_hp(game, passives, pokemon) <= 0) {
                            return true;
                        }
                    }
                }
                return false;
            }

        } // namespace

        bool can_pay_cost(const GameState& game, const PokemonInPlay& pokemon, const rules::EnergyList& cost) {
            FixedVector<EnergyMask, kDeckSize> units;
            for (const CardIndex card : pokemon.energy) {
                for (const EnergyMask unit : rules::energy_provided(game, pokemon, card)) {
                    units.push_back(unit);
                }
            }
            FixedVector<EnergyType, 8> typed;
            std::size_t colorless = 0;
            for (const EnergyType symbol : cost) {
                if (symbol == EnergyType::Colorless) {
                    ++colorless;
                } else {
                    typed.push_back(symbol);
                }
            }
            if (units.size() < typed.size() + colorless) {
                return false;
            }
            // Each typed symbol needs its own unit that can be that type; whatever is left pays for Colorless.
            // Costs are at most a few symbols, so trying every assignment is cheap.
            std::array<bool, kDeckSize> used{};
            const auto assign = [&](const auto& self, std::size_t i) -> bool {
                if (i == typed.size()) {
                    return true;
                }
                for (std::size_t u = 0; u < units.size(); ++u) {
                    if (!used[u] && (units[u] & energy_mask(typed[i])) != 0) {
                        used[u] = true;
                        if (self(self, i + 1)) {
                            return true;
                        }
                        used[u] = false;
                    }
                }
                return false;
            };
            return assign(assign, 0);
        }

        int attack_damage(const GameState& game, const PokemonInPlay& attacker, const PokemonInPlay& defender, const Attack& attack) {
            return rules::attack_damage(game, attacker, defender, attack.damage);
        }

        void add_attack_actions(const GameState& game, std::vector<Action>& out) {
            if (!rules::can_attack(game, game.current_player, true)) {
                return;
            }
            const PlayerState& p = game.player(game.current_player);
            const PokemonInPlay& active = *p.active;
            const auto offer = [&](AttackRef ref, CardIndex card) {
                const Attack& attack = rules::attack_text(game, ref);
                if ((game.turn != 1 || attack.first_turn || rules::attacks_first_turn(game, active)) && rules::can_use_attack(game, active, ref) &&
                    can_pay_cost(game, active, rules::attack_cost(game, active, ref)) &&
                    (attack.conditions.empty() || holds_for(game, game.current_player, active.id(), attack.conditions))) {
                    out.push_back(Action{ActionKind::Attack, card, kActiveSlot, ref.index});
                }
            };
            const auto& attacks = game.def(active.top()).attacks;
            for (std::size_t i = 0; i < attacks.size(); ++i) {
                offer(AttackRef{active.top(), static_cast<std::uint8_t>(i)}, kNoCard);
            }
            for (const AttackRef ref : rules::borrowed_attacks(game, active)) {
                offer(ref, ref.text_from);
            }
        }

        void apply_attack(GameState& game, const Action& action) {
            const auto player = static_cast<std::uint8_t>(game.current_player);
            PokemonInPlay& attacker = *game.player(player).active;
            const EffectContext who{player, attacker.id(), attacker.top()};
            const AttackRef attack{action.card == kNoCard ? attacker.top() : action.card, action.amount};

            game.pending.pop_back();
            ++game.flags.attacks_used;
            game.history.this_turn().attacker = who.self;
            game.history.this_turn().attack = attack;
            bool tails = false;
            for (int coin = rules::attack_flip_coins(game, attacker); coin > 0; --coin) {
                tails = !game.rng.coin_flip() || tails;
            }
            if (confusion_stops_attack(game, attacker) || tails) {
                finish_attack(game, who);
                return;
            }
            start_effect(game, who, ProgramRef{attack.text_from, ProgramKind::Attack, attack.index}, AfterEffect::FinishAttack);
        }

        void finish_attack(GameState& game, const EffectContext& who) {
            const std::uint8_t player = who.player;
            for (const CardIndex card : game.flags.returning) {
                PlayerState& owner = game.player(owner_of(card));
                if (!owner.discard.contains(card)) {
                    continue;
                }
                PokemonInPlay* holder = find_pokemon(game, who.self);
                if (game.def(card).returns_to == Zone::Hand) {
                    owner.discard.remove(card);
                    owner.hand.push_back(card);
                } else if (holder != nullptr) {
                    owner.discard.remove(card);
                    holder->energy.push_back(card);
                }
            }
            game.flags.returning.clear();
            raise(game, Event{EventKind::AttackDone, player, who.self, kNoCard});
            const PokemonInPlay* still_active = game.player(player).active ? &*game.player(player).active : nullptr;
            if (still_active != nullptr && still_active->id() == who.self &&
                game.flags.attacks_used < rules::attacks_per_turn(game, *still_active)) {
                game.pending.push_back(Decision{DecisionKind::ExtraAttack, player, 0, who.self});
            } else {
                game.phase = TurnPhase::AfterMain;
            }
            handle_knockouts(game, true);
            continue_game(game);
        }

        void perform_attack(GameState& game, const EffectContext& who, AttackRef attack) {
            start_effect(game, who, ProgramRef{attack.text_from, ProgramKind::Attack, attack.index}, AfterEffect::Nothing);
        }

        int deal_attack_damage(GameState& game, const EffectContext& who, int base, rules::DamageOptions options) {
            const PokemonInPlay* attacker = find_pokemon(game, who.self);
            PlayerState& opponent = game.player(opponent_of(who.player));
            if (attacker == nullptr || !opponent.active) {
                return 0;
            }
            PokemonInPlay& defender = *opponent.active;
            const int damage = rules::attack_damage(game, *attacker, defender, base, options);
            take_attack_damage(game, defender, who.self, damage, base);
            return std::max(damage, 0);
        }

        void take_prizes(GameState& game, int player, int count) {
            PlayerState& p = game.player(player);
            for (int i = 0; i < count && !p.prizes.empty(); ++i) {
                p.hand.push_back(p.prizes.pop_back());
                p.face_up_prizes.remove(p.hand.back());
                ++game.history.this_turn().prizes_taken[static_cast<std::size_t>(player)];
            }
        }

        void take_attack_damage(GameState& game, PokemonInPlay& target, CardIndex attacker, int damage, int base) {
            const CardIndex id = target.id();
            const std::uint8_t owner = static_cast<std::uint8_t>(owner_of(id));
            const bool from_opponent = owner_of(attacker) != owner;
            if (damage > 0 && rules::damage_prevented_on_heads(game, target) && game.rng.coin_flip()) {
                return;
            }
            if (base > 0 && from_opponent && target.tool != kNoCard) {
                const PokemonInPlay* attacking = find_pokemon(game, attacker);
                const CardDef& tool = game.def(target.tool);
                const bool berry = attacking != nullptr && std::any_of(tool.modifiers.begin(), tool.modifiers.end(), [&](const Modifier& m) {
                                       return m.what == Modifies::DamageTaken && m.discard && matches(m.from, game.def(attacking->top()));
                                   });
                if (berry) {
                    game.player(owner).discard.push_back(target.tool);
                    target.tool = kNoCard;
                }
            }
            if (damage <= 0) {
                return;
            }
            const bool was_out = rules::is_knocked_out(game, target);
            const bool had_full_hp = target.damage_counters == 0;
            if (target.damaged_turn != game.turn) {
                target.damaged_turn = game.turn;
                target.damage_taken = 0;
            }
            target.damage_taken = static_cast<std::uint16_t>(target.damage_taken + damage);
            target.damage_counters = static_cast<std::uint16_t>(target.damage_counters + damage / 10);
            bool knocked_out = !was_out && rules::is_knocked_out(game, target);
            if (knocked_out && !target.knocked_out) {
                if (const auto survival = rules::knock_out_survival(game, target, from_opponent, had_full_hp); survival && (!survival->flip || game.rng.coin_flip())) {
                    target.damage_counters = static_cast<std::uint16_t>(std::max(0, rules::max_hp(game, target) - 10) / 10);
                    if (survival->discard != kNoCard && target.tool == survival->discard) {
                        game.player(owner).discard.push_back(target.tool);
                        target.tool = kNoCard;
                    }
                    knocked_out = false;
                }
            }
            if (from_opponent) {
                for (const LastingEffect& effect : game.lasting) {
                    if (effect.kind == LastingKind::Retaliate && effect.turn == game.turn && effect.pokemon == id) {
                        if (PokemonInPlay* attacking = find_pokemon(game, attacker)) {
                            const int counters = effect.amount > 0 ? effect.amount / 10 : damage / 10;
                            attacking->damage_counters = static_cast<std::uint16_t>(attacking->damage_counters + counters);
                        }
                    }
                }
            }
            raise(game, Event{EventKind::DamagedByAttack, owner, id, attacker});
            if (knocked_out && from_opponent) {
                knocked_out_by_attack(game, owner, id);
            }
        }

        void handle_knockouts(GameState& game, bool after_attack) {
            std::array<bool, kPlayers> needs_new_active{};
            const bool knocked_out = any_knocked_out(game);
            for (int p = 0; p < kPlayers && knocked_out; ++p) {
                PlayerState& player = game.player(p);
                if (player.active && rules::is_knocked_out(game, *player.active)) {
                    knockout(game, p, *player.active, after_attack);
                    player.active.reset();
                    needs_new_active[static_cast<std::size_t>(p)] = true;
                }
                for (std::size_t i = player.bench.size(); i-- > 0;) {
                    if (rules::is_knocked_out(game, player.bench[i])) {
                        knockout(game, p, player.bench[i], after_attack);
                        player.bench.erase_at(i);
                    }
                }
            }

            check_for_winner(game);
            if (game.is_over()) {
                return;
            }

            const int current = game.current_player;
            for (const int p : {current, opponent_of(current)}) {
                const bool asked = std::any_of(game.pending.begin(), game.pending.end(), [p](const Decision& decision) {
                    return decision.kind == DecisionKind::PromoteActive && decision.player == p;
                });
                if (!asked && (needs_new_active[static_cast<std::size_t>(p)] || !game.player(p).active)) {
                    game.pending.push_back(Decision{DecisionKind::PromoteActive, static_cast<std::uint8_t>(p), 0, 0});
                }
            }
            enforce_bench_limits(game, current); // a Tera Pokemon was Knocked Out, so Area Zero's 8 may be back to 5
        }

        void add_promote_actions(const GameState& game, std::vector<Action>& out) {
            const PlayerState& p = game.player(game.decision().player);
            for (std::size_t i = 0; i < p.bench.size(); ++i) {
                out.push_back(Action{ActionKind::Promote, kNoCard, bench_slot(i), 0});
            }
        }

        void add_extra_attack_actions(const GameState& game, std::vector<Action>& out) {
            const PlayerState& p = game.player(game.current_player);
            if (p.active && p.active->id() == game.decision().target) {
                add_attack_actions(game, out);
            }
            out.push_back(Action{ActionKind::EndTurn, kNoCard, kActiveSlot, 0});
        }

        void apply_promote(GameState& game, const Action& action) {
            const int player = game.decision().player;
            game.pending.pop_back();
            PlayerState& p = game.player(player);
            const std::size_t index = static_cast<std::size_t>(action.target) - 1;
            p.active = p.bench[index];
            p.active->promoted_turn = game.turn;
            p.bench.erase_at(index);
            raise(game, Event{EventKind::Promoted, static_cast<std::uint8_t>(player), p.active->id(), kNoCard});
            continue_game(game);
        }

    } // namespace detail

} // namespace pokebot
