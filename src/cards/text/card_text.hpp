#pragma once

#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "cards/card/card.hpp"

namespace pokebot {

    struct WrittenPart {
        std::string label;
        std::string attack;
        std::string ability;
        std::string text;
    };

    std::string write_effects_text(const nlohmann::json& effects);

    std::string write_attack_text(const Attack& attack);

    std::string write_card_rules_text(const CardDef& card);

    std::vector<WrittenPart> write_card_text(const CardDef& card);

    std::string write_rule_box(const CardDef& card);

    bool fully_written(const std::string& text);

} // namespace pokebot
