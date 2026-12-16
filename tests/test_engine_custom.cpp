#include <catch2/catch_test_macros.hpp>

#include "engine/engine.hpp"
#include "engine/internal.hpp"
#include "engine/invariants/invariants.hpp"
#include "engine/knowledge/knowledge.hpp"
#include "engine/rules/rules.hpp"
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
using pokebot::TrainerKind;
namespace rules = pokebot::rules;

namespace {

    CardDef trainer(const char* id, const char* name, TrainerKind kind, const char* fields) {
        const json j = json::parse(fields);
        CardDef c;
        c.id = id;
        c.name = name;
        c.kind = pokebot::CardKind::Trainer;
        c.trainer_kind = kind;
        c.text = "test card";
        c.requirements = j.value("requires", json::array());
        c.effects = j.value("effects", json::array());
        c.passive = j.value("passive", json::array());
        return c;
    }

    // TST-1 Basicmon -> TST-2 Midmon (Stage 1) -> TST-3 Topmon (Stage 2). TST-4 Plainmon. TST-5 Teramon ex (Tera).
    // TST-6 Energy. TST-7 Candy (Rare Candy). TST-8 Tome (Transformation Tome). TST-9 Zero (Area Zero Underdepths).
    // TST-10 Other Stadium.
    CardDB sample_db() {
        CardDB db;
        db.add(test::basic_pokemon("TST-1", "Basicmon", 70));
        db.add(test::evolution("TST-2", "Midmon", pokebot::Stage::Stage1, "Basicmon", 100));
        db.add(test::evolution("TST-3", "Topmon", pokebot::Stage::Stage2, "Midmon", 150));
        db.add(test::basic_pokemon("TST-4", "Plainmon", 90));
        CardDef tera = test::basic_pokemon("TST-5", "Teramon ex", 200);
        tera.rules.ex = true;
        tera.rules.tera = true;
        db.add(tera);
        db.add(test::basic_energy("TST-6", "Darkness Energy", EnergyType::Darkness));
        db.add(trainer("TST-7", "Candy", TrainerKind::Item, R"({"requires": [{"custom": "rare_candy"}], "effects": [{"op": "custom", "name": "rare_candy"}]})"));
        db.add(trainer("TST-8", "Tome", TrainerKind::Item,
                       R"({"requires": [{"hand_has": {"name": "Tome"}}, {"custom": "transformation_tome"}],
                           "effects": [{"op": "custom", "name": "transformation_tome"}]})"));
        db.add(trainer("TST-9", "Zero", TrainerKind::Stadium, R"({"passive": [{"modify": "bench_size", "set": 8, "if_tera_in_play": true, "applies_to": "all"}]})"));
        db.add(trainer("TST-10", "Other", TrainerKind::Stadium, "{}"));
        return db;
    }

    const pokebot::Decklist kDeck = test::deck({{4, 1}, {4, 2}, {4, 3}, {4, 4}, {4, 5}, {24, 6}, {4, 7}, {4, 8}, {4, 9}, {4, 10}});

    // Turn 4 (past everyone's first turn): `me` has Basicmon Active (played earlier) and an empty Bench.
    struct Fixture {
        CardDB db = sample_db();
        CardTable table{db, kDeck, kDeck};
        GameState game = pokebot::new_game(table, 28);
        int me = 0;
        int them = 0;

        Fixture() {
            test::play_setup(game);
            test::end_turns(game, 3);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            test::set_active(game, me, "TST-1");
            test::clear_bench(game, me);
            auto& p = game.player(me);
            for (const auto card : p.hand) { // the hand may already hold a Stage 2 or a Tome
                p.deck.push_back(card);
            }
            p.hand.clear();
        }
        Fixture(const Fixture&) = delete;
        Fixture& operator=(const Fixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }

