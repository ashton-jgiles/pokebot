#include "deck_check.hpp"

#include <algorithm>
#include <map>
#include <sstream>
#include <utility>

#include "cards/validator/deck_validator.hpp"

namespace pokebot::import {

    namespace {

        constexpr std::string_view kFirstLine = "line 1: ";

        struct Known {
            CardDef card;
            const StandardCard* entry = nullptr;
            bool imported = false;
        };

        bool is_total_line(std::string_view line) {
            const std::size_t first = line.find_first_not_of(" \t\r");
            return first != std::string_view::npos && line.substr(first).starts_with("Total Cards:");
        }

    } // namespace

    Decklist parse_deck_lines(std::string_view text, std::vector<std::string>& unreadable) {
        Decklist deck;
        int line = 0;
        for (std::size_t start = 0; start <= text.size();) {
            const std::size_t end = text.find('\n', start);
            const std::string_view raw = text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
            ++line;
            if (!is_total_line(raw)) {
                std::istringstream in{std::string(raw)};
                try {
                    for (DeckEntry& entry : parse_decklist(in).entries) {
                        deck.entries.push_back(std::move(entry));
                    }
                } catch (const DecklistError& e) {
                    std::string message = e.what();
                    if (message.starts_with(kFirstLine)) {
                        message.erase(0, kFirstLine.size());
                    }
                    unreadable.push_back("line " + std::to_string(line) + ": " + message);
                }
            }
            if (end == std::string_view::npos) {
                break;
            }
            start = end + 1;
        }
        return deck;
    }

    DeckCheck check_deck(std::string_view text, const Catalog& catalog, const CardDB& imported) {
        DeckCheck check;
        check.deck = parse_deck_lines(text, check.unreadable);
        check.format_checked = catalog.complete();
        check.cards = check.deck.total_cards();

        std::map<std::string, Known> known;
        std::vector<std::string> order;
        std::vector<CardDef> cards;
        for (const DeckEntry& entry : check.deck.entries) {
            const std::string id = card_id(entry);
            if (known.contains(id)) {
                continue;
            }
            Known found;
            if (const CardDef* card = imported.find(id)) {
                found.card = *card;
                found.imported = true;
                found.entry = catalog.printing(id);
                if (found.entry == nullptr) {
                    found.entry = catalog.same_card(*card);
                }
            } else if (const StandardCard* listed = catalog.printing(id)) {
                found.card = listed->card;
                found.card.id = id;
                found.entry = listed;
            } else {
                continue;
            }
            order.push_back(id);
            cards.push_back(found.card);
            known.emplace(id, std::move(found));
        }

        check.problems = validate_deck(check.deck, CardDB::from(std::move(cards)), ": not in the cached Standard sets or imported").problems;
        if (check.format_checked) {
            for (const std::string& id : order) {
                const Known& found = known.at(id);
                if (catalog.printing(id) == nullptr && found.entry == nullptr) {
                    check.problems.push_back("not Standard-legal: " + id + " " + found.card.name);
                }
            }
        }

        std::map<std::string, std::vector<std::string>> missing;
        for (const std::string& id : order) {
            missing.emplace(id, readiness_gaps(known.at(id).card));
        }
        for (const DeckEntry& entry : check.deck.entries) {
            const auto it = known.find(card_id(entry));
            if (it == known.end()) {
                continue;
            }
            const Known& found = it->second;
            const bool unreadable = !found.imported && found.entry != nullptr && !found.entry->problems.empty();
            if (!unreadable && missing.at(it->first).empty()) {
                check.ready += entry.count;
                if (found.entry != nullptr && found.entry->translated) {
                    check.translated += entry.count;
                }
            }
        }

        for (const DeckEntry& entry : check.deck.entries) {
            const std::string id = card_id(entry);
            const auto it = known.find(id);
            if ((it == known.end() || !it->second.imported) && std::find(check.to_import.begin(), check.to_import.end(), id) == check.to_import.end()) {
                check.to_import.push_back(id);
            }
        }
        for (const std::string& id : order) {
            const Known& found = known.at(id);
            if (!found.imported) {
                for (const std::string& problem : found.entry->problems) {
                    check.needs.push_back(id + " " + found.card.name + ": " + problem);
                }
            }
            for (const std::string& item : missing.at(id)) {
                check.needs.push_back(item);
            }
        }
        return check;
    }

} // namespace pokebot::import
