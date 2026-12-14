#include <algorithm>

#include <catch2/catch_test_macros.hpp>

#include "engine/engine.hpp"
#include "engine/internal.hpp"
#include "engine/invariants/invariants.hpp"
#include "support/test_cards.hpp"
#include "support/test_game.hpp"

using nlohmann::json;
using pokebot::Action;
using pokebot::ActionKind;
using pokebot::CardDB;
using pokebot::CardDef;
using pokebot::CardTable;
using pokebot::DecisionKind;
using pokebot::EnergyType;
using pokebot::GameState;
using pokebot::kActiveSlot;

namespace {

    CardDef with_passive(const char* id, const char* name, int hp, const char* passive) {
        CardDef c = test::basic_pokemon(id, name, hp);
        pokebot::Ability ability;
        ability.name = "Guard";
        ability.text = "test ability";
        ability.passive = json::parse(passive);
        c.abilities = {ability};
        c.attacks = {test::attack("Hit", {EnergyType::Colorless}, 10)};
        return c;
    }

    // TST-21 Finalmon (300 HP). TST-22 Evomon (evolves from Finalmon). TST-23 Lockmon (no Items while Active). TST-24 Lazymon (can't attack with 9 cards or
    // fewer in hand). TST-25 Earlymon (evolves early while Active), TST-26 Earlyevo. TST-27 Pack (Item). TST-28 Energy. TST-29 Boltmon (Zap, 70).
    CardDB final_db() {
        using E = EnergyType;
        const auto with = [](const char* name, int damage, const char* effects, const char* requirements = "[]") {
            auto a = test::attack(name, {E::Colorless}, damage);
            a.effects = json::parse(effects);
            a.requirements = json::parse(requirements);
            return a;
        };
        CardDef final = test::basic_pokemon("TST-21", "Finalmon", 300);
        final.attacks = {
            with("Hit", 50, "[]"),
            with("Gated", 10, "[]", R"([{"count_in": {"of": "hand", "at_least": 7, "at_most": 7}}])"),
            with("Recall", 0, R"([{"op": "devolve", "each": true, "target": {"stage": "evolution"}}])"),
            with("Whirl", 0, R"([{"op": "shuffle_into_deck", "on": "bench"}])"),
            with("Claim", 0, R"([{"op": "take_prizes", "count": 2}])"),
            with("Mimic", 0, R"([{"op": "use_attack", "from": "opponent_active"}])"),
            with("Trim", 0, R"([{"op": "opponent_discards", "until": 3}])"),
            with("Transfer", 0, R"([{"op": "move_counters", "all": true, "source_bench": true, "on": "active"}])"),
            with("Spread", 0, R"([{"op": "damage_to", "player": "each", "each": true, "target": {"damaged": true}, "except_self": true, "amount": 50}])"),
            with("Rush", 10, R"([{"op": "if", "condition": {"promoted_this_turn": true}, "then": [{"op": "add_damage", "amount": 50}]}, {"op": "damage"}])"),
        };
        CardDef evo = test::evolution("TST-22", "Evomon", pokebot::Stage::Stage1, "Finalmon", 100);
        evo.attacks = {test::attack("Hit", {E::Colorless}, 30)};
        CardDef early = with_passive("TST-25", "Earlymon", 60, R"([{"modify": "evolve_early", "if_active": true}])");
        CardDef early_evo = test::evolution("TST-26", "Earlyevo", pokebot::Stage::Stage1, "Earlymon", 100);
        CardDef pack;
        pack.id = "TST-27";
        pack.name = "Pack";
        pack.kind = pokebot::CardKind::Trainer;
        pack.trainer_kind = pokebot::TrainerKind::Item;
        pack.text = "test card";
        pack.effects = json::parse(R"([{"op": "draw", "count": 1}])");
        CardDef bolt = test::basic_pokemon("TST-29", "Boltmon", 300);
        bolt.attacks = {test::attack("Zap", {E::Colorless}, 70)};

        CardDB db;
        for (const auto& card : {final, evo, with_passive("TST-23", "Lockmon", 100, R"([{"modify": "no_play", "if_active": true, "cards": {"kind": "trainer", "trainer": "item"}}])"),
                                 with_passive("TST-24", "Lazymon", 100, R"([{"modify": "cant_attack", "if": [{"count_in": {"of": "hand", "at_most": 9}}]}])"), early, early_evo, pack,
                                 bolt}) {
            db.add(card);
        }
        db.add(test::basic_energy("TST-28", "Energy", E::Colorless));
        return db;
    }

