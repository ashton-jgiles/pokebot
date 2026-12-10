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

    struct CardLists {
        std::map<std::string, std::string, std::less<>> engine;
        std::set<std::string, std::less<>> text;
        bool listed(std::string_view id) const { return engine.contains(id) || text.contains(id); }
    };

    CardLists load_card_lists(const std::filesystem::path& engine_file, const std::filesystem::path& text_file, const CardDB& db);

} // namespace pokebot
