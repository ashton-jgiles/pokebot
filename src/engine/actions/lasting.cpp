#include <vector>

#include "engine/internal.hpp"

namespace pokebot {

    namespace detail {

        namespace {

            std::uint16_t turn_for(const GameState& game, Until until) {
                switch (until) {
                    case Until::ThisTurn:
                        return game.turn;
                    case Until::OpponentsNextTurn:
                        return static_cast<std::uint16_t>(game.turn + 1);
                    case Until::YourNextTurn:
                    case Until::EndOfYourNextTurn:
                        return static_cast<std::uint16_t>(game.turn + 2);
                    case Until::LeavesActive:
                        return kUntilLeavesActive;
                }
                return game.turn;
            }

        } // namespace

        void add_lasting(GameState& game, const EffectRun& run, const Step& step) {
            LastingEffect effect;
            effect.kind = step.lasting.kind;
            effect.turn = turn_for(game, step.lasting.until);
            effect.amount = step.amount;
            effect.only_ex = step.lasting.only_ex;
            effect.prevent_effects = step.lasting.prevent_effects;
            effect.from_basic = step.lasting.from_basic;
            effect.attacker_no_rule_box = step.lasting.attacker_no_rule_box;
            effect.attacker_type = step.lasting.attacker_type;
            switch (step.lasting.on) {
                case LastingOn::Self:
                    effect.player = run.who.player;
                    effect.pokemon = run.who.self;
                    break;
                case LastingOn::Defending: {
                    effect.player = static_cast<std::uint8_t>(opponent_of(run.who.player));
                    const PlayerState& opponent = game.player(effect.player);
                    if (!opponent.active ||
                        (run.program.kind == ProgramKind::Attack && rules::effects_prevented(game, *opponent.active, rules::EffectSource::Attack, find_pokemon(game, run.who.self)))) {
                        return;
                    }
                    effect.pokemon = opponent.active->id();
                    break;
                }
                case LastingOn::Player:
                    effect.player = static_cast<std::uint8_t>(step.side == Side::Opponent ? opponent_of(run.who.player) : run.who.player);
                    if (step.lasting.while_active) {
                        effect.holder = run.who.self;
                    }
                    break;
                case LastingOn::Target:
                    if (run.targets.empty()) {
                        return;
                    }
                    effect.pokemon = run.targets[0];
                    effect.player = static_cast<std::uint8_t>(owner_of(run.targets[0]));
                    break;
            }
            if (step.lasting.filtered) {
                effect.filtered = true;
                effect.source = run.program;
                effect.step = static_cast<std::uint8_t>(run.pc);
            }
            if (step.lasting.this_attack) {
                effect.attack = AttackRef{run.program.card, run.program.index};
            }
            if (effect.kind == LastingKind::BaseDamage) {
                const auto& attacks = game.def(run.program.card).attacks;
                for (std::size_t i = 0; i < attacks.size(); ++i) {
                    if (attacks[i].name == step.filter.has_attack) {
                        effect.attack = AttackRef{run.program.card, static_cast<std::uint8_t>(i)};
                    }
                }
                if (effect.attack.text_from == kNoCard) {
                    return;
                }
            }
            if (effect.kind == LastingKind::CantUseAttack) {
                effect.attack = step.lasting.on == LastingOn::Defending ? run.chosen_attack : AttackRef{run.program.card, run.program.index};
                if (effect.attack.text_from == kNoCard) {
                    return;
                }
            }
            if (effect.pokemon == kNoCard && step.lasting.on != LastingOn::Player) {
                return;
            }
            if (step.lasting.until == Until::EndOfYourNextTurn) {
                LastingEffect first = effect;
                first.turn = static_cast<std::uint16_t>(game.turn + 1);
                game.lasting.push_back(first);
            }
            game.lasting.push_back(effect);
        }

        void end_of_turn_effects(GameState& game) {
            std::vector<CardIndex> discarded;
            for (const LastingEffect& effect : game.lasting) {
                if (effect.turn == game.turn && effect.kind == LastingKind::EndOfTurnDiscard) {
                    discarded.push_back(effect.pokemon);
                }
            }
            for (const CardIndex id : discarded) {
                discard_from_play(game, id);
            }
            for (const LastingEffect& effect : game.lasting) {
                if (effect.turn != game.turn || effect.kind != LastingKind::EndOfTurnDiscardHand) {
                    continue;
                }
                PlayerState& p = game.player(effect.player);
                if (static_cast<int>(p.hand.size()) >= effect.amount) {
                    while (!p.hand.empty()) {
                        p.discard.push_back(p.hand.pop_back());
                    }
                }
            }
            for (const LastingEffect& effect : game.lasting) {
                if (effect.turn != game.turn || (effect.kind != LastingKind::EndOfTurnCounters && effect.kind != LastingKind::EndOfTurnKnockOut)) {
                    continue;
                }
                if (PokemonInPlay* pokemon = find_pokemon(game, effect.pokemon)) {
                    if (effect.kind == LastingKind::EndOfTurnKnockOut) {
                        pokemon->knocked_out = true;
                    } else {
                        pokemon->damage_counters = static_cast<std::uint16_t>(pokemon->damage_counters + effect.amount / 10);
                    }
                }
            }
        }

        void end_effects_on(GameState& game, CardIndex pokemon) {
            const PlayerState& owner = game.player(owner_of(pokemon));
            const bool active = owner.active && owner.active->id() == pokemon;
            for (std::size_t i = game.lasting.size(); i-- > 0;) {
                if (game.lasting[i].pokemon == pokemon || (game.lasting[i].holder == pokemon && !active)) {
                    game.lasting.erase_at(i);
                }
            }
        }

        void expire_lasting(GameState& game) {
            for (std::size_t i = game.lasting.size(); i-- > 0;) {
                if (game.lasting[i].turn < game.turn) {
                    game.lasting.erase_at(i);
                }
            }
        }

    } // namespace detail

} // namespace pokebot
