#include <filesystem>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "cards/db/card_db.hpp"
#include "standard/standard.hpp"
#include "standard/worklist.hpp"
#include "support/card_files.hpp"

using nlohmann::json;
using pokebot::import::build_worklist;
using pokebot::import::card_signature;
using pokebot::import::commit_translations;
using pokebot::import::Coverage;
using pokebot::import::expand_energy_symbols;
using pokebot::import::link_reprints;
using pokebot::import::PoolWrite;
using pokebot::import::printing_id;
using pokebot::import::standard_coverage;
using pokebot::import::StandardCard;
using pokebot::import::StoredTranslations;
using pokebot::import::translate_generated;
using pokebot::import::WorkCard;
using pokebot::import::worklist_json;
using pokebot::import::write_pool;

namespace {

    struct TempDir {
        std::filesystem::path path;
        TempDir() {
            std::random_device rd;
            path = std::filesystem::temp_directory_path() / ("pokebot-standard-" + std::to_string(rd()));
            std::filesystem::create_directories(path);
        }
        ~TempDir() {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;
    };

    json pokemon(const std::string& local_id, const std::string& name, const std::string& stage, int hp, const std::string& text, bool legal = true) {
        json card = {{"id", "xx-" + local_id},
                     {"localId", local_id},
                     {"name", name},
                     {"category", "Pokemon"},
                     {"stage", stage},
                     {"hp", hp},
                     {"types", {"Fire"}},
                     {"legal", {{"standard", legal}, {"expanded", true}}},
                     {"attacks", {{{"name", "Hit"}, {"cost", {"Fire"}}, {"damage", 30}, {"effect", text}}}}};
        return card;
    }

    const json kCorrections = json::parse(R"({"cards": {}, "evolves_from": {}})");

