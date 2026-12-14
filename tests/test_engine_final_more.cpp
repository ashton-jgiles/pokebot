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

namespace {

    CardDef with_ability(const char* id, const char* name, const char* passive, Trigger trigger = Trigger::None, const char* effects = "[]", bool active_only = false) {
        CardDef c = test::basic_pokemon(id, name, 100);
        pokebot::Ability ability;
        ability.name = "Power";
        ability.text = "test ability";
        ability.passive = json::parse(passive);
        ability.trigger = trigger;
        ability.effects = json::parse(effects);
        ability.once_per_turn = false;
        ability.active_only = active_only;
        c.abilities = {ability};
        c.attacks = {test::attack("Hit", {EnergyType::Colorless}, 10)};
        return c;
    }

    // TST-31 Moremon (300 HP, the attacks below). TST-32 Toxmon (Poison puts 5 more on the opponent's Pokemon while it's Active). TST-33 Holemon (2 counters
    // on the opponent's Pokemon that moves to their Bench). TST-34 Sandmon (at Checkup while Active, 2 counters on each of the opponent's Basic Pokemon).
    // TST-35 Dancemon (+40 HP to your Pokemon, not stacking). TST-36 Stopmon (Active Pokemon can't be healed). TST-37/38/39 Grass, Water and Colorless Energy.
    CardDB more_db() {
        using E = EnergyType;
        const auto with = [](const char* name, int damage, const char* effects) {
            auto a = test::attack(name, {E::Colorless}, damage);
            a.effects = json::parse(effects);
            return a;
        };
        CardDef more = test::basic_pokemon("TST-31", "Moremon", 300);
        more.attacks = {
            with("Hit", 50, "[]"),
            with("Spread", 0, R"([{"op": "attach_spread", "from": "deck_top", "look": 5, "any": true, "filter": {"kind": "energy", "type": "grass"}}])"),
            with("Pick", 0, R"([{"op": "search_deck", "count": 3, "filter": {"kind": "energy", "basic": true}, "different_types": true}])"),
            with("Reveal", 0,
                 R"([{"op": "reveal_deck", "count": 5, "filter": {"kind": "energy"}, "found_to": "discard", "rest_to": "deck"}, {"op": "set_damage", "per": 10, "for_each": {"of": "found"}}, {"op": "damage"}])"),
            with("Strip", 0, R"([{"op": "discard_attached", "each": true, "filter": {"kind": "energy"}}])"),
            with("Kiss", 0, R"([{"op": "lasting", "effect": "end_of_turn_discard", "on": "defending", "until": "opponents_next_turn"}])"),
            with("Bite", 0, R"([{"op": "lasting", "effect": "attach_counters", "on": "defending", "until": "opponents_next_turn", "amount": 8}])"),
            with("Win", 0, R"([{"op": "win_game"}])"),
            with("Leave", 10, R"([{"op": "damage"}, {"op": "discard_from_play", "on": "self"}])"),
            with("Poison", 0, R"([{"op": "special_condition", "condition": "poisoned"}])"),
            with("Mend", 0, R"([{"op": "heal_self", "amount": 30}])"),
            with("Daze", 0, R"([{"op": "special_condition", "condition": "confused", "count": 8}])"),
        };
        CardDB db;
        for (const auto& card :
             {more, with_ability("TST-32", "Toxmon", R"([{"modify": "poison_counters", "add": 5, "applies_to": "opponents", "if_active": true}])"),
              with_ability("TST-33", "Holemon", "[]", Trigger::OpponentToBench, R"([{"op": "counters_to", "on": "that", "count": 2}])"),
              with_ability("TST-34", "Sandmon", "[]", Trigger::Checkup, R"([{"op": "counters_to", "each": true, "count": 2, "target": {"stage": "basic"}}])", true),
              with_ability("TST-35", "Dancemon", R"([{"modify": "max_hp", "add": 40, "applies_to": "yours", "no_stack": true}])"),
              with_ability("TST-36", "Stopmon", R"([{"modify": "no_heal", "applies_to": "all", "target_active": true}])")}) {
            db.add(card);
        }
        db.add(test::basic_energy("TST-37", "Grass", E::Grass));
        db.add(test::basic_energy("TST-38", "Water", E::Water));
        db.add(test::basic_energy("TST-39", "Plain", E::Colorless));
        return db;
    }

    const pokebot::Decklist kMoreDeck = test::deck({{4, 31}, {2, 32}, {2, 33}, {2, 34}, {4, 35}, {2, 36}, {10, 37}, {10, 38}, {24, 39}});