        bool can_play(const char* id) {
            for (const auto& action : pokebot::legal_actions(game)) {
                if (action.kind == ActionKind::PlayTrainer && game.def(action.card).id == id) {
                    return true;
                }
            }
            return false;
        }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

} // namespace

TEST_CASE("Rare Candy evolves a Basic straight to Stage 2", "[custom]") {
    Fixture f;
    test::put_in_hand(f.game, f.me, "TST-7");
    CHECK_FALSE(f.can_play("TST-7")); // no Stage 2 in hand
    const auto topmon = test::put_in_hand(f.game, f.me, "TST-3");
    REQUIRE(f.can_play("TST-7"));

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-7"));
    REQUIRE(f.game.decision().kind == DecisionKind::CustomChoice);
    const auto choices = pokebot::legal_actions(f.game);
    REQUIRE(choices.size() == 1);
    CHECK(choices[0].card == topmon);
    CHECK(choices[0].target == kActiveSlot);
    pokebot::apply(f.game, choices[0]);

    CHECK(f.mine().active->stack.size() == 2);
    CHECK(f.mine().active->top() == topmon);
    CHECK(f.game.decision().kind == DecisionKind::MainPhase);
    f.check_cards();
}

TEST_CASE("Rare Candy can't be used on the first turns or on a Pokemon played this turn", "[custom]") {
    {
        Fixture f;
        test::put_in_hand(f.game, f.me, "TST-7");
        test::put_in_hand(f.game, f.me, "TST-3");
        f.mine().active->turn_played = f.game.turn; // put into play this turn
        CHECK_FALSE(f.can_play("TST-7"));
    }
    {
        Fixture f;
        test::put_in_hand(f.game, f.me, "TST-7");
        test::put_in_hand(f.game, f.me, "TST-3");
        f.game.turn = 2;
        f.mine().active->turn_played = 0;
        CHECK_FALSE(f.can_play("TST-7"));
    }
}

TEST_CASE("Transformation Tome: two at once, swapping a Basic in play with one from the discard pile", "[custom]") {
    Fixture f;
    test::attach_from_deck(f.game, f.me, kActiveSlot, "TST-6");
    f.mine().active->damage_counters = 3;
    const auto old_basic = f.mine().active->id();
    const auto plainmon = test::take_from_deck(f.game, f.me, "TST-4");
    f.mine().discard.push_back(plainmon);

    test::put_in_hand(f.game, f.me, "TST-8");
    CHECK_FALSE(f.can_play("TST-8")); // needs a second Tome
    test::put_in_hand(f.game, f.me, "TST-8");
    REQUIRE(f.can_play("TST-8"));

    const auto discard = f.mine().discard.size();
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-8"));
    REQUIRE(f.game.decision().kind == DecisionKind::CustomChoice);
    pokebot::apply(f.game, Action{ActionKind::ChooseCard, plainmon, kActiveSlot, 0});

    CHECK(f.mine().active->id() == plainmon);
    CHECK(f.mine().active->energy.size() == 1);   // the attached cards stay
    CHECK(f.mine().active->damage_counters == 3); // and so does the damage
    CHECK(f.mine().discard.contains(old_basic));
    CHECK(f.mine().discard.size() == discard + 2); // both Tomes in, Basicmon in, Plainmon out
    f.check_cards();
}

TEST_CASE("Transformation Tome Knocks Out the new Basic if its damage is more than its HP", "[custom]") {
    Fixture f;
    test::set_active(f.game, f.me, "TST-4"); // Plainmon, 90 HP
    f.mine().active->damage_counters = 8;
    test::add_to_bench(f.game, f.me, "TST-4");
    const auto basicmon = test::take_from_deck(f.game, f.me, "TST-1"); // 70 HP
    f.mine().discard.push_back(basicmon);
    test::put_in_hand(f.game, f.me, "TST-8");
    test::put_in_hand(f.game, f.me, "TST-8");

    const auto prizes = f.game.player(f.them).prizes.size();
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-8"));
    pokebot::apply(f.game, Action{ActionKind::ChooseCard, basicmon, kActiveSlot, 0});

    CHECK_FALSE(f.mine().active.has_value());
    CHECK(f.mine().discard.contains(basicmon));
    CHECK(f.game.player(f.them).prizes.size() == prizes - 1);
    CHECK(f.game.decision().kind == DecisionKind::PromoteActive);
    f.check_cards();
}

TEST_CASE("Area Zero Underdepths: 8 Bench spaces with a Tera Pokemon in play", "[custom]") {
    Fixture f;
    f.mine().stadium = test::take_from_deck(f.game, f.me, "TST-9");
    CHECK(rules::bench_size(f.game, f.me) == 5);
    test::add_to_bench(f.game, f.me, "TST-5");
    CHECK(rules::bench_size(f.game, f.me) == 8);
    CHECK(rules::bench_size(f.game, f.them) == 5); // no Tera Pokemon of theirs
    f.check_cards();
}

TEST_CASE("when Area Zero leaves play, a player over the limit discards down to 5", "[custom]") {
    Fixture f;
    f.mine().stadium = test::take_from_deck(f.game, f.me, "TST-9");
    for (const char* id : {"TST-5", "TST-1", "TST-4", "TST-4", "TST-5", "TST-1"}) {
        test::add_to_bench(f.game, f.me, id);
    }
    REQUIRE(f.mine().bench.size() == 6);
    CHECK(pokebot::check_invariants(f.game).empty());

    test::put_in_hand(f.game, f.me, "TST-10");
    f.game.flags.stadium_played = false;
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-10"));
    REQUIRE(f.game.decision().kind == DecisionKind::DiscardBenched);
    CHECK(f.game.decision().amount == 1);
    CHECK(pokebot::check_invariants(f.game).empty()); // over the limit, but the discard is pending
    pokebot::apply(f.game, Action{ActionKind::DiscardBenched, pokebot::kNoCard, pokebot::bench_slot(5), 0});
    CHECK(f.mine().bench.size() == 5);
    CHECK(f.game.decision().kind == DecisionKind::MainPhase);
    f.check_cards();
}

TEST_CASE("custom effects are checked when the cards load", "[custom]") {
    CHECK_THROWS_AS(pokebot::compile_trainer(json::parse(R"([{"op": "custom", "name": "time_travel"}])")), pokebot::CardDataError);
    CHECK_THROWS_AS(pokebot::compile_conditions(json::parse(R"([{"custom": "time_travel"}])")), pokebot::CardDataError);
    CHECK_THROWS_AS(pokebot::compile_passive(json::parse(R"([{"modify": "bench_size", "add": 3}])")), pokebot::CardDataError);
}

namespace {