    const StandardCard* named(const Coverage& coverage, const std::string& name) {
        for (const StandardCard& entry : coverage.cards) {
            if (entry.card.name == name) {
                return &entry;
            }
        }
        return nullptr;
    }

} // namespace

TEST_CASE("printing ids are the set code and the number, without padding", "[standard]") {
    CHECK(printing_id("TWM", "130") == "TWM-130");
    CHECK(printing_id("MEE", "007") == "MEE-7");
    CHECK(printing_id("30C", "B").empty());
    CHECK(printing_id("TWM", "0").empty());
}

TEST_CASE("reprints with the same rules are one card, whatever their tags and spacing", "[standard]") {
    TempDir dir;
    json set = json::array();
    set.push_back(pokemon("001", "Testmon", "Basic", 70, "Draw a card."));
    set.push_back(pokemon("101", "Testmon", "Basic", 70, "Draw  a <em>card</em>."));
    set.push_back(pokemon("002", "Testmon", "Basic", 80, "Draw a card."));
    set.push_back(pokemon("003", "Oldmon", "Basic", 60, "", false));
    set.push_back(pokemon("C", "Promomon", "Basic", 60, ""));
    const Coverage coverage = standard_coverage({{"TST", set}}, kCorrections, dir.path);
    CHECK(coverage.printings == 5);
    CHECK(coverage.not_legal.at("TST") == 1);
    CHECK(coverage.unnumbered == 1);
    REQUIRE(coverage.cards.size() == 2);
    CHECK(coverage.cards[0].printings == std::vector<std::string>{"TST-1", "TST-101"});
    CHECK(coverage.cards[1].printings == std::vector<std::string>{"TST-2"});
    CHECK(card_signature(coverage.cards[0].card) != card_signature(coverage.cards[1].card));
}

TEST_CASE("a card is complete when any printing has its effects or its text is translated, and missing ones are listed", "[standard]") {
    TempDir dir;
    json set = json::array();
    set.push_back(pokemon("001", "Testmon", "Basic", 70, "Draw a card."));
    set.push_back(pokemon("101", "Testmon", "Basic", 70, "Draw a card."));
    set.push_back(pokemon("002", "Plainmon", "Basic", 90, ""));
    set.push_back(pokemon("003", "Drawmon", "Basic", 90, "Draw 2 cards."));
    set.push_back(pokemon("005", "Oddmon", "Basic", 90, "Draw a card and win the game."));
    json ex = pokemon("004", "Bigmon ex", "Basic", 200, "");
    ex["suffix"] = "ex";
    set.push_back(ex);
    test::write_card(dir.path, "TST-101") << R"({"attacks": {"Hit": {"effects": [{"op": "draw"}]}}})";
    const Coverage coverage = standard_coverage({{"TST", set}}, kCorrections, dir.path);

    const StandardCard* testmon = named(coverage, "Testmon");
    REQUIRE(testmon);
    CHECK(testmon->missing.empty());
    CHECK(testmon->effects_from == "TST-101");
    CHECK(testmon->card.attacks[0].effects.size() == 1);
    REQUIRE(named(coverage, "Plainmon"));
    CHECK(named(coverage, "Plainmon")->missing.empty());
    REQUIRE(named(coverage, "Drawmon"));
    CHECK(named(coverage, "Drawmon")->missing.empty());
    CHECK(named(coverage, "Drawmon")->translated);
    CHECK(named(coverage, "Drawmon")->effects_from.empty());
    CHECK_FALSE(testmon->translated);
    REQUIRE(named(coverage, "Oddmon"));
    CHECK(named(coverage, "Oddmon")->missing == std::vector<std::string>{"TST-5 Oddmon: attack Hit"});
    REQUIRE(named(coverage, "Bigmon ex"));
    CHECK(named(coverage, "Bigmon ex")->tera_unchecked);
    CHECK_FALSE(testmon->tera_unchecked);
}

TEST_CASE("missing and contradictory data is a problem, and corrections fix it", "[standard]") {
    TempDir dir;
    json set = json::array();
    set.push_back(pokemon("001", "Midmon", "Stage1", 90, ""));
    set.push_back(pokemon("002", "Bigmon", "Basic", 300, ""));
    json evolved = pokemon("003", "Bigmon", "Stage2", 310, "");
    evolved["evolveFrom"] = "Midmon";
    set.push_back(evolved);
    set.push_back(json{{"id", "xx-004"}, {"localId", "004"}, {"name", "Blank"}, {"category", "Trainer"}, {"trainerType", "Item"}, {"legal", {{"standard", true}}}});
    set.push_back(json{{"id", "xx-005"}, {"localId", "005"}, {"name", "Odd"}, {"category", "Pokemon"}, {"stage", "VMAX"}, {"hp", 300}, {"types", {"Fire"}}, {"legal", {{"standard", true}}}});
    const Coverage before = standard_coverage({{"TST", set}}, kCorrections, dir.path);
    for (const char* name : {"Midmon", "Bigmon", "Odd"}) {
        INFO(name);
        REQUIRE(named(before, name));
        CHECK(named(before, name)->problems.size() == 1);
    }
    REQUIRE(named(before, "Blank"));
    CHECK(named(before, "Blank")->problems.empty());
    CHECK(named(before, "Blank")->missing == std::vector<std::string>{"TST-4 Blank: no text to play it by"});

    const json corrections = json::parse(R"({"cards": {"xx-002": {"stage": "Stage2", "evolveFrom": "Midmon"}},
        "evolves_from": {"Midmon": "Babymon"}})");
    const Coverage after = standard_coverage({{"TST", set}}, corrections, dir.path);
    for (const StandardCard& entry : after.cards) {
        INFO(entry.card.name);
        if (entry.card.name == "Midmon" || entry.card.name == "Bigmon") {
            CHECK(entry.problems.empty());
        }
    }
}

TEST_CASE("a textless Trainer printing is complete through a Trainer of the same name with effects", "[standard]") {
    TempDir dir;
    const auto trainer = [](const std::string& local_id, const std::string& name, const std::string& text) {
        json card = {{"id", "xx-" + local_id}, {"localId", local_id}, {"name", name}, {"category", "Trainer"}, {"trainerType", "Item"}, {"legal", {{"standard", true}}}};
        if (!text.empty()) {
            card["effect"] = text;
        }
        return card;
    };
    json set = json::array({trainer("001", "Test Ball", "Draw a card and win the game."), trainer("009", "Test Ball", ""), trainer("010", "Other Ball", "")});
    test::write_card(dir.path, "TST-1") << R"({"effects": [{"op": "draw"}]})";
    const Coverage coverage = standard_coverage({{"TST", set}}, kCorrections, dir.path);
    for (const StandardCard& entry : coverage.cards) {
        INFO(entry.printings.front());
        CHECK(entry.problems.empty());
        if (entry.card.name == "Test Ball") {
            CHECK(entry.missing.empty());
            CHECK(entry.effects_from == "TST-1");
        } else {
            CHECK(entry.missing == std::vector<std::string>{"TST-10 Other Ball: no text to play it by"});
        }
    }
}

