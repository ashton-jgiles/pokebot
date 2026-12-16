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
using pokebot::CardTable;
using pokebot::DecisionKind;
using pokebot::EnergyType;
using pokebot::GameState;
using pokebot::kActiveSlot;
namespace rules = pokebot::rules;

namespace {

    CardDef with_passive(const char* id, const char* name, int hp, const char* passive) {
        CardDef c = test::basic_pokemon(id, name, hp);
        pokebot::Ability ability;
        ability.name = "Guard";
        ability.text = "test ability";
        ability.passive = json::parse(passive);
        c.abilities = {ability};
        return c;
    }

    CardDB sample_db() {
        using E = EnergyType;
        const auto with = [](const char* name, int damage, const char* effects) {
            auto a = test::attack(name, {E::Colorless}, damage);
            a.effects = json::parse(effects);
            return a;
        };
        CardDef shield = test::basic_pokemon("TST-1", "Shieldmon", 200);
        shield.attacks = {
            with("Hit", 50, "[]"),
            with("Brace", 10, R"([{"op": "lasting", "effect": "takes_less", "amount": 30, "until": "opponents_next_turn"}])"),
            with("Wall", 10, R"([{"op": "lasting", "effect": "prevent_damage", "prevent_effects": true, "until": "opponents_next_turn"}])"),
            with("Guard", 10, R"([{"op": "lasting", "effect": "prevent_damage", "amount": 40, "until": "opponents_next_turn"}])"),
            with("Weaken", 10, R"([{"op": "lasting", "effect": "deals_less", "amount": 20, "on": "defending", "until": "opponents_next_turn"}])"),
            with("Mark", 10, R"([{"op": "lasting", "effect": "takes_more", "amount": 30, "on": "defending", "until": "your_next_turn"}])"),
            with("Charge", 10, R"([{"op": "lasting", "effect": "damage_bonus", "amount": 30, "until": "your_next_turn"}])"),
            with("Daze", 10, R"([{"op": "lasting", "effect": "attack_flip", "on": "defending", "until": "opponents_next_turn"}])"),
            with("Jab", 30, "[]"),
            with("Sting", 0, R"([{"op": "special_condition", "condition": "poisoned"}, {"op": "counters_to", "on": "active", "count": 2}])"),
            with("Splash", 0, R"([{"op": "damage_to", "each": true, "on": "bench", "amount": 20}])"),
        };
        CardDef big = test::basic_pokemon("TST-3", "Bigmon ex", 200);
        big.rules.ex = true;
        big.attacks = {with("Hit", 50, "[]")};
        CardDef armor;
        armor.id = "TST-6";
        armor.name = "Armor";
        armor.kind = pokebot::CardKind::Trainer;
        armor.trainer_kind = pokebot::TrainerKind::Tool;
        armor.text = "test card";
        armor.passive = json::parse(R"([{"modify": "damage_taken", "add": -30}])");

        CardDB db;
        for (const auto& card : {shield, big, armor,
                                 with_passive("TST-2", "Benchwall", 100, R"([{"modify": "prevent_damage", "if_benched": true}, {"modify": "prevent_effects", "if_benched": true}])"),
                                 with_passive("TST-4", "Exguard", 100, R"([{"modify": "prevent_damage", "from": {"rule_box": true}}])"),
                                 with_passive("TST-7", "Auramon", 100, R"([{"modify": "damage_dealt", "add": -20, "applies_to": "opponents", "if_active": true}])")}) {
            db.add(card);
        }
        db.add(test::basic_energy("TST-5", "Psychic Energy", E::Psychic));
        return db;
    }

    const pokebot::Decklist kDeck = test::deck({{4, 1}, {4, 2}, {4, 3}, {4, 4}, {36, 5}, {4, 6}, {4, 7}});

    Action attack(std::uint8_t index) {
        return Action{ActionKind::Attack, pokebot::kNoCard, kActiveSlot, index};
    }

    // Turn 2. Both players have Shieldmon Active with 2 Energy; `them` has Benchwall and Shieldmon on the Bench, `me` nothing.
    struct Fixture {
        CardDB db = sample_db();
        CardTable table{db, kDeck, kDeck};
        GameState game = pokebot::new_game(table, 16);
        int me = 0;
        int them = 0;

