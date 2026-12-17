#include "set_updates.hpp"

#include <algorithm>
#include <cctype>
#include <tuple>

#include "translate.hpp"

namespace pokebot::import {
    namespace {

        using nlohmann::json;

        std::set<std::string> known_ids(const json& sets_file) {
            std::set<std::string> ids;
            for (const auto& [code, id] : sets_file.items()) {
                if (id.is_string()) {
                    ids.insert(id.get<std::string>());
                }
            }
            return ids;
        }

        std::string code_of(const std::string& printing) {
            const std::size_t dash = printing.rfind('-');
            return dash == std::string::npos ? printing : printing.substr(0, dash);
        }

        std::string named(const CardDef& card) {
            return std::to_string(static_cast<int>(card.kind)) + ":" + card.name;
        }

    } // namespace

    SetFacts set_facts(const json& detail, const std::string& series) {
        SetFacts out;
        out.id = detail.value("id", "");
        out.series = series;
        const json abbreviation = detail.value("abbreviation", json());
        out.code = abbreviation.is_object() ? abbreviation.value("official", "") : "";
        out.name = detail.value("name", "");
        out.release_date = detail.value("releaseDate", "");
        const json count = detail.value("cardCount", json());
        if (count.is_object()) {
            out.cards = count.value("total", 0);
        }
        return out;
    }

    int count_legal(const json& cards) {
        int legal = 0;
        if (!cards.is_array()) {
            return legal;
        }
        for (const json& card : cards) {
            legal += standard_legal(card) ? 1 : 0;
        }
        return legal;
    }

    std::vector<std::string> unmarked_cards(const json& cards) {
        std::vector<std::string> out;
        if (!cards.is_array()) {
            return out;
        }
        for (const json& card : cards) {
            if (card.is_object() && !standard_legal(card)) {
                out.push_back(card.value("id", "") + " " + card.value("name", ""));
            }
        }
        return out;
    }

    std::string newest_release(const json& sets_file, const std::vector<SetFacts>& sets) {
        const std::set<std::string> ids = known_ids(sets_file);
        std::string newest;
        for (const SetFacts& set : sets) {
            if (ids.contains(set.id) && set.release_date > newest) {
                newest = set.release_date;
            }
        }
        return newest;
    }

    bool worth_counting(const SetFacts& set, const json& sets_file, const std::string& newest) {
        if (known_ids(sets_file).contains(set.id)) {
            return false;
        }
        return newest.empty() || set.release_date.empty() || set.release_date >= newest;
    }

    SetUpdate compare_sets(const json& sets_file, const std::vector<std::string>& known_series, const json& series_list, const std::vector<SetFacts>& sets,
                           const std::vector<CorrectionCheck>& corrections) {
        SetUpdate out;
        const std::set<std::string> ids = known_ids(sets_file);
        const std::string newest = newest_release(sets_file, sets);
        std::vector<SetFacts> ordered = sets;
        std::stable_sort(ordered.begin(), ordered.end(),
                         [](const SetFacts& a, const SetFacts& b) { return std::tie(a.release_date, a.id) < std::tie(b.release_date, b.id); });
        for (const SetFacts& set : ordered) {
            if (ids.contains(set.id)) {
                continue;
            }
            if (!newest.empty() && !set.release_date.empty() && set.release_date < newest) {
                continue;
            }
            if (set.legal_cards > 0) {
                (set.code.empty() ? out.without_code : out.to_add).push_back(set);
            } else {
                out.not_standard.push_back(set);
            }
        }
        if (series_list.is_array()) {
            std::optional<std::size_t> last;
            for (std::size_t i = 0; i < series_list.size(); ++i) {
                const json& item = series_list[i];
                if (item.is_object() && std::find(known_series.begin(), known_series.end(), item.value("id", "")) != known_series.end()) {
                    last = i;
                }
            }
            for (std::size_t i = last ? *last + 1 : series_list.size(); i < series_list.size(); ++i) {
                const json& item = series_list[i];
                if (item.is_object()) {
                    out.new_series.emplace_back(item.value("id", ""), item.value("name", ""));
                }
            }
        }
        for (const CorrectionCheck& check : corrections) {
            if (check.legal > 0) {
                out.corrections_to_drop.push_back(check);
            }
        }
        return out;
    }

    std::string sentence_shape(const std::string& sentence) {
        std::string out;
        bool digits = false;
        for (const char c : sentence) {
            if (std::isdigit(static_cast<unsigned char>(c))) {
                if (!digits) {
                    out += '#';
                }
                digits = true;
            } else {
                out += c;
                digits = false;
            }
        }
        return out;
    }

    NewCards new_cards(const Coverage& coverage, const std::set<std::string>& set_codes) {
        NewCards out;
        std::map<std::string, ShapeCount> shapes;
        for (const StandardCard& entry : coverage.cards) {
            const auto inside = std::count_if(entry.printings.begin(), entry.printings.end(), [&](const std::string& id) { return set_codes.contains(code_of(id)); });
            if (inside == 0) {
                continue;
            }
            if (static_cast<std::size_t>(inside) < entry.printings.size()) {
                ++out.reprints;
                continue;
            }
            const std::string label = entry.printings.front() + " " + entry.card.name;
            if (!entry.problems.empty()) {
                out.problems.push_back(label);
            } else if (!entry.effects_from.empty() && !entry.translated) {
                out.with_effects.push_back(label);
            } else if (entry.missing.empty()) {
                out.complete.push_back(label);
            } else {
                (entry.translated ? out.partial : out.missing).push_back(label);
                std::set<std::string> unread;
                for (const auto& [part, why] : translate_card(entry.card).unread) {
                    unread.insert(sentence_shape(why));
                }
                for (const std::string& shape : unread) {
                    ShapeCount& count = shapes[shape];
                    count.shape = shape;
                    ++count.cards;
                    count.alone += unread.size() == 1 ? 1 : 0;
                }
            }
        }
        for (const auto& [shape, count] : shapes) {
            out.shapes.push_back(count);
        }
        std::sort(out.shapes.begin(), out.shapes.end(), [](const ShapeCount& a, const ShapeCount& b) {
            return std::tie(b.cards, b.alone, a.shape) < std::tie(a.cards, a.alone, b.shape);
        });
        return out;
    }

    Rotation find_rotation(const std::vector<CardDef>& generated, const Coverage& coverage) {
        std::set<std::string> legal_ids;
        std::set<std::string> signatures;
        std::set<std::string> names;
        for (const StandardCard& entry : coverage.cards) {
            legal_ids.insert(entry.printings.begin(), entry.printings.end());
            signatures.insert(card_signature(entry.card));
            if (entry.card.kind != CardKind::Pokemon) {
                names.insert(named(entry.card));
            }
        }
        Rotation out;
        for (const CardDef& card : generated) {
            if (legal_ids.contains(card.id)) {
                continue;
            }
            if (signatures.contains(card_signature(card)) || (card.kind != CardKind::Pokemon && names.contains(named(card)))) {
                ++out.kept_by_reprint;
                continue;
            }
            out.left.emplace(card.id, card.name);
        }
        return out;
    }

    std::vector<std::string> rotated_entries(const Decklist& deck, const Rotation& rotation) {
        std::vector<std::string> out;
        for (const DeckEntry& entry : deck.entries) {
            if (rotation.left.contains(printing_id(entry.set_code, std::to_string(entry.number)))) {
                out.push_back(to_line(entry));
            }
        }
        return out;
    }

} // namespace pokebot::import