    CardDB effects_db() {
        CardDB db = sample_db();
        db.add(trainer("TST-11", "Evo", TrainerKind::Item, R"({"effects": [{"op": "evolve_from_deck", "each": true}]})"));
        db.add(trainer("TST-12", "Faint", TrainerKind::Item, R"({"effects": [{"op": "knock_out", "on": "active"}]})"));
        db.add(trainer("TST-13", "Swoon", TrainerKind::Item, R"({"effects": [{"op": "knock_out", "on": "active", "player": "you"}]})"));
        db.add(trainer("TST-14", "Peek", TrainerKind::Item, R"({"effects": [{"op": "reveal_hand"}]})"));
        db.add(trainer("TST-15", "Swat", TrainerKind::Item, R"({"effects": [{"op": "from_opponent_hand", "to": "deck_bottom", "filter": {"kind": "energy"}}]})"));
        db.add(trainer("TST-16", "Lure", TrainerKind::Item, R"({"effects": [{"op": "from_opponent_hand", "to": "bench", "any": true, "filter": {"kind": "pokemon", "stage": "basic"}}]})"));
        CardDef costmon = test::basic_pokemon("TST-17", "Costmon", 120);
        pokebot::Ability prep;
        prep.name = "Prep";
        prep.passive = json::parse(R"([{"modify": "attack_cost", "per": -1, "for_each": {"of": "benched", "player": "opponent"}}])");
        costmon.abilities.push_back(prep);
        pokebot::Attack big;
        big.name = "Big";
        big.cost = {EnergyType::Darkness, EnergyType::Colorless, EnergyType::Colorless, EnergyType::Colorless};
        big.damage = 100;
        costmon.attacks.push_back(big);
        pokebot::Attack riposte;
        riposte.name = "Riposte";
        riposte.cost = {EnergyType::Darkness, EnergyType::Darkness, EnergyType::Colorless};
        riposte.damage = 130;
        riposte.cost_change = json::parse(R"([{"modify": "attack_cost", "cost": ["darkness"], "if": [{"self_damaged": true}]}])");
        costmon.attacks.push_back(riposte);
        db.add(costmon);
        db.add(trainer("TST-18", "Band", TrainerKind::Tool, R"({"passive": [{"modify": "attack_cost", "add": -1}]})"));
        db.add(trainer("TST-19", "Mine", TrainerKind::Stadium, R"({"passive": [{"modify": "attack_cost", "add": 1, "applies_to": "all"}]})"));
        db.add(trainer("TST-20", "Need", TrainerKind::Item, R"({"requires": [{"supporter_played": {"name": "Helper"}}], "effects": [{"op": "draw", "count": 1}]})"));
        db.add(trainer("TST-23", "Jab", TrainerKind::Item, R"({"effects": [{"op": "counters_to", "until_hp": 30, "on": "active"}]})"));
        db.add(trainer("TST-24", "Doom", TrainerKind::Item, R"({"effects": [{"op": "knock_out", "each": true, "target": {"hp_left_at_most": 30}}]})"));
        db.add(trainer("TST-25", "Rest", TrainerKind::Item, R"({"effects": [{"op": "draw", "count": 1}, {"op": "end_turn"}]})"));
        db.add(trainer("TST-26", "Shake", TrainerKind::Item, R"({"effects": [{"op": "discard_random", "count": 2, "to": "deck"}]})"));
        db.add(trainer("TST-21", "Helper", TrainerKind::Supporter, R"({"effects": [{"op": "draw", "count": 1}]})"));
        CardDef slider = test::basic_pokemon("TST-22", "Slider", 80, 2);
        pokebot::Ability agile;
        agile.name = "Agile";
        agile.passive = json::parse(R"([{"modify": "retreat_cost", "set": 0, "if": [{"self_no_energy": true}]}])");
        slider.abilities.push_back(agile);
        db.add(slider);
        return db;
    }

