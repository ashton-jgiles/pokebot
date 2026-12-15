#include "engine/invariants/invariants.hpp"

#include <array>
#include <string>

#include "engine/knowledge/knowledge.hpp"
#include "engine/rules/rules.hpp"

namespace pokebot {

    namespace {

        class Checker {
        public:
            explicit Checker(const GameState& game) : game_(game) {}

            std::vector<std::string> run() {
                for (int p = 0; p < kPlayers; ++p) {
                    check_player(p);
                }
                for (std::size_t card = 0; card < kMaxCards; ++card) {
                    if (copies_[card] != 1) {
                        fail("card " + std::to_string(card) + " appears " + std::to_string(copies_[card]) + " times");
                    }
                }
                check_decisions();
                if (game_.player(0).stadium != kNoCard && game_.player(1).stadium != kNoCard) {
                    fail("two Stadiums are in play");
                }
                for (const LastingEffect& effect : game_.lasting) {
                    if (effect.turn < game_.turn) {
                        fail("a lasting effect for turn " + std::to_string(effect.turn) + " is still there on turn " + std::to_string(game_.turn));
                    }
                }
                return std::move(problems_);
            }

        private:
            void fail(std::string problem) { problems_.push_back(std::move(problem)); }

            // Records that `card` was found in a zone belonging to `zone_owner`.
            bool note(CardIndex card, int zone_owner, const std::string& where) {
                if (card >= kMaxCards) {
                    fail(where + " holds an invalid card number " + std::to_string(card));
                    return false;
                }
                ++copies_[card];
                if (owner_of(card) != zone_owner) {
                    fail("card " + std::to_string(card) + " is in " + where + " but belongs to player " + std::to_string(owner_of(card)));
                }
                return true;
            }

            template <class Zone>
            void note_zone(const Zone& zone, int owner, const std::string& where) {
                for (const CardIndex card : zone) {
                    note(card, owner, where);
                }
            }

            void check_pokemon(const PokemonInPlay& pokemon, int owner, const std::string& where) {
                if (pokemon.stack.empty()) {
                    fail(where + " has no cards");
                    return;
                }
                bool cards_valid = true;
                for (const CardIndex card : pokemon.stack) {
                    cards_valid = note(card, owner, where) && cards_valid;
                }
                for (const CardIndex card : pokemon.energy) {
                    if (note(card, owner, where + "'s Energy") && game_.def(card).kind != CardKind::Energy) {
                        fail(where + " has a non-Energy card attached as Energy: " + game_.def(card).name);
                    }
                }
                if (pokemon.tool != kNoCard) {
                    note(pokemon.tool, owner, where + "'s Tool");
                }
                if (pokemon.tool2 != kNoCard) {
                    note(pokemon.tool2, owner, where + "'s second Tool");
                    if (pokemon.tool == kNoCard) {
                        fail(where + " has a second Tool but no first");
                    }
                }
                if (!cards_valid) {
                    return;
                }

                const CardDef& base = game_.def(pokemon.stack[0]);
                if (!base.plays_as_pokemon()) {
                    fail(where + " doesn't start with a Pokemon: " + base.name);
                }
                for (std::size_t i = 1; i < pokemon.stack.size(); ++i) {
                    const CardDef& below = game_.def(pokemon.stack[i - 1]);
                    const CardDef& above = game_.def(pokemon.stack[i]);
                    const bool rare_candy = below.stage == Stage::Basic && above.stage == Stage::Stage2;
                    if (above.evolves_from != below.name && !rare_candy) {
                        fail(where + ": " + above.name + " doesn't evolve from " + below.name);
                    }
                }
                const CardDef& top = game_.def(pokemon.top());
                if (game_.effects.empty() && !retreat_pending() && rules::is_knocked_out(game_, pokemon)) {
                    fail(where + " (" + top.name + ") has " + std::to_string(pokemon.damage_counters * 10) + " damage on " +
                         std::to_string(rules::max_hp(game_, pokemon)) + " HP and should have been Knocked Out");
                }
            }

