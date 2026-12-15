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

namespace {

    CardDef powered(const char* id, const char* name, const char* passive) {
        CardDef c = test::basic_pokemon(id, name, 300);
        pokebot::Ability ability;
        ability.name = "Power";
        ability.text = "test ability";
        ability.passive = json::parse(passive);
        ability.once_per_turn = false;
        c.abilities = {ability};
        c.attacks = {test::attack("Hit", {EnergyType::Colorless}, 10)};
        return c;
    }

    CardDef trainer(const char* id, const char* name, pokebot::TrainerKind kind) {
        CardDef c;
        c.id = id;
        c.name = name;
        c.kind = pokebot::CardKind::Trainer;
        c.trainer_kind = kind;
        return c;
    }

    CardDef special(const char* id, const char* name) {
        CardDef c = test::basic_energy(id, name, EnergyType::Colorless);
        c.energy_kind = pokebot::EnergyKind::Special;
        return c;
    }

    // TST-71 Hitter (300 HP, the attacks below) -> TST-72 Midder (Stage 1) -> TST-73 Topper (Stage 2, the same attacks). TST-74 Calm (the opponent's
    // Pokemon can't go to the hand). TST-75 Plain Energy. TST-76 Capsule (a Tool). TST-77 Treads (Fighting and Metal with Capsule). TST-78 Legacy (1 fewer
    // Prize card once a game). TST-79 Boomer (back onto its Pokemon). TST-80 Homer (to the hand). TST-81 Prism and TST-82 Floette (Stadiums; Floette
    // replaces Prism). TST-83 Spice (a Special Energy). TST-84 Benchmon.
    CardDB fifth_db() {
        using E = EnergyType;
        const auto with = [](const char* name, int damage, const char* effects) {
            auto a = test::attack(name, {E::Colorless}, damage);
            a.effects = json::parse(effects);
            return a;
        };
        const std::vector<pokebot::Attack> attacks = {
            with("Hit", 300, "[]"),
            with("Strip", 0, R"([{"op": "discard_from_target", "cards": [{"kind": "trainer", "trainer": "tool"}, {"kind": "energy", "special": true}]}])"),
            with("Down", 0, R"([{"op": "knock_out_least_hp", "except_self": true}])"),
            with("Back", 0, R"([{"op": "devolve", "player": "you", "any_number": true}])"),
            with("Slice", 0, R"([{"op": "counters_on_self", "up_to": true, "count": 3}, {"op": "set_damage", "per": 20, "for_each": {"of": "moved"}}, {"op": "damage"}])"),
            with("Salvo", 0, R"([{"op": "damage_to", "amount": 20, "repeat": 3}])"),
            with("Home", 0, R"([{"op": "return_self_to_hand"}])"),
            with("Purge", 10, R"([{"op": "damage"}, {"op": "discard_all_attached_energy"}])"),
        };
        CardDef hitter = test::basic_pokemon("TST-71", "Hitter", 300);
        hitter.attacks = attacks;
        CardDef topper = test::evolution("TST-73", "Topper", pokebot::Stage::Stage2, "Midder", 300);
        topper.attacks = attacks;
        CardDB db;
        db.add(hitter);
        db.add(test::evolution("TST-72", "Midder", pokebot::Stage::Stage1, "Hitter", 300));
        db.add(topper);
        db.add(powered("TST-74", "Calm", R"([{"modify": "no_return_to_hand", "applies_to": "opponents"}])"));
        db.add(test::basic_energy("TST-75", "Plain", E::Colorless));
        db.add(trainer("TST-76", "Capsule", pokebot::TrainerKind::Tool));
        db.add(powered("TST-77", "Treads", R"([{"modify": "extra_type", "types": ["fighting", "metal"], "if": [{"self_has_tool": {"name": "Capsule"}}]}])"));
        CardDef legacy = special("TST-78", "Legacy");
        legacy.prize_cut_once = true;
        db.add(legacy);
        CardDef boomer = special("TST-79", "Boomer");
        boomer.returns = json{{"to", "self"}};
        db.add(boomer);
        CardDef homer = special("TST-80", "Homer");
        homer.returns = json{{"to", "hand"}, {"holder", {{"type", "colorless"}}}};
        db.add(homer);
        db.add(trainer("TST-81", "Prism", pokebot::TrainerKind::Stadium));
        CardDef floette = trainer("TST-82", "Floette", pokebot::TrainerKind::Stadium);
        floette.replaces = "Prism";
        db.add(floette);
        db.add(special("TST-83", "Spice"));
        db.add(test::basic_pokemon("TST-84", "Benchmon", 300));
        return db;
    }

