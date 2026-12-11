#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "cards/db/card_db.hpp"
#include "core/decklist.hpp"
#include "engine/shared/rng.hpp"

namespace pokebot {

    struct RandomDeckPool {
        std::vector<std::string> cards;
        std::map<std::string, std::size_t, std::less<>> card_of;
        std::vector<std::string> pokemon;
        std::vector<std::string> trainers;
        std::vector<std::string> special_energy;
        std::map<EnergyType, std::string> basic_energy;
    };

    RandomDeckPool random_deck_pool(const CardDB& db);

    Decklist random_deck(const RandomDeckPool& pool, const CardDB& db, Rng& rng);

} // namespace pokebot