    const pokebot::Decklist kFinalDeck = test::deck({{4, 21}, {4, 22}, {4, 23}, {4, 24}, {4, 25}, {4, 26}, {4, 27}, {4, 29}, {28, 28}});

    Action attack(std::uint8_t index) {
        return Action{ActionKind::Attack, pokebot::kNoCard, kActiveSlot, index};
    }

    bool offered(const GameState& game, ActionKind kind, const std::string& id = "", int amount = -1) {
        const auto actions = pokebot::legal_actions(game);
        return std::any_of(actions.begin(), actions.end(), [&](const Action& action) {
            return action.kind == kind && (id.empty() || (action.card != pokebot::kNoCard && game.def(action.card).id == id)) && (amount < 0 || action.amount == amount);
        });
    }

    // Turn 2. Both players have Finalmon Active with 1 Energy; `them` has Finalmon on the Bench.
    struct FinalFixture {
        CardDB db = final_db();
        CardTable table{db, kFinalDeck, kFinalDeck};
        GameState game = pokebot::new_game(table, 16);
        int me = 0;
        int them = 0;

        FinalFixture() {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            for (const int p : {me, them}) {
                test::set_active(game, p, "TST-21");
                test::clear_bench(game, p);
                test::attach_from_deck(game, p, kActiveSlot, "TST-28");
            }
            test::add_to_bench(game, them, "TST-21");
        }
        FinalFixture(const FinalFixture&) = delete;
        FinalFixture& operator=(const FinalFixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }
        pokebot::PlayerState& theirs() { return game.player(them); }

        void hand_size(int player, std::size_t size) {
            pokebot::PlayerState& p = game.player(player);
            while (!p.hand.empty()) {
                p.deck.push_back(p.hand.pop_back());
            }
            while (p.hand.size() < size) {
                p.hand.push_back(p.deck.pop_back());
            }
        }

        void answer_all(ActionKind kind) {
            for (int i = 0; i < 20 && !game.pending.empty(); ++i) {
                if (offered(game, kind)) {
                    pokebot::apply(game, test::find_action(game, kind));
                } else if (offered(game, ActionKind::ChooseDone)) {
                    pokebot::apply(game, test::find_action(game, ActionKind::ChooseDone));
                } else {
                    return;
                }
            }
        }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

} // namespace

TEST_CASE("an attack with a requirement is offered only while it holds", "[final]") {
    FinalFixture f;
    f.hand_size(f.me, 6);
    CHECK_FALSE(offered(f.game, ActionKind::Attack, "", 1));
    CHECK(offered(f.game, ActionKind::Attack, "", 0));
    f.hand_size(f.me, 7);
    CHECK(offered(f.game, ActionKind::Attack, "", 1));
    f.check_cards();
}

TEST_CASE("devolving puts the highest Stage card into its owner's hand and keeps the damage", "[final]") {
    FinalFixture f;
    const pokebot::CardIndex evolution = test::take_from_deck(f.game, f.them, "TST-22");
    f.theirs().active->stack.push_back(evolution);
    f.theirs().active->damage_counters = 5;
    pokebot::apply(f.game, attack(2));
    CHECK(f.theirs().active->stack.size() == 1);
    CHECK(f.theirs().active->damage_counters == 5);
    CHECK(f.theirs().hand.contains(evolution));
    f.check_cards();
}

TEST_CASE("a chosen Benched Pokemon and its cards are shuffled into their deck", "[final]") {
    FinalFixture f;
    const pokebot::CardIndex benched = f.theirs().bench[0].top();
    pokebot::apply(f.game, attack(3));
    f.answer_all(ActionKind::ChoosePokemon);
    CHECK(f.theirs().bench.empty());
    CHECK((f.theirs().deck.contains(benched) || f.theirs().hand.contains(benched)));
    f.check_cards();
}

TEST_CASE("taking Prize cards by an effect, and winning by it", "[final]") {
    {
        FinalFixture f;
        const std::size_t hand = f.mine().hand.size();
        pokebot::apply(f.game, attack(4));
        CHECK(f.mine().prizes.size() == 4);
        CHECK(f.mine().hand.size() == hand + 2);
        f.check_cards();
    }
    {
        FinalFixture f;
        while (f.mine().prizes.size() > 2) {
            f.mine().deck.push_back(f.mine().prizes.pop_back());
        }
        pokebot::apply(f.game, attack(4));
        CHECK(f.game.is_over());
        CHECK(f.game.result == (f.me == 0 ? pokebot::GameResult::Player0Wins : pokebot::GameResult::Player1Wins));
    }
}

TEST_CASE("using 1 of the opponent's Active Pokemon's attacks as this attack", "[final]") {
    FinalFixture f;
    test::set_active(f.game, f.them, "TST-29");
    pokebot::apply(f.game, attack(5));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseAttack);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseAttack));
    CHECK(f.theirs().active->damage_counters == 7);
    f.check_cards();
}