    const pokebot::Decklist kFifthDeck =
        test::deck({{4, 71}, {4, 72}, {4, 73}, {4, 74}, {8, 75}, {4, 76}, {4, 77}, {4, 78}, {4, 79}, {4, 80}, {4, 81}, {4, 82}, {4, 83}, {4, 84}});

    Action attack(std::uint8_t index) {
        return Action{ActionKind::Attack, kNoCard, kActiveSlot, index};
    }

    // Turn 2. Both players have Hitter Active with 1 Energy; `them` has Benchmon on the Bench.
    struct FifthFixture {
        CardDB db = fifth_db();
        CardTable table{db, kFifthDeck, kFifthDeck};
        GameState game = pokebot::new_game(table, 51);
        int me = 0;
        int them = 0;

        FifthFixture() {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            for (const int p : {me, them}) {
                test::set_active(game, p, "TST-71");
                test::clear_bench(game, p);
                test::attach_from_deck(game, p, kActiveSlot, "TST-75");
            }
            test::add_to_bench(game, them, "TST-84");
        }
        FifthFixture(const FifthFixture&) = delete;
        FifthFixture& operator=(const FifthFixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }
        pokebot::PlayerState& theirs() { return game.player(them); }

        bool deciding(DecisionKind kind) const { return game.current_player == me && !game.is_over() && game.decision().kind == kind; }

        void choose_all() {
            for (int i = 0; i < 8 && deciding(DecisionKind::ChooseCards); ++i) {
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

TEST_CASE("a Stadium that can only replace a named Stadium, even after another Stadium this turn", "[final]") {
    FifthFixture f;
    const CardIndex floette = test::put_in_hand(f.game, f.me, "TST-82");
    CHECK_FALSE(pokebot::rules::can_play_stadium(f.game, f.me, floette));
    f.mine().stadium = test::take_from_deck(f.game, f.me, "TST-81");
    f.game.flags.stadium_played = true;
    CHECK(pokebot::rules::can_play_stadium(f.game, f.me, floette));
    f.check_cards();
}

TEST_CASE("a second and third type while a named Tool is attached", "[final]") {
    FifthFixture f;
    test::set_active(f.game, f.me, "TST-77");
    CHECK_FALSE(pokebot::rules::types(f.game, *f.mine().active).contains(EnergyType::Fighting));
    f.mine().active->tool = test::take_from_deck(f.game, f.me, "TST-76");
    const auto types = pokebot::rules::types(f.game, *f.mine().active);
    CHECK(types.contains(EnergyType::Fighting));
    CHECK(types.contains(EnergyType::Metal));
    f.check_cards();
}

TEST_CASE("a Tool and a Special Energy discarded from 1 of the opponent's Pokemon", "[final]") {
    FifthFixture f;
    const CardIndex tool = test::take_from_deck(f.game, f.them, "TST-76");
    f.theirs().active->tool = tool;
    test::attach_from_deck(f.game, f.them, kActiveSlot, "TST-83");
    pokebot::apply(f.game, attack(1));
    if (f.deciding(DecisionKind::ChoosePokemon)) {
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChoosePokemon, "", kActiveSlot));
    }
    f.choose_all();
    CHECK(f.theirs().active->tool == kNoCard);
    CHECK(f.theirs().discard.contains(tool));
    REQUIRE(f.theirs().active->energy.size() == 1);
    CHECK(f.game.def(f.theirs().active->energy[0]).id == "TST-75");
    f.check_cards();
}

TEST_CASE("the Pokemon with the least HP left is Knocked Out", "[final]") {
    FifthFixture f;
    f.theirs().bench[0].damage_counters = 29;
    pokebot::apply(f.game, attack(2));
    f.choose_all();
    CHECK(f.theirs().bench.empty());
    CHECK(f.mine().prizes.size() == 5);
    f.check_cards();
}

TEST_CASE("devolving your own Pokemon by any number of Evolution cards", "[final]") {
    FifthFixture f;
    const CardIndex mid = test::take_from_deck(f.game, f.me, "TST-72");
    const CardIndex top = test::take_from_deck(f.game, f.me, "TST-73");
    f.mine().active->stack.push_back(mid);
    f.mine().active->stack.push_back(top);
    pokebot::apply(f.game, attack(3));
    if (f.deciding(DecisionKind::ChoosePokemon)) {
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChoosePokemon, "", kActiveSlot));
    }
    REQUIRE(f.deciding(DecisionKind::ChooseYesNo));
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::AnswerYes));
    CHECK(f.mine().active->stack.size() == 1);
    CHECK(f.mine().hand.contains(mid));
    CHECK(f.mine().hand.contains(top));
    f.check_cards();
}