TEST_CASE("decklists' Energy symbols read as the names TCGdex gives", "[standard]") {
    CHECK(expand_energy_symbols("Telepathic {P} Energy") == "Telepathic Psychic Energy");
    CHECK(expand_energy_symbols("Rocky {F} Energy") == "Rocky Fighting Energy");
    CHECK(expand_energy_symbols("Ultra Ball") == "Ultra Ball");
    CHECK(expand_energy_symbols("{X} and {") == "{X} and {");
}

TEST_CASE("a printing without its own effects uses those of a reprint with the same rules", "[standard]") {
    TempDir generated;
    TempDir effects;
    const auto card = [](const std::string& id, int hp) {
        return json{{"id", id}, {"name", "Testmon"}, {"kind", "pokemon"}, {"rules", json::array()}, {"stage", "basic"}, {"hp", hp}, {"types", {"fire"}}, {"weakness", nullptr}, {"resistance", nullptr}, {"retreat", 1}, {"abilities", json::array()}, {"attacks", {{{"name", "Hit"}, {"cost", {"fire"}}, {"damage", 10}, {"damage_mod", "none"}, {"text", "Draw a card."}, {"effects", json::array()}}}}};
    };
    test::write_card(generated.path, "TST-1") << card("TST-1", 70).dump();
    test::write_card(generated.path, "OLD-5") << card("OLD-5", 70).dump();
    test::write_card(generated.path, "TST-2") << card("TST-2", 80).dump();
    test::write_card(effects.path, "TST-1") << R"({"attacks": {"Hit": {"effects": [{"op": "draw"}]}}})";

    const auto links = link_reprints(generated.path, effects.path);
    CHECK(links == std::map<std::string, std::string>{{"OLD-5", "TST-1"}});
    CHECK(link_reprints(generated.path, effects.path) == links);
    const pokebot::CardDB db = pokebot::CardDB::load(generated.path, effects.path);
    CHECK(db.at("OLD-5").attacks[0].effects.size() == 1);
    CHECK(db.at("TST-2").attacks[0].effects.empty());

    std::filesystem::remove(pokebot::card_file(effects.path, "TST-1"));
    CHECK(link_reprints(generated.path, effects.path).empty());
    std::ifstream in(pokebot::card_file(generated.path, "OLD-5"));
    CHECK_FALSE(json::parse(in).contains("same_as"));
}

TEST_CASE("a Trainer printing TCGdex gave no text uses the effects of a Trainer with the same name", "[standard]") {
    TempDir generated;
    TempDir effects;
    const auto item = [](const std::string& id, const std::string& name, const std::string& text) {
        return json{{"id", id}, {"name", name}, {"kind", "trainer"}, {"trainer_kind", "item"}, {"rules", json::array()}, {"text", text}, {"effects", json::array()}};
    };
    test::write_card(generated.path, "TST-1") << item("TST-1", "Test Ball", "Draw a card.").dump();
    test::write_card(generated.path, "NEW-9") << item("NEW-9", "Test Ball", "").dump();
    test::write_card(generated.path, "NEW-10") << item("NEW-10", "Other Ball", "").dump();
    test::write_card(effects.path, "TST-1") << R"({"effects": [{"op": "draw"}]})";

    CHECK(link_reprints(generated.path, effects.path) == std::map<std::string, std::string>{{"NEW-9", "TST-1"}});
    const pokebot::CardDB db = pokebot::CardDB::load(generated.path, effects.path);
    CHECK(db.at("NEW-9").effects.size() == 1);
    CHECK(db.at("NEW-10").effects.empty());
}

