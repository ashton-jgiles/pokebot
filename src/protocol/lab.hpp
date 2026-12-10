#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "agents/flat_mc/deck_model.hpp"
#include "cards/db/card_db.hpp"
#include "protocol/views.hpp"

namespace pokebot::protocol {

    struct Cards {
        Cards(CardDB cards, const std::filesystem::path& archetypes);
        Cards(const Cards&) = delete;
        Cards& operator=(const Cards&) = delete;

        CardDB db;
        ArchetypeLibrary library;
        DeckModel model;
    };

    std::shared_ptr<const Cards> load_cards(const std::filesystem::path& data);

    class Lab {
    public:
        virtual ~Lab() = default;

        virtual Json catalog(bool download) = 0;
        virtual Json search(const std::string& text, const std::string& kind, int limit) = 0;
        virtual Json check(const std::string& text, const CardDB& db) = 0;
        virtual std::shared_ptr<const Cards> import_cards(const std::vector<std::string>& ids, Json& report) = 0;
    };

} // namespace pokebot::protocol
