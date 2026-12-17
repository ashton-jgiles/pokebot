#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "cards/db/card_db.hpp"
#include "checks/deck_check.hpp"
#include "standard/catalog.hpp"
#include "tcg_dex/tcgdex.hpp"

using nlohmann::json;
using pokebot::CardDB;
using pokebot::CardDef;
using pokebot::CardKind;
using pokebot::import::Catalog;
using pokebot::import::check_deck;
using pokebot::import::DeckCheck;
using pokebot::import::fold_name;
using pokebot::import::HttpClient;
using pokebot::import::HttpError;
using pokebot::import::StandardCard;
using pokebot::import::TcgdexClient;
using pokebot::import::TcgdexOptions;

namespace {

    class NoHttp final : public HttpClient {
    public:
        std::string get(const std::string& url) override { throw HttpError("no request expected for " + url); }

        std::string post_json(const std::string& url, const std::string&) override { throw HttpError("no request expected for " + url); }
    };

    json pokemon(const std::string& set, const std::string& local_id, const std::string& name, int hp, const std::string& text, bool legal = true) {
        return json{{"id", set + "-" + local_id},
                    {"localId", local_id},
                    {"name", name},
                    {"category", "Pokemon"},
                    {"stage", "Basic"},
                    {"hp", hp},
                    {"types", {"Fire"}},
                    {"legal", {{"standard", legal}, {"expanded", true}}},
                    {"attacks", {{{"name", "Hit"}, {"cost", {"Fire"}}, {"damage", 30}, {"effect", text}}}}};
    }

    struct CachedSets {
        std::filesystem::path path;

        explicit CachedSets(bool with_uncached_set) {
            std::random_device rd;
            path = std::filesystem::temp_directory_path() / ("pokebot-test-catalog-" + std::to_string(rd()));
            std::filesystem::create_directories(path / "raw" / "bulk");
            std::filesystem::create_directories(path / "effects");
            std::ofstream(path / "sets.json") << (with_uncached_set ? R"({"OLD": "old", "TST": "tst", "NEW": "new"})" : R"({"OLD": "old", "TST": "tst"})");
            write("old", {pokemon("old", "001", "Plainmon", 70, ""), pokemon("old", "002", "Flabébé", 60, ""),
                          pokemon("old", "003", "Retiredmon", 60, "", false)});
            write("tst", {pokemon("tst", "001", "Plainmon", 70, ""), pokemon("tst", "002", "Drawmon", 70, "Draw 2 cards."),
                          pokemon("tst", "003", "Oddmon", 90, "Draw a card and win the game."),
                          json{{"id", "tst-004"}, {"localId", "004"}, {"name", "Basic Fire Energy"}, {"category", "Energy"}, {"energyType", "Normal"}, {"legal", {{"standard", true}}}}});
        }

        ~CachedSets() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }

        CachedSets(const CachedSets&) = delete;
        CachedSets& operator=(const CachedSets&) = delete;

        void write(const std::string& set_id, const std::vector<json>& cards) const {
            std::ofstream(path / "raw" / "bulk" / (set_id + ".json")) << json{{"id", set_id}, {"cards", cards}}.dump();
        }

        Catalog catalog() const {
            NoHttp http;
            TcgdexOptions options;
            options.cache_dir = path / "raw";
            options.sets_file = path / "sets.json";
            options.offline = true;
            options.retry_delay = std::chrono::milliseconds(0);
            options.request_gap = std::chrono::milliseconds(0);
            TcgdexClient tcgdex(http, options);
            return Catalog::build(tcgdex, path / "sets.json", json::parse(R"({"cards": {}, "evolves_from": {}})"), path / "effects");
        }
    };

    std::vector<std::string> names(const std::vector<const StandardCard*>& cards) {
        std::vector<std::string> out;
        for (const StandardCard* card : cards) {
            out.push_back(card->card.name);
        }
        return out;
    }

} // namespace

