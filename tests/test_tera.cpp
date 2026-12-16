#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "cards/db/card_db.hpp"
#include "engine/engine.hpp"
#include "engine/invariants/invariants.hpp"
#include "engine/rules/rules.hpp"
#include "support/real_decks.hpp"
#include "support/test_game.hpp"

using pokebot::Action;
using pokebot::ActionKind;
using pokebot::CardDef;
using pokebot::CardKind;
using pokebot::CardTable;
using pokebot::DecisionKind;
using pokebot::GameState;
using pokebot::kActiveSlot;
namespace rules = pokebot::rules;

namespace {

    const pokebot::Decklist kList{{
        {4, "Hop's Zacian ex", "JTG", 186},
        {4, "Wellspring Mask Ogerpon ex", "TWM", 64},
        {4, "Latias ex", "SSP", 76},
        {4, "Area Zero Underdepths", "SCR", 131},
        {44, "Psychic Energy", "MEE", 13},
    }};

    const std::string kZacian = "JTG-186";
    const std::string kOgerpon = "TWM-64";
    const std::string kLatias = "SSP-76";
    const std::string kAreaZero = "SCR-131";
    const std::string kEnergy = "MEE-13";

    Action insta_strike() {
        return Action{ActionKind::Attack, pokebot::kNoCard, kActiveSlot, 0};
    }

    Action choose_benched(std::size_t index) {
        return Action{ActionKind::ChoosePokemon, pokebot::kNoCard, pokebot::bench_slot(index), 0};
    }

    struct Fixture {
        CardTable table;
        GameState game;
        int me = 0;
        int them = 0;

        explicit Fixture(const test::RealDecks& real) : table(real.db, kList, kList), game(pokebot::new_game(table, 14)) {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            for (const int p : {me, them}) {
                test::prizes_of_energy(game, p, kEnergy);
            }
            test::set_active(game, me, kZacian);
            test::clear_bench(game, me);
            test::attach_from_deck(game, me, kActiveSlot, kEnergy);
            test::set_active(game, them, kOgerpon);
            test::clear_bench(game, them);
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

TEST_CASE("the real Wellspring Mask Ogerpon ex is Tera, through its reprint link", "[tera]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    CHECK(real->db.at(kOgerpon).rules.tera);
    CHECK(real->db.at(kOgerpon).rules.ex);
    CHECK_FALSE(real->db.at(kZacian).rules.tera);
    CHECK_FALSE(real->db.at(kLatias).rules.tera);
}

TEST_CASE("Insta-Strike damages an Active Tera Pokemon but not a Benched one", "[tera]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    for (const std::size_t target : {std::size_t{0}, std::size_t{1}}) {
        Fixture f(*real);
        test::add_to_bench(f.game, f.them, kOgerpon);
        test::add_to_bench(f.game, f.them, kLatias);
        pokebot::apply(f.game, insta_strike());
        REQUIRE(f.game.decision().kind == DecisionKind::ChoosePokemon);
        pokebot::apply(f.game, choose_benched(target));
        REQUIRE(f.theirs().active);
        CHECK(f.theirs().active->damage_counters == 3);
        CHECK(f.theirs().bench[0].damage_counters == 0);
        CHECK(f.theirs().bench[1].damage_counters == (target == 1 ? 3 : 0));
        f.check_cards();
    }
}

TEST_CASE("Area Zero Underdepths: 8 spaces with the real Tera card, back to 5 when it's Knocked Out", "[tera]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    Fixture f(*real);
    f.theirs().stadium = test::take_from_deck(f.game, f.them, kAreaZero);
    for (const std::string& id : {kLatias, kLatias, kLatias, kLatias, kZacian, kZacian, kZacian}) {
        test::add_to_bench(f.game, f.them, id);
    }
    REQUIRE(f.theirs().bench.size() == 7);
    CHECK(rules::bench_size(f.game, f.them) == 8);
    CHECK(rules::bench_size(f.game, f.me) == 5);
    CHECK(pokebot::check_invariants(f.game).empty());

    f.theirs().active->damage_counters = 18;
    pokebot::apply(f.game, insta_strike());
    REQUIRE(f.game.decision().kind == DecisionKind::ChoosePokemon);
    pokebot::apply(f.game, choose_benched(0));

    bool discarded = false;
    for (int step = 0; step < 20 && !f.game.is_over() && f.game.decision().kind != DecisionKind::MainPhase; ++step) {
        if (f.game.decision().kind == DecisionKind::DiscardBenched) {
            discarded = true;
            CHECK(f.game.decision().player == f.them);
        }
        pokebot::apply(f.game, pokebot::legal_actions(f.game).front());
    }
    REQUIRE(f.game.decision().kind == DecisionKind::MainPhase);
    CHECK(discarded);
    CHECK(f.mine().prizes.size() == 4);
    REQUIRE(f.theirs().active);
    CHECK(f.theirs().bench.size() <= 5);
    CHECK(rules::bench_size(f.game, f.them) == 5);
    f.check_cards();
}

TEST_CASE("the real pool's Tera, Ancient and Future marks are consistent", "[tera]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    std::vector<std::string> problems;
    for (const std::string& id : real->db.ids()) {
        const CardDef& card = real->db.at(id);
        if (card.rules.tera && (card.kind != CardKind::Pokemon || !card.rules.ex || card.rules.mega)) {
            problems.push_back(id + " is Tera but not a non-Mega Pokemon ex");
        }
        if (card.ancient && card.future) {
            problems.push_back(id + " is both Ancient and Future");
        }
        if ((card.ancient || card.future) && card.kind == CardKind::Energy) {
            problems.push_back(id + " is an Ancient or Future Energy");
        }
    }

    const std::filesystem::path root = POKEBOT_SOURCE_DIR;
    for (const std::filesystem::path& file : pokebot::card_files(root / "data/cards/generated")) {
        std::ifstream in(file);
        const nlohmann::json card = nlohmann::json::parse(in);
        const std::string same_as = card.value("same_as", "");
        if (same_as.empty() || real->db.find(same_as) == nullptr) {
            continue;
        }
        const CardDef& reprint = real->db.at(card.at("id").get<std::string>());
        const CardDef& linked = real->db.at(same_as);
        if (reprint.rules.tera != linked.rules.tera || reprint.ancient != linked.ancient || reprint.future != linked.future) {
            problems.push_back(reprint.id + " differs from " + same_as + " in Tera, Ancient or Future");
        }
    }

    for (const std::string& problem : problems) {
        UNSCOPED_INFO(problem);
    }
    CHECK(problems.empty());
}
