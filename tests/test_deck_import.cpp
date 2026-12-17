#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "cards/db/card_db.hpp"
#include "core/decklist.hpp"
#include "support/card_files.hpp"
#include "tcg_dex/deck_import.hpp"
#include "tcg_dex/tcgdex.hpp"

using nlohmann::json;
using pokebot::CardDB;
using pokebot::DeckEntry;
using pokebot::Decklist;
using pokebot::import::CardPlaces;
using pokebot::import::DeckImporter;
using pokebot::import::HttpClient;
using pokebot::import::HttpError;
using pokebot::import::ImportedCard;
using pokebot::import::Readiness;
using pokebot::import::TcgdexClient;
using pokebot::import::TcgdexOptions;

namespace {

    constexpr const char* kBase = "https://api.tcgdex.net/v2/en";

    class FakeHttp final : public HttpClient {
    public:
        void queue(const std::string& path, std::string body) { responses_[kBase + path].push_back(std::move(body)); }

        std::string get(const std::string& url) override {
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

    struct TempDir {
        std::filesystem::path path;

        TempDir() {
            std::random_device rd;
            path = std::filesystem::temp_directory_path() / ("pokebot-test-import-" + std::to_string(rd()));
            std::filesystem::create_directories(path / "effects");
            std::ofstream(path / "sets.json") << R"({"TST": "tst"})";
        }

        ~TempDir() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }

        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;

        std::filesystem::path generated() const { return path / "generated"; }

        std::filesystem::path effects() const { return path / "effects"; }
    };

    TcgdexOptions options(const TempDir& dir) {
        TcgdexOptions made;
        made.cache_dir = dir.path / "raw";
        made.sets_file = dir.path / "sets.json";
        made.retry_delay = std::chrono::milliseconds(0);
        made.request_gap = std::chrono::milliseconds(0);
        return made;
    }

    std::string set_listing(const std::vector<std::string>& local_ids) {
        json cards = json::array();
        for (const std::string& local_id : local_ids) {
            cards.push_back({{"id", "tst-" + local_id}, {"localId", local_id}});
        }
        return json{{"id", "tst"}, {"cards", cards}}.dump();
    }

    std::string pokemon(const std::string& local_id, const std::string& name, int hp, const std::string& text, bool legal = true) {
        json card = {{"id", "tst-" + local_id},
                     {"localId", local_id},
                     {"name", name},
                     {"category", "Pokemon"},
                     {"stage", "Basic"},
                     {"hp", hp},
                     {"types", {"Fire"}},
                     {"legal", {{"standard", legal}, {"expanded", true}}},
                     {"attacks", {{{"name", "Hit"}, {"cost", {"Fire"}}, {"damage", 30}, {"effect", text}}}}};
        if (name.ends_with(" ex")) {
            card["suffix"] = "ex";
        }
        return card.dump();
    }

    const json kCorrections = json::parse(R"({"cards": {}, "evolves_from": {}})");

