#include <catch2/catch_test_macros.hpp>

#include "engine/engine.hpp"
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

    CardDB sample_db() {
        using E = EnergyType;
        const auto with = [](const char* name, int damage, const char* effects) {
            auto a = test::attack(name, {E::Colorless}, damage);
            a.effects = json::parse(effects);
            return a;
        };
        CardDef medic = test::basic_pokemon("TST-1", "Medicmon", 200);
        medic.types = {E::Fire};
        medic.attacks = {
            with("Recover", 30, R"([{"op": "heal_self", "amount": 30}])"),
            with("Patch", 0, R"([{"op": "heal_to", "amount": 50}])"),
            with("Aid", 0, R"([{"op": "heal_to", "each": true, "amount": 20}])"),
            with("Reckless", 60, R"([{"op": "damage_self", "amount": 30}])"),
            with("Spray", 0, R"([{"op": "damage_to", "each": true, "on": "bench", "amount": 20}])"),
            with("Pierce", 40, R"([{"op": "ignore_weakness"}, {"op": "ignore_resistance"}, {"op": "damage"}])"),
            with("Hunt", 20, R"([{"op": "if", "condition": {"opponent_active_is": {"rule_box": true}}, "then": [{"op": "add_damage", "amount": 50}]}, {"op": "damage"}])"),
            with("Finish", 10, R"([{"op": "if", "condition": {"opponent_active_damaged": true}, "then": [{"op": "add_damage", "amount": 30}]}, {"op": "damage"}])"),
            with("Tally", 0, R"([{"op": "set_damage", "per": 10, "for_each": {"of": "in_play"}}, {"op": "damage"}])"),
            with("Sum", 0, R"([{"op": "set_damage", "per": 10, "for_each": {"of": "active_damage_counters", "player": "opponent"}}, {"op": "damage"}])"),
            with("Strip", 0, R"([{"op": "discard_target_energy", "on": "active"}])"),
            with("Drain", 30, R"([{"op": "damage"}, {"op": "heal_self", "same_as_damage": true}])"),
            with("Steps", 0, R"([{"op": "move_energy", "player": "opponent", "on": "active", "to": "bench"}])"),
            with("Tighten", 0, R"([{"op": "opponent_discards", "count": 2}])"),
            with("Dig", 0, R"([{"op": "look_at_top", "count": 2, "bottom": true, "take": 1, "rest": "shuffle"}])"),
            with("Wash", 0, R"([{"op": "opponent_energy_to_hand", "on": "active"}])"),
            with("Wave", 0, R"([{"op": "damage_to", "each": true, "on": "bench", "player": "each", "amount": 20}])"),
            with("Air", 0, R"([{"op": "recover"}])"),
            with("Peek", 0, R"([{"op": "look_at_top", "to": "discard", "up_to": true, "rest": "top"}])"),
            with("Fetch", 0, R"([{"op": "search_deck", "for_each": {"of": "benched", "player": "opponent"}, "filter": {"kind": "energy"}}])"),
        };
        CardDef resist = test::basic_pokemon("TST-2", "Resistmon", 200);
        resist.types = {E::Grass};
        resist.weakness = pokebot::Weakness{E::Fire, 2};
        resist.resistance = pokebot::Resistance{E::Fire, 30};
        CardDef rule = test::basic_pokemon("TST-3", "Rulemon ex", 200);
        rule.rules.ex = true;
        CardDef potion;
        potion.id = "TST-5";
        potion.name = "Potion";
        potion.kind = pokebot::CardKind::Trainer;
        potion.trainer_kind = pokebot::TrainerKind::Item;
        potion.text = "test card";
        potion.requirements = json::parse(R"([{"has_damaged": true}])");
        potion.effects = json::parse(R"([{"op": "heal_to", "amount": 30}])");

        CardDB db;
        for (const auto& card : {medic, resist, rule, potion}) {
            db.add(card);
        }
        db.add(test::basic_energy("TST-4", "Fire Energy", E::Fire));
        return db;
    }

    const pokebot::Decklist kDeck = test::deck({{4, 1}, {4, 2}, {4, 3}, {44, 4}, {4, 5}});

    Action attack(std::uint8_t index) {
        return Action{ActionKind::Attack, pokebot::kNoCard, kActiveSlot, index};
    }

    // Turn 2. `me`: Medicmon Active with 1 Energy, Medicmon on the Bench.
    // `them`: Resistmon Active (Weakness and Resistance Fire); Bench 0 is Rulemon ex, Bench 1 is Resistmon.
    struct Fixture {
        CardDB db = sample_db();
        CardTable table{db, kDeck, kDeck};
        GameState game = pokebot::new_game(table, 14);
        int me = 0;
        int them = 0;

        Fixture() {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            test::set_active(game, me, "TST-1");
            test::clear_bench(game, me);
            test::add_to_bench(game, me, "TST-1");
            test::attach_from_deck(game, me, kActiveSlot, "TST-4");
            test::set_active(game, them, "TST-2");
            test::clear_bench(game, them);
            test::add_to_bench(game, them, "TST-3");
            test::add_to_bench(game, them, "TST-2");
        }
        Fixture(const Fixture&) = delete;
        Fixture& operator=(const Fixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }
        pokebot::PlayerState& theirs() { return game.player(them); }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

} // namespace