        Fixture() {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            for (const int p : {me, them}) {
                test::set_active(game, p, "TST-1");
                test::clear_bench(game, p);
                test::attach_from_deck(game, p, kActiveSlot, "TST-5");
                test::attach_from_deck(game, p, kActiveSlot, "TST-5");
            }
            test::add_to_bench(game, them, "TST-2");
            test::add_to_bench(game, them, "TST-1");
        }
        Fixture(const Fixture&) = delete;
        Fixture& operator=(const Fixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }
        pokebot::PlayerState& theirs() { return game.player(them); }

        void both_attack(std::uint8_t mine_first, std::uint8_t theirs_next) {
            pokebot::apply(game, attack(mine_first));
            REQUIRE(game.current_player == them);
            REQUIRE(game.decision().kind == DecisionKind::MainPhase);
            pokebot::apply(game, attack(theirs_next));
        }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

    CardDef trainer(const char* id, const char* name, pokebot::TrainerKind kind, pokebot::Trigger trigger, const char* effects, const char* passive) {
        CardDef c;
        c.id = id;
        c.name = name;
        c.kind = pokebot::CardKind::Trainer;
        c.trainer_kind = kind;
        c.text = "test card";
        c.trigger = trigger;
        c.effects = json::parse(effects);
        c.passive = json::parse(passive);
        return c;
    }

    // TST-11 Fightmon (Fire, 300 HP). TST-12 Hidemon. TST-13 Hidermon (flip). TST-14 Helmet, TST-15 Bomb, TST-16 Berry, TST-17 Charm (Tools).
    // TST-18 Lab (Stadium). TST-19 Fire Energy.
    CardDB tools_db() {
        using E = EnergyType;
        using pokebot::TrainerKind;
        using pokebot::Trigger;
        const auto with = [](const char* name, int damage, const char* effects) {
            auto a = test::attack(name, {E::Colorless}, damage);
            a.effects = json::parse(effects);
            return a;
        };
        CardDef fight = test::basic_pokemon("TST-11", "Fightmon", 300);
        fight.types = {E::Fire};
        fight.attacks = {
            with("Hit", 50, "[]"),
            with("Ram", 40, R"([{"op": "lasting", "effect": "retaliate", "amount": 60, "until": "opponents_next_turn"}])"),
            with("Bash", 40, R"([{"op": "lasting", "effect": "retaliate", "until": "opponents_next_turn"}])"),
            with("Overwrite", 10, R"([{"op": "damage"}, {"op": "lasting", "effect": "weakness", "on": "defending", "type": "fire", "until": "end_of_your_next_turn"}])"),
            with("Signal", 50, R"([{"op": "damage"}, {"op": "extra_prizes"}])"),
            with("Lock", 10, R"([{"op": "damage"}, {"op": "lock_attack"}])"),
            with("Pollen", 10, R"([{"op": "damage"}, {"op": "lasting", "effect": "extra_prizes", "on": "defending", "amount": 2, "until": "your_next_turn"}])"),
            with("Lava", 10, R"([{"op": "damage"}, {"op": "lasting", "effect": "prevent_damage", "from": {"burned": true}, "until": "opponents_next_turn"}])"),
            with("Guard", 10,
                 R"([{"op": "damage"}, {"op": "lasting", "effect": "takes_less", "on": "player", "amount": 30, "target": {"type": "fire"}, "until": "opponents_next_turn"}])"),
            with("Rush", 10, R"([{"op": "damage"}, {"op": "lasting", "effect": "damage_bonus", "amount": 50, "this_attack": true, "until": "your_next_turn"}])"),
            with("Steel", 10, R"([{"op": "damage"}, {"op": "lasting", "effect": "no_weakness", "until": "opponents_next_turn"}])"),
            with("Ink", 10, R"([{"op": "damage"}, {"op": "lasting", "effect": "attack_flip", "on": "defending", "coins": 2, "until": "opponents_next_turn"}])"),
            with("Jam", 10, R"([{"op": "damage"}, {"op": "lasting", "effect": "no_evolving", "on": "player", "player": "opponent", "until": "opponents_next_turn"}])"),
            with("Shards", 10, R"([{"op": "damage"}, {"op": "lasting", "effect": "no_energy_from_hand", "on": "defending", "until": "opponents_next_turn"}])"),
            with("Chill", 10, R"([{"op": "damage"}, {"op": "lasting", "effect": "end_of_turn_counters", "on": "defending", "amount": 90, "until": "opponents_next_turn"}])"),
            with("Crunch", 0, R"([{"op": "lasting", "effect": "end_of_turn_knock_out", "on": "defending", "until": "opponents_next_turn"}])"),
            with("Unleash", 10, R"([{"op": "damage"}, {"op": "lasting", "effect": "cant_attack", "on": "player", "until": "your_next_turn"}])"),
        };
        CardDB db;
        for (const auto& card :
             {fight, with_passive("TST-12", "Hidemon", 100, R"([{"modify": "prevent_effects", "abilities": true}])"),
              with_passive("TST-13", "Hidermon", 100, R"([{"modify": "prevent_damage", "flip": true}])"),
              trainer("TST-14", "Helmet", TrainerKind::Tool, Trigger::DamagedByAttack, R"([{"op": "draw", "count": 2}])", "[]"),
              trainer("TST-15", "Bomb", TrainerKind::Tool, Trigger::DamagedByAttack, R"([{"op": "counters_to", "count": 12, "on": "active"}, {"op": "discard_this_card"}])", "[]"),
              trainer("TST-16", "Berry", TrainerKind::Tool, Trigger::None, "[]", R"([{"modify": "damage_taken", "add": -60, "from": {"type": "fire"}, "discard": true}])"),
              trainer("TST-17", "Charm", TrainerKind::Tool, Trigger::None, "[]", R"([{"modify": "damage_taken", "add": -30, "from": {"type": "water"}}])"),
              trainer("TST-18", "Lab", TrainerKind::Stadium, Trigger::None, "[]",
                      R"([{"modify": "damage_taken", "add": -30, "applies_to": "all", "filter": {"type": "fire"}, "from_opponent": true}])")}) {
            db.add(card);
        }
        db.add(test::basic_energy("TST-19", "Fire Energy", E::Fire));
        return db;
    }

