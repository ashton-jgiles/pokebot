#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "cards/db/card_db.hpp"
#include "cards/text/card_text.hpp"
#include "text_check.hpp"

using nlohmann::json;
using pokebot::CardDB;
using pokebot::CardDef;
using pokebot::import::check_card_text;
using pokebot::import::TextCheck;

namespace {

    json pokemon(const json& effects, const std::string& damage_mod = "none", int damage = 30) {
        return json{{"id", "TST-1"},
                    {"name", "Testmon"},
                    {"kind", "pokemon"},
                    {"rules", json::array()},
                    {"stage", "basic"},
                    {"hp", 100},
                    {"types", {"fire"}},
                    {"weakness", nullptr},
                    {"resistance", nullptr},
                    {"retreat", 1},
                    {"abilities", json::array()},
                    {"attacks", {{{"name", "Hit"}, {"cost", {"fire"}}, {"damage", damage}, {"damage_mod", damage_mod}, {"text", "The real text."}, {"effects", effects}}}}};
    }

    json trainer(const std::string& kind, const json& effects, const json& requirements) {
        json card = {{"id", "TST-2"}, {"name", "Testcard"}, {"kind", "trainer"}, {"trainer_kind", kind}, {"rules", json::array()}, {"text", "The real text."}, {"effects", effects}};
        if (!requirements.empty()) {
            card["requires"] = requirements;
        }
        return card;
    }

    CardDef compiled(const json& card) {
        CardDB db;
        db.add(card.get<CardDef>());
        return db.at(card.at("id").get<std::string>());
    }

    std::string attack_text(const json& effects, const std::string& damage_mod = "none", int damage = 30) {
        return pokebot::write_attack_text(compiled(pokemon(effects, damage_mod, damage)).attacks[0]);
    }

    std::string round_trip(const json& card) {
        std::string out;
        for (const TextCheck& check : check_card_text(compiled(card))) {
            if (check.result != "same") {
                out += "\n  " + check.label + ": " + check.result + " " + check.why + "\n    " + check.written;
            }
        }
        return out;
    }

} // namespace

TEST_CASE("attacks are written in the current sets' words", "[card_text]") {
    CHECK(attack_text(json::parse(R"([{"op": "draw", "count": 1}])")) == "Draw a card.");
    CHECK(attack_text(json::parse(R"([{"op": "search_deck", "count": 2, "reveal": true, "filter": {"kind": "energy", "basic": true, "type": "fire"}}])")) ==
          "Search your deck for up to 2 Basic {R} Energy cards, reveal them, and put them into your hand. Then, shuffle your deck.");
    CHECK(attack_text(json::parse(R"([{"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "damage"}, {"op": "special_condition", "condition": "paralyzed"}]}])")) ==
          "Flip a coin. If tails, this attack does nothing. Your opponent's Active Pokémon is now Paralyzed.");
    CHECK(attack_text(json::parse(R"([{"op": "set_damage", "per": 20, "for_each": {"of": "hand", "player": "opponent"}}, {"op": "damage"}])"), "times", 20) ==
          "This attack does 20 damage for each card in your opponent's hand.");
    CHECK(attack_text(json::parse(R"([{"op": "damage_to", "targets": 2, "on": "bench", "amount": 20}])")) == "This attack also does 20 damage to 2 of your opponent's Benched Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "special_condition", "condition": "burned"}, {"op": "special_condition", "condition": "confused"}])")) ==
          "Your opponent's Active Pokémon is now Burned and Confused.");
    CHECK(pokebot::write_card_rules_text(compiled(trainer("item", json::parse(R"([{"op": "switch_active", "player": "opponent"}, {"op": "switch_active"}])"),
                                                          json::parse(R"([{"opponent_has_benched": true}])")))) ==
          "Switch in 1 of your opponent's Benched Pokémon to the Active Spot. If you do, switch your Active Pokémon with 1 of your Benched Pokémon.");
}

