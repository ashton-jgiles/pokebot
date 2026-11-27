#pragma once

#include <algorithm>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "cards/db/card_db.hpp"
#include "core/decklist.hpp"

namespace test {

    struct RealDecks {
        pokebot::CardDB db;
        std::vector<pokebot::Decklist> decks;
        std::vector<std::string> names;

        const pokebot::Decklist& deck(const std::string& name) const {
            const auto it = std::find(names.begin(), names.end(), name);
            if (it == names.end()) {
                throw std::runtime_error("no deck " + name + " in data/decks");
            }
            return decks[static_cast<std::size_t>(it - names.begin())];
        }
    };

    // The project's real card data and decks, or nothing if pokebot-import hasn't been run.
    inline std::unique_ptr<RealDecks> load_real_decks() {
        const std::filesystem::path root = POKEBOT_SOURCE_DIR;
        if (!std::filesystem::exists(root / "data/cards/generated")) {
            return nullptr;
        }
        auto real = std::make_unique<RealDecks>();
        real->db = pokebot::CardDB::load(root / "data/cards/generated", root / "data/cards/effects");
        std::vector<std::filesystem::path> files;
        for (const auto& file : std::filesystem::directory_iterator(root / "data/decks")) {
            if (file.path().extension() == ".txt") {
                files.push_back(file.path());
            }
        }
        std::sort(files.begin(), files.end());
        for (const std::filesystem::path& file : files) {
            real->decks.push_back(pokebot::load_decklist(file));
            real->names.push_back(file.stem().string());
        }
        return real;
    }

} // namespace test