    const pokebot::Decklist kToolDeck = test::deck({{4, 11}, {4, 12}, {4, 13}, {2, 14}, {2, 15}, {2, 16}, {2, 17}, {2, 18}, {38, 19}});

    // Turn 2. Both players have Fightmon Active with 1 Energy; `them` has Fightmon on the Bench.
    struct ToolFixture {
        CardDB db = tools_db();
        CardTable table{db, kToolDeck, kToolDeck};
        GameState game = pokebot::new_game(table, 16);
        int me = 0;
        int them = 0;

        ToolFixture() {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            for (const int p : {me, them}) {
                test::set_active(game, p, "TST-11");
                test::clear_bench(game, p);
                test::attach_from_deck(game, p, kActiveSlot, "TST-19");
            }
            test::add_to_bench(game, them, "TST-11");
        }
        ToolFixture(const ToolFixture&) = delete;
        ToolFixture& operator=(const ToolFixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }
        pokebot::PlayerState& theirs() { return game.player(them); }

        void both_attack(std::uint8_t mine_first, std::uint8_t theirs_next) {
            pokebot::apply(game, attack(mine_first));
            REQUIRE(game.current_player == them);
            REQUIRE(game.decision().kind == DecisionKind::MainPhase);
            pokebot::apply(game, attack(theirs_next));
        }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

} // namespace

TEST_CASE("a game's cards say once whether any of them has a damage passive", "[protection]") {
    const CardDB db = sample_db();
    CHECK(CardTable(db, kDeck, kDeck).has_damage_passives());
    const pokebot::Decklist plain = test::deck({{4, 1}, {4, 3}, {52, 5}});
    CHECK_FALSE(CardTable(db, plain, plain).has_damage_passives());
    CHECK(CardTable(db, plain, kDeck).has_damage_passives());
    CHECK(CardTable(db, plain, kDeck).shuffled(7).has_damage_passives());
}

TEST_CASE("this Pokemon takes less damage during the opponent's next turn, then not", "[protection]") {
    Fixture f;
    f.both_attack(1, 0);
    CHECK(f.mine().active->damage_counters == 2);
    pokebot::apply(f.game, attack(8));
    pokebot::apply(f.game, attack(0));
    CHECK(f.mine().active->damage_counters == 7);
    f.check_cards();
}

TEST_CASE("preventing all damage, or damage up to an amount", "[protection]") {
    {
        Fixture f;
        f.both_attack(2, 0);
        CHECK(f.mine().active->damage_counters == 0);
    }
    {
        Fixture f;
        f.both_attack(3, 8);
        CHECK(f.mine().active->damage_counters == 0);
    }
    {
        Fixture f;
        f.both_attack(3, 0);
        CHECK(f.mine().active->damage_counters == 5);
        f.check_cards();
    }
}

TEST_CASE("preventing effects stops Special Conditions and damage counters", "[protection]") {
    Fixture f;
    f.both_attack(2, 9);
    CHECK(f.mine().active->damage_counters == 0);
    CHECK_FALSE(f.mine().active->special.any());
    f.check_cards();
}

TEST_CASE("the Defending Pokemon does less damage, or takes more", "[protection]") {
    {
        Fixture f;
        f.both_attack(4, 0);
        CHECK(f.mine().active->damage_counters == 3);
    }
    {
        Fixture f;
        f.both_attack(5, 8);
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 1 + 8);
        f.check_cards();
    }
}

TEST_CASE("this Pokemon's attacks do more damage during your next turn", "[protection]") {
    Fixture f;
    f.both_attack(6, 8);
    pokebot::apply(f.game, attack(0));
    CHECK(f.theirs().active->damage_counters == 1 + 8);
    f.check_cards();
}

TEST_CASE("the Defending Pokemon's attack happens only on heads", "[protection]") {
    int happened = 0;
    for (int seed = 0; seed < 12; ++seed) {
        Fixture f;
        for (int i = 0; i < seed; ++i) {
            f.game.rng.coin_flip();
        }
        f.both_attack(7, 0);
        happened += f.mine().active->damage_counters == 5 ? 1 : 0;
        CHECK((f.mine().active->damage_counters == 0 || f.mine().active->damage_counters == 5));
        f.check_cards();
    }
    CHECK(happened > 0);
    CHECK(happened < 12);
}

TEST_CASE("passives: a Tool that reduces damage, prevention from Pokemon ex, on the Bench, and less damage while Active", "[protection]") {
    {
        Fixture f;
        f.theirs().active->tool = test::take_from_deck(f.game, f.them, "TST-6");
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 2);
        f.check_cards();
    }
    {
        Fixture f;
        test::set_active(f.game, f.them, "TST-4");
        test::set_active(f.game, f.me, "TST-3");
        test::attach_from_deck(f.game, f.me, kActiveSlot, "TST-5");
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 0);
    }
    {
        Fixture f;
        test::set_active(f.game, f.them, "TST-4");
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 5);
    }
    {
        Fixture f;
        pokebot::apply(f.game, attack(10));
        CHECK(f.theirs().bench[0].damage_counters == 0);
        CHECK(f.theirs().bench[1].damage_counters == 2);
    }
    {
        Fixture f;
        test::set_active(f.game, f.them, "TST-7");
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 3);
        f.check_cards();
    }
}