TEST_CASE("healing this Pokemon, a chosen damaged one, or each of yours", "[damage_effects]") {
    {
        Fixture f;
        f.mine().active->damage_counters = 5;
        pokebot::apply(f.game, attack(0));
        CHECK(f.mine().active->damage_counters == 2);
        f.check_cards();
    }
    {
        Fixture f;
        f.mine().bench[0].damage_counters = 3;
        pokebot::apply(f.game, attack(1));
        REQUIRE(f.game.decision().kind == DecisionKind::ChoosePokemon);
        const auto actions = pokebot::legal_actions(f.game);
        REQUIRE(actions.size() == 1);
        CHECK(actions[0].target == pokebot::bench_slot(0));
        pokebot::apply(f.game, actions[0]);
        CHECK(f.mine().bench[0].damage_counters == 0);
        f.check_cards();
    }
    {
        Fixture f;
        f.mine().active->damage_counters = 4;
        f.mine().bench[0].damage_counters = 1;
        pokebot::apply(f.game, attack(2));
        CHECK(f.game.decision().kind != DecisionKind::ChoosePokemon);
        CHECK(f.mine().active->damage_counters == 2);
        CHECK(f.mine().bench[0].damage_counters == 0);
        f.check_cards();
    }
}

TEST_CASE("an Item that heals can be played only with a damaged Pokemon", "[damage_effects]") {
    Fixture f;
    test::put_in_hand(f.game, f.me, "TST-5");
    CHECK_FALSE(test::offers(pokebot::legal_actions(f.game), ActionKind::PlayTrainer));
    f.mine().bench[0].damage_counters = 2;
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-5"));
    REQUIRE(f.game.decision().kind == DecisionKind::ChoosePokemon);
    pokebot::apply(f.game, pokebot::legal_actions(f.game)[0]);
    CHECK(f.mine().bench[0].damage_counters == 0);
    f.check_cards();
}

TEST_CASE("damage to itself goes on the attacker, without Weakness or Resistance", "[damage_effects]") {
    Fixture f;
    pokebot::apply(f.game, attack(3));
    CHECK(f.mine().active->damage_counters == 3);
    CHECK(f.theirs().active->damage_counters == 9);
    f.check_cards();
}

TEST_CASE("each target: every Benched Pokemon at once, with no choice", "[damage_effects]") {
    Fixture f;
    pokebot::apply(f.game, attack(4));
    CHECK(f.game.decision().kind != DecisionKind::ChoosePokemon);
    CHECK(f.theirs().bench[0].damage_counters == 2);
    CHECK(f.theirs().bench[1].damage_counters == 2);
    CHECK(f.theirs().active->damage_counters == 0);
    f.check_cards();
}

TEST_CASE("an attack can ignore Weakness and Resistance", "[damage_effects]") {
    Fixture f;
    pokebot::apply(f.game, attack(5));
    CHECK(f.theirs().active->damage_counters == 4);
    f.check_cards();
}

TEST_CASE("conditions on the opponent's Active Pokemon", "[damage_effects]") {
    {
        Fixture f;
        test::set_active(f.game, f.them, "TST-3");
        pokebot::apply(f.game, attack(6));
        CHECK(f.theirs().active->damage_counters == 7);
    }
    {
        Fixture f;
        pokebot::apply(f.game, attack(6));
        CHECK(f.theirs().active->damage_counters == 1);
    }
    {
        Fixture f;
        test::set_active(f.game, f.them, "TST-3");
        pokebot::apply(f.game, attack(7));
        CHECK(f.theirs().active->damage_counters == 1);
    }
    {
        Fixture f;
        test::set_active(f.game, f.them, "TST-3");
        f.theirs().active->damage_counters = 2;
        pokebot::apply(f.game, attack(7));
        CHECK(f.theirs().active->damage_counters == 6);
        f.check_cards();
    }
}

TEST_CASE("counting your Pokemon in play and the counters on the opponent's Active", "[damage_effects]") {
    {
        Fixture f;
        test::set_active(f.game, f.them, "TST-3");
        pokebot::apply(f.game, attack(8));
        CHECK(f.theirs().active->damage_counters == 2);
    }
    {
        Fixture f;
        test::set_active(f.game, f.them, "TST-3");
        f.theirs().active->damage_counters = 3;
        pokebot::apply(f.game, attack(9));
        CHECK(f.theirs().active->damage_counters == 6);
        f.check_cards();
    }
}

TEST_CASE("discarding an Energy from the opponent's Active needs no choice of Pokemon", "[damage_effects]") {
    Fixture f;
    test::attach_from_deck(f.game, f.them, kActiveSlot, "TST-4");
    test::attach_from_deck(f.game, f.them, pokebot::bench_slot(0), "TST-4");
    const auto discard = f.theirs().discard.size();
    pokebot::apply(f.game, attack(10));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard, "TST-4"));
    CHECK(f.theirs().active->energy.empty());
    CHECK(f.theirs().bench[0].energy.size() == 1);
    CHECK(f.theirs().discard.size() == discard + 1);
    f.check_cards();
}

