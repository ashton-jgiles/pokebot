#include <algorithm>

#include <catch2/catch_test_macros.hpp>

#include "engine/engine.hpp"
#include "engine/internal.hpp"
#include "engine/invariants/invariants.hpp"
#include "engine/rules/rules.hpp"
#include "support/test_cards.hpp"
#include "support/test_game.hpp"

using nlohmann::json;
using pokebot::Action;
using pokebot::ActionKind;
using pokebot::CardDB;
using pokebot::CardDef;
using pokebot::CardIndex;
using pokebot::CardTable;
using pokebot::DecisionKind;
using pokebot::EnergyType;
using pokebot::GameState;
using pokebot::kActiveSlot;
using pokebot::kNoCard;
using pokebot::Trigger;

namespace {

    CardDef powered(const char* id, const char* name, const char* passive, Trigger trigger = Trigger::None, const char* effects = "[]") {
        CardDef c = test::basic_pokemon(id, name, 300);
        pokebot::Ability ability;
        ability.name = "Power";
        ability.text = "test ability";
        ability.passive = json::parse(passive);
        ability.trigger = trigger;
        ability.effects = json::parse(effects);
        ability.once_per_turn = false;
        c.abilities = {ability};
        c.attacks = {test::attack("Hit", {EnergyType::Colorless}, 10)};
        return c;
    }

    CardDef trainer(const char* id, const char* name, pokebot::TrainerKind kind, const char* passive) {
        CardDef c;
        c.id = id;
        c.name = name;
        c.kind = pokebot::CardKind::Trainer;
        c.trainer_kind = kind;
        c.passive = json::parse(passive);
        return c;
    }

    // TST-61 Hitmon (300 HP, the attacks below). TST-62 Ghostmon (goes to the hand when Knocked Out). TST-63 Dualmon (also Fighting and Psychic).
    // TST-64 Slidemon (the opponent flips to retreat). TST-65 Plain Energy. TST-66 Band (a Tool). TST-67 Vital (an Item that stays in the discard pile).
    // TST-68 Carrier (attaches a Tool from the deck when played to the Bench). TST-69 Benchmon. TST-70 Kissmon (flips for 1 more Prize card).
    CardDB fourth_db() {
        using E = EnergyType;
        const auto with = [](const char* name, int damage, const char* effects) {
            auto a = test::attack(name, {E::Colorless}, damage);
            a.effects = json::parse(effects);
            return a;
        };
        CardDef hit = test::basic_pokemon("TST-61", "Hitmon", 300);
        hit.attacks = {
            with("Hit", 300, "[]"),
            with("Brief", 300,
                 R"([{"op": "lasting", "effect": "extra_prizes", "on": "player", "until": "this_turn", "amount": 1, "target": {"name": "Hitmon"}}, {"op": "damage"}])"),
            with("Quake", 0, R"([{"op": "lasting", "effect": "trainer_flip", "on": "player", "player": "opponent", "until": "opponents_next_turn"}])"),
            with("Guard", 0,
                 R"([{"op": "lasting", "effect": "prevent_damage", "on": "player", "until": "opponents_next_turn", "target": {"name": "Hitmon"}, "while_active": true}])"),
            with("Herd", 0, R"([{"op": "damage_to", "per": 50, "flip_for_each": {"of": "in_play", "filter": {"name_has": "Hit"}}}])"),
            with("Burn", 10,
                 R"([{"op": "discard_deck_top"}, {"op": "add_damage", "per": 140, "for_each": {"of": "discarded", "filter": {"kind": "energy"}}},
                     {"op": "discard_deck_top", "player": "opponent"}, {"op": "add_damage", "per": 140, "for_each": {"of": "discarded", "player": "opponent", "filter": {"kind": "energy"}}},
                     {"op": "damage"}])"),
            with("Scrap", 0, R"([{"op": "discard_chosen_tools", "count": 2, "up_to": true}])"),
            with("Fetch", 0, R"([{"op": "from_discard", "count": 1, "filter": {"kind": "trainer"}}])"),
        };
        CardDB db;
        db.add(hit);
        db.add(powered("TST-62", "Ghostmon", R"([{"modify": "to_hand_on_knock_out"}])"));
        db.add(powered("TST-63", "Dualmon", R"([{"modify": "extra_type", "types": ["fighting", "psychic"]}])"));
        db.add(powered("TST-64", "Slidemon", R"([{"modify": "retreat_flip", "applies_to": "opponents", "no_stack": true}])"));
        db.add(test::basic_energy("TST-65", "Plain", E::Colorless));
        db.add(trainer("TST-66", "Band", pokebot::TrainerKind::Tool, R"([{"modify": "max_hp", "add": 10}])"));
        CardDef vital = trainer("TST-67", "Vital", pokebot::TrainerKind::Item, "[]");
        vital.stays_in_discard = true;
        db.add(vital);
        db.add(powered("TST-68", "Carrier", "[]", Trigger::PlayedToBench, R"([{"op": "search_deck", "count": 1, "filter": {"kind": "trainer", "trainer": "tool"}, "to": "self"}])"));
        db.add(test::basic_pokemon("TST-69", "Benchmon", 300));
        db.add(powered("TST-70", "Kissmon", R"([{"modify": "knock_out_flip_prize", "no_stack": true}])"));
        return db;
    }

    const pokebot::Decklist kFourthDeck = test::deck({{4, 61}, {4, 62}, {4, 63}, {4, 64}, {24, 65}, {4, 66}, {4, 67}, {4, 68}, {4, 69}, {4, 70}});

    Action attack(std::uint8_t index) {
        return Action{ActionKind::Attack, kNoCard, kActiveSlot, index};
    }

    // Turn 2. Both players have Hitmon Active with 1 Energy; `them` has Benchmon on the Bench.
    struct FourthFixture {
        CardDB db = fourth_db();
        CardTable table{db, kFourthDeck, kFourthDeck};
        GameState game;
        int me = 0;
        int them = 0;

        explicit FourthFixture(std::uint64_t seed = 41) : game(pokebot::new_game(table, seed)) {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            for (const int p : {me, them}) {
                test::set_active(game, p, "TST-61");
                test::clear_bench(game, p);
                test::attach_from_deck(game, p, kActiveSlot, "TST-65");
            }
            test::add_to_bench(game, them, "TST-69");
        }
        FourthFixture(const FourthFixture&) = delete;
        FourthFixture& operator=(const FourthFixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }
        pokebot::PlayerState& theirs() { return game.player(them); }

        void choose_all() {
            for (int i = 0; i < 8 && game.current_player == me && game.decision().kind == DecisionKind::ChooseCards; ++i) {
                const bool more = test::offers(pokebot::legal_actions(game), ActionKind::ChooseCard);
                pokebot::apply(game, test::find_action(game, more ? ActionKind::ChooseCard : ActionKind::ChooseDone));
            }
        }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

} // namespace