    const pokebot::Decklist kEffectDeck = test::deck({{4, 1}, {3, 2}, {4, 3}, {4, 4}, {4, 6}, {3, 11}, {3, 12}, {3, 13}, {3, 14}, {3, 15}, {3, 16}, {3, 17}, {3, 18}, {3, 19}, {2, 20}, {2, 21}, {2, 22}, {2, 23}, {2, 24}, {2, 25}, {2, 26}});

    struct EffectFixture {
        CardDB db = effects_db();
        CardTable table{db, kEffectDeck, kEffectDeck};
        GameState game = pokebot::new_game(table, 28);
        int me = 0;

        EffectFixture() {
            test::play_setup(game);
            test::end_turns(game, 3);
            me = game.current_player;
            test::set_active(game, me, "TST-1");
            test::clear_bench(game, me);
            auto& p = game.player(me);
            for (const auto card : p.hand) {
                p.deck.push_back(card);
            }
            p.hand.clear();
        }
        EffectFixture(const EffectFixture&) = delete;
        EffectFixture& operator=(const EffectFixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

} // namespace

TEST_CASE("evolve_from_deck puts a card that evolves from each Pokemon onto it, but not onto one played this turn", "[custom]") {
    EffectFixture f;
    f.mine().active->turn_played = 0;
    test::add_to_bench(f.game, f.me, "TST-1");
    f.mine().bench[0].turn_played = f.game.turn; // played this turn: it can't evolve yet
    test::put_in_hand(f.game, f.me, "TST-11");
    const auto deck = f.mine().deck.size();

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-11"));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    for (const auto& action : pokebot::legal_actions(f.game)) {
        if (action.kind == ActionKind::ChooseCard) {
            CHECK(f.game.def(action.card).id == "TST-2"); // only Midmon evolves from Basicmon
        }
    }
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard, "TST-2"));

