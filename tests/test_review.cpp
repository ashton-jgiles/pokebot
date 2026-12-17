#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "standard/review.hpp"
#include "support/card_files.hpp"

using nlohmann::json;
using pokebot::import::build_review;
using pokebot::import::read_batch;
using pokebot::import::Review;
using pokebot::import::review_markdown;
using pokebot::import::ReviewCard;

namespace {

    struct TempDir {
        std::filesystem::path path;
        TempDir() {
            std::random_device rd;
            path = std::filesystem::temp_directory_path() / ("pokebot-review-" + std::to_string(rd()));
            std::filesystem::create_directories(path);
        }
        ~TempDir() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;
    };

    json pokemon(const std::string& id) {
        return json{{"id", id}, {"name", "Testmon"}, {"kind", "pokemon"}, {"rules", json::array()}, {"stage", "basic"}, {"hp", 70}, {"types", {"fire"}}, {"weakness", nullptr}, {"resistance", nullptr}, {"retreat", 1}, {"abilities", json::array()}, {"attacks", {{{"name", "Hit"}, {"cost", {"fire"}}, {"damage", 10}, {"damage_mod", "none"}, {"text", "Draw a card."}, {"effects", json::array()}}}}};
    }

    std::vector<std::string> ids_of(const std::vector<ReviewCard>& cards) {
        std::vector<std::string> out;
        for (const ReviewCard& card : cards) {
            out.push_back(card.id);
        }
        return out;
    }

} // namespace

TEST_CASE("a batch is its ids, one a line, each once", "[review]") {
    TempDir dir;
    std::ofstream(dir.path / "001.txt") << "TST-1\r\n\r\n  TST-2  \r\n";
    CHECK(read_batch(dir.path / "001.txt") == std::vector<std::string>{"TST-1", "TST-2"});
    std::ofstream(dir.path / "002.txt") << "TST-1\nTST-1\n";
    CHECK_THROWS(read_batch(dir.path / "002.txt"));
    std::ofstream(dir.path / "003.txt") << "\n";
    CHECK_THROWS(read_batch(dir.path / "003.txt"));
    CHECK_THROWS(read_batch(dir.path / "004.txt"));
}

TEST_CASE("the review sheet lists the cards that don't load, then the noted ones and others at random, the same each time", "[review]") {
    TempDir generated;
    TempDir effects;
    const std::string draw = R"({"attacks": {"Hit": {"effects": [{"op": "draw", "count": 1}]}}})";
    std::vector<std::string> ids = {"TST-1", "TST-2", "TST-3", "TST-4", "NONE-1"};
    for (int n = 10; n < 22; ++n) {
        ids.push_back("TST-" + std::to_string(n));
    }
    for (const std::string& id : ids) {
        if (id != "NONE-1") {
            test::write_card(generated.path, id) << pokemon(id).dump();
        }
        if (id != "NONE-1" && id != "TST-4" && id != "TST-2" && id != "TST-3") {
            test::write_card(effects.path, id) << draw;
        }
    }
    test::write_card(effects.path, "TST-2") << R"({"attacks": {"Hit": {"effects": [{"op": "draw", "count": 1}]}}, "note": "the card drawn isn't checked"})";
    test::write_card(effects.path, "TST-3") << R"({"attacks": {"Hit": {"effects": [{"op": "no_such_op"}]}}})";

    const Review review = build_review("007", ids, generated.path, effects.path);
    CHECK(ids_of(review.failed) == std::vector<std::string>{"TST-3", "TST-4", "NONE-1"});
    CHECK(review.failed[1].error == "no effects file");
    CHECK(review.failed[2].error == "not a card in the pool");
    CHECK(review.to_look_at.size() + review.rest.size() == 14);
    CHECK(review.to_look_at.size() >= 10);
    const auto noted = std::find_if(review.to_look_at.begin(), review.to_look_at.end(), [](const ReviewCard& card) { return card.id == "TST-2"; });
    REQUIRE(noted != review.to_look_at.end());
    CHECK(noted->note == "the card drawn isn't checked");
    CHECK(std::find(noted->reasons.begin(), noted->reasons.end(), "it has a note") != noted->reasons.end());
    CHECK(ids_of(build_review("007", ids, generated.path, effects.path).to_look_at) == ids_of(review.to_look_at));

    const std::string sheet = review_markdown(review);
    CHECK(sheet.starts_with("# Batch 007\n"));
    CHECK(sheet.find("## Cards that don't load (3)") != std::string::npos);
    CHECK(sheet.find("Note: the card drawn isn't checked") != std::string::npos);
    CHECK(sheet.find("- Real: Draw a card.") != std::string::npos);
    CHECK(sheet.find("## The rest (") != std::string::npos);
}