TEST_CASE("the opponent discards until they have 3 cards in their hand", "[final]") {
    FinalFixture f;
    f.hand_size(f.them, 6);
    const std::size_t discard = f.theirs().discard.size();
    pokebot::apply(f.game, attack(6));
    f.answer_all(ActionKind::ChooseCard);
    CHECK(f.theirs().hand.size() == 4);
    CHECK(f.theirs().discard.size() == discard + 3);
    f.check_cards();
}

TEST_CASE("moving all damage counters from a Benched Pokemon to the opponent's Active Pokemon", "[final]") {
    FinalFixture f;
    test::add_to_bench(f.game, f.me, "TST-21");
    f.mine().bench[0].damage_counters = 6;
    pokebot::apply(f.game, attack(7));
    f.answer_all(ActionKind::ChoosePokemon);
    CHECK(f.mine().bench[0].damage_counters == 0);
    CHECK(f.theirs().active->damage_counters == 6);
    f.check_cards();
}

TEST_CASE("damage to each damaged Pokemon on both sides, except this one", "[final]") {
    FinalFixture f;
    test::add_to_bench(f.game, f.me, "TST-21");
    f.mine().active->damage_counters = 2;
    f.mine().bench[0].damage_counters = 1;
    f.theirs().active->damage_counters = 1;
    pokebot::apply(f.game, attack(8));
    CHECK(f.mine().active->damage_counters == 2);
    CHECK(f.mine().bench[0].damage_counters == 6);
    CHECK(f.theirs().active->damage_counters == 6);
    CHECK(f.theirs().bench[0].damage_counters == 0);
    f.check_cards();
}

TEST_CASE("an attack that counts moving from the Bench to the Active Spot this turn", "[final]") {
    {
        FinalFixture f;
        pokebot::apply(f.game, attack(9));
        CHECK(f.theirs().active->damage_counters == 1);
    }
    {
        FinalFixture f;
        test::add_to_bench(f.game, f.me, "TST-21");
        test::attach_from_deck(f.game, f.me, 1, "TST-28");
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::Retreat));
        f.answer_all(ActionKind::DiscardEnergy);
        REQUIRE(f.mine().active->promoted_turn == f.game.turn);
        pokebot::apply(f.game, attack(9));
        CHECK(f.theirs().active->damage_counters == 6);
        f.check_cards();
    }
}

TEST_CASE("a passive that stops the opponent playing Items while this Pokemon is Active", "[final]") {
    FinalFixture f;
    test::put_in_hand(f.game, f.me, "TST-27");
    test::set_active(f.game, f.them, "TST-23");
    CHECK_FALSE(offered(f.game, ActionKind::PlayTrainer, "TST-27"));
    test::set_active(f.game, f.them, "TST-21");
    test::add_to_bench(f.game, f.them, "TST-23");
    CHECK(offered(f.game, ActionKind::PlayTrainer, "TST-27"));
    f.check_cards();
}

TEST_CASE("a passive that stops this Pokemon attacking unless its condition is met", "[final]") {
    FinalFixture f;
    test::set_active(f.game, f.me, "TST-24");
    test::attach_from_deck(f.game, f.me, kActiveSlot, "TST-28");
    f.hand_size(f.me, 5);
    CHECK_FALSE(offered(f.game, ActionKind::Attack));
    f.hand_size(f.me, 10);
    CHECK(offered(f.game, ActionKind::Attack));
    f.check_cards();
}

TEST_CASE("a Pokemon that can evolve during the first turn while it is Active", "[final]") {
    FinalFixture f;
    REQUIRE(f.game.turn == 2);
    test::put_in_hand(f.game, f.me, "TST-26");
    test::add_to_bench(f.game, f.me, "TST-25");
    CHECK_FALSE(offered(f.game, ActionKind::Evolve, "TST-26"));
    test::set_active(f.game, f.me, "TST-25");
    CHECK(offered(f.game, ActionKind::Evolve, "TST-26"));
    f.check_cards();
}
