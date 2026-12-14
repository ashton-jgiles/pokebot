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
using pokebot::Trigger;
using pokebot::rules::EffectSource;

namespace {

    CardDef powered(const char* id, const char* name, const char* passive, Trigger trigger = Trigger::None, const char* effects = "[]", const char* conditions = "[]",
                    bool no_stack = false) {
        CardDef c = test::basic_pokemon(id, name, 300);
        pokebot::Ability ability;
        ability.name = "Power";
        ability.text = "test ability";
        ability.passive = json::parse(passive);
        ability.trigger = trigger;
        ability.effects = json::parse(effects);
        ability.requirements = json::parse(conditions);
        ability.once_per_turn = false;
        ability.no_stack = no_stack;
        c.abilities = {ability};
        c.attacks = {test::attack("Hit", {EnergyType::Colorless}, 10)};
        return c;
    }

    // TST-41 Bigmon (300 HP, the attacks below). TST-42 Shellmon (prevents damage of 200 or more). TST-43 Paymon (2 counters on the Attacking Pokemon when it's
    // damaged). TST-44 Groupmon (3 counters on the Attacking Pokemon when your Active Bigmon is damaged). TST-45 Darkmon (4 counters on the opponent's Pokemon
    // that evolves, not stacking). TST-46 Evomon (Stage 1 from Bigmon). TST-47 Watchmon (damage counters can't be moved). TST-48 Guardmon (prevents the effects
    // of the opponent's Abilities). TST-49 Plain Energy. TST-50 Hidemon (prevents the effects of the opponent's attacks and Abilities). TST-51 Benchmon.
    CardDB third_db() {
        using E = EnergyType;
        const auto with = [](const char* name, int damage, const char* effects) {
            auto a = test::attack(name, {E::Colorless}, damage);
            a.effects = json::parse(effects);
            return a;
        };
        CardDef big = test::basic_pokemon("TST-41", "Bigmon", 300);
        big.attacks = {
            with("Hit", 50, "[]"),
            with("Double", 0, R"([{"op": "multiply_counters", "each": true, "factor": 2}])"),
            with("Focus", 0, R"([{"op": "lasting", "effect": "base_damage", "amount": 240, "attack": "Big", "until": "your_next_turn"}])"),
            with("Big", 10, "[]"),
            with("Blaze", 100, R"([{"op": "damage"}, {"op": "lasting", "effect": "cant_use_attack", "until": "leaves_active"}])"),
            with("Amarys", 0, R"([{"op": "draw", "count": 4}, {"op": "lasting", "effect": "end_of_turn_discard_hand", "on": "player", "amount": 5, "until": "this_turn"}])"),
            with("Hit200", 200, "[]"),
            with("Hit190", 190, "[]"),
            with("Order", 0, R"([{"op": "reorder_top", "count": 3}])"),
            with("Prizes", 0, R"([{"op": "prizes_to_deck"}])"),
        };
        CardDB db;
        for (const auto& card :
             {big, powered("TST-42", "Shellmon", R"([{"modify": "prevent_damage", "at_least": 200}])"),
              powered("TST-43", "Paymon", "[]", Trigger::AnyDamagedByAttack, R"([{"op": "counters_to", "on": "active", "count": 2}])", R"([{"that_is_self": true}])"),
              powered("TST-44", "Groupmon", "[]", Trigger::AnyDamagedByAttack, R"([{"op": "counters_to", "on": "active", "count": 3}])",
                      R"([{"that_is": {"name": "Bigmon"}}, {"that_active": true}])"),
              powered("TST-45", "Darkmon", "[]", Trigger::OpponentEvolved, R"([{"op": "counters_to", "on": "that", "count": 4}])", "[]", true),
              test::evolution("TST-46", "Evomon", pokebot::Stage::Stage1, "Bigmon", 300),
              powered("TST-47", "Watchmon", R"([{"modify": "no_counter_moves", "applies_to": "all"}])"),
              powered("TST-48", "Guardmon", R"([{"modify": "prevent_effects", "only_abilities": true}])")}) {
            db.add(card);
        }
        db.add(test::basic_energy("TST-49", "Plain", E::Colorless));
        db.add(powered("TST-50", "Hidemon", R"([{"modify": "prevent_effects", "abilities": true}])"));
        db.add(test::basic_pokemon("TST-51", "Benchmon", 300));
        return db;
    }

