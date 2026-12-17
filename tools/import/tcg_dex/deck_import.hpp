#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "cards/db/card_db.hpp"
#include "core/decklist.hpp"
#include "standard/standard.hpp"
#include "tcgdex.hpp"

namespace pokebot::import {

    struct CardPlaces {
        std::filesystem::path generated;
        std::filesystem::path effects;
    };

    struct ImportedCard {
        std::string label;
        std::string id;
        std::string name;
        std::string decklist_name;
        std::string error;
    };

    struct Readiness {
        std::size_t cards = 0;
        std::size_t ready = 0;
        std::size_t translated = 0;
        std::vector<std::string> lines;
    };

    class DeckImporter {
    public:
        DeckImporter(TcgdexClient& tcgdex, nlohmann::json corrections, CardPlaces places);

        std::vector<ImportedCard> add(const Decklist& deck);
        void finish();
        Readiness readiness(const Decklist& deck, const CardDB& db) const;

        const std::map<std::string, std::vector<std::string>>& review() const { return review_; }
        std::size_t distinct() const { return seen_.size(); }
        int failures() const { return failures_; }
        int name_mismatches() const { return name_mismatches_; }
        const std::map<std::string, std::string>& links() const { return links_; }
        const StoredTranslations& translations() const { return stored_; }

    private:
        void import_card(const DeckEntry& entry, ImportedCard& imported);

        TcgdexClient& tcgdex_;
        nlohmann::json corrections_;
        CardPlaces places_;
        std::set<std::pair<std::string, int>> seen_;
        std::map<std::string, bool> standard_printing_;
        std::map<std::string, std::vector<std::string>> review_;
        std::map<std::string, std::string> review_ids_;
        std::map<std::string, std::string> links_;
        StoredTranslations stored_;
        int failures_ = 0;
        int name_mismatches_ = 0;
    };

} // namespace pokebot::import
