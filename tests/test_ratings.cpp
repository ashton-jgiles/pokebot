#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "harness/fitness/ratings.hpp"

using Catch::Approx;
using pokebot::AgentRating;
using pokebot::GameResult;
using pokebot::RatingTable;
using pokebot::RunAgent;
using pokebot::StoredGame;

namespace {

    RunAgent agent(const std::string& kind, const std::string& settings = "", const std::string& label = "0.1.0") {
        return RunAgent{kind, kind, settings.empty() ? kind : settings, label};
    }

    void play(std::vector<StoredGame>& games, const RunAgent& a, const RunAgent& b, int a_wins, int b_wins, int draws = 0) {
        const auto add = [&](GameResult result, bool a_first) {
            StoredGame game;
            game.data = "d1";
            game.agents = a_first ? std::array<RunAgent, 2>{a, b} : std::array<RunAgent, 2>{b, a};
            game.replay.result = result;
            games.push_back(game);
        };
        for (int k = 0; k < a_wins; ++k) {
            const bool a_first = k % 2 == 0;
            add(a_first ? GameResult::Player0Wins : GameResult::Player1Wins, a_first);
        }
        for (int k = 0; k < b_wins; ++k) {
            const bool a_first = k % 2 == 1;
            add(a_first ? GameResult::Player1Wins : GameResult::Player0Wins, a_first);
        }
        for (int k = 0; k < draws; ++k) {
            add(GameResult::Draw, k % 2 == 0);
        }
    }

    const AgentRating& find(const RatingTable& table, const std::string& kind) {
        for (const AgentRating& rating : table.agents) {
            if (rating.agent.kind == kind) {
                return rating;
            }
        }
        throw std::runtime_error("no agent " + kind);
    }

    double elo_of(double score) {
        return 400.0 * std::log10(score / (1.0 - score));
    }

} // namespace

TEST_CASE("two agents' ratings differ by the Elo of their score, with its interval", "[ratings]") {
    std::vector<StoredGame> games;
    play(games, agent("strong"), agent("ref", "reference settings"), 300, 100);
    const RatingTable table = pokebot::rate_agents(games, "reference settings");
    CHECK(table.games == 400);
    REQUIRE(table.agents.size() == 2);
    CHECK(table.agents[0].agent.kind == "strong");
    CHECK(table.agents[0].elo == Approx(elo_of(0.75)));
    const double sd = 1.0 / std::sqrt(400.0 * 0.75 * 0.25) * 400.0 / std::log(10.0);
    CHECK(table.agents[0].error == Approx(1.96 * sd));
    CHECK(table.agents[0].games == 400);
    CHECK(table.agents[0].points == 300.0);
    CHECK(table.agents[1].anchor);
    CHECK(table.agents[1].elo == 0.0);
    CHECK(table.agents[1].error == 0.0);
}

TEST_CASE("ratings from consistent results are the ratings that made them, and draws count a half", "[ratings]") {
    std::vector<StoredGame> games;
    const RunAgent a = agent("a");
    const RunAgent b = agent("b", "reference settings");
    const RunAgent c = agent("c");
    play(games, a, b, 70, 20, 10);
    play(games, b, c, 75, 25);
    play(games, a, c, 90, 10);
    const RatingTable table = pokebot::rate_agents(games, "reference settings");
    REQUIRE(table.agents.size() == 3);
    CHECK(find(table, "b").anchor);
    CHECK(find(table, "a").elo == Approx(elo_of(0.75)).margin(1e-6));
    CHECK(find(table, "c").elo == Approx(-elo_of(0.75)).margin(1e-6));
    CHECK(find(table, "a").points == 70.0 + 5.0 + 90.0);
    CHECK(table.agents[0].agent.kind == "a");
    CHECK(table.agents[2].agent.kind == "c");
}

TEST_CASE("an agent that only lost, only won or never met the rated ones isn't rated", "[ratings]") {
    std::vector<StoredGame> games;
    const RunAgent ref = agent("ismcts", "reference settings");
    play(games, agent("greedy"), ref, 40, 60);
    play(games, agent("random"), ref, 0, 50);
    play(games, agent("deep"), ref, 50, 0);
    play(games, agent("lonely1"), agent("lonely2"), 5, 5);
    play(games, ref, ref, 3, 3);
    const RatingTable table = pokebot::rate_agents(games, "reference settings");
    CHECK(table.games == 100 + 50 + 50 + 10);
    CHECK(find(table, "ismcts").rated);
    CHECK(find(table, "greedy").rated);
    CHECK(find(table, "greedy").elo == Approx(elo_of(0.4)));
    CHECK_FALSE(find(table, "random").rated);
    CHECK(find(table, "random").why == "lost every game against the rated agents");
    CHECK_FALSE(find(table, "deep").rated);
    CHECK(find(table, "deep").why == "won every game against the rated agents");
    CHECK_FALSE(find(table, "lonely1").rated);
    CHECK(find(table, "lonely1").why == "played none of the rated agents");
    CHECK(table.agents[0].rated);
    CHECK(table.agents[1].rated);
    CHECK_FALSE(table.agents[2].rated);
}

TEST_CASE("without the reference agent, the most-played agent is at 0, and labels tell agents apart", "[ratings]") {
    std::vector<StoredGame> games;
    const RunAgent old_one = agent("ismcts", "", "old");
    const RunAgent new_one = agent("ismcts", "", "new");
    play(games, new_one, old_one, 60, 40);
    play(games, agent("greedy"), old_one, 30, 70);
    const RatingTable table = pokebot::rate_agents(games, "reference settings");
    REQUIRE(table.agents.size() == 3);
    const AgentRating& at_zero = table.agents[1];
    CHECK(at_zero.anchor);
    CHECK(at_zero.agent.label == "old");
    CHECK(table.agents[0].agent.label == "new");
    CHECK(table.agents[0].elo == Approx(elo_of(0.6)));
    CHECK(pokebot::rate_agents({}, "reference settings").agents.empty());
}
