#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "cards/card/card.hpp"
#include "standard.hpp"
#include "tcg_dex/tcgdex.hpp"

namespace pokebot::import {

    struct CatalogSets {
        std::vector<std::pair<std::string, nlohmann::json>> sets;
        std::vector<std::string> missing;
    };

    CatalogSets read_catalog_sets(TcgdexClient& tcgdex, const std::filesystem::path& sets_file);

    std::string fold_name(std::string_view text);

    class Catalog {
    public:
        Catalog() = default;
        Catalog(Coverage coverage, std::vector<std::string> missing_sets);

        static Catalog build(TcgdexClient& tcgdex, const std::filesystem::path& sets_file, const nlohmann::json& corrections,
                             const std::filesystem::path& effects_dir);

        bool loaded() const { return !cards_.empty(); }
        bool complete() const { return loaded() && missing_sets_.empty(); }
        const std::vector<std::string>& missing_sets() const { return missing_sets_; }
        const std::vector<StandardCard>& cards() const { return cards_; }

        const StandardCard* printing(std::string_view id) const;
        const StandardCard* same_card(const CardDef& card) const;
        std::vector<const StandardCard*> search(std::string_view text, std::optional<CardKind> kind = std::nullopt, std::size_t limit = 50) const;

    private:
        std::vector<StandardCard> cards_;
        std::vector<std::string> missing_sets_;
        std::map<std::string, std::size_t, std::less<>> by_printing_;
        std::map<std::string, std::size_t> by_signature_;
        std::vector<std::string> folded_;
    };

} // namespace pokebot::import
