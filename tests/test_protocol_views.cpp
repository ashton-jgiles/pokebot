#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "agents/random/random_agent.hpp"
#include "engine/describe/describe.hpp"
#include "engine/engine.hpp"
#include "engine/observation/observation.hpp"
#include "harness/match.hpp"
#include "protocol/views.hpp"
#include "support/real_decks.hpp"
#include "support/test_game.hpp"

using pokebot::Action;
using pokebot::ActionKind;
using pokebot::CardDef;
using pokebot::CardKind;
using pokebot::CardTable;
using pokebot::DecisionKind;
using pokebot::GameResult;
using pokebot::GameState;
using pokebot::Observation;
using pokebot::observe;
using pokebot::RootChoice;
using pokebot::TurnPhase;
using pokebot::protocol::Json;

namespace {

    GameState played(const CardTable& table, std::size_t actions) {
        GameState game = pokebot::new_game(table, 7);
        pokebot::BiasedRandomAgent agent(7);
        for (std::size_t i = 0; i < actions && !game.is_over(); ++i) {
            const auto legal = pokebot::legal_actions(game);
            pokebot::apply_legal(game, pokebot::ask(agent, game, legal));
        }
        return game;
    }

    const CardDef* find_card(const CardTable& table, CardKind kind, bool with_attacks) {
        for (std::size_t i = 0; i < pokebot::kMaxCards; ++i) {
            const CardDef& def = table.def(static_cast<pokebot::CardIndex>(i));
            if (def.kind == kind && (!with_attacks || !def.attacks.empty())) {
                return &def;
            }
        }
        return nullptr;
    }

} // namespace

TEST_CASE("every kind has a name", "[protocol]") {
    using pokebot::protocol::to_string;
    CHECK(to_string(ActionKind::ChooseTurnOrder) == "choose_turn_order");
    CHECK(to_string(ActionKind::DiscardBenched) == "discard_benched");
    CHECK(to_string(DecisionKind::ChooseTurnOrder) == "choose_turn_order");
    CHECK(to_string(DecisionKind::DiscardBenched) == "discard_benched");
    CHECK(to_string(TurnPhase::Checkup) == "checkup");
    CHECK(to_string(GameResult::Draw) == "draw");
    CHECK(pokebot::to_string(CardKind::Energy) == "energy");
}

TEST_CASE("a card's view has its facts and text, with where the text is from", "[protocol]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    const CardTable table(real->db, real->deck("dragapult"), real->deck("basic-box"));
    const pokebot::protocol::ImportedText text;
    const CardDef* pokemon = find_card(table, CardKind::Pokemon, true);
    REQUIRE(pokemon != nullptr);
    const Json view = pokebot::protocol::card_view(*pokemon, text);
    CHECK(view["id"] == pokemon->id);
    CHECK(view["kind"] == "pokemon");
    CHECK(view["hp"] == pokemon->hp);
    CHECK(view["attacks"].size() == pokemon->attacks.size());
    CHECK(view["attacks"][0]["name"] == pokemon->attacks[0].name);
    CHECK(view["attacks"][0]["text"] == pokemon->attacks[0].text);
    CHECK(view["text_source"] == "imported");

    const CardDef* trainer = find_card(table, CardKind::Trainer, false);
    REQUIRE(trainer != nullptr);
    const Json trainer_view = pokebot::protocol::card_view(*trainer, text);
    CHECK(trainer_view["kind"] == "trainer");
    CHECK_FALSE(trainer_view.contains("hp"));
    CHECK(trainer_view["text"] == trainer->text);
}

