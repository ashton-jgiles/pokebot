#include "catalog.hpp"

#include <algorithm>
#include <exception>
#include <fstream>
#include <stdexcept>
#include <tuple>

namespace pokebot::import {

    namespace {

        constexpr std::string_view kLatin1 = "aaaaaaaceeeeiiiidnoooooxouuuuytsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
        static_assert(kLatin1.size() == 64);

    } // namespace

    CatalogSets read_catalog_sets(TcgdexClient& tcgdex, const std::filesystem::path& sets_file) {
        std::ifstream in(sets_file, std::ios::binary);
        if (!in) {
            throw std::runtime_error("cannot open " + sets_file.string());
        }
        const nlohmann::ordered_json codes = nlohmann::ordered_json::parse(in);
        CatalogSets out;
        for (const auto& item : codes.items()) {
            const std::string& code = item.key();
            try {
                out.sets.emplace_back(code, tcgdex.set_cards(code));
            } catch (const std::exception&) {
                out.missing.push_back(code);
            }
        }
        return out;
    }

    std::string fold_name(std::string_view text) {
        std::string out;
        out.reserve(text.size());
        for (std::size_t i = 0; i < text.size(); ++i) {
            const auto c = static_cast<unsigned char>(text[i]);
            if (c == 0xC3 && i + 1 < text.size()) {
                const auto next = static_cast<unsigned char>(text[i + 1]);
                if (next >= 0x80 && next <= 0xBF) {
                    out += kLatin1[next - 0x80U];
                    ++i;
                    continue;
                }
            }
            if (c == 0xE2 && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0x80 && static_cast<unsigned char>(text[i + 2]) == 0x99) {
                out += '\'';
                i += 2;
                continue;
            }
            out += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : text[i];
        }
        return out;
    }

    Catalog::Catalog(Coverage coverage, std::vector<std::string> missing_sets)
        : cards_(std::move(coverage.cards)), missing_sets_(std::move(missing_sets)) {
        for (std::size_t i = 0; i < cards_.size(); ++i) {
            for (const std::string& id : cards_[i].printings) {
                by_printing_.emplace(id, i);
            }
            by_signature_.emplace(card_signature(cards_[i].card), i);
            folded_.push_back(fold_name(cards_[i].card.name));
        }
    }

    Catalog Catalog::build(TcgdexClient& tcgdex, const std::filesystem::path& sets_file, const nlohmann::json& corrections,
                           const std::filesystem::path& effects_dir) {
        CatalogSets read = read_catalog_sets(tcgdex, sets_file);
        return Catalog(standard_coverage(read.sets, corrections, effects_dir), std::move(read.missing));
    }

    const StandardCard* Catalog::printing(std::string_view id) const {
        const auto it = by_printing_.find(id);
        return it == by_printing_.end() ? nullptr : &cards_[it->second];
    }

    const StandardCard* Catalog::same_card(const CardDef& card) const {
        const auto it = by_signature_.find(card_signature(card));
        return it == by_signature_.end() ? nullptr : &cards_[it->second];
    }

    std::vector<const StandardCard*> Catalog::search(std::string_view text, std::optional<CardKind> kind, std::size_t limit) const {
        const std::string wanted = fold_name(text);
        std::vector<std::tuple<bool, std::string_view, std::size_t>> found;
        for (std::size_t i = 0; i < cards_.size(); ++i) {
            if (kind && cards_[i].card.kind != *kind) {
                continue;
            }
            const std::size_t at = folded_[i].find(wanted);
            if (at != std::string::npos) {
                found.emplace_back(at != 0, folded_[i], i);
            }
        }
        std::sort(found.begin(), found.end());
        std::vector<const StandardCard*> out;
        for (const auto& entry : found) {
            if (out.size() == limit) {
                break;
            }
            out.push_back(&cards_[std::get<2>(entry)]);
        }
        return out;
    }

} // namespace pokebot::import