TEST_CASE("damage counters on itself up to a number, and damage for each", "[final]") {
    FifthFixture f;
    pokebot::apply(f.game, attack(4));
    for (const ActionKind answer : {ActionKind::AnswerYes, ActionKind::AnswerYes, ActionKind::AnswerNo}) {
        REQUIRE(f.deciding(DecisionKind::ChooseYesNo));
        pokebot::apply(f.game, test::find_action(f.game, answer));
    }
    CHECK(f.mine().active->damage_counters == 2);
    CHECK(f.theirs().active->damage_counters == 4);
    f.check_cards();
}

TEST_CASE("the same Pokemon chosen several times takes the damage for each time", "[final]") {
    FifthFixture f;
    pokebot::apply(f.game, attack(5));
    for (int i = 0; i < 3; ++i) {
        REQUIRE(f.deciding(DecisionKind::ChoosePokemon));
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChoosePokemon, "", kActiveSlot));
    }
    CHECK(f.theirs().active->damage_counters == 6);
    CHECK(f.theirs().bench[0].damage_counters == 0);
    f.check_cards();
}

TEST_CASE("the opponent's passive keeps your Pokemon from going to your hand", "[final]") {
    FifthFixture f;
    test::add_to_bench(f.game, f.them, "TST-74");
    const CardIndex active = f.mine().active->id();
    pokebot::apply(f.game, attack(6));
    REQUIRE(f.mine().active.has_value());
    CHECK(f.mine().active->id() == active);
    f.check_cards();
}

TEST_CASE("1 fewer Prize card once a game, and Special Energy that comes back after the attack", "[final]") {
    {
        FifthFixture f;
        test::attach_from_deck(f.game, f.them, kActiveSlot, "TST-78");
        pokebot::apply(f.game, attack(0));
        CHECK(f.mine().prizes.size() == 6);
        CHECK(f.theirs().prize_cut_used);
        f.check_cards();
    }
    {
        FifthFixture f;
        test::attach_from_deck(f.game, f.me, kActiveSlot, "TST-79");
        test::attach_from_deck(f.game, f.me, kActiveSlot, "TST-80");
        const CardIndex boomer = f.mine().active->energy[1];
        const CardIndex homer = f.mine().active->energy[2];
        pokebot::apply(f.game, attack(7));
        CHECK(f.mine().active->energy.contains(boomer));
        CHECK(f.mine().hand.contains(homer));
        CHECK(f.mine().active->energy.size() == 1);
        f.check_cards();
    }
}