TEST_CASE("Tera, Ancient and Future show on a card's view and on a Pokemon in play", "[protocol]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    const pokebot::protocol::ImportedText text;
    const Json tera = pokebot::protocol::card_view(real->db.at("TWM-64"), text);
    CHECK(tera["rules"]["tera"] == true);
    CHECK(tera["tags"] == Json::array());
    CHECK(pokebot::protocol::card_view(real->db.at("TEF-123"), text)["tags"] == Json::array({"ancient"}));
    CHECK(pokebot::protocol::card_view(real->db.at("TEF-81"), text)["tags"] == Json::array({"future"}));

    const pokebot::Decklist list{{
        {4, "Wellspring Mask Ogerpon ex", "TWM", 64},
        {4, "Raging Bolt ex", "TEF", 123},
        {4, "Iron Crown ex", "TEF", 81},
        {48, "Psychic Energy", "MEE", 13},
    }};
    const CardTable table(real->db, list, list);
    GameState game = pokebot::new_game(table, 3);
    test::play_setup(game);
    test::prizes_of_energy(game, 0, "MEE-13");
    test::set_active(game, 0, "TWM-64");
    test::clear_bench(game, 0);
    test::add_to_bench(game, 0, "TEF-123");
    test::add_to_bench(game, 0, "TEF-81");
    pokebot::detail::note_visible(game);
    for (int viewer = 0; viewer < pokebot::kPlayers; ++viewer) {
        const Json view = pokebot::protocol::observation_view(observe(game, viewer));
        const Json& side = view["players"][std::size_t{0}];
        REQUIRE(side["active"].is_object());
        REQUIRE(side["bench"].size() == 2);
        CHECK(side["active"]["marks"] == Json::array({"tera"}));
        CHECK(side["bench"][0]["marks"] == Json::array({"ancient"}));
        CHECK(side["bench"][1]["marks"] == Json::array({"future"}));
    }
}

TEST_CASE("the view shows the opponent's hand only as far as the viewer knows it", "[protocol]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    const CardTable table(real->db, real->deck("dragapult"), real->deck("basic-box"));
    const GameState game = played(table, 40);
    for (int viewer = 0; viewer < pokebot::kPlayers; ++viewer) {
        const Observation observation = observe(game, viewer);
        const Json view = pokebot::protocol::observation_view(observation);
        const int other = pokebot::opponent_of(viewer);
        CHECK(view["viewer"] == viewer);
        CHECK(view["players"][static_cast<std::size_t>(viewer)]["hand"].size() == game.player(viewer).hand.size());
        CHECK(view["players"][static_cast<std::size_t>(other)]["hand"].size() == observation.player(other).hand.size());
        CHECK(view["players"][static_cast<std::size_t>(other)]["hand_size"] == game.player(other).hand.size());
        CHECK(view["decision"]["text"] == pokebot::describe_decision(observation));
    }
}

TEST_CASE("actions, events and analysis carry the engine's own descriptions, and analysis a win chance", "[protocol]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    const CardTable table(real->db, real->deck("dragapult"), real->deck("basic-box"));
    const GameState game = played(table, 20);
    REQUIRE_FALSE(game.is_over());
    const int player = game.decision().player;
    const Observation observation = observe(game, player);
    const auto legal = pokebot::legal_actions(game);

    const Json actions = pokebot::protocol::actions_view(observation, legal);
    REQUIRE(actions.size() == legal.size());
    for (std::size_t i = 0; i < legal.size(); ++i) {
        CHECK(actions[i]["text"] == pokebot::describe(observation, legal[i]));
        CHECK(actions[i]["kind"] == pokebot::protocol::to_string(legal[i].kind));
    }

    GameState after = game;
    pokebot::apply_legal(after, legal.front());
    for (int viewer = 0; viewer < pokebot::kPlayers; ++viewer) {
        const Json event = pokebot::protocol::event_view(game, legal.front(), after, viewer);
        CHECK(event["type"] == "action");
        CHECK(event["player"] == player);
        CHECK(event["text"] == pokebot::describe(game, legal.front(), after, viewer));
    }

    const std::vector<RootChoice> choices{RootChoice{pokebot::Plan{{legal.front()}}, 12, 0.25}, RootChoice{pokebot::Plan{{legal.back()}}, 0, 0.0}};
    const Json analysis = pokebot::protocol::analysis_view(observation, choices);
    REQUIRE(analysis["plans"].size() == 2);
    CHECK(analysis["plans"][0]["visits"] == 12);
    CHECK(analysis["plans"][0]["mean"] == 0.25);
    CHECK(analysis["plans"][0]["win_chance"].get<double>() == Catch::Approx(0.625));
    CHECK(analysis["plans"][1]["win_chance"].is_null());
    CHECK(analysis["plans"][0]["actions"][0] == pokebot::describe(observation, legal.front()));
}
