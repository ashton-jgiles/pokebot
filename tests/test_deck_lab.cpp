#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "cards/db/card_db.hpp"
#include "labs/deck_lab.hpp"
#include "protocol/lab.hpp"
#include "support/card_files.hpp"

using pokebot::import::DeckLab;
using pokebot::import::HttpClient;
using pokebot::import::HttpError;
using pokebot::import::TcgdexOptions;
using pokebot::protocol::Cards;
using pokebot::protocol::Json;

namespace {

    constexpr const char* kBase = "https://api.tcgdex.net/v2/en";

    class FakeHttp final : public HttpClient {
    public:
        int requests = 0;

        void queue(const std::string& path, std::string body) { responses_[kBase + path].push_back(std::move(body)); }

        std::string get(const std::string& url) override {
            ++requests;
            auto& waiting = responses_[url];
            if (waiting.empty()) {
                throw HttpError("no response queued for " + url);
            }
            std::string body = waiting.front();
            waiting.pop_front();
            return body;
        }

        std::string post_json(const std::string& url, const std::string&) override { throw HttpError("no post expected for " + url); }

    private:
        std::map<std::string, std::deque<std::string>> responses_;
    };

    nlohmann::json plainmon() {
        return nlohmann::json{{"id", "tst-001"},
                              {"localId", "001"},
                              {"name", "Plainmon"},
                              {"category", "Pokemon"},
                              {"stage", "Basic"},
                              {"hp", 70},
                              {"types", {"Fire"}},
                              {"legal", {{"standard", true}, {"expanded", true}}},
                              {"attacks", {{{"name", "Hit"}, {"cost", {"Fire"}}, {"damage", 30}, {"effect", ""}}}}};
    }

    nlohmann::json fire_energy() {
        return nlohmann::json{
            {"id", "tst-002"}, {"localId", "002"}, {"name", "Basic Fire Energy"}, {"category", "Energy"}, {"energyType", "Normal"}, {"legal", {{"standard", true}}}};
    }

    struct DataDir {
        std::filesystem::path path;

        DataDir() {
            std::random_device rd;
            path = std::filesystem::temp_directory_path() / ("pokebot-test-deck-lab-" + std::to_string(rd()));
            std::filesystem::create_directories(path / "cards" / "raw" / "bulk");
            std::filesystem::create_directories(path / "cards" / "effects");
            std::filesystem::create_directories(path / "archetypes" / "box");
            std::ofstream(path / "cards" / "sets.json") << R"({"TST": "tst"})";
            std::ofstream(path / "cards" / "corrections.json") << R"({"cards": {}, "evolves_from": {}})";
            std::ofstream(path / "cards" / "raw" / "bulk" / "tst.json") << nlohmann::json{{"id", "tst"}, {"cards", {plainmon(), fire_energy()}}}.dump();
            std::ofstream(path / "archetypes" / "box" / "main.txt") << "4 Plainmon TST 1\n56 Basic {R} Energy TST 2\n";
        }

        ~DataDir() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }

        DataDir(const DataDir&) = delete;
        DataDir& operator=(const DataDir&) = delete;
    };

    TcgdexOptions quick() {
        TcgdexOptions made;
        made.retry_delay = std::chrono::milliseconds(0);
        made.request_gap = std::chrono::milliseconds(0);
        made.max_attempts = 1;
        return made;
    }

    std::string set_listing() {
        return nlohmann::json{{"id", "tst"}, {"cards", {{{"id", "tst-001"}, {"localId", "001"}}, {{"id", "tst-002"}, {"localId", "002"}}}}}.dump();
    }

} // namespace

TEST_CASE("the lab gives the catalog, searches it and checks lists from the cache alone", "[deck_lab]") {
    const DataDir data;
    FakeHttp http;
    DeckLab lab(http, data.path, quick());

    const Json catalog = lab.catalog(false);
    CHECK(catalog["loaded"] == true);
    CHECK(catalog["complete"] == true);
    CHECK(catalog["missing_sets"].empty());
    CHECK(catalog["cards"] == 2);

    const Json found = lab.search("plain", "", 10);
    REQUIRE(found["cards"].size() == 1);
    CHECK(found["cards"][0]["name"] == "Plainmon");
    CHECK(found["cards"][0]["kind"] == "pokemon");
    CHECK(found["cards"][0]["newest"] == "TST-1");
    CHECK(found["cards"][0]["complete"] == true);
    CHECK(lab.search("", "energy", 10)["cards"].size() == 1);
    CHECK(lab.search("", "trainer", 10)["cards"].empty());

    const Json check = lab.check("4 Plainmon TST 1\n56 Basic {R} Energy TST 2\n", pokebot::CardDB());
    CHECK(check["legal"] == true);
    CHECK(check["cards"] == 60);
    CHECK(check["ready"] == 60);
    CHECK(check["to_import"] == Json::array({"TST-1", "TST-2"}));
    REQUIRE(check["entries"].size() == 2);
    CHECK(check["entries"][0] == Json{{"count", 4}, {"name", "Plainmon"}, {"set", "TST"}, {"number", 1}});
    CHECK(http.requests == 0);
}

TEST_CASE("importing fetches the cards and gives new card data, and a failure gives none", "[deck_lab]") {
    const DataDir data;
    FakeHttp http;
    DeckLab lab(http, data.path, quick());

    http.queue("/sets/tst", set_listing());
    http.queue("/cards/tst-001", plainmon().dump());
    Json failed_report = Json::object();
    CHECK(lab.import_cards({"TST-1", "TST-9", "nonsense"}, failed_report) == nullptr);
    CHECK(failed_report["imported"] == Json::array({Json{{"id", "TST-1"}, {"name", "Plainmon"}}}));
    REQUIRE(failed_report["failed"].size() == 2);
    CHECK(failed_report["failed"][0] == Json{{"id", "nonsense"}, {"error", "not a card id"}});
    CHECK(failed_report["failed"][1]["id"] == "TST-9");

    http.queue("/cards/tst-002", fire_energy().dump());
    Json report = Json::object();
    const std::shared_ptr<const Cards> cards = lab.import_cards({"TST-1", "TST-2"}, report);
    REQUIRE(cards != nullptr);
    CHECK(report["failed"].empty());
    CHECK(report["imported"].size() == 2);
    CHECK(report["network_requests"] == 1);
    CHECK(cards->db.size() == 2);
    CHECK(cards->db.at("TST-2").name == "Fire Energy");
    CHECK(cards->library.size() == 1);
    CHECK(std::filesystem::is_regular_file(pokebot::card_file(data.path / "cards" / "generated", "TST-1")));
}