TEST_CASE("a Tool answers when the opponent's attack damages its Active Pokemon", "[protection]") {
    {
        ToolFixture f;
        f.theirs().active->tool = test::take_from_deck(f.game, f.them, "TST-14");
        const auto hand = f.theirs().hand.size();
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().hand.size() == hand + 2 + 1);
        f.check_cards();
    }
    {
        ToolFixture f;
        const auto bomb = test::take_from_deck(f.game, f.them, "TST-15");
        f.theirs().active->tool = bomb;
        pokebot::apply(f.game, attack(0));
        CHECK(f.mine().active->damage_counters == 12);
        CHECK(f.theirs().active->tool == pokebot::kNoCard);
        CHECK(std::find(f.theirs().discard.begin(), f.theirs().discard.end(), bomb) != f.theirs().discard.end());
        f.check_cards();
    }
}

TEST_CASE("a Berry takes less damage from its type once, then it's discarded; other passives match their attackers", "[protection]") {
    {
        ToolFixture f;
        f.theirs().active->tool = test::take_from_deck(f.game, f.them, "TST-16");
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 0);
        CHECK(f.theirs().active->tool == pokebot::kNoCard);
        f.check_cards();
    }
    {
        ToolFixture f;
        f.theirs().active->tool = test::take_from_deck(f.game, f.them, "TST-17");
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 5);
        CHECK(f.theirs().active->tool != pokebot::kNoCard);
    }
    {
        ToolFixture f;
        f.mine().stadium = test::take_from_deck(f.game, f.me, "TST-18");
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 2);
        f.check_cards();
    }
}

