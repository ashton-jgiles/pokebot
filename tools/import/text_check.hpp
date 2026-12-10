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
    };

    std::vector<TextCheck> check_card_text(const CardDef& card);

} // namespace pokebot::import