TEST_CASE("written attacks and Trainers read back as the effects they were written from", "[card_text]") {
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "draw", "count": 2}])"))).empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "search_deck", "count": 2, "reveal": true, "filter": {"kind": "energy", "basic": true, "type": "fire"}}])"))).empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "damage"}, {"op": "special_condition", "condition": "paralyzed"}]}])")))
              .empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "set_damage", "per": 20, "for_each": {"of": "hand", "player": "opponent"}}, {"op": "damage"}])"), "times", 20)).empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "damage_to", "targets": 2, "on": "bench", "amount": 20}])"))).empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "may", "effects": [{"op": "move_attached_energy", "count": 2, "to": "discard"}]},
                                             {"op": "if", "condition": {"moved_at_least": 1}, "then": [{"op": "add_damage", "amount": 60}]}, {"op": "damage"}])"),
                             "plus"))
              .empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "add_damage", "amount": 30}]}, {"op": "damage"}])"), "plus"))
              .empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "lasting", "effect": "cant_attack", "until": "your_next_turn"}])"))).empty());
    CHECK(round_trip(trainer("item", json::parse(R"([{"op": "discard_from_hand", "count": 2}, {"op": "search_deck", "count": 1, "filter": {"kind": "pokemon"}}])"),
                             json::parse(R"([{"hand_besides": 2}])")))
              .empty());
    CHECK(round_trip(trainer("supporter", json::parse(R"([{"op": "draw", "count": 3}])"), json::array())).empty());
    CHECK(round_trip(trainer("item", json::parse(R"([{"op": "switch_active", "player": "opponent"}, {"op": "switch_active"}])"), json::parse(R"([{"opponent_has_benched": true}])")))
              .empty());
    CHECK(round_trip(trainer("supporter", json::parse(R"([{"op": "switch_active", "filter": {"kind": "pokemon", "name_prefix": "Team Rocket's"}}, {"op": "switch_active", "player": "opponent"}])"),
                             json::parse(R"([{"active_is": {"kind": "pokemon", "name_prefix": "Team Rocket's"}}, {"bench_has": {"kind": "pokemon", "name_prefix": "Team Rocket's"}}])")))
              .empty());
    CHECK(round_trip(trainer("stadium", json::parse(R"([{"op": "search_deck", "count": 1, "to": "bench", "filter": {"kind": "pokemon", "stage": "basic"}}])"),
                             json::parse(R"([{"bench_not_full": true}])")))
              .empty());
}

TEST_CASE("a part the writer can't say yet says so", "[card_text]") {
    CHECK(pokebot::write_effects_text(json::parse(R"([{"op": "frobnicate"}])")) == "[no text for the op frobnicate].");
    json tool = trainer("tool", json::array(), json::array());
    tool["passive"] = json::parse(R"([{"modify": "max_hp", "add": 50}])");
    const auto parts = pokebot::write_card_text(compiled(tool));
    REQUIRE(parts.size() == 1);
    CHECK_FALSE(pokebot::fully_written(parts[0].text));
    const std::vector<TextCheck> checks = check_card_text(compiled(tool));
    REQUIRE(checks.size() == 1);
    CHECK(checks[0].result == "not written");
    CHECK(checks[0].real == "The real text.");
}

TEST_CASE("every committed translation's attacks and Trainer text read back the same", "[card_text]") {
    const std::filesystem::path root = POKEBOT_SOURCE_DIR;
    if (!std::filesystem::exists(root / "data/cards/generated")) {
        SKIP("no generated card data; run pokebot-import first");
    }
    const CardDB db = CardDB::load(root / "data/cards/generated", root / "data/cards/effects");
    std::string failures;
    int checked = 0;
    for (const auto& file : std::filesystem::directory_iterator(root / "data/cards/effects")) {
        std::ifstream in(file.path(), std::ios::binary);
        if (json::parse(in).value("source", "") != "translator") {
            continue;
        }
        const CardDef* card = db.find(file.path().stem().string());
        if (card == nullptr) {
            continue;
        }
        for (const TextCheck& check : check_card_text(*card)) {
            if (check.result == "not written") {
                continue;
            }
            ++checked;
            if (check.result != "same") {
                failures += "\n  " + check.label + ": " + check.result + " " + check.why + "\n    real:    " + check.real + "\n    written: " + check.written;
            }
        }
    }
    INFO("failures:" << failures);
    CHECK(failures.empty());
    CHECK(checked > 0);
}
