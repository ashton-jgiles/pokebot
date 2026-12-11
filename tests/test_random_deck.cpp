#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "agents/random/random_agent.hpp"
#include "cards/db/card_db.hpp"
#include "cards/validator/deck_validator.hpp"
#include "harness/match.hpp"
#include "harness/random_deck.hpp"

using nlohmann::json;
using pokebot::CardDB;
using pokebot::CardDef;
using pokebot::CardKind;
using pokebot::Decklist;
using pokebot::EnergyKind;
using pokebot::random_deck;
using pokebot::random_deck_pool;
using pokebot::RandomDeckPool;
using pokebot::Rng;
using pokebot::Stage;

namespace {

    CardDef pokemon(const std::string& id, const std::string& name, const std::string& stage, const std::string& from, const std::string& type) {
        json card = {{"id", id}, {"name", name}, {"kind", "pokemon"}, {"stage", stage}, {"hp", 60}, {"types", {type}}, {"retreat", 1}, {"attacks", {{{"name", "Hit"}, {"cost", {type}}, {"damage", 20}}}}};
        if (!from.empty()) {
            card["evolves_from"] = from;
        }
        return card.get<CardDef>();
    }

    CardDef item(const std::string& id, const std::string& name, bool effects = true) {
        json card = {{"id", id}, {"name", name}, {"kind", "trainer"}, {"trainer_kind", "item"}, {"text", effects ? "Draw a card." : ""}};
        if (effects) {
            card["effects"] = json::array({{{"op", "draw"}, {"count", 1}}});
        }
        return card.get<CardDef>();
    }

    CardDef energy(const std::string& id, const std::string& type) {
        return json{{"id", id}, {"name", "Basic Energy"}, {"kind", "energy"}, {"energy_kind", "basic"}, {"provides", {type}}}.get<CardDef>();
    }

    CardDB test_pool() {
        std::vector<CardDef> cards;
        for (const std::string type : {"fire", "water"}) {
            const std::string set = type == "fire" ? "FIR" : "WAT";
            for (int n = 1; n <= 5; ++n) {
                cards.push_back(pokemon(set + "-" + std::to_string(n), set + " Basic " + std::to_string(n), "basic", "", type));
            }
            cards.push_back(pokemon(set + "-11", set + " Middle", "stage1", set + " Basic 1", type));
            cards.push_back(pokemon(set + "-12", set + " Top", "stage2", set + " Middle", type));
            cards.push_back(pokemon(set + "-13", set + " Lonely", "stage1", "Nobody", type));
        }
        cards.push_back(pokemon("OLD-1", "FIR Basic 1", "basic", "", "fire"));
        for (int n = 1; n <= 10; ++n) {
            cards.push_back(item("ITM-" + std::to_string(n), "Item " + std::to_string(n)));
        }
        cards.push_back(item("ITM-20", "Rare Candy"));
        cards.push_back(item("ITM-21", "Blank Item", false));
        cards.back().text.clear();
        cards.push_back(energy("NRG-1", "fire"));
        cards.push_back(energy("NRG-2", "water"));
        return CardDB::from(cards);
    }

} // namespace

TEST_CASE("the random deck pool has each complete card once, and every printing of it", "[random_deck]") {
    const CardDB db = test_pool();
    const RandomDeckPool pool = random_deck_pool(db);
    CHECK(pool.card_of.at("OLD-1") == pool.card_of.at("FIR-1"));
    CHECK_FALSE(pool.card_of.contains("ITM-21"));
    CHECK(pool.cards.size() == db.size() - 2);
    CHECK(pool.trainers.size() == 11);
    CHECK(pool.basic_energy.size() == 2);
    CHECK(pool.special_energy.empty());
}

TEST_CASE("a random deck is legal, of 1 or 2 types, with whole evolution lines and the parts in their ranges, the same for the same seed", "[random_deck]") {
    const CardDB db = test_pool();
    const RandomDeckPool pool = random_deck_pool(db);
    Rng rng(7);
    for (int deck_number = 0; deck_number < 30; ++deck_number) {
        const Decklist deck = random_deck(pool, db, rng);
        CHECK(pokebot::validate_deck(deck, db).legal());
        int pokemon = 0;
        int trainers = 0;
        int basic_energy = 0;
        std::set<pokebot::EnergyType> types;
        std::set<std::string> names;
        for (const pokebot::DeckEntry& entry : deck.entries) {
            const CardDef& card = db.at(pokebot::card_id(entry));
            names.insert(card.name);
            if (card.kind == CardKind::Pokemon) {
                pokemon += entry.count;
                types.insert(card.types.begin(), card.types.end());
            } else if (card.kind == CardKind::Trainer) {
                trainers += entry.count;
            } else if (card.energy_kind == EnergyKind::Basic) {
                basic_energy += entry.count;
            }
        }
        for (const pokebot::DeckEntry& entry : deck.entries) {
            const CardDef& card = db.at(pokebot::card_id(entry));
            if (card.kind == CardKind::Pokemon && card.stage != Stage::Basic) {
                CHECK(names.contains(card.evolves_from));
            }
            if (card.stage == Stage::Stage2) {
                CHECK(names.contains("Rare Candy"));
            }
            CHECK(card.name != "FIR Lonely");
            CHECK(card.name != "WAT Lonely");
        }
        CHECK(pokemon >= 12);
        CHECK(pokemon <= 20);
        CHECK(trainers >= 25);
        CHECK(trainers <= 35);
        CHECK(basic_energy >= 8);
        CHECK(types.size() <= 2);
    }
    Rng first(3);
    Rng second(3);
    CHECK(random_deck(pool, db, first) == random_deck(pool, db, second));
}

TEST_CASE("random decks from the real pool play with every invariant checked", "[random_deck]") {
    const std::filesystem::path root = POKEBOT_SOURCE_DIR;
    if (!std::filesystem::exists(root / "data/cards/generated")) {
        SKIP("no generated card data; run pokebot-import first");
    }
    const CardDB db = CardDB::load(root / "data/cards/generated", root / "data/cards/effects");
    const RandomDeckPool pool = random_deck_pool(db);
    Rng rng(1);
    for (std::uint64_t seed = 1; seed <= 4; ++seed) {
        const Decklist deck0 = random_deck(pool, db, rng);
        const Decklist deck1 = random_deck(pool, db, rng);
        CHECK(pokebot::validate_deck(deck0, db).legal());
        const pokebot::CardTable table(db, deck0, deck1);
        pokebot::RandomAgent agent0(seed * 2);
        pokebot::RandomAgent agent1(seed * 2 + 1);
        const pokebot::GameRecord record = pokebot::play_game(table, seed, agent0, agent1);
        CHECK(record.end != pokebot::GameEnd::ActionLimit);
    }
}