TEST_CASE("more Prize cards for a Knock Out by a matching attacker, and a coin for 1 more", "[final]") {
    {
        FourthFixture f;
        pokebot::apply(f.game, attack(1));
        CHECK(f.mine().prizes.size() == 4);
        f.check_cards();
    }
    bool one = false;
    bool two = false;
    for (std::uint64_t seed = 1; seed <= 16; ++seed) {
        FourthFixture f(seed);
        test::add_to_bench(f.game, f.me, "TST-70");
        pokebot::apply(f.game, attack(0));
        const std::size_t taken = 6 - f.mine().prizes.size();
        CHECK((taken == 1 || taken == 2));
        one = one || taken == 1;
        two = two || taken == 2;
        f.check_cards();
    }
    CHECK(one);
    CHECK(two);
}

TEST_CASE("a Pokemon Knocked Out by an attack goes into its owner's hand", "[final]") {
    FourthFixture f;
    test::set_active(f.game, f.them, "TST-62");
    const CardIndex ghost = f.theirs().active->id();
    pokebot::apply(f.game, attack(0));
    CHECK(f.theirs().hand.contains(ghost));
    CHECK_FALSE(f.theirs().discard.contains(ghost));
    CHECK(f.mine().prizes.size() == 5);
    f.check_cards();
}

TEST_CASE("a Pokemon with a second type", "[final]") {
    FourthFixture f;
    test::set_active(f.game, f.me, "TST-63");
    const auto types = pokebot::rules::types(f.game, *f.mine().active);
    CHECK(types.contains(EnergyType::Colorless));
    CHECK(types.contains(EnergyType::Fighting));
    CHECK(types.contains(EnergyType::Psychic));
    f.check_cards();
}

TEST_CASE("the opponent's Active Pokemon flips a coin to retreat", "[final]") {
    bool moved = false;
    bool stayed = false;
    for (std::uint64_t seed = 1; seed <= 16; ++seed) {
        FourthFixture f(seed);
        test::add_to_bench(f.game, f.me, "TST-69");
        test::add_to_bench(f.game, f.them, "TST-64");
        const CardIndex before = f.mine().active->id();
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::Retreat));
        f.choose_all();
        if (f.mine().active->id() == before) {
            stayed = true;
            CHECK(f.mine().active->energy.size() == 1);
        } else {
            moved = true;
            CHECK(f.mine().bench[0].energy.empty());
        }
        CHECK(f.game.flags.retreated);
        f.check_cards();
    }
    CHECK(moved);
    CHECK(stayed);
}

