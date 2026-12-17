#include <algorithm>
#include <filesystem>
#include <random>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "convert.hpp"
#include "standard/set_updates.hpp"
#include "standard/standard.hpp"
#include "support/card_files.hpp"

using nlohmann::json;
using pokebot::import::compare_sets;
using pokebot::import::convert_card;
using pokebot::import::CorrectionCheck;
using pokebot::import::count_legal;
using pokebot::import::Coverage;
using pokebot::import::find_rotation;
using pokebot::import::new_cards;
using pokebot::import::NewCards;
using pokebot::import::newest_release;
using pokebot::import::rotated_entries;
using pokebot::import::Rotation;
using pokebot::import::sentence_shape;
using pokebot::import::set_facts;
using pokebot::import::SetFacts;
using pokebot::import::SetUpdate;
using pokebot::import::standard_coverage;
using pokebot::import::unmarked_cards;
using pokebot::import::worth_counting;

namespace {

    struct TempDir {
        std::filesystem::path path;
        TempDir() {
            std::random_device rd;
            path = std::filesystem::temp_directory_path() / ("pokebot-sets-" + std::to_string(rd()));
            std::filesystem::create_directories(path);
        }
        ~TempDir() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;
    };

    SetFacts facts(const std::string& id, const std::string& code, const std::string& date, int legal_cards) {
        SetFacts set;
        set.id = id;
        set.series = "me";
        set.code = code;
        set.name = "Set " + id;
        set.release_date = date;
        set.cards = 100;
        set.legal_cards = legal_cards;
        return set;
    }

    json pokemon(const std::string& local_id, const std::string& name, const std::vector<std::string>& texts, bool legal = true) {
        json attacks = json::array();
        for (std::size_t i = 0; i < texts.size(); ++i) {
            attacks.push_back({{"name", "Move " + std::to_string(i + 1)}, {"cost", {"Fire"}}, {"damage", 30}, {"effect", texts[i]}});
        }
        return {{"id", "xx-" + local_id},
                {"localId", local_id},
                {"name", name},
                {"category", "Pokemon"},
                {"stage", "Basic"},
                {"hp", 70},
                {"types", {"Fire"}},
                {"legal", {{"standard", legal}, {"expanded", true}}},
                {"attacks", attacks}};
    }

    const json kCorrections = json::parse(R"({"cards": {}, "evolves_from": {}})");

    bool has(const std::vector<std::string>& list, const std::string& item) {
        return std::find(list.begin(), list.end(), item) != list.end();
    }

} // namespace

TEST_CASE("a set's facts come from its TCGdex detail, and only legal cards are counted", "[set-updates]") {
    const SetFacts set = set_facts(json::parse(R"({"id": "me07", "name": "New Set", "releaseDate": "2027-01-29", "abbreviation": {"official": "NEW"},
                                                   "cardCount": {"total": 190, "official": 120}, "legal": {"standard": true, "expanded": true}})"),
                                   "me");
    CHECK(set.id == "me07");
    CHECK(set.series == "me");
    CHECK(set.code == "NEW");
    CHECK(set.name == "New Set");
    CHECK(set.release_date == "2027-01-29");
    CHECK(set.cards == 190);
    CHECK(set.legal_cards == -1);

    const SetFacts bare = set_facts(json::parse(R"({"id": "me07.5"})"), "me");
    CHECK(bare.code.empty());
    CHECK(bare.release_date.empty());

    CHECK(count_legal(json::parse(R"([{"legal": {"standard": true}}, {"legal": {"standard": false}}, {}, {"legal": {"standard": true}}])")) == 2);
    CHECK(count_legal(json()) == 0);
    CHECK(unmarked_cards(json::parse(R"([{"id": "me06-1", "name": "A", "legal": {"standard": true}}, {"id": "me06-2", "name": "B Energy", "legal": {"standard": false}}])")) ==
          std::vector<std::string>{"me06-2 B Energy"});
}

