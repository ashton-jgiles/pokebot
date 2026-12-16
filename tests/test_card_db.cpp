#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "cards/db/card_db.hpp"
#include "support/card_files.hpp"

using nlohmann::json;
using pokebot::CardDataError;
using pokebot::CardDB;
using pokebot::CardDef;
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
    test::write_card(generated, "TST-1") << sample_pokemon().dump();
    test::write_card(generated, "OLD-1") << reprint.dump();
    test::write_card(generated, "OWN-1") << own.dump();
    test::write_card(effects, "TST-1") << R"({"attacks": {"Zap": {"effects": [{"op": "draw"}]}}})";
    test::write_card(effects, "OWN-1") << R"({"attacks": {"Zap": {"effects": [{"op": "draw"}, {"op": "draw"}]}}})";
    {
        const CardDB db = CardDB::load(generated, effects);
        CHECK(db.at("OLD-1").attacks[0].effects.size() == 1);
        CHECK(db.at("OWN-1").attacks[0].effects.size() == 2);
    }
    std::filesystem::remove(pokebot::card_file(effects, "TST-1"));
    CHECK_THROWS_AS(CardDB::load(generated, effects), CardDataError);
    std::filesystem::remove(pokebot::card_file(generated, "OLD-1"));
    std::filesystem::remove(pokebot::card_file(generated, "OWN-1"));
    std::filesystem::remove(pokebot::card_file(effects, "OWN-1"));
    test::write_card(effects, "NONE-1") << R"({"attacks": {"Zap": {"effects": []}}, "source": "translator"})";
    CHECK(CardDB::load(generated, effects).find("NONE-1") == nullptr);
    test::write_card(effects, "NONE-2") << R"({"attacks": {"Zap": {"effects": []}}})";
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
    test::write_card(generated, "TRN-1") << translated.dump();
    test::write_card(generated, "OWN-1") << written.dump();
    test::write_card(effects, "OWN-1") << R"({"attacks": {"Zap": {"effects": [{"op": "draw"}, {"op": "draw"}]}}})";
    {
        const CardDB db = CardDB::load(generated, effects);
        CHECK(db.at("TRN-1").attacks[0].effects.size() == 1);
        CHECK(db.at("OWN-1").attacks[0].effects.size() == 2);
    }
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
}

TEST_CASE("card files sit in a folder per set, and one outside its set's folder is an error", "[card_db]") {
    std::random_device rd;
    const auto root = std::filesystem::temp_directory_path() / ("pokebot-set-folders-" + std::to_string(rd()));
    CHECK(pokebot::set_code_of("DRI-15") == "DRI");
    CHECK(pokebot::card_file(root, "30C-154") == root / "30C" / "30C-154.json");
    CHECK(pokebot::card_files(root).empty());
    test::write_card(root, "TST-2") << "{}";
    test::write_card(root, "TST-1") << "{}";
    test::write_card(root, "OLD-1") << "{}";
    CHECK(pokebot::card_files(root) == std::vector<std::filesystem::path>{root / "OLD" / "OLD-1.json", root / "TST" / "TST-1.json", root / "TST" / "TST-2.json"});
    std::ofstream(root / "TST-3.json") << "{}";
    CHECK_THROWS_AS(pokebot::card_files(root), CardDataError);
    std::filesystem::remove(root / "TST-3.json");
    std::ofstream(root / "OLD" / "TST-4.json") << "{}";
    CHECK_THROWS_AS(pokebot::card_files(root), CardDataError);
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
}