TEST_CASE("healing this Pokemon by the damage its attack did", "[damage_effects]") {
    Fixture f;
    f.mine().active->damage_counters = 8;
    pokebot::apply(f.game, attack(11)); // 30, doubled for Weakness, less 30 for Resistance
    CHECK(f.theirs().active->damage_counters == 3);
    CHECK(f.mine().active->damage_counters == 5);
    f.check_cards();
}

TEST_CASE("moving an Energy from the opponent's Active to 1 of their Benched Pokemon", "[damage_effects]") {
    Fixture f;
    test::attach_from_deck(f.game, f.them, kActiveSlot, "TST-4");
    pokebot::apply(f.game, attack(12));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard, "TST-4"));
    REQUIRE(f.game.decision().kind == DecisionKind::ChoosePokemon);
    CHECK(f.game.decision().player == f.me);
    const auto choices = pokebot::legal_actions(f.game);
    REQUIRE(choices.size() == 2);
    pokebot::apply(f.game, choices[1]);
    CHECK(f.theirs().active->energy.empty());
    CHECK(f.theirs().bench[1].energy.size() == 1);
    f.check_cards();
}

TEST_CASE("the opponent chooses the cards they discard from their hand", "[damage_effects]") {
    Fixture f;
    const auto hand = f.theirs().hand.size();
    const auto discard = f.theirs().discard.size();
    REQUIRE(hand >= 2);
    pokebot::apply(f.game, attack(13));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    CHECK(f.game.decision().player == f.them);
    for (const auto& action : pokebot::legal_actions(f.game)) {
        CHECK(f.theirs().hand.contains(action.card));
    }
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard));
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard));
    CHECK(f.theirs().discard.size() == discard + 2);
    CHECK(f.theirs().hand.size() == hand - 1); // 2 discarded, and 1 drawn as their turn starts
    f.check_cards();
}

TEST_CASE("looking at the bottom cards of the deck", "[damage_effects]") {
    Fixture f;
    const auto& deck = f.mine().deck;
    const auto bottom = deck[0];
    const auto second = deck[1];
    pokebot::apply(f.game, attack(14));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    for (const auto& action : pokebot::legal_actions(f.game)) {
        CHECK((action.card == bottom || action.card == second));
    }
    const auto taken = test::find_action(f.game, ActionKind::ChooseCard).card;
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard));
    CHECK(f.mine().hand.contains(taken));
    f.check_cards();
}

TEST_CASE("an Energy from the opponent's Active goes to their hand", "[damage_effects]") {
    Fixture f;
    test::attach_from_deck(f.game, f.them, kActiveSlot, "TST-4");
    const auto energy = f.theirs().active->energy[0];
    pokebot::apply(f.game, attack(15));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard, "TST-4"));
    CHECK(f.theirs().active->energy.empty());
    CHECK(f.theirs().hand.contains(energy));
    f.check_cards();
}

TEST_CASE("damage to each Benched Pokemon, both yours and your opponent's", "[damage_effects]") {
    Fixture f;
    pokebot::apply(f.game, attack(16));
    CHECK(f.theirs().bench[0].damage_counters == 2);
    CHECK(f.theirs().bench[1].damage_counters == 2);
    CHECK(f.mine().bench[0].damage_counters == 2);
    CHECK(f.mine().active->damage_counters == 0);
    f.check_cards();
}

TEST_CASE("this Pokemon recovers from all Special Conditions", "[damage_effects]") {
    Fixture f;
    f.mine().active->special.burned = true;
    f.mine().active->special.poison = 1;
    pokebot::apply(f.game, attack(17));
    CHECK_FALSE(f.mine().active->special.any());
    CHECK(f.mine().active->damage_counters == 0); // nothing left for Pokemon Checkup
    f.check_cards();
}

TEST_CASE("looking at the top card, and discarding it or leaving it there", "[damage_effects]") {
    {
        Fixture f;
        const auto top = f.mine().deck.back();
        pokebot::apply(f.game, attack(18));
        REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
        const auto choices = pokebot::legal_actions(f.game);
        CHECK(test::offers(choices, ActionKind::ChooseDone));
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard));
        CHECK(f.mine().discard.contains(top));
        f.check_cards();
    }
    {
        Fixture f;
        const auto top = f.mine().deck.back();
        const auto deck = f.mine().deck.size();
        pokebot::apply(f.game, attack(18));
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseDone));
        CHECK(f.mine().deck.back() == top);
        CHECK(f.mine().deck.size() == deck);
        f.check_cards();
    }
}

TEST_CASE("a search for up to as many cards as a count", "[damage_effects]") {
    Fixture f;
    pokebot::apply(f.game, attack(19));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    CHECK(f.game.decision().amount == 2); // the opponent has 2 Benched Pokemon
    CHECK(test::offers(pokebot::legal_actions(f.game), ActionKind::ChooseDone));
    f.check_cards();
}