TEST_CASE("damage counters go back on the Attacking Pokemon during the opponent's next turn", "[protection]") {
    {
        ToolFixture f;
        f.both_attack(1, 0);
        CHECK(f.mine().active->damage_counters == 5);
        CHECK(f.theirs().active->damage_counters == 4 + 6);
        f.check_cards();
    }
    {
        ToolFixture f;
        f.both_attack(2, 0);
        CHECK(f.theirs().active->damage_counters == 4 + 5);
        f.check_cards();
    }
}

TEST_CASE("the Defending Pokemon's Weakness changes until the end of your next turn", "[protection]") {
    ToolFixture f;
    f.both_attack(3, 0);
    CHECK(f.theirs().active->damage_counters == 1);
    pokebot::apply(f.game, attack(0));
    CHECK(f.theirs().active->damage_counters == 1 + 10);
    f.check_cards();
}

TEST_CASE("Knock Outs give more Prize cards, from this attack or during your next turn", "[protection]") {
    {
        ToolFixture f;
        f.theirs().active->damage_counters = 28;
        const auto prizes = f.mine().prizes.size();
        pokebot::apply(f.game, attack(4));
        CHECK(f.mine().prizes.size() == prizes - 2);
        f.check_cards();
    }
    {
        ToolFixture f;
        f.both_attack(6, 0);
        f.theirs().active->damage_counters = 28;
        const auto prizes = f.mine().prizes.size();
        pokebot::apply(f.game, attack(0));
        CHECK(f.mine().prizes.size() == prizes - 3);
        f.check_cards();
    }
}

TEST_CASE("the Defending Pokemon can't use a chosen attack during the opponent's next turn", "[protection]") {
    ToolFixture f;
    pokebot::apply(f.game, attack(5));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseAttack);
    const auto options = pokebot::legal_actions(f.game);
    CHECK(options.size() == 17);
    pokebot::apply(f.game, options[0]);
    REQUIRE(f.game.current_player == f.them);
    const auto actions = pokebot::legal_actions(f.game);
    const auto can_use = [&](std::uint8_t index) {
        return std::any_of(actions.begin(), actions.end(), [&](const Action& a) { return a.kind == ActionKind::Attack && a.amount == index; });
    };
    CHECK_FALSE(can_use(0));
    CHECK(can_use(1));
    f.check_cards();
}

TEST_CASE("damage prevented on heads, and effects of Abilities prevented", "[protection]") {
    int prevented = 0;
    for (int seed = 0; seed < 12; ++seed) {
        ToolFixture f;
        test::set_active(f.game, f.them, "TST-13");
        for (int i = 0; i < seed; ++i) {
            f.game.rng.coin_flip();
        }
        pokebot::apply(f.game, attack(0));
        prevented += f.theirs().active->damage_counters == 0 ? 1 : 0;
        CHECK((f.theirs().active->damage_counters == 0 || f.theirs().active->damage_counters == 5));
        f.check_cards();
    }
    CHECK(prevented > 0);
    CHECK(prevented < 12);

    ToolFixture f;
    test::set_active(f.game, f.them, "TST-12");
    CHECK(pokebot::rules::effects_prevented(f.game, *f.theirs().active, pokebot::rules::EffectSource::Ability));
    CHECK_FALSE(pokebot::rules::effects_prevented(f.game, *f.mine().active, pokebot::rules::EffectSource::Ability));
}

