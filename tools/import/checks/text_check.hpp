#pragma once

#include <string>
#include <vector>

#include "cards/card/card.hpp"

namespace pokebot::import {

    struct TextCheck {
        std::string label;
        std::string real;
        std::string written;
        std::string result;
        std::string why;
        std::vector<std::string> facts;
        bool same_wording = false;
    };

    std::vector<TextCheck> check_card_text(const CardDef& card);

    std::vector<std::string> fact_differences(const std::string& real, const std::string& written);

    bool same_wording(const std::string& real, const std::string& written);

} // namespace pokebot::import
