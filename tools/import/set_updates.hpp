#pragma once

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "cards/card/card.hpp"
#include "core/decklist.hpp"
#include "standard.hpp"

namespace pokebot::import {

    struct SetFacts {
        std::string id;
        std::string series;
        std::string code;
        std::string name;
        std::string release_date;
        int cards = 0;
        int legal_cards = -1;
    };

    SetFacts set_facts(const nlohmann::json& detail, const std::string& series);

    int count_legal(const nlohmann::json& cards);

    std::vector<std::string> unmarked_cards(const nlohmann::json& cards);

    std::string newest_release(const nlohmann::json& sets_file, const std::vector<SetFacts>& sets);

    bool worth_counting(const SetFacts& set, const nlohmann::json& sets_file, const std::string& newest);

    struct CorrectionCheck {
        std::string set_id;
        int legal = 0;
        int cards = 0;
        std::vector<std::string> unmarked;
    };

    struct SetUpdate {
        std::vector<SetFacts> to_add;
        std::vector<SetFacts> without_code;
        std::vector<SetFacts> not_standard;
        std::vector<std::pair<std::string, std::string>> new_series;
        std::vector<CorrectionCheck> corrections_to_drop;
    };

    SetUpdate compare_sets(const nlohmann::json& sets_file, const std::vector<std::string>& known_series, const nlohmann::json& series_list,
                           const std::vector<SetFacts>& sets, const std::vector<CorrectionCheck>& corrections);

    std::string sentence_shape(const std::string& sentence);

    struct ShapeCount {
        std::string shape;
        int cards = 0;
        int alone = 0;
    };

    struct NewCards {
        int reprints = 0;
        std::vector<std::string> with_effects;
        std::vector<std::string> complete;
        std::vector<std::string> partial;
        std::vector<std::string> missing;
        std::vector<std::string> problems;
        std::vector<ShapeCount> shapes;
    };

    NewCards new_cards(const Coverage& coverage, const std::set<std::string>& set_codes);

    struct Rotation {
        std::map<std::string, std::string> left;
        int kept_by_reprint = 0;
    };

    Rotation find_rotation(const std::vector<CardDef>& generated, const Coverage& coverage);

    std::vector<std::string> rotated_entries(const Decklist& deck, const Rotation& rotation);

} // namespace pokebot::import