    const pokebot::Decklist kThirdDeck = test::deck({{4, 41}, {2, 42}, {2, 43}, {2, 44}, {4, 45}, {4, 46}, {2, 47}, {2, 48}, {32, 49}, {2, 50}, {4, 51}});

    Action attack(std::uint8_t index) {
        return Action{ActionKind::Attack, pokebot::kNoCard, kActiveSlot, index};
    }

    // Turn 2. Both players have Bigmon Active with 1 Energy; `them` has Benchmon on the Bench.
    struct ThirdFixture {
        CardDB db = third_db();
        CardTable table{db, kThirdDeck, kThirdDeck};
        GameState game = pokebot::new_game(table, 31);
        int me = 0;
        int them = 0;

        ThirdFixture() {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            for (const int p : {me, them}) {
                test::set_active(game, p, "TST-41");
                test::clear_bench(game, p);
                test::attach_from_deck(game, p, kActiveSlot, "TST-49");
            }
            test::add_to_bench(game, them, "TST-51");
        }
        ThirdFixture(const ThirdFixture&) = delete;
        ThirdFixture& operator=(const ThirdFixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }
        pokebot::PlayerState& theirs() { return game.player(them); }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

} // namespace

TEST_CASE("doubling the damage counters on each of the opponent's Pokemon", "[final]") {
    ThirdFixture f;
    f.theirs().active->damage_counters = 3;
    f.theirs().bench[0].damage_counters = 2;
    pokebot::apply(f.game, attack(1));
    CHECK(f.theirs().active->damage_counters == 6);
    CHECK(f.theirs().bench[0].damage_counters == 4);
    f.check_cards();
}

TEST_CASE("a base damage set for the next turn, and an attack that can't be used until the Pokemon leaves the Active Spot", "[final]") {
    {
        ThirdFixture f;
        pokebot::apply(f.game, attack(2));
        test::end_turns(f.game, 1);
        REQUIRE(f.game.current_player == f.me);
        pokebot::apply(f.game, attack(3));
        CHECK(f.theirs().active->damage_counters == 24);
        f.check_cards();
    }
    {
        ThirdFixture f;
        test::add_to_bench(f.game, f.me, "TST-51");
        const CardIndex blazing = f.mine().active->id();
        pokebot::apply(f.game, attack(4));
        test::end_turns(f.game, 1);
        REQUIRE(f.game.current_player == f.me);
        CHECK_FALSE(pokebot::rules::can_use_attack(f.game, *f.mine().active, 4));
        CHECK(pokebot::rules::can_use_attack(f.game, *f.mine().active, 0));
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::Retreat));
        for (int i = 0; i < 5 && f.game.decision().kind == DecisionKind::ChooseCards; ++i) {
            pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard));
        }
        const pokebot::PokemonInPlay* benched = pokebot::detail::find_pokemon(f.game, blazing);
        REQUIRE(benched != nullptr);
        CHECK(pokebot::rules::can_use_attack(f.game, *benched, 4));
        f.check_cards();
    }
}

TEST_CASE("a hand of 5 or more cards is discarded at the end of the turn", "[final]") {
    ThirdFixture f;
    const std::size_t hand = f.mine().hand.size();
    const std::size_t discard = f.mine().discard.size();
    pokebot::apply(f.game, attack(5));
    REQUIRE(f.game.current_player == f.them);
    CHECK(f.mine().hand.empty());
    CHECK(f.mine().discard.size() == discard + hand + 4);
    f.check_cards();
}

