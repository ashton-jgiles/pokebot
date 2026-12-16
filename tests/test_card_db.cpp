#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "cards/db/card_db.hpp"

using nlohmann::json;
using pokebot::CardDataError;
using pokebot::CardDB;
using pokebot::CardDef;
using pokebot::CardLists;
using pokebot::load_card_lists;
using pokebot::merge_effects;

namespace {

    json sample_pokemon() {
        return json::parse(R"({
            "id": "TST-1", "name": "Testmon ex", "kind": "pokemon", "rules": ["ex"],
            "stage": "basic", "hp": 200, "types": ["psychic"], "weakness": null, "resistance": null,
            "retreat": 1, "abilities": [],
            "attacks": [{"name": "Zap", "cost": ["psychic"], "damage": 30, "damage_mod": "none",
                         "text": "Put 2 damage counters on 1 of your opponent's Pokemon.",
                         "effects": []}]})");
    }

} // namespace

TEST_CASE("card JSON round-trips through CardDef", "[card_db]") {
    const auto card = sample_pokemon().get<CardDef>();
    CHECK(json(card).get<CardDef>().attacks[0].damage == 30);
    CHECK(card.prize_value() == 2);
}

TEST_CASE("a database can be built from a list of cards, each compiled", "[card_db]") {
    CardDef first = sample_pokemon().get<CardDef>();
    CardDef second = first;
    second.id = "TST-2";
    const CardDB db = CardDB::from({first, second});
    CHECK(db.size() == 2);
    REQUIRE(db.find("TST-2") != nullptr);
    CHECK(db.at("TST-2").name == "Testmon ex");
    CHECK(db.find("TST-3") == nullptr);
}

TEST_CASE("effects files add rules and attack effects", "[card_db]") {
    const json overrides = json::parse(R"({
        "rules": ["ex", "tera"],
        "attacks": {"Zap": {"effects": [{"op": "place_damage_counters", "count": 2}]}}})");
    const auto card = merge_effects(sample_pokemon(), overrides).get<CardDef>();
    CHECK(card.rules.tera);
    CHECK(card.attacks[0].effects.size() == 1);
    CHECK(card.attacks[0].text.starts_with("Put 2")); // generated fields are kept
    CHECK_FALSE(merge_effects(sample_pokemon(), json{{"note", "an approximation"}}).contains("note"));
}

TEST_CASE("a Trainer with no text and no effects isn't ready to play", "[card_db]") {
    CardDef lantern;
    lantern.id = "TST-9";
    lantern.name = "Lantern";
    lantern.kind = pokebot::CardKind::Trainer;
    lantern.trainer_kind = pokebot::TrainerKind::Item;
    CHECK(pokebot::missing_effects(lantern).empty());
    CHECK(pokebot::readiness_gaps(lantern) == std::vector<std::string>{"TST-9 Lantern: no text to play it by"});
    CardDef cap = lantern;
    cap.trainer_kind = pokebot::TrainerKind::Tool;
    pokebot::Attack gift;
    gift.name = "Gift";
    cap.attacks = {gift};
    CHECK(pokebot::readiness_gaps(cap).empty());
    lantern.effects = json::array({json{{"op", "draw"}, {"count", 1}}});
    CHECK(pokebot::readiness_gaps(lantern).empty());
    CardDef plain;
    plain.id = "TST-8";
    plain.name = "Plain";
    plain.kind = pokebot::CardKind::Pokemon;
    CHECK(pokebot::readiness_gaps(plain).empty());
    CardDef energy;
    energy.id = "TST-7";
    energy.name = "Odd Energy";
    energy.kind = pokebot::CardKind::Energy;
    energy.energy_kind = pokebot::EnergyKind::Special;
    CHECK(pokebot::readiness_gaps(energy) == std::vector<std::string>{"TST-7 Odd Energy: no text to play it by"});
    energy.energy_kind = pokebot::EnergyKind::Basic;
    CHECK(pokebot::readiness_gaps(energy).empty());
}

