#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "cards/db/card_db.hpp"
#include "standard/catalog.hpp"
#include "core/decklist.hpp"

namespace pokebot::import {

    struct DeckCheck {
        Decklist deck;
        std::vector<std::string> unreadable;
        std::vector<std::string> problems;
        bool format_checked = false;
        int cards = 0;
        int ready = 0;
        int translated = 0;
        std::vector<std::string> to_import;
        std::vector<std::string> needs;

        bool legal() const { return unreadable.empty() && problems.empty(); }
    };

    Decklist parse_deck_lines(std::string_view text, std::vector<std::string>& unreadable);

    DeckCheck check_deck(std::string_view text, const Catalog& catalog, const CardDB& imported);

} // namespace pokebot::import
