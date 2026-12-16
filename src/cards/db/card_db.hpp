#pragma once

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "cards/card/card.hpp"
#include "core/decklist.hpp"

namespace pokebot {
    std::string card_id(const DeckEntry& entry);

    // Card files sit in a folder per set: <dir>/DRI/DRI-15.json.
    std::string set_code_of(std::string_view id);
    std::filesystem::path card_file(const std::filesystem::path& dir, std::string_view id);
    std::vector<std::filesystem::path> card_files(const std::filesystem::path& dir);

    nlohmann::json merge_effects(nlohmann::json generated, const nlohmann::json& overrides);

    nlohmann::json card_with_effects(const std::filesystem::path& generated_file, const std::filesystem::path& effects_dir);

    std::vector<std::string> missing_effects(const CardDef& card);

    std::vector<std::string> readiness_gaps(const CardDef& card);

    class CardDB {
    public:
        static CardDB load(const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir);
        static CardDB from(std::vector<CardDef> cards);
        void add(CardDef card);
        const CardDef* find(std::string_view id) const;
        const CardDef& at(std::string_view id) const;
        std::size_t size() const { return cards_.size(); }
        std::vector<std::string> missing_effects() const;
        std::vector<std::string> ids() const;

    private:
        std::map<std::string, CardDef, std::less<>> cards_;
    };

} // namespace pokebot