TEST_CASE("damage of 200 or more is prevented, and less is not", "[final]") {
    {
        ThirdFixture f;
        test::set_active(f.game, f.them, "TST-42");
        pokebot::apply(f.game, attack(6));
        CHECK(f.theirs().active->damage_counters == 0);
        f.check_cards();
    }
    {
        ThirdFixture f;
        test::set_active(f.game, f.them, "TST-42");
        pokebot::apply(f.game, attack(7));
        CHECK(f.theirs().active->damage_counters == 19);
        f.check_cards();
    }
}

TEST_CASE("Abilities that answer the damaged Pokemon itself, or another Active Pokemon", "[final]") {
    {
        ThirdFixture f;
        test::set_active(f.game, f.them, "TST-43");
        pokebot::apply(f.game, attack(0));
        CHECK(f.mine().active->damage_counters == 2);
        f.check_cards();
    }
    {
        ThirdFixture f;
        test::add_to_bench(f.game, f.them, "TST-44");
        pokebot::apply(f.game, attack(0));
        CHECK(f.theirs().active->damage_counters == 5);
        CHECK(f.mine().active->damage_counters == 3);
        f.check_cards();
    }
}

TEST_CASE("an Ability that doesn't stack answers the opponent's evolving once", "[final]") {
    ThirdFixture f;
    test::add_to_bench(f.game, f.me, "TST-45");
    test::add_to_bench(f.game, f.me, "TST-45");
    test::end_turns(f.game, 1);
    REQUIRE(f.game.current_player == f.them);
    test::put_in_hand(f.game, f.them, "TST-46");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::Evolve, "TST-46", kActiveSlot));
    CHECK(f.theirs().active->damage_counters == 4);
    f.check_cards();
}

TEST_CASE("damage counters that can't be moved, and effects prevented by source", "[final]") {
    ThirdFixture f;
    CHECK_FALSE(pokebot::rules::counter_moves_blocked(f.game));
    test::add_to_bench(f.game, f.me, "TST-47");
    CHECK(pokebot::rules::counter_moves_blocked(f.game));
    test::set_active(f.game, f.them, "TST-48");
    CHECK(pokebot::rules::effects_prevented(f.game, *f.theirs().active, EffectSource::Ability));
    CHECK_FALSE(pokebot::rules::effects_prevented(f.game, *f.theirs().active, EffectSource::Attack));
    test::set_active(f.game, f.them, "TST-50");
    CHECK(pokebot::rules::effects_prevented(f.game, *f.theirs().active, EffectSource::Ability));
    CHECK(pokebot::rules::effects_prevented(f.game, *f.theirs().active, EffectSource::Attack));
    f.check_cards();
}

TEST_CASE("the top cards of the deck are put back, and the Prize cards are swapped for the top of the deck", "[final]") {
    {
        ThirdFixture f;
        const std::size_t deck = f.mine().deck.size();
        std::vector<CardIndex> top(f.mine().deck.end() - 3, f.mine().deck.end());
        std::sort(top.begin(), top.end());
        pokebot::apply(f.game, attack(8));
        for (int i = 0; i < 5 && f.game.current_player == f.me && f.game.decision().kind == DecisionKind::ChooseCards; ++i) {
            pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard));
        }
        REQUIRE(f.game.current_player == f.them);
        REQUIRE(f.mine().deck.size() == deck);
        std::vector<CardIndex> after(f.mine().deck.end() - 3, f.mine().deck.end());
        std::sort(after.begin(), after.end());
        CHECK(after == top);
        f.check_cards();
    }
    {
        ThirdFixture f;
        const std::size_t deck = f.mine().deck.size();
        pokebot::apply(f.game, attack(9));
        CHECK(f.mine().prizes.size() == 6);
        CHECK(f.mine().deck.size() == deck);
        f.check_cards();
    }
}