TEST_CASE("new sets, sets without a code, sets not marked legal, new series and corrections that can go are found", "[set-updates]") {
    const json sets_file = json::parse(R"({"AAA": "me01", "BBB": "me02"})");
    std::vector<SetFacts> sets = {facts("sv01", "SVI", "2023-03-31", -1), facts("me01", "AAA", "2025-09-26", -1), facts("me02", "BBB", "2025-11-14", -1),
                                  facts("me01.5", "ZZZ", "2025-10-10", -1), facts("me04", "DDD", "2026-05-01", 150), facts("me03", "CCC", "2026-01-30", 180),
                                  facts("me03.5", "", "2026-03-01", 40), facts("me05", "EEE", "2026-07-01", 0), facts("mfb", "", "", 0)};

    const std::string newest = newest_release(sets_file, sets);
    CHECK(newest == "2025-11-14");
    CHECK_FALSE(worth_counting(sets[0], sets_file, newest));
    CHECK_FALSE(worth_counting(sets[1], sets_file, newest));
    CHECK_FALSE(worth_counting(sets[3], sets_file, newest));
    CHECK(worth_counting(sets[4], sets_file, newest));
    CHECK(worth_counting(sets[6], sets_file, newest));
    CHECK(worth_counting(sets[7], sets_file, newest));
    CHECK(worth_counting(sets[8], sets_file, newest));

    const json series_list = json::parse(R"([{"id": "base", "name": "Base"}, {"id": "sv", "name": "Scarlet & Violet"},
                                             {"id": "me", "name": "Mega Evolution"}, {"id": "zz", "name": "Next Era"}])");
    const std::vector<CorrectionCheck> corrections = {{"me02", 0, 120, {}}, {"me04", 149, 150, {"me04-133 Some Energy"}}};
    const SetUpdate update = compare_sets(sets_file, {"sv", "me"}, series_list, sets, corrections);

    REQUIRE(update.to_add.size() == 2);
    CHECK(update.to_add[0].id == "me03");
    CHECK(update.to_add[1].id == "me04");
    REQUIRE(update.without_code.size() == 1);
    CHECK(update.without_code[0].id == "me03.5");
    REQUIRE(update.not_standard.size() == 2);
    CHECK(update.not_standard[0].id == "mfb");
    CHECK(update.not_standard[1].id == "me05");
    REQUIRE(update.new_series.size() == 1);
    CHECK(update.new_series[0] == std::pair<std::string, std::string>{"zz", "Next Era"});
    REQUIRE(update.corrections_to_drop.size() == 1);
    CHECK(update.corrections_to_drop[0].set_id == "me04");
    CHECK(update.corrections_to_drop[0].unmarked == std::vector<std::string>{"me04-133 Some Energy"});

    const SetUpdate nothing = compare_sets(sets_file, {"sv", "me"}, json::parse(R"([{"id": "sv"}, {"id": "me"}])"), {sets[1], sets[2]}, {});
    CHECK(nothing.to_add.empty());
    CHECK(nothing.without_code.empty());
    CHECK(nothing.not_standard.empty());
    CHECK(nothing.new_series.empty());
    CHECK(nothing.corrections_to_drop.empty());
}

TEST_CASE("a sentence's shape hides its numbers", "[set-updates]") {
    CHECK(sentence_shape("Flip 3 coins. This attack does 20 damage for each heads.") == "Flip # coins. This attack does # damage for each heads.");
    CHECK(sentence_shape("") == "");
}

TEST_CASE("new cards are counted by how complete they are, reprints apart, with the sentences not read", "[set-updates]") {
    TempDir dir;
    test::write_card(dir.path, "NEW-1") << R"({"attacks": {"Move 1": {"effects": [{"op": "draw"}]}}})";
    const json old_set = json::array({pokemon("1", "Oldmon", {""}), pokemon("2", "Reprintmon", {"Heal 30 damage from this Pokémon."})});
    const json new_set = json::array({pokemon("1", "Filedmon", {"Draw a card quickly."}), pokemon("2", "Vanillamon", {""}),
                                      pokemon("3", "Reprintmon", {"Heal 30 damage from this Pokémon."}),
                                      pokemon("4", "Halfmon", {"Heal 30 damage from this Pokémon.", "Draw a card quickly."}),
                                      pokemon("5", "Lostmon", {"Draw a card quickly."}), pokemon("6", "Illegalmon", {""}, false)});
    const Coverage coverage = standard_coverage({{"OLD", old_set}, {"NEW", new_set}}, kCorrections, dir.path);
    const NewCards cards = new_cards(coverage, {"NEW"});

    CHECK(cards.reprints == 1);
    CHECK(cards.with_effects == std::vector<std::string>{"NEW-1 Filedmon"});
    CHECK(cards.complete == std::vector<std::string>{"NEW-2 Vanillamon"});
    CHECK(cards.partial == std::vector<std::string>{"NEW-4 Halfmon"});
    CHECK(cards.missing == std::vector<std::string>{"NEW-5 Lostmon"});
    CHECK(cards.problems.empty());
    REQUIRE(cards.shapes.size() == 1);
    CHECK(cards.shapes[0].cards == 2);
    CHECK(cards.shapes[0].alone == 2);

    const NewCards none = new_cards(coverage, {"XYZ"});
    CHECK(none.reprints == 0);
    CHECK(none.complete.empty());
}

TEST_CASE("rotation lists the cards with no legal printing left, keeps those with a legal reprint, and flags the decks that use them", "[set-updates]") {
    TempDir dir;
    const json new_set = json::array({pokemon("1", "Staymon", {""})});
    const Coverage coverage = standard_coverage({{"NEW", new_set}}, kCorrections, dir.path);
    const std::vector<pokebot::CardDef> generated = {convert_card(pokemon("1", "Staymon", {""}), "NEW-1").card, convert_card(pokemon("1", "Staymon", {""}), "OLD-1").card,
                                                     convert_card(pokemon("2", "Gonemon", {""}), "OLD-2").card};
    const Rotation rotation = find_rotation(generated, coverage);

    CHECK(rotation.kept_by_reprint == 1);
    REQUIRE(rotation.left.size() == 1);
    CHECK(rotation.left.at("OLD-2") == "Gonemon");

    pokebot::Decklist deck;
    deck.entries = {{4, "Staymon", "OLD", 1}, {2, "Gonemon", "OLD", 2}, {54, "Fire Energy", "MEE", 2}};
    const std::vector<std::string> entries = rotated_entries(deck, rotation);
    REQUIRE(entries.size() == 1);
    CHECK(has(entries, pokebot::to_line(deck.entries[1])));

    pokebot::Decklist clean;
    clean.entries = {{4, "Staymon", "NEW", 1}};
    CHECK(rotated_entries(clean, rotation).empty());
}
