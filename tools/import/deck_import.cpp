#include "deck_import.hpp"

#include <algorithm>
#include <exception>
#include <fstream>
#include <iterator>
#include <utility>

#include "convert.hpp"

namespace pokebot::import {

    namespace {

        constexpr const char* kTeraNote = "Pokemon ex: check whether it's Tera, then add its rules to ";
        constexpr const char* kProvidesNote = "Special Energy: fill in what it provides in its effects file";
        constexpr const char* kNoTextNote = "Trainer with no rules text";

        nlohmann::json effects_of(const std::filesystem::path& effects_dir, const std::string& id) {
            std::ifstream in(card_file(effects_dir, id), std::ios::binary);
            if (!in) {
                return nlohmann::json::object();
            }
            const nlohmann::json effects = nlohmann::json::parse(in, nullptr, false);
            return effects.is_object() ? effects : nlohmann::json::object();
        }

        bool settled_by(const std::string& note, const nlohmann::json& effects) {
            if (note.starts_with(kTeraNote)) {
                return effects.contains("rules");
            }
            if (note == kProvidesNote) {
                return effects.contains("provides") || effects.contains("provides_when");
            }
            if (note == kNoTextNote) {
                return std::any_of(effects.items().begin(), effects.items().end(), [](const auto& item) { return item.key() != "note" && item.key() != "source"; });
            }
            return false;
        }

        bool effects_file_sets(const std::filesystem::path& effects_dir, const std::string& id, const char* key) {
            std::ifstream in(card_file(effects_dir, id), std::ios::binary);
            if (!in) {
                return false;
            }
            try {
                return nlohmann::json::parse(in).contains(key);
            } catch (const nlohmann::json::exception&) {
                return false;
            }
        }

    } // namespace

    DeckImporter::DeckImporter(TcgdexClient& tcgdex, nlohmann::json corrections, CardPlaces places)
        : tcgdex_(tcgdex), corrections_(std::move(corrections)), places_(std::move(places)) {}

    std::vector<ImportedCard> DeckImporter::add(const Decklist& deck) {
        std::vector<ImportedCard> imported;
        for (const DeckEntry& entry : deck.entries) {
            if (!seen_.emplace(entry.set_code, entry.number).second) {
                continue;
            }
            ImportedCard& card = imported.emplace_back();
            card.label = entry.set_code + " " + std::to_string(entry.number);
            card.id = card_id(entry);
            try {
                import_card(entry, card);
            } catch (const std::exception& e) {
                ++failures_;
                card.error = e.what();
            }
        }
        return imported;
    }

    void DeckImporter::import_card(const DeckEntry& entry, ImportedCard& imported) {
        const nlohmann::json card = apply_corrections(tcgdex_.card({entry.set_code, entry.number}), corrections_);
        imported.name = card.at("name").get<std::string>();
        if (imported.name != expand_energy_symbols(entry.name) && !entry.name.starts_with("Basic {")) {
            ++name_mismatches_;
            imported.decklist_name = entry.name;
        }
        const std::string& id = imported.id;
        standard_printing_[id] = standard_legal(card);
        const Conversion conversion = convert_card(card, id);
        std::filesystem::create_directories(card_file(places_.generated, id).parent_path());
        std::ofstream(card_file(places_.generated, id), std::ios::binary) << nlohmann::json(conversion.card).dump(2) << '\n';
        const std::string label = id + " " + imported.name;
        review_ids_[label] = id;
        const bool provides_written = effects_file_sets(places_.effects, id, "provides");
        for (const std::string& problem : conversion.problems) {
            review_[label].push_back(problem);
        }
        for (const std::string& note : conversion.notes) {
            if (provides_written && conversion.card.kind == CardKind::Energy) {
                continue;
            }
            review_[label].push_back(note);
        }
        if (conversion.tera_unknown && !effects_file_sets(places_.effects, id, "rules")) {
            review_[label].push_back(kTeraNote + card_file("effects", id).generic_string());
        }
    }

    void DeckImporter::finish() {
        links_ = link_reprints(places_.generated, places_.effects);
        stored_ = translate_generated(places_.generated, places_.effects);
        for (auto it = review_.begin(); it != review_.end();) {
            const std::string& id = review_ids_.at(it->first);
            nlohmann::json effects = effects_of(places_.effects, id);
            if (effects.empty()) {
                if (const auto link = links_.find(id); link != links_.end()) {
                    effects = effects_of(places_.effects, link->second);
                }
            }
            std::erase_if(it->second, [&](const std::string& note) { return settled_by(note, effects); });
            it = it->second.empty() ? review_.erase(it) : std::next(it);
        }
    }

    Readiness DeckImporter::readiness(const Decklist& deck, const CardDB& db) const {
        std::vector<std::string> ids;
        for (const DeckEntry& entry : deck.entries) {
            if (const std::string id = card_id(entry); std::find(ids.begin(), ids.end(), id) == ids.end()) {
                ids.push_back(id);
            }
        }
        Readiness result;
        result.cards = ids.size();
        for (const std::string& id : ids) {
            const CardDef* card = db.find(id);
            if (card == nullptr) {
                result.lines.push_back("not imported: " + id);
                continue;
            }
            const std::vector<std::string> missing = missing_effects(*card);
            if (missing.empty()) {
                ++result.ready;
            }
            if (stored_.cards.contains(id)) {
                if (missing.empty()) {
                    ++result.translated;
                }
                result.lines.push_back("translated: " + id + " " + card->name);
            }
            for (const std::string& item : missing) {
                result.lines.push_back("needs effects: " + item);
            }
            if (const auto legal = standard_printing_.find(id); legal != standard_printing_.end() && !legal->second) {
                const auto link = links_.find(id);
                result.lines.push_back(link != links_.end() ? "older printing: " + id + " " + card->name + ", the same card as " + link->second
                                                            : "TCGdex doesn't mark this printing Standard-legal: " + id + " " + card->name);
            }
        }
        return result;
    }

} // namespace pokebot::import