TEST_CASE("cards without effects get a stored translation, and lose it once they have their own", "[standard]") {
    TempDir generated;
    TempDir effects;
    const auto card = [](const std::string& id, const std::string& text) {
        return json{{"id", id}, {"name", "Testmon"}, {"kind", "pokemon"}, {"rules", json::array()}, {"stage", "basic"}, {"hp", 70}, {"types", {"fire"}}, {"weakness", nullptr}, {"resistance", nullptr}, {"retreat", 1}, {"abilities", json::array()}, {"attacks", {{{"name", "Hit"}, {"cost", {"fire"}}, {"damage", 10}, {"damage_mod", "none"}, {"text", text}, {"effects", json::array()}}}}};
    };
    test::write_card(generated.path, "TST-1") << card("TST-1", "Draw a card.").dump();
    test::write_card(generated.path, "TST-2") << card("TST-2", "Draw 2 cards.").dump();
    test::write_card(generated.path, "TST-3") << card("TST-3", "Draw a card and win the game.").dump();
    test::write_card(effects.path, "TST-1") << R"({"attacks": {"Hit": {"effects": [{"op": "draw"}, {"op": "draw"}]}}})";

    const StoredTranslations stored = translate_generated(generated.path, effects.path);
    CHECK(stored.cards == std::set<std::string>{"TST-2"});
    CHECK(stored.complete == 1);
    CHECK(stored.problems.empty());
    const pokebot::CardDB db = pokebot::CardDB::load(generated.path, effects.path);
    CHECK(db.at("TST-1").attacks[0].effects.size() == 2);
    CHECK(pokebot::missing_effects(db.at("TST-2")).empty());
    CHECK_FALSE(pokebot::missing_effects(db.at("TST-3")).empty());

    test::write_card(effects.path, "TST-2") << R"({"attacks": {"Hit": {"effects": [{"op": "draw"}]}}})";
    CHECK(translate_generated(generated.path, effects.path).cards.empty());
    std::ifstream in(pokebot::card_file(generated.path, "TST-2"));
    CHECK_FALSE(json::parse(in).contains("translation"));
}

TEST_CASE("the pool writes every Standard printing not already written, and keeps those that are", "[standard]") {
    TempDir dir;
    const std::filesystem::path generated = dir.path / "generated";
    std::filesystem::create_directories(generated);
    test::write_card(generated, "TST-3") << "kept";
    json set = json::array();
    set.push_back(pokemon("001", "Plainmon", "Basic", 70, ""));
    set.push_back(pokemon("002", "Oldmon", "Basic", 60, "", false));
    set.push_back(pokemon("C", "Promomon", "Basic", 60, ""));
    set.push_back(pokemon("003", "Keptmon", "Basic", 60, ""));
    set.push_back(json{{"id", "xx-005"}, {"localId", "005"}, {"name", "Weird"}, {"category", "Mystery"}, {"legal", {{"standard", true}}}});
    json other = json::array();
    other.push_back(pokemon("001", "Newmon", "Basic", 80, "", false));
    const json corrections = json::parse(R"({"cards": {}, "evolves_from": {}, "standard_sets": ["yy"]})");
    json listed = other[0];
    listed["id"] = "yy-001";

    const PoolWrite pool = write_pool({{"TST", set}, {"NEW", json::array({listed})}}, corrections, generated);
    CHECK(pool.written == 2);
    CHECK(pool.kept == 1);
    REQUIRE(pool.failed.size() == 1);
    CHECK(pool.failed[0].starts_with("TST-5 Weird: "));
    CHECK(std::filesystem::is_regular_file(pokebot::card_file(generated, "TST-1")));
    CHECK(std::filesystem::is_regular_file(pokebot::card_file(generated, "NEW-1")));
    CHECK_FALSE(std::filesystem::exists(pokebot::card_file(generated, "TST-2")));
    std::ifstream kept(pokebot::card_file(generated, "TST-3"));
    std::string text;
    std::getline(kept, text);
    CHECK(text == "kept");
    std::ifstream written(pokebot::card_file(generated, "TST-1"));
    CHECK(json::parse(written).at("name") == "Plainmon");
}