TEST_CASE("the opponent flips for their Trainer cards during their next turn", "[final]") {
    FourthFixture f;
    pokebot::apply(f.game, attack(2));
    REQUIRE(f.game.current_player == f.them);
    CHECK(pokebot::rules::trainer_flips(f.game, f.them));
    CHECK_FALSE(pokebot::rules::trainer_flips(f.game, f.me));
    const CardIndex vital = test::put_in_hand(f.game, f.them, "TST-67");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-67"));
    CHECK(f.theirs().discard.contains(vital));
    f.check_cards();
}

TEST_CASE("damage to your matching Pokemon is prevented while the Pokemon that did it stays Active", "[final]") {
    {
        FourthFixture f;
        pokebot::apply(f.game, attack(3));
        REQUIRE(f.game.current_player == f.them);
        pokebot::apply(f.game, attack(0));
        CHECK(f.mine().active->damage_counters == 0);
        f.check_cards();
    }
    {
        FourthFixture f;
        test::add_to_bench(f.game, f.me, "TST-69");
        pokebot::apply(f.game, attack(3));
        REQUIRE(f.game.current_player == f.them);
        const CardIndex guard = f.mine().active->id();
        std::swap(*f.mine().active, f.mine().bench[0]);
        pokebot::detail::end_effects_on(f.game, guard);
        CHECK(std::none_of(f.game.lasting.begin(), f.game.lasting.end(), [](const pokebot::LastingEffect& e) { return e.kind == pokebot::LastingKind::PreventDamage; }));
        f.check_cards();
    }
}

TEST_CASE("a coin for each matching Pokemon, and damage for each heads to the chosen Pokemon", "[final]") {
    FourthFixture f;
    pokebot::apply(f.game, attack(4));
    if (f.game.current_player == f.me && f.game.decision().kind == DecisionKind::ChoosePokemon) {
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChoosePokemon, "", kActiveSlot));
    }
    const int counters = f.theirs().active->damage_counters;
    CHECK((counters == 0 || counters == 5));
    CHECK(f.theirs().bench[0].damage_counters == 0);
    f.check_cards();
}

TEST_CASE("the top card of each deck is discarded, and Energy among them adds damage", "[final]") {
    FourthFixture f;
    const bool mine = f.game.def(f.mine().deck.back()).kind == pokebot::CardKind::Energy;
    const bool theirs = f.game.def(f.theirs().deck.back()).kind == pokebot::CardKind::Energy;
    pokebot::apply(f.game, attack(5));
    CHECK(f.theirs().active->damage_counters == 1 + 14 * ((mine ? 1 : 0) + (theirs ? 1 : 0)));
    f.check_cards();
}

TEST_CASE("Tools chosen on both players' Pokemon are discarded", "[final]") {
    FourthFixture f;
    const CardIndex my_band = test::take_from_deck(f.game, f.me, "TST-66");
    const CardIndex their_band = test::take_from_deck(f.game, f.them, "TST-66");
    f.mine().active->tool = my_band;
    f.theirs().active->tool = their_band;
    pokebot::apply(f.game, attack(6));
    f.choose_all();
    CHECK(f.mine().active->tool == kNoCard);
    CHECK(f.theirs().active->tool == kNoCard);
    CHECK(f.mine().discard.contains(my_band));
    CHECK(f.theirs().discard.contains(their_band));
    f.check_cards();
}

TEST_CASE("a card that stays in the discard pile can't be chosen for the hand", "[final]") {
    FourthFixture f;
    const CardIndex vital = test::take_from_deck(f.game, f.me, "TST-67");
    const CardIndex band = test::take_from_deck(f.game, f.me, "TST-66");
    f.mine().discard.push_back(vital);
    f.mine().discard.push_back(band);
    pokebot::apply(f.game, attack(7));
    if (f.game.current_player == f.me && f.game.decision().kind == DecisionKind::ChooseCards) {
        for (const Action& action : pokebot::legal_actions(f.game)) {
            CHECK(action.card != vital);
        }
    }
    f.choose_all();
    CHECK(f.mine().discard.contains(vital));
    CHECK_FALSE(f.mine().hand.contains(vital));
    f.check_cards();
}

TEST_CASE("a Pokemon played to the Bench attaches a Tool from the deck to itself", "[final]") {
    FourthFixture f;
    test::put_in_hand(f.game, f.me, "TST-68");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayBasic, "TST-68"));
    f.choose_all();
    REQUIRE_FALSE(f.mine().bench.empty());
    const CardIndex tool = f.mine().bench.back().tool;
    REQUIRE(tool != kNoCard);
    CHECK(f.game.def(tool).id == "TST-66");
    f.check_cards();
}
