#pragma once

#include <filesystem>
#include <fstream>
#include <string_view>

#include "cards/db/card_db.hpp"

namespace test {

    inline std::ofstream write_card(const std::filesystem::path& dir, std::string_view id) {
        const std::filesystem::path file = pokebot::card_file(dir, id);
        std::filesystem::create_directories(file.parent_path());
        return std::ofstream(file);
    }

} // namespace test
