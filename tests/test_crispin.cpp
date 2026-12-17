#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "cards/db/card_db.hpp"
#include "engine/engine.hpp"
#include "engine/invariants/invariants.hpp"
#include "support/real_decks.hpp"
#include "support/test_game.hpp"

using pokebot::Action;
using pokebot::ActionKind;
using pokebot::CardTable;
using pokebot::DecisionKind;
using pokebot::Decklist;
using pokebot::EnergyType;
using pokebot::GameState;

namespace {

    const std::string kCrispin = "SCR-133";
    const std::string kLatias = "SSP-76";

    Decklist list(int fire, int lightning) {
        Decklist deck;
        deck.entries.push_back({4, "Latias ex", "SSP", 76});
        deck.entries.push_back({4, "Crispin", "SCR", 133});
        deck.entries.push_back({fire, "Fire Energy", "MEE", 2});
        if (lightning > 0) {
            deck.entries.push_back({lightning, "Lightning Energy", "MEE", 4});
        }
        return deck;
    }

    template <typename Zone>
    int count_of(const GameState& game, const Zone& zone, EnergyType type) {
        int found = 0;
        for (const pokebot::CardIndex card : zone) {
            const pokebot::CardDef& def = game.def(card);
            found += def.kind == pokebot::CardKind::Energy && !def.provides.empty() && def.provides.front() == type ? 1 : 0;
        }
        return found;
    }

    struct Played {
        std::vector<std::set<EnergyType>> offered;
        int fire_in_hand = 0;
        int attached = 0;
        std::set<EnergyType> attached_types;
    };

    Played play_crispin(const test::RealDecks& real, const Decklist& deck, bool take_one) {
        const CardTable table(real.db, deck, deck);
        GameState game = pokebot::new_game(table, 33);
        test::play_setup(game);
        test::end_turns(game, 1);
        const int me = game.current_player;
        test::set_active(game, me, kLatias);
        test::clear_bench(game, me);
        test::put_in_hand(game, me, kCrispin);
        const int fire_before = count_of(game, game.player(me).hand, EnergyType::Fire);
        const std::size_t attached_before = game.player(me).active->energy.size();

        pokebot::apply(game, test::find_action(game, ActionKind::PlayTrainer, kCrispin));
        Played played;
        for (int steps = 0; game.decision().kind != DecisionKind::MainPhase; ++steps) {
            REQUIRE(steps < 20);
            const std::vector<Action> legal = pokebot::legal_actions(game);
            std::set<EnergyType> types;
            const Action* card = nullptr;
            for (const Action& action : legal) {
                if (action.kind == ActionKind::ChooseCard) {
                    types.insert(game.def(action.card).provides.front());
                    if (card == nullptr || game.def(action.card).provides.front() == EnergyType::Fire) {
                        card = &action;
                    }
                }
            }
            if (!types.empty()) {
                played.offered.push_back(types);
            }
            if (card != nullptr && (take_one || played.offered.size() > 1)) {
                pokebot::apply(game, *card);
                continue;
            }
            const auto done = std::find_if(legal.begin(), legal.end(), [](const Action& action) { return action.kind == ActionKind::ChooseDone; });
            const auto active = std::find_if(legal.begin(), legal.end(), [](const Action& action) {
                return action.kind == ActionKind::ChoosePokemon && action.target == pokebot::kActiveSlot;
            });
            pokebot::apply(game, done != legal.end() ? *done : active != legal.end() ? *active
                                                                                     : legal.front());
        }

        CHECK(pokebot::check_invariants(game).empty());
        CHECK(test::cards_accounted_for(game.player(me)) == 60);
        played.fire_in_hand = count_of(game, game.player(me).hand, EnergyType::Fire) - fire_before;
        const pokebot::PokemonInPlay& active = *game.player(me).active;
        played.attached = static_cast<int>(active.energy.size() - attached_before);
        for (std::size_t i = attached_before; i < active.energy.size(); ++i) {
            played.attached_types.insert(game.def(active.energy[i]).provides.front());
        }
        return played;
    }

} // namespace

TEST_CASE("Crispin attaches only Energy of a type other than the one put into the hand", "[crispin]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    const Played played = play_crispin(*real, list(26, 26), true);
    REQUIRE(played.offered.size() == 2);
    CHECK(played.offered[0] == std::set<EnergyType>{EnergyType::Fire, EnergyType::Lightning});
    CHECK(played.offered[1] == std::set<EnergyType>{EnergyType::Lightning});
    CHECK(played.fire_in_hand == 1);
    CHECK(played.attached == 1);
    CHECK(played.attached_types == std::set<EnergyType>{EnergyType::Lightning});
}

TEST_CASE("Crispin with one type of Basic Energy in the deck puts it into the hand and attaches nothing", "[crispin]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    const Played played = play_crispin(*real, list(52, 0), true);
    REQUIRE(played.offered.size() == 1);
    CHECK(played.offered[0] == std::set<EnergyType>{EnergyType::Fire});
    CHECK(played.fire_in_hand == 1);
    CHECK(played.attached == 0);
}

TEST_CASE("Crispin attaches nothing when nothing was put into the hand", "[crispin]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    const Played played = play_crispin(*real, list(26, 26), false);
    REQUIRE(played.offered.size() == 1);
    CHECK(played.fire_in_hand == 0);
    CHECK(played.attached == 0);
}