TEST_CASE("the catalog reads the cached sets in release order, and names the sets not cached", "[deck_check]") {
    const CachedSets cached(true);
    const Catalog catalog = cached.catalog();
    CHECK(catalog.loaded());
    CHECK_FALSE(catalog.complete());
    CHECK(catalog.missing_sets() == std::vector<std::string>{"NEW"});

    const StandardCard* plainmon = catalog.printing("TST-1");
    REQUIRE(plainmon != nullptr);
    CHECK(catalog.printing("OLD-1") == plainmon);
    CHECK(plainmon->printings == std::vector<std::string>{"OLD-1", "TST-1"});
    CHECK(catalog.printing("OLD-3") == nullptr);
    REQUIRE(catalog.printing("TST-2") != nullptr);
    CHECK(catalog.printing("TST-2")->translated);
    REQUIRE(catalog.printing("TST-3") != nullptr);
    CHECK(catalog.printing("TST-3")->missing == std::vector<std::string>{"TST-3 Oddmon: attack Hit"});

    CardDef strange = plainmon->card;
    strange.id = "SVI-6";
    strange.name = "Strangemon";
    const DeckCheck check = check_deck("4 Strangemon SVI 6\n", catalog, CardDB::from({strange}));
    CHECK_FALSE(check.format_checked);
    CHECK(check.problems == std::vector<std::string>{"deck has 4 cards; it must have exactly 60"});
}

TEST_CASE("search finds any part of a name, ignoring case and accents, and can keep one kind", "[deck_check]") {
    const CachedSets cached(false);
    const Catalog catalog = cached.catalog();
    CHECK(catalog.complete());
    CHECK(fold_name("Flabébé ÉX") == "flabebe ex");
    CHECK(fold_name("Team Rocket’s") == "team rocket's");

    CHECK(names(catalog.search("flabebe")) == std::vector<std::string>{"Flabébé"});
    CHECK(names(catalog.search("FLABÉ")) == std::vector<std::string>{"Flabébé"});
    CHECK(names(catalog.search("o")) == std::vector<std::string>{"Oddmon", "Drawmon", "Plainmon"});
    CHECK(names(catalog.search("mon", std::nullopt, 2)) == std::vector<std::string>{"Drawmon", "Oddmon"});
    CHECK(names(catalog.search("", CardKind::Energy)) == std::vector<std::string>{"Fire Energy"});
    CHECK(catalog.search("zzz").empty());
}

TEST_CASE("a list made of catalog cards is checked before any is imported", "[deck_check]") {
    const CachedSets cached(false);
    const Catalog catalog = cached.catalog();
    const DeckCheck check = check_deck("Pokémon: 3\n4 Plainmon TST 1\n4 Drawmon TST 2\n2 Oddmon TST 3\n\nEnergy: 1\n50 Basic {R} Energy TST 4\n\nTotal Cards: 60\n",
                                       catalog, CardDB());
    CHECK(check.unreadable.empty());
    CHECK(check.problems.empty());
    CHECK(check.legal());
    CHECK(check.format_checked);
    CHECK(check.deck.entries.size() == 4);
    CHECK(check.cards == 60);
    CHECK(check.ready == 58);
    CHECK(check.translated == 4);
    CHECK(check.to_import == std::vector<std::string>{"TST-1", "TST-2", "TST-3", "TST-4"});
    CHECK(check.needs == std::vector<std::string>{"TST-3 Oddmon: attack Hit"});
}

TEST_CASE("the check names lines it can't read, unknown printings, broken rules and printings not legal", "[deck_check]") {
    const CachedSets cached(false);
    const Catalog catalog = cached.catalog();
    CardDef older = catalog.printing("TST-1")->card;
    older.id = "SVI-5";
    CardDef strange = older;
    strange.id = "SVI-6";
    strange.name = "Strangemon";
    const CardDB imported = CardDB::from({older, strange});

    const DeckCheck check = check_deck("4 Plainmon SVI 5\n4 Strangemon SVI 6\n1 Plainmon TST 1\n1 Ghostmon TST 9\n4 Drawmon TST x\n50 Basic {R} Energy TST 4\n",
                                       catalog, imported);
    CHECK(check.unreadable == std::vector<std::string>{"line 5: bad card number 'x'"});
    CHECK(check.problems == std::vector<std::string>{"unknown card TST-9 (\"Ghostmon\"): not in the cached Standard sets or imported",
                                                     "5 cards named \"Plainmon\"; at most 4 are allowed", "not Standard-legal: SVI-6 Strangemon"});
    CHECK_FALSE(check.legal());
    CHECK(check.cards == 60);
    CHECK(check.ready == 59);
    CHECK(check.translated == 0);
    CHECK(check.to_import == std::vector<std::string>{"TST-1", "TST-9", "TST-4"});
    CHECK(check.needs.empty());
}