            void check_player(int p) {
                const PlayerState& player = game_.player(p);
                const std::string who = "player " + std::to_string(p) + "'s ";
                note_zone(player.deck, p, who + "deck");
                note_zone(player.hand, p, who + "hand");
                note_zone(player.prizes, p, who + "Prize cards");
                for (const CardIndex card : player.face_up_prizes) {
                    if (!player.prizes.contains(card)) {
                        fail(who + "face-up Prize card " + std::to_string(card) + " isn't one of their Prize cards");
                    }
                }
                for (const CardIndex card : player.prizes) { // a face-down Prize card is known only to the opponent who looked at it
                    if (card < kMaxCards && !player.face_up_prizes.contains(card) && knows_where(game_, p, card)) {
                        fail("player " + std::to_string(p) + " knows which card their face-down Prize card " + std::to_string(card) + " is");
                    }
                }
                note_zone(player.discard, p, who + "discard pile");
                note_zone(player.lost_zone, p, who + "Lost Zone");
                note_zone(player.resolving, p, who + "cards being played");
                if (player.stadium != kNoCard) {
                    note(player.stadium, p, who + "stadium");
                    if (game_.def(player.stadium).trainer_kind != TrainerKind::Stadium) {
                        fail(who + "Stadium in play isn't a stadium card");
                    }
                }
                if (player.stadium_half != kNoCard) {
                    note(player.stadium_half, p, who + "Stadium's other half");
                    if (player.stadium == kNoCard || game_.def(player.stadium_half).name != game_.def(player.stadium).name || !game_.def(player.stadium).two_halves) {
                        fail(who + "Stadium's other half isn't the other half of the Stadium in play");
                    }
                }
                if (!game_.is_over() && !player.resolving.empty() && game_.effects.empty()) {
                    fail(who + "card is still being played but no effect is running");
                }
                if (player.active) {
                    const SpecialConditions& special = player.active->special;
                    if (special.asleep + special.confused + special.paralyzed > 1) {
                        fail(who + "Active Pokemon has more than one of Asleep, Confused and Paralyzed");
                    }
                    check_pokemon(*player.active, p, who + "Active Pokemon");
                }
                if (!game_.is_over() && player.bench.size() > rules::bench_size(game_, p) && !bench_discard_pending(p)) {
                    fail(who + "Bench has " + std::to_string(player.bench.size()) + " Pokemon, more than " +
                         std::to_string(rules::bench_size(game_, p)) + ", and no discard is pending");
                }
                for (std::size_t i = 0; i < player.bench.size(); ++i) {
                    if (player.bench[i].special.any()) {
                        fail(who + "Bench " + std::to_string(i + 1) + " has a Special Condition, but only the Active Pokemon can");
                    }
                    check_pokemon(player.bench[i], p, who + "Bench " + std::to_string(i + 1));
                }
            }

            bool retreat_pending() const {
                return !game_.pending.empty() && game_.pending.back().kind == DecisionKind::RetreatDiscard;
            }

            bool bench_discard_pending(int player) const {
                for (const Decision& decision : game_.pending) {
                    if (decision.kind == DecisionKind::DiscardBenched && decision.player == player) {
                        return true;
                    }
                }
                return false;
            }

            bool promotion_pending(int player) const {
                for (const Decision& decision : game_.pending) {
                    if (decision.kind == DecisionKind::PromoteActive && decision.player == player) {
                        return true;
                    }
                }
                return false;
            }

            void check_decisions() {
                if (game_.is_over()) {
                    if (!game_.pending.empty() || !game_.effects.empty()) {
                        fail("the game is over but a decision or effect is still pending");
                    }
                    return;
                }
                if (game_.pending.empty()) {
                    fail("the game isn't over but no decision is pending");
                    return;
                }
                for (const Decision& decision : game_.pending) {
                    if (decision.player >= kPlayers) {
                        fail("a pending decision belongs to player " + std::to_string(decision.player));
                    }
                }
                const Decision& decision = game_.decision();
                const bool effect_decision = decision.kind == DecisionKind::ChooseCards || decision.kind == DecisionKind::ChoosePokemon || decision.kind == DecisionKind::ChooseYesNo || decision.kind == DecisionKind::ChooseAttack ||
                                             decision.kind == DecisionKind::CustomChoice;
                if (effect_decision && game_.effects.empty()) {
                    fail("an effect's decision is pending but no effect is running");
                }
                if ((decision.kind == DecisionKind::MainPhase || decision.kind == DecisionKind::ExtraAttack) &&
                    (decision.player != game_.current_player || game_.phase != TurnPhase::Main)) {
                    fail("a main-phase decision for a player whose turn it isn't, or outside the main phase");
                }
                if (game_.turn > 0) {
                    for (int p = 0; p < kPlayers; ++p) {
                        if (!game_.player(p).active && !promotion_pending(p)) {
                            fail("player " + std::to_string(p) + " has no Active Pokemon and isn't choosing one");
                        }
                    }
                }
            }

            const GameState& game_;
            std::array<int, kMaxCards> copies_{};
            std::vector<std::string> problems_;
        };

    } // namespace

    std::vector<std::string> check_invariants(const GameState& game) {
        return Checker(game).run();
    }

} // namespace pokebot
