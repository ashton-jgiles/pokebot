#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "agents/flat_mc/deck_model.hpp"
#include "agents/random/random_agent.hpp"
#include "harness/fitness/calibration.hpp"
#include "harness/match.hpp"
#include "support/real_decks.hpp"

using Catch::Approx;
using pokebot::CalibrationMap;
using pokebot::CalibrationPoint;
using pokebot::CalibrationRefs;

namespace {

    CalibrationPoint point(double mean, double result, std::uint64_t seed = 0) {
        CalibrationPoint p;
        p.seed = seed;
        p.mean = mean;
        p.result = result;
        return p;
    }

    CalibrationRefs refs(const std::vector<CalibrationPoint>& points) {
        CalibrationRefs out;
        for (const CalibrationPoint& p : points) {
            out.push_back(&p);
        }
        return out;
    }

    std::vector<CalibrationPoint> made_by(const CalibrationMap& map, std::uint64_t seeds) {
        std::vector<CalibrationPoint> points;
        for (std::uint64_t seed = 0; seed < seeds; ++seed) {
            for (int i = 0; i < 40; ++i) {
                const double mean = -0.95 + 1.9 * static_cast<double>((static_cast<int>(seed) * 7 + i * 13) % 97) / 96.0;
                points.push_back(point(mean, map.chance(mean), seed));
            }
        }
        return points;
    }

} // namespace

TEST_CASE("the raw map is (1 + mean) / 2, and a map's chance rises with the mean", "[calibration]") {
    const CalibrationMap raw;
    CHECK(raw.chance(0.0) == Approx(0.5));
    CHECK(raw.chance(0.6) == Approx(0.8));
    CHECK(raw.chance(-0.6) == Approx(0.2));
    CHECK(raw.chance(1.0) == Approx(0.9995));
    CHECK(raw.chance(-1.0) == Approx(0.0005));
    const CalibrationMap map{0.6, 0.1};
    double last = 0.0;
    for (int i = -10; i <= 10; ++i) {
        const double chance = map.chance(i / 10.0);
        CHECK(chance > last);
        CHECK(chance < 1.0);
        last = chance;
    }
}

TEST_CASE("a fit recovers the map that made the results", "[calibration]") {
    const CalibrationMap truth{0.6, 0.1};
    const std::vector<CalibrationPoint> points = made_by(truth, 20);
    const CalibrationMap fitted = pokebot::fit_calibration(refs(points));
    CHECK(fitted.slope == Approx(0.6).margin(1e-6));
    CHECK(fitted.offset == Approx(0.1).margin(1e-6));
    CHECK(pokebot::fit_calibration({}).slope == 1.0);
}

TEST_CASE("a score has the log loss, the Brier score and the calibration error over bins of the shown chance", "[calibration]") {
    const std::vector<CalibrationPoint> points{point(0.0, 1.0), point(0.0, 0.0), point(0.0, 1.0), point(0.0, 1.0)};
    const auto score = pokebot::score_calibration(refs(points), [](const CalibrationPoint&) { return 0.5; });
    CHECK(score.positions == 4);
    CHECK(score.log_loss == Approx(std::log(2.0)));
    CHECK(score.brier == Approx(0.25));
    CHECK(score.bins[5].positions == 4);
    CHECK(score.bins[5].shown == Approx(0.5));
    CHECK(score.bins[5].won == Approx(0.75));
    CHECK(score.error == Approx(0.25));
}

TEST_CASE("calibrate fits on held-out seeds and finds the raw map too sure", "[calibration]") {
    const std::vector<CalibrationPoint> points = made_by(CalibrationMap{0.5, 0.0}, 50);
    const pokebot::CalibrationReport report = pokebot::calibrate(points);
    CHECK(report.positions == static_cast<long long>(points.size()));
    CHECK(report.map.slope == Approx(0.5).margin(1e-6));
    CHECK(report.fitted.log_loss < report.raw.log_loss);
    CHECK(report.fitted.error < report.raw.error);
    CHECK(report.loss_change < -2.0 * report.loss_change_error);
    CHECK(report.loss_change == Approx(report.fitted.log_loss - report.raw.log_loss));
}