    CHECK(f.mine().active->stack.size() == 2);
    CHECK(f.game.def(f.mine().active->top()).id == "TST-2");
    CHECK(f.mine().active->turn_played == f.game.turn); // it evolved this turn
    CHECK(f.mine().bench[0].stack.size() == 1);
    CHECK(f.mine().deck.size() == deck - 1);
    CHECK(f.game.decision().kind == DecisionKind::MainPhase);
    f.check_cards();
}

TEST_CASE("evolve_from_deck may find nothing", "[custom]") {
    EffectFixture f;
    f.mine().active->turn_played = 0;
    f.mine().active->damage_counters = 2;
    test::put_in_hand(f.game, f.me, "TST-11");
    const auto deck = f.mine().deck.size();

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-11"));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseDone));

    CHECK(f.mine().active->stack.size() == 1);
    CHECK(f.mine().active->damage_counters == 2);
    CHECK(f.mine().deck.size() == deck);
    CHECK(f.game.decision().kind == DecisionKind::MainPhase);
    f.check_cards();
}

TEST_CASE("knock_out Knocks Out the opponent's Active Pokemon whatever its HP, and a Prize card is taken", "[custom]") {
    EffectFixture f;
    const int them = pokebot::opponent_of(f.me);
    test::set_active(f.game, them, "TST-1");
    test::clear_bench(f.game, them);
    test::add_to_bench(f.game, them, "TST-1");
    test::put_in_hand(f.game, f.me, "TST-12");
    const auto prizes = f.mine().prizes.size();
    const auto discard = f.game.player(them).discard.size();

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-12"));

    CHECK(f.mine().prizes.size() == prizes - 1);
    CHECK(f.game.player(them).discard.size() == discard + 1);
    REQUIRE(f.game.decision().kind == DecisionKind::PromoteActive);
    CHECK(f.game.decision().player == them);
    CHECK_FALSE(f.game.player(them).active.has_value());
    f.check_cards();
}

TEST_CASE("knock_out on your own Pokemon gives your opponent a Prize card", "[custom]") {
    EffectFixture f;
    const int them = pokebot::opponent_of(f.me);
    test::add_to_bench(f.game, f.me, "TST-1");
    test::put_in_hand(f.game, f.me, "TST-13");
    const auto prizes = f.game.player(them).prizes.size();

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-13"));

    CHECK(f.game.player(them).prizes.size() == prizes - 1);
    REQUIRE(f.game.decision().kind == DecisionKind::PromoteActive);
    CHECK(f.game.decision().player == f.me);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::Promote));
    CHECK(f.game.decision().kind == DecisionKind::MainPhase);
    CHECK_FALSE(f.mine().active->knocked_out);
    f.check_cards();
}

TEST_CASE("reveal_hand shows you every card in your opponent's hand", "[custom]") {
    EffectFixture f;
    const int them = pokebot::opponent_of(f.me);
    test::put_in_hand(f.game, them, "TST-6");
    test::put_in_hand(f.game, f.me, "TST-14");
    bool hidden = false;
    for (const auto card : f.game.player(them).hand) {
        hidden = hidden || !pokebot::knows_where(f.game, f.me, card);
    }
    REQUIRE(hidden);

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-14"));

    for (const auto card : f.game.player(them).hand) {
        CHECK(pokebot::knows_where(f.game, f.me, card));
    }
    CHECK(f.game.decision().kind == DecisionKind::MainPhase);
    f.check_cards();
}