    Action attack(std::uint8_t index) {
        return Action{ActionKind::Attack, pokebot::kNoCard, kActiveSlot, index};
    }

    std::vector<std::string> card_choices(const GameState& game) {
        std::vector<std::string> ids;
        for (const Action& action : pokebot::legal_actions(game)) {
            if (action.kind == ActionKind::ChooseCard) {
                ids.push_back(game.def(action.card).id);
            }
        }
        return ids;
    }

    std::size_t attached_energy(const pokebot::PlayerState& p) {
        std::size_t total = p.active ? p.active->energy.size() : 0;
        for (const pokebot::PokemonInPlay& pokemon : p.bench) {
            total += pokemon.energy.size();
        }
        return total;
    }

    // Turn 2. Both players have Moremon Active with 1 Energy; `them` has Moremon on the Bench.
    struct MoreFixture {
        CardDB db = more_db();
        CardTable table{db, kMoreDeck, kMoreDeck};
        GameState game = pokebot::new_game(table, 21);
        int me = 0;
        int them = 0;

        MoreFixture() {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            for (const int p : {me, them}) {
                test::set_active(game, p, "TST-31");
                test::clear_bench(game, p);
                test::attach_from_deck(game, p, kActiveSlot, "TST-39");
            }
            test::add_to_bench(game, them, "TST-31");
        }
        MoreFixture(const MoreFixture&) = delete;
        MoreFixture& operator=(const MoreFixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }
        pokebot::PlayerState& theirs() { return game.player(them); }

        void on_top(int player, const std::string& id) {
            game.player(player).deck.push_back(test::take_from_deck(game, player, id));
        }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

} // namespace

TEST_CASE("Energy found on top of the deck is attached one card at a time, to the Pokemon chosen for each", "[final]") {
    MoreFixture f;
    test::add_to_bench(f.game, f.me, "TST-35");
    f.on_top(f.me, "TST-37");
    f.on_top(f.me, "TST-37");
    const std::size_t deck = f.mine().deck.size();
    const std::size_t attached = attached_energy(f.mine());
    pokebot::apply(f.game, attack(1));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard, "TST-37"));
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard, "TST-37"));
    while (f.game.decision().kind == DecisionKind::ChooseCards) {
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseDone));
    }
    REQUIRE(f.game.decision().kind == DecisionKind::ChoosePokemon);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChoosePokemon, "", 1));
    REQUIRE(f.game.decision().kind == DecisionKind::ChoosePokemon);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChoosePokemon, "", kActiveSlot));
    while (!f.game.pending.empty() && f.game.decision().kind == DecisionKind::ChoosePokemon) {
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChoosePokemon));
    }
    const std::size_t taken = deck - f.mine().deck.size();
    CHECK(taken >= 2);
    CHECK(attached_energy(f.mine()) == attached + taken);
    CHECK(f.mine().bench[0].energy.size() >= 1);
    f.check_cards();
}

TEST_CASE("a search for Energy of different types offers no type already taken", "[final]") {
    MoreFixture f;
    pokebot::apply(f.game, attack(2));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseCards);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard, "TST-37"));
    auto ids = card_choices(f.game);
    CHECK(std::find(ids.begin(), ids.end(), "TST-37") == ids.end());
    CHECK(std::find(ids.begin(), ids.end(), "TST-38") != ids.end());
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard, "TST-38"));
    ids = card_choices(f.game);
    CHECK(ids == std::vector<std::string>{"TST-39"});
    f.check_cards();
}

TEST_CASE("revealing the top cards counts the matching ones, discards them and shuffles the rest back", "[final]") {
    MoreFixture f;
    for (int i = 0; i < 2; ++i) {
        f.on_top(f.me, "TST-35");
    }
    for (int i = 0; i < 3; ++i) {
        f.on_top(f.me, "TST-39");
    }
    const std::size_t deck = f.mine().deck.size();
    const std::size_t discard = f.mine().discard.size();
    pokebot::apply(f.game, attack(3));
    CHECK(f.theirs().active->damage_counters == 3);
    CHECK(f.mine().discard.size() == discard + 3);
    CHECK(f.mine().deck.size() == deck - 3);
    f.check_cards();
}

TEST_CASE("discarding the matching attached cards from all of the opponent's Pokemon", "[final]") {
    MoreFixture f;
    test::attach_from_deck(f.game, f.them, 1, "TST-37");
    const std::size_t discard = f.theirs().discard.size();
    pokebot::apply(f.game, attack(4));
    CHECK(attached_energy(f.theirs()) == 0);
    CHECK(f.theirs().discard.size() == discard + 2);
    f.check_cards();
}