TEST_CASE("lasting protection with a filter on the attacker or on your Pokemon, and a bonus for this attack only", "[protection]") {
    {
        ToolFixture f;
        pokebot::apply(f.game, attack(7));
        f.game.player(f.them).active->special.burned = true;
        pokebot::apply(f.game, attack(0));
        CHECK(f.mine().active->damage_counters == 0);
        f.check_cards();
    }
    {
        ToolFixture f;
        f.both_attack(7, 0);
        CHECK(f.mine().active->damage_counters == 5);
    }
    {
        ToolFixture f;
        f.both_attack(8, 0);
        CHECK(f.mine().active->damage_counters == 2);
        f.check_cards();
    }
    {
        ToolFixture f;
        f.both_attack(9, 0);
        pokebot::apply(f.game, attack(9));
        CHECK(f.theirs().active->damage_counters == 1 + 6);
    }
    {
        ToolFixture f;
        f.both_attack(9, 0);
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 1 + 5);
        f.check_cards();
    }
}

TEST_CASE("no Weakness, and an attack that needs 2 heads", "[protection]") {
    {
        ToolFixture f;
        f.both_attack(3, 10);
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 1 + 5);
        f.check_cards();
    }
    int happened = 0;
    for (int seed = 0; seed < 16; ++seed) {
        ToolFixture f;
        for (int i = 0; i < seed; ++i) {
            f.game.rng.coin_flip();
        }
        f.both_attack(11, 0);
        happened += f.mine().active->damage_counters == 5 ? 1 : 0;
        CHECK((f.mine().active->damage_counters == 0 || f.mine().active->damage_counters == 5));
    }
    CHECK(happened > 0);
    CHECK(happened < 8);
}

TEST_CASE("locks: no evolving from the hand, no Energy from the hand on the Defending Pokemon, none of your Pokemon attacking", "[protection]") {
    {
        ToolFixture f;
        pokebot::apply(f.game, attack(12));
        CHECK_FALSE(rules::can_evolve_from_hand(f.game, f.them));
        CHECK(rules::can_evolve_from_hand(f.game, f.me));
    }
    {
        ToolFixture f;
        test::put_in_hand(f.game, f.them, "TST-19");
        pokebot::apply(f.game, attack(13));
        const auto actions = pokebot::legal_actions(f.game);
        const auto attach_to = [&](pokebot::Slot slot) {
            return std::any_of(actions.begin(), actions.end(), [&](const Action& a) { return a.kind == ActionKind::AttachEnergy && a.target == slot; });
        };
        CHECK_FALSE(attach_to(kActiveSlot));
        CHECK(attach_to(pokebot::bench_slot(0)));
        f.check_cards();
    }
    {
        ToolFixture f;
        f.both_attack(16, 0);
        CHECK_FALSE(rules::can_attack(f.game, f.me, false));
        f.check_cards();
    }
}

TEST_CASE("at the end of the opponent's next turn, damage counters or a Knock Out", "[protection]") {
    {
        ToolFixture f;
        f.both_attack(14, 0);
        CHECK(f.theirs().active->damage_counters == 1 + 9);
        f.check_cards();
    }
    {
        ToolFixture f;
        const auto prizes = f.mine().prizes.size();
        f.both_attack(15, 0);
        CHECK(f.mine().prizes.size() == prizes - 1);
        f.check_cards();
    }
}

TEST_CASE("the opponent's Active Pokemon is Knocked Out once its damage reaches its HP", "[protection]") {
    ToolFixture f;
    const auto conditions = pokebot::compile_conditions(json::parse(R"([{"opponent_active_knocked_out": true}])"));
    CHECK_FALSE(pokebot::detail::holds_for(f.game, f.me, f.mine().active->id(), conditions));
    f.theirs().active->damage_counters = 30;
    CHECK(pokebot::detail::holds_for(f.game, f.me, f.mine().active->id(), conditions));
}