TEST_CASE("effects files can't name attacks that don't exist", "[card_db]") {
    const json typo = json::parse(R"({"attacks": {"Zapp": {"effects": []}}})");
    CHECK_THROWS_AS(merge_effects(sample_pokemon(), typo), CardDataError);
}

TEST_CASE("lists everything that still needs effects", "[card_db]") {
    CardDB db;
    db.add(sample_pokemon().get<CardDef>());
    const auto missing = db.missing_effects();
    REQUIRE(missing.size() == 1);
    CHECK(missing[0] == "TST-1 Testmon ex: attack Zap");
}

TEST_CASE("an Ability marked no_effect isn't missing, and the reason is kept", "[card_db]") {
    auto pokemon = sample_pokemon();
    pokemon["abilities"] = json::parse(R"([{"name": "Damp", "text": "Does nothing here.", "no_effect": "nothing it stops is in our pool"}])");
    pokemon["attacks"][0]["effects"] = json::parse(R"([{"op": "draw", "count": 1}])");
    const auto card = pokemon.get<CardDef>();
    CHECK(card.abilities[0].no_effect == "nothing it stops is in our pool");
    const json saved = card;
    CHECK(saved.get<CardDef>().abilities[0].no_effect == card.abilities[0].no_effect);

    CardDB db;
    db.add(card);
    CHECK(db.missing_effects().empty());
}

TEST_CASE("bad card data is reported, not silently accepted", "[card_db]") {
    auto bad = sample_pokemon();
    bad["kind"] = "pokemonn";
    CHECK_THROWS_AS(bad.get<CardDef>(), CardDataError);

    auto wrong_type = sample_pokemon();
    wrong_type["hp"] = "200";
    CHECK_THROWS_AS(wrong_type.get<CardDef>(), CardDataError);
}

TEST_CASE("a card's same_as uses another card's effects file, unless it has its own", "[card_db]") {
    std::random_device rd;
    const auto root = std::filesystem::temp_directory_path() / ("pokebot-same-as-" + std::to_string(rd()));
    const auto generated = root / "generated";
    const auto effects = root / "effects";
    std::filesystem::create_directories(generated);
    std::filesystem::create_directories(effects);
    json reprint = sample_pokemon();
    reprint["id"] = "OLD-1";
    reprint["same_as"] = "TST-1";
    json own = sample_pokemon();
    own["id"] = "OWN-1";
    own["same_as"] = "TST-1";
    std::ofstream(generated / "TST-1.json") << sample_pokemon().dump();
    std::ofstream(generated / "OLD-1.json") << reprint.dump();
    std::ofstream(generated / "OWN-1.json") << own.dump();
    std::ofstream(effects / "TST-1.json") << R"({"attacks": {"Zap": {"effects": [{"op": "draw"}]}}})";
    std::ofstream(effects / "OWN-1.json") << R"({"attacks": {"Zap": {"effects": [{"op": "draw"}, {"op": "draw"}]}}})";
    {
        const CardDB db = CardDB::load(generated, effects);
        CHECK(db.at("OLD-1").attacks[0].effects.size() == 1);
        CHECK(db.at("OWN-1").attacks[0].effects.size() == 2);
    }
    std::filesystem::remove(effects / "TST-1.json");
    CHECK_THROWS_AS(CardDB::load(generated, effects), CardDataError);
    std::filesystem::remove(generated / "OLD-1.json");
    std::filesystem::remove(generated / "OWN-1.json");
    std::filesystem::remove(effects / "OWN-1.json");
    std::ofstream(effects / "NONE-1.json") << R"({"attacks": {"Zap": {"effects": []}}, "source": "translator"})";
    CHECK(CardDB::load(generated, effects).find("NONE-1") == nullptr);
    std::ofstream(effects / "NONE-2.json") << R"({"attacks": {"Zap": {"effects": []}}})";
    CHECK_THROWS_AS(CardDB::load(generated, effects), CardDataError);
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
}