TEST_CASE("from_opponent_hand puts the card you choose on the bottom of their deck", "[custom]") {
    EffectFixture f;
    const int them = pokebot::opponent_of(f.me);
    test::put_in_hand(f.game, them, "TST-6");
    test::put_in_hand(f.game, f.me, "TST-15");
    const auto hand = f.game.player(them).hand.size();

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-15"));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    CHECK(f.game.decision().player == f.me);
    for (const auto& action : pokebot::legal_actions(f.game)) {
        if (action.kind == ActionKind::ChooseCard) {
            CHECK(f.game.def(action.card).kind == pokebot::CardKind::Energy);
        }
    }
    const Action pick = test::find_action(f.game, ActionKind::ChooseCard, "TST-6");
    const auto energy = pick.card;
    pokebot::apply(f.game, pick);

    CHECK(f.game.player(them).hand.size() == hand - 1);
    CHECK(f.game.player(them).deck[0] == energy);
    CHECK(pokebot::knows_where(f.game, f.me, energy));
    CHECK(f.game.decision().kind == DecisionKind::MainPhase);
    f.check_cards();
}

TEST_CASE("from_opponent_hand puts Basic Pokemon from their hand onto their Bench", "[custom]") {
    EffectFixture f;
    const int them = pokebot::opponent_of(f.me);
    test::clear_bench(f.game, them);
    test::put_in_hand(f.game, them, "TST-1");
    test::put_in_hand(f.game, f.me, "TST-16");

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-16"));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    const Action pick = test::find_action(f.game, ActionKind::ChooseCard, "TST-1");
    const auto basic = pick.card;
    pokebot::apply(f.game, pick);
    while (f.game.decision().kind == DecisionKind::ChooseCards) {
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseDone));
    }

    REQUIRE(f.game.player(them).bench.size() >= 1);
    bool benched = false;
    for (const auto& pokemon : f.game.player(them).bench) {
        benched = benched || pokemon.id() == basic;
    }
    CHECK(benched);
    CHECK(f.mine().bench.empty());
    CHECK(f.game.decision().kind == DecisionKind::MainPhase);
    f.check_cards();
}

TEST_CASE("attack_cost changes the cost the rules give: by a count, by an attack's own cost_change, by a Tool and by a Stadium", "[custom]") {
    EffectFixture f;
    const int them = pokebot::opponent_of(f.me);
    test::set_active(f.game, f.me, "TST-17");
    test::clear_bench(f.game, them);
    const auto cost = [&](std::size_t attack) {
        const auto list = rules::attack_cost(f.game, *f.mine().active, attack);
        return std::vector<EnergyType>(list.begin(), list.end());
    };
    const EnergyType d = EnergyType::Darkness;
    const EnergyType c = EnergyType::Colorless;

    CHECK(cost(0) == std::vector<EnergyType>{d, c, c, c});
    test::add_to_bench(f.game, them, "TST-1");
    test::add_to_bench(f.game, them, "TST-4");
    CHECK(cost(0) == std::vector<EnergyType>{d, c});
    test::add_to_bench(f.game, them, "TST-2");
    test::add_to_bench(f.game, them, "TST-3");
    CHECK(cost(0) == std::vector<EnergyType>{d});

    CHECK(cost(1) == std::vector<EnergyType>{d, d});
    f.mine().active->damage_counters = 1;
    CHECK(cost(1) == std::vector<EnergyType>{d});

    test::clear_bench(f.game, them);
    f.mine().active->damage_counters = 0;
    f.mine().active->tool = test::take_from_deck(f.game, f.me, "TST-18");
    CHECK(cost(0) == std::vector<EnergyType>{d, c, c});
    f.mine().stadium = test::take_from_deck(f.game, f.me, "TST-19");
    CHECK(cost(0) == std::vector<EnergyType>{d, c, c, c});
    f.check_cards();
}