TEST_CASE("a card complete by translation gets its translation committed once, on its first printing", "[standard]") {
    TempDir dir;
    const std::filesystem::path generated = dir.path / "generated";
    const std::filesystem::path effects = dir.path / "effects";
    std::filesystem::create_directories(effects);
    json set = json::array();
    set.push_back(pokemon("001", "Drawmon", "Basic", 70, "Draw a card."));
    set.push_back(pokemon("101", "Drawmon", "Basic", 70, "Draw a card."));
    set.push_back(pokemon("002", "Oddmon", "Basic", 70, "Draw a card and win the game."));
    set.push_back(pokemon("003", "Plainmon", "Basic", 70, ""));
    write_pool({{"TST", set}}, kCorrections, generated);
    translate_generated(generated, effects);

    const Coverage before = standard_coverage({{"TST", set}}, kCorrections, effects);
    CHECK(commit_translations(before, generated, effects) == 1);
    std::ifstream in(pokebot::card_file(effects, "TST-1"));
    const json committed = json::parse(in);
    CHECK(committed.at("source") == "translator");
    CHECK(committed.at("attacks").at("Hit").at("effects").size() == 1);
    CHECK_FALSE(std::filesystem::exists(pokebot::card_file(effects, "TST-101")));
    CHECK_FALSE(std::filesystem::exists(pokebot::card_file(effects, "TST-2")));

    const Coverage after = standard_coverage({{"TST", set}}, kCorrections, effects);
    CHECK(named(after, "Drawmon")->translated);
    CHECK(named(after, "Drawmon")->effects_from == "TST-1");
    CHECK(commit_translations(after, generated, effects) == 0);
    link_reprints(generated, effects);
    const pokebot::CardDB db = pokebot::CardDB::load(generated, effects);
    CHECK(db.at("TST-101").attacks[0].effects.size() == 1);
}

TEST_CASE("the worklist has each card still missing effects once, the decks' first, then the newest sets, with what the translator read", "[standard]") {
    TempDir generated;
    TempDir effects;
    const auto card = [](const std::string& id, int hp, const std::string& text) {
        return json{{"id", id}, {"name", "Testmon"}, {"kind", "pokemon"}, {"rules", json::array()}, {"stage", "basic"}, {"hp", hp}, {"types", {"fire"}}, {"weakness", nullptr}, {"resistance", nullptr}, {"retreat", 1}, {"abilities", json::array()}, {"attacks", {{{"name", "Hit"}, {"cost", {"fire"}}, {"damage", 10}, {"damage_mod", "none"}, {"text", text}, {"effects", json::array()}}}}};
    };
    test::write_card(generated.path, "TST-1") << card("TST-1", 70, "Draw a card. Win the game.").dump();
    test::write_card(generated.path, "OLD-5") << card("OLD-5", 70, "Draw a card. Win the game.").dump();
    test::write_card(generated.path, "TST-2") << card("TST-2", 60, "Draw 2 cards.").dump();
    test::write_card(generated.path, "TST-3") << card("TST-3", 80, "Win the game.").dump();
    test::write_card(generated.path, "NEW-7") << card("NEW-7", 100, "Win the game.").dump();
    translate_generated(generated.path, effects.path);
    const pokebot::CardDB db = pokebot::CardDB::load(generated.path, effects.path);

    const std::vector<WorkCard> cards = build_worklist(generated.path, effects.path, db, {"NEW", "TST", "OLD"}, {"OLD-5"});
    REQUIRE(cards.size() == 3);
    CHECK(cards[0].id == "OLD-5");
    CHECK(cards[1].id == "NEW-7");
    CHECK(cards[2].id == "TST-3");
    CHECK(cards[0].in_decks);
    CHECK_FALSE(cards[1].in_decks);
    CHECK(cards[0].printings == std::vector<std::string>{"TST-1", "OLD-5"});
    CHECK(cards[0].kind == "pokemon");
    CHECK(cards[0].missing == std::vector<std::string>{"OLD-5 Testmon: attack Hit"});
    CHECK(cards[0].group == "attack: draw");
    CHECK(cards[2].group == "attack: nothing read");
    REQUIRE(cards[0].parts.size() == 1);
    CHECK(cards[0].parts[0].part == "attack Hit");
    CHECK(cards[0].parts[0].text == "Draw a card. Win the game.");
    CHECK(cards[0].parts[0].cost == "fire");
    CHECK(cards[0].parts[0].damage == "10");
    CHECK(cards[0].parts[0].unread.size() == 1);
    CHECK_FALSE(cards[0].parts[0].why.empty());

    const json written = worklist_json(cards);
    REQUIRE(written.at("cards").size() == 3);
    CHECK(written.at("cards")[0].at("group") == "attack: draw");
    CHECK(written.at("cards")[0].at("parts")[0].at("read")[0].at("op") == "draw");
}