TEST_CASE("the Defending Pokemon is discarded at the end of the opponent's next turn, with no Prize cards", "[final]") {
    MoreFixture f;
    const CardIndex defending = f.theirs().active->top();
    pokebot::apply(f.game, attack(5));
    REQUIRE(f.game.current_player == f.them);
    test::end_turns(f.game, 1);
    CHECK(f.theirs().discard.contains(defending));
    CHECK(f.mine().prizes.size() == 6);
    REQUIRE(f.game.decision().kind == DecisionKind::PromoteActive);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::Promote));
    CHECK(f.theirs().active);
    f.check_cards();
}

TEST_CASE("damage counters when the opponent attaches Energy from their hand to the Defending Pokemon", "[final]") {
    MoreFixture f;
    pokebot::apply(f.game, attack(6));
    REQUIRE(f.game.current_player == f.them);
    test::put_in_hand(f.game, f.them, "TST-39");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::AttachEnergy, "TST-39", kActiveSlot));
    CHECK(f.theirs().active->damage_counters == 8);
    f.check_cards();
}

TEST_CASE("winning the game by an effect, and discarding this Pokemon after its attack", "[final]") {
    {
        MoreFixture f;
        pokebot::apply(f.game, attack(7));
        CHECK(f.game.is_over());
        CHECK(f.game.result == (f.me == 0 ? pokebot::GameResult::Player0Wins : pokebot::GameResult::Player1Wins));
    }
    {
        MoreFixture f;
        test::add_to_bench(f.game, f.me, "TST-35");
        const CardIndex self = f.mine().active->top();
        pokebot::apply(f.game, attack(8));
        CHECK(f.theirs().active->damage_counters == 1);
        CHECK(f.mine().discard.contains(self));
        CHECK(f.mine().prizes.size() == 6);
        CHECK(f.theirs().prizes.size() == 6);
    }
}

TEST_CASE("Poison and Confusion with more damage counters", "[final]") {
    {
        MoreFixture f;
        pokebot::apply(f.game, attack(9));
        CHECK(f.theirs().active->damage_counters == 1);
        test::set_active(f.game, f.me, "TST-32");
        CHECK(pokebot::rules::poison_counters(f.game, *f.theirs().active) == 6);
    }
    {
        MoreFixture f;
        pokebot::apply(f.game, attack(11));
        CHECK(f.theirs().active->special.confused);
        CHECK(f.theirs().active->special.confusion == 8);
    }
}

TEST_CASE("triggers for the opponent's Pokemon moving to the Bench and for Pokemon Checkup", "[final]") {
    {
        MoreFixture f;
        test::add_to_bench(f.game, f.me, "TST-33");
        pokebot::apply(f.game, attack(0));
        REQUIRE(f.game.current_player == f.them);
        const CardIndex leaving = f.theirs().active->id();
        pokebot::apply(f.game, test::find_action(f.game, ActionKind::Retreat));
        for (int i = 0; i < 5 && f.game.decision().kind == DecisionKind::ChooseCards; ++i) {
            pokebot::apply(f.game, test::find_action(f.game, ActionKind::ChooseCard));
        }
        const pokebot::PokemonInPlay* moved = pokebot::detail::find_pokemon(f.game, leaving);
        REQUIRE(moved != nullptr);
        CHECK(moved->damage_counters == 7);
        f.check_cards();
    }
    {
        MoreFixture f;
        test::set_active(f.game, f.me, "TST-34");
        test::end_turns(f.game, 1);
        CHECK(f.theirs().active->damage_counters == 2);
        CHECK(f.theirs().bench[0].damage_counters == 2);
        f.check_cards();
    }
}

TEST_CASE("a passive that doesn't stack counts once, and a Pokemon that can't be healed", "[final]") {
    MoreFixture f;
    test::add_to_bench(f.game, f.me, "TST-35");
    CHECK(pokebot::rules::max_hp(f.game, *f.mine().active) == 340);
    test::add_to_bench(f.game, f.me, "TST-35");
    CHECK(pokebot::rules::max_hp(f.game, *f.mine().active) == 340);
    f.mine().active->damage_counters = 5;
    test::add_to_bench(f.game, f.me, "TST-36");
    pokebot::apply(f.game, attack(10));
    CHECK(f.mine().active->damage_counters == 5);
    f.check_cards();
}
