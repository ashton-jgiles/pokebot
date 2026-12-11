#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "cards/db/card_db.hpp"
#include "core/decklist.hpp"

namespace pokebot {

    struct DeckValidation {
        std::vector<std::string> problems;

        bool legal() const { return problems.empty(); }
    };

    DeckValidation validate_deck(const Decklist& deck, const CardDB& db, std::string_view unknown_hint = "; run pokebot-import on this deck");

} // namespace pokebot