    Decklist deck(const std::vector<DeckEntry>& entries) {
        return Decklist{entries};
    }

} // namespace

TEST_CASE("imports each card once, writes it, and says how ready each deck is", "[deck_import]") {
    TempDir dir;
    FakeHttp http;
    http.queue("/sets/tst", set_listing({"001", "002", "003"}));
    http.queue("/cards/tst-001", pokemon("001", "Plainmon", 70, ""));
    http.queue("/cards/tst-002", pokemon("002", "Drawmon", 70, "Draw 2 cards."));
    http.queue("/cards/tst-003", pokemon("003", "Oddmon", 90, "Draw a card and win the game."));
    TcgdexClient tcgdex(http, options(dir));
    DeckImporter importer(tcgdex, kCorrections, CardPlaces{dir.generated(), dir.effects()});
    const Decklist first = deck({{4, "Plainman", "TST", 1}, {4, "Drawmon", "TST", 2}});
    const Decklist second = deck({{2, "Drawmon", "TST", 2}, {3, "Oddmon", "TST", 3}});

    const std::vector<ImportedCard> one = importer.add(first);
    REQUIRE(one.size() == 2);
    CHECK(one[0].label == "TST 1");
    CHECK(one[0].id == "TST-1");
    CHECK(one[0].name == "Plainmon");
    CHECK(one[0].decklist_name == "Plainman");
    CHECK(one[0].error.empty());
    CHECK(one[1].name == "Drawmon");
    CHECK(one[1].decklist_name.empty());

    const std::vector<ImportedCard> two = importer.add(second);
    REQUIRE(two.size() == 1);
    CHECK(two[0].id == "TST-3");
    CHECK(importer.distinct() == 3);
    CHECK(importer.failures() == 0);
    CHECK(importer.name_mismatches() == 1);
    CHECK(std::filesystem::is_regular_file(pokebot::card_file(dir.generated(), "TST-1")));
    CHECK(std::filesystem::is_regular_file(pokebot::card_file(dir.generated(), "TST-3")));

    importer.finish();
    CHECK(importer.translations().cards == std::set<std::string>{"TST-2"});
    CHECK(importer.links().empty());
    const CardDB db = CardDB::load(dir.generated(), dir.effects());

    const Readiness ready_first = importer.readiness(first, db);
    CHECK(ready_first.cards == 2);
    CHECK(ready_first.ready == 2);
    CHECK(ready_first.translated == 1);
    CHECK(ready_first.lines == std::vector<std::string>{"translated: TST-2 Drawmon"});

    const Readiness ready_second = importer.readiness(second, db);
    CHECK(ready_second.cards == 2);
    CHECK(ready_second.ready == 1);
    CHECK(ready_second.translated == 1);
    CHECK(ready_second.lines == std::vector<std::string>{"translated: TST-2 Drawmon", "needs effects: TST-3 Oddmon: attack Hit"});
}

TEST_CASE("a card that can't be fetched fails alone, and printings to check are named", "[deck_import]") {
    TempDir dir;
    FakeHttp http;
    http.queue("/sets/tst", set_listing({"004"}));
    http.queue("/cards/tst-004", pokemon("004", "Bigmon ex", 200, "", false));
    TcgdexClient tcgdex(http, options(dir));
    DeckImporter importer(tcgdex, kCorrections, CardPlaces{dir.generated(), dir.effects()});
    const Decklist list = deck({{2, "Bigmon ex", "TST", 4}, {1, "Ghostmon", "TST", 9}});

    const std::vector<ImportedCard> cards = importer.add(list);
    REQUIRE(cards.size() == 2);
    CHECK(cards[0].error.empty());
    CHECK(cards[1].label == "TST 9");
    CHECK(cards[1].name.empty());
    CHECK_FALSE(cards[1].error.empty());
    CHECK(importer.failures() == 1);
    CHECK_FALSE(std::filesystem::exists(pokebot::card_file(dir.generated(), "TST-9")));

    REQUIRE(importer.review().contains("TST-4 Bigmon ex"));
    const std::vector<std::string>& notes = importer.review().at("TST-4 Bigmon ex");
    CHECK(std::any_of(notes.begin(), notes.end(), [](const std::string& note) { return note.starts_with("Pokemon ex: check whether it's Tera"); }));

    importer.finish();
    const CardDB db = CardDB::load(dir.generated(), dir.effects());
    const Readiness readiness = importer.readiness(list, db);
    CHECK(readiness.cards == 2);
    CHECK(readiness.ready == 1);
    CHECK(readiness.translated == 0);
    CHECK(readiness.lines == std::vector<std::string>{"TCGdex doesn't mark this printing Standard-legal: TST-4 Bigmon ex", "not imported: TST-9"});
}

TEST_CASE("a note the reprint's effects already answer is dropped once the reprints are linked", "[deck_import]") {
    TempDir dir;
    FakeHttp http;
    http.queue("/sets/tst", set_listing({"004", "005"}));
    http.queue("/cards/tst-004", pokemon("004", "Bigmon ex", 200, ""));
    http.queue("/cards/tst-005", pokemon("005", "Hugemon ex", 220, ""));
    TcgdexClient tcgdex(http, options(dir));
    DeckImporter importer(tcgdex, kCorrections, CardPlaces{dir.generated(), dir.effects()});
    importer.add(deck({{2, "Bigmon ex", "TST", 4}, {2, "Hugemon ex", "TST", 5}}));
    REQUIRE(importer.review().contains("TST-4 Bigmon ex"));
    REQUIRE(importer.review().contains("TST-5 Hugemon ex"));
    CHECK(importer.review().at("TST-4 Bigmon ex") == std::vector<std::string>{"Pokemon ex: check whether it's Tera, then add its rules to effects/TST/TST-4.json"});

    json old = json::parse(std::ifstream(pokebot::card_file(dir.generated(), "TST-4")));
    old["id"] = "OLD-4";
    test::write_card(dir.generated(), "OLD-4") << old.dump();
    test::write_card(dir.effects(), "OLD-4") << R"({"rules": ["ex"]})";
    importer.finish();
    CHECK(importer.links().at("TST-4") == "OLD-4");
    CHECK_FALSE(importer.review().contains("TST-4 Bigmon ex"));
    CHECK(importer.review().contains("TST-5 Hugemon ex"));
}