TEST_CASE("supporter_played holds only after that Supporter was played from the hand this turn", "[custom]") {
    EffectFixture f;
    test::put_in_hand(f.game, f.me, "TST-20");
    test::put_in_hand(f.game, f.me, "TST-21");
    const auto playable = [&](const char* id) {
        for (const auto& action : pokebot::legal_actions(f.game)) {
            if (action.kind == ActionKind::PlayTrainer && f.game.def(action.card).id == id) {
                return true;
            }
        }
        return false;
    };
    CHECK_FALSE(playable("TST-20"));
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-21"));
    REQUIRE(f.game.decision().kind == DecisionKind::MainPhase);
    CHECK(playable("TST-20"));
    test::end_turns(f.game, 2);
    CHECK(f.game.flags.supporter == pokebot::kNoCard);
    f.check_cards();
}

TEST_CASE("a passive's if conditions are tested on the Pokemon it applies to", "[custom]") {
    EffectFixture f;
    test::set_active(f.game, f.me, "TST-22");
    CHECK(rules::retreat_cost(f.game, *f.mine().active) == 0);
    test::attach_from_deck(f.game, f.me, kActiveSlot, "TST-6");
    CHECK(rules::retreat_cost(f.game, *f.mine().active) == 2);
    f.check_cards();
}

TEST_CASE("a Benched count matches its filter", "[custom]") {
    EffectFixture f;
    test::clear_bench(f.game, f.me);
    test::add_to_bench(f.game, f.me, "TST-1");
    test::add_to_bench(f.game, f.me, "TST-4");
    test::add_to_bench(f.game, f.me, "TST-4");
    pokebot::Count count;
    count.kind = pokebot::CountKind::Benched;
    CHECK(pokebot::detail::count_for(f.game, f.me, pokebot::kNoCard, count) == 3);
    count.filter.name = "Basicmon";
    CHECK(pokebot::detail::count_for(f.game, f.me, pokebot::kNoCard, count) == 1);
    count.filter = pokebot::CardFilter{};
    count.filter.name_has = "lain";
    CHECK(pokebot::detail::count_for(f.game, f.me, pokebot::kNoCard, count) == 2);
    f.check_cards();
}

TEST_CASE("counters go on until an HP left, and state filters match HP left and damage counters", "[custom]") {
    EffectFixture f;
    const int them = pokebot::opponent_of(f.me);
    test::set_active(f.game, them, "TST-1");
    test::clear_bench(f.game, them);
    test::add_to_bench(f.game, them, "TST-1");
    f.game.player(them).active->damage_counters = 2;
    test::put_in_hand(f.game, f.me, "TST-23");
    test::put_in_hand(f.game, f.me, "TST-24");
    const auto prizes = f.mine().prizes.size();

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-23"));
    CHECK(f.game.player(them).active->damage_counters == 4);
    pokebot::CardFilter exact;
    exact.damage_counters = 4;
    CHECK(pokebot::detail::matches_pokemon(f.game, exact, *f.game.player(them).active));
    CHECK_FALSE(pokebot::detail::matches_pokemon(f.game, exact, f.game.player(them).bench[0]));
    pokebot::CardFilter low;
    low.hp_left_at_most = 30;
    CHECK(pokebot::detail::matches_pokemon(f.game, low, *f.game.player(them).active));
    CHECK_FALSE(pokebot::detail::matches_pokemon(f.game, low, f.game.player(them).bench[0]));

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-24"));
    CHECK(f.mine().prizes.size() == prizes - 1);
    CHECK(f.game.player(them).bench.size() == 1);
    f.check_cards();
}

TEST_CASE("an Item that ends the turn ends it once it's finished", "[custom]") {
    EffectFixture f;
    test::put_in_hand(f.game, f.me, "TST-25");
    const auto discard = f.mine().discard.size();

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-25"));

    CHECK(f.mine().discard.size() == discard + 1);
    CHECK(f.game.current_player == pokebot::opponent_of(f.me));
    CHECK(f.game.decision().kind == DecisionKind::MainPhase);
    CHECK_FALSE(f.game.flags.turn_ends);
    f.check_cards();
}