TEST_CASE("a card's stored translation is used only when it has no effects file", "[card_db]") {
    std::random_device rd;
    const auto root = std::filesystem::temp_directory_path() / ("pokebot-translation-" + std::to_string(rd()));
    const auto generated = root / "generated";
    const auto effects = root / "effects";
    std::filesystem::create_directories(generated);
    std::filesystem::create_directories(effects);
    json translated = sample_pokemon();
    translated["id"] = "TRN-1";
    translated["translation"] = json::parse(R"({"attacks": {"Zap": {"effects": [{"op": "draw"}]}}})");
    json written = translated;
    written["id"] = "OWN-1";
    std::ofstream(generated / "TRN-1.json") << translated.dump();
    std::ofstream(generated / "OWN-1.json") << written.dump();
    std::ofstream(effects / "OWN-1.json") << R"({"attacks": {"Zap": {"effects": [{"op": "draw"}, {"op": "draw"}]}}})";
    {
        const CardDB db = CardDB::load(generated, effects);
        CHECK(db.at("TRN-1").attacks[0].effects.size() == 1);
        CHECK(db.at("OWN-1").attacks[0].effects.size() == 2);
    }
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
}

TEST_CASE("the engine and text lists name cards in the pool, each card on one list at most", "[card_db]") {
    std::random_device rd;
    const auto root = std::filesystem::temp_directory_path() / ("pokebot-lists-" + std::to_string(rd()));
    std::filesystem::create_directories(root);
    const auto engine = root / "engine-list.json";
    const auto text = root / "text-list.json";
    CardDef second = sample_pokemon().get<CardDef>();
    second.id = "TST-2";
    const CardDB db = CardDB::from({sample_pokemon().get<CardDef>(), second});
    const auto write = [&](const std::string& engine_json, const std::string& text_json) {
        std::ofstream(engine) << engine_json;
        std::ofstream(text) << text_json;
    };

    CHECK(load_card_lists(engine, text, db).engine.empty());
    write(R"({"TST-1": "a Pokémon put back into the deck from play"})", R"(["TST-2"])");
    const CardLists lists = load_card_lists(engine, text, db);
    CHECK(lists.engine.at("TST-1") == "a Pokémon put back into the deck from play");
    CHECK(lists.listed("TST-1"));
    CHECK(lists.listed("TST-2"));
    CHECK_FALSE(lists.listed("TST-3"));

    write(R"({"TST-1": "x"})", R"(["TST-1"])");
    CHECK_THROWS_AS(load_card_lists(engine, text, db), CardDataError);
    write(R"({"NONE-1": "x"})", "[]");
    CHECK_THROWS_AS(load_card_lists(engine, text, db), CardDataError);
    write("{}", R"(["NONE-1"])");
    CHECK_THROWS_AS(load_card_lists(engine, text, db), CardDataError);
    write("{}", R"(["TST-2", "TST-2"])");
    CHECK_THROWS_AS(load_card_lists(engine, text, db), CardDataError);
    write(R"({"TST-1": ""})", "[]");
    CHECK_THROWS_AS(load_card_lists(engine, text, db), CardDataError);
    write("[]", "{}");
    CHECK_THROWS_AS(load_card_lists(engine, text, db), CardDataError);
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
}

TEST_CASE("the committed engine and text lists name cards in the pool", "[card_db]") {
    const std::filesystem::path root = POKEBOT_SOURCE_DIR;
    if (!std::filesystem::exists(root / "data/cards/generated")) {
        SKIP("no generated card data; run pokebot-import first");
    }
    const CardDB db = CardDB::load(root / "data/cards/generated", root / "data/cards/effects");
    CHECK_NOTHROW(load_card_lists(root / "data/cards/engine-list.json", root / "data/cards/text-list.json", db));
}
