#pragma once

#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "cards/db/card_db.hpp"

namespace pokebot::import {

    struct WorkPart {
        std::string part;
        std::string text;
        std::string cost;
        std::string damage;
        nlohmann::json read = nlohmann::json::array();
        std::vector<std::string> unread;
        std::string why;
    };

    struct WorkCard {
        std::string id;
        std::string name;
        std::string kind;
        std::string group;
        bool in_decks = false;
        std::vector<std::string> printings;
        std::vector<std::string> missing;
        std::vector<WorkPart> parts;
    };

    std::vector<WorkCard> build_worklist(const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir, const CardDB& db,
                                         const CardLists& lists, const std::vector<std::string>& sets_newest_first, const std::set<std::string>& deck_ids);

    nlohmann::json worklist_json(const std::vector<WorkCard>& cards);

} // namespace pokebot::import