TEST_CASE("evolved from a Pokemon of that name this turn", "[custom]") {
    EffectFixture f;
    const auto conditions = pokebot::compile_conditions(json::parse(R"([{"self_evolved_from": "Basicmon"}])"));
    auto& active = *f.mine().active;
    CHECK_FALSE(pokebot::detail::holds_for(f.game, f.me, active.id(), conditions)); // not evolved
    const auto evolution = test::take_from_deck(f.game, f.me, "TST-4");
    active.stack.push_back(evolution);
    active.turn_played = f.game.turn;
    CHECK(pokebot::detail::holds_for(f.game, f.me, active.id(), conditions));
    active.turn_played = static_cast<std::uint16_t>(f.game.turn - 1);
    CHECK_FALSE(pokebot::detail::holds_for(f.game, f.me, active.id(), conditions)); // on an earlier turn
    active.stack.pop_back();
    f.mine().deck.push_back(evolution);
    f.check_cards();
}

TEST_CASE("random cards from the opponent's hand are shuffled into their deck", "[custom]") {
    EffectFixture f;
    const int them = pokebot::opponent_of(f.me);
    test::put_in_hand(f.game, f.me, "TST-26");
    const auto hand = f.game.player(them).hand.size();
    const auto deck = f.game.player(them).deck.size();
    const auto discard = f.game.player(them).discard.size();
    REQUIRE(hand >= 2);

    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-26"));

    CHECK(f.game.player(them).hand.size() == hand - 2);
    CHECK(f.game.player(them).deck.size() == deck + 2);
    CHECK(f.game.player(them).discard.size() == discard);
    f.check_cards();
}

TEST_CASE("conditions on counts, Energy, Special Conditions, healing and last turn's attack", "[custom]") {
    EffectFixture f;
    const int them = pokebot::opponent_of(f.me);
    auto& active = *f.mine().active;
    const auto holds = [&](const char* requirement) {
        return pokebot::detail::holds_for(f.game, f.me, active.id(), pokebot::compile_conditions(json::parse(requirement)));
    };
    CHECK_FALSE(holds(R"([{"count_at_least": {"of": "discard", "filter": {"kind": "trainer"}, "at_least": 1}}])"));
    f.mine().discard.push_back(test::take_from_deck(f.game, f.me, "TST-14"));
    CHECK(holds(R"([{"count_at_least": {"of": "discard", "filter": {"kind": "trainer"}, "at_least": 1}}])"));

    f.game.player(them).active->energy.clear();
    active.energy.clear();
    CHECK(holds(R"([{"energy_vs_opponent_active": "same"}])"));
    CHECK_FALSE(holds(R"([{"energy_vs_opponent_active": "more"}])"));
    active.energy.push_back(test::take_from_deck(f.game, f.me, "TST-6"));
    CHECK(holds(R"([{"energy_vs_opponent_active": "more"}])"));

    CHECK_FALSE(holds(R"([{"opponent_active_affected": true}])"));
    f.game.player(them).active->special.asleep = true;
    CHECK(holds(R"([{"opponent_active_affected": true}])"));

    CHECK_FALSE(holds(R"([{"self_healed": true}])"));
    active.healed_turn = f.game.turn;
    CHECK(holds(R"([{"self_healed": true}])"));

    const auto costmon = test::take_from_deck(f.game, f.me, "TST-17");
    auto& last = f.game.history.turns[2];
    last.player = static_cast<std::uint8_t>(f.me);
    last.attacker = active.id();
    last.attack = pokebot::AttackRef{costmon, 0};
    CHECK(holds(R"([{"self_used_last_turn": "Big"}])"));
    CHECK_FALSE(holds(R"([{"self_used_last_turn": "Riposte"}])"));
    CHECK_FALSE(holds(R"([{"other_used_last_turn": {"name": "Basicmon"}}])")); // it was this Pokemon
    f.mine().deck.push_back(costmon);

    pokebot::CardFilter damaged;
    damaged.damaged = true;
    CHECK_FALSE(pokebot::detail::matches_pokemon(f.game, damaged, active));
    active.damage_counters = 1;
    CHECK(pokebot::detail::matches_pokemon(f.game, damaged, active));
}