TEST_CASE("on the real decks, the lab searches each position from its player's view, the same on any number of threads", "[calibration]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    const std::filesystem::path root = POKEBOT_SOURCE_DIR;
    const pokebot::ArchetypeLibrary library = pokebot::ArchetypeLibrary::load(root / "data/archetypes", real->db);
    const pokebot::DeckModel model(library);
    std::vector<pokebot::Replay> games;
    for (std::uint64_t seed = 1; seed <= 2; ++seed) {
        const pokebot::CardTable table(real->db, real->deck("dragapult"), real->deck("basic-box"));
        pokebot::BiasedRandomAgent first(seed * 2);
        pokebot::BiasedRandomAgent second(seed * 2 + 1);
        const auto record = pokebot::play_game(table, seed, first, second);
        pokebot::Replay replay;
        replay.seed = seed;
        replay.players[0] = {"dragapult.txt", "biased", real->deck("dragapult")};
        replay.players[1] = {"basic-box.txt", "biased", real->deck("basic-box")};
        replay.actions = record.moves;
        replay.result = record.result;
        games.push_back(replay);
    }
    pokebot::IsMctsOptions options;
    options.iterations = 8;
    options.macros.searcher_budget = 60;
    options.macros.searcher_plans = 4;
    options.macros.opponent_budget = 15;
    options.macros.opponent_plans = 2;
    const std::vector<CalibrationPoint> one = pokebot::calibration_points(real->db, model, games, options, 1);
    const std::vector<CalibrationPoint> two = pokebot::calibration_points(real->db, model, games, options, 2);
    REQUIRE(!one.empty());
    REQUIRE(one.size() == two.size());
    for (std::size_t i = 0; i < one.size(); ++i) {
        CHECK(one[i].action == two[i].action);
        CHECK(one[i].mean == two[i].mean);
        CHECK(one[i].mean >= -1.0);
        CHECK(one[i].mean <= 1.0);
        CHECK(one[i].visits >= 1);
        CHECK(one[i].visits <= 8);
        CHECK((one[i].result == 0.0 || one[i].result == 0.5 || one[i].result == 1.0));
        CHECK(one[i].evaluation >= -1.0);
        CHECK(one[i].evaluation <= 1.0);
        CHECK(one[i].seed == games[one[i].game].seed);
    }
}

TEST_CASE("the chosen map is the raw one, kept in B3's file", "[calibration]") {
    const CalibrationMap chosen = pokebot::chosen_calibration();
    CHECK(chosen == CalibrationMap{});
    CHECK(pokebot::load_calibration(std::filesystem::path(POKEBOT_SOURCE_DIR) / "data/calibration/b3/map.txt") == chosen);
}

TEST_CASE("a map file needs a slope and an offset, each once with one number", "[calibration]") {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "pokebot-calibration-map.txt";
    const auto with = [&](const std::string& text) {
        std::ofstream(path, std::ios::binary) << text;
        return path;
    };
    CHECK(pokebot::load_calibration(with("offset -0.5\r\n\r\nslope 0.75\r\n")) == CalibrationMap{.slope = 0.75, .offset = -0.5});
    CHECK_THROWS(pokebot::load_calibration(with("slope 1\n")));
    CHECK_THROWS(pokebot::load_calibration(with("slope 1\noffset 0\nslope 2\n")));
    CHECK_THROWS(pokebot::load_calibration(with("slope 1\noffset 0 0\n")));
    CHECK_THROWS(pokebot::load_calibration(with("slope 1\noffset x\n")));
    CHECK_THROWS(pokebot::load_calibration(with("slope 1\noffset 0\nscale 2\n")));
    std::filesystem::remove(path);
    CHECK_THROWS(pokebot::load_calibration(path));
}
