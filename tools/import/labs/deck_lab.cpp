#include "deck_lab.hpp"

#include <charconv>
#include <fstream>
#include <stdexcept>
#include <utility>

#include "checks/deck_check.hpp"
#include "tcg_dex/deck_import.hpp"

namespace pokebot::import {

    namespace {

        using protocol::Json;

        std::string kind_name(CardKind kind) {
            switch (kind) {
                case CardKind::Pokemon:
                    return "pokemon";
                case CardKind::Trainer:
                    return "trainer";
                case CardKind::Energy:
                    return "energy";
            }
            return "unknown";
        }

        Json card_json(const StandardCard& entry) {
            return Json{{"name", entry.card.name},
                        {"kind", kind_name(entry.card.kind)},
                        {"printings", entry.printings},
                        {"newest", entry.printings.empty() ? std::string() : entry.printings.back()},
                        {"complete", entry.problems.empty() && entry.missing.empty()},
                        {"translated", entry.translated},
                        {"missing", entry.missing},
                        {"problems", entry.problems}};
        }

        std::optional<DeckEntry> entry_of(const std::string& id) {
            const std::size_t dash = id.rfind('-');
            if (dash == std::string::npos || dash == 0) {
                return std::nullopt;
            }
            int number = 0;
            const char* first = id.data() + dash + 1;
            const char* last = id.data() + id.size();
            const auto [end, error] = std::from_chars(first, last, number);
            if (error != std::errc{} || end != last || number <= 0) {
                return std::nullopt;
            }
            return DeckEntry{1, "", id.substr(0, dash), number};
        }

        nlohmann::json read_corrections(const std::filesystem::path& path) {
            std::ifstream in(path, std::ios::binary);
            if (!in) {
                throw std::runtime_error("cannot open " + path.string());
            }
            return nlohmann::json::parse(in);
        }

    } // namespace

    DeckLab::DeckLab(HttpClient& http, std::filesystem::path data, TcgdexOptions options)
        : http_(http), data_(std::move(data)), options_(std::move(options)) {
        options_.cache_dir = data_ / "cards" / "raw";
        options_.sets_file = data_ / "cards" / "sets.json";
        corrections_ = read_corrections(data_ / "cards" / "corrections.json");
    }

    TcgdexOptions DeckLab::offline() const {
        TcgdexOptions made = options_;
        made.offline = true;
        return made;
    }

    const Catalog& DeckLab::loaded() {
        if (!catalog_) {
            TcgdexClient tcgdex(http_, offline());
            catalog_ = Catalog::build(tcgdex, options_.sets_file, corrections_, data_ / "cards" / "effects");
        }
        return *catalog_;
    }

    Json DeckLab::catalog(bool download) {
        Json reply = Json::object();
        if (download) {
            TcgdexClient tcgdex(http_, options_);
            catalog_ = Catalog::build(tcgdex, options_.sets_file, corrections_, data_ / "cards" / "effects");
            reply["network_requests"] = tcgdex.network_requests();
        }
        const Catalog& current = loaded();
        reply["loaded"] = current.loaded();
        reply["complete"] = current.complete();
        reply["missing_sets"] = current.missing_sets();
        reply["cards"] = current.cards().size();
        return reply;
    }

    Json DeckLab::search(const std::string& text, const std::string& kind, int limit) {
        std::optional<CardKind> only;
        if (kind == "pokemon") {
            only = CardKind::Pokemon;
        } else if (kind == "trainer") {
            only = CardKind::Trainer;
        } else if (kind == "energy") {
            only = CardKind::Energy;
        }
        Json cards = Json::array();
        for (const StandardCard* entry : loaded().search(text, only, static_cast<std::size_t>(limit))) {
            cards.push_back(card_json(*entry));
        }
        return Json{{"cards", cards}};
    }

    Json DeckLab::check(const std::string& text, const CardDB& db) {
        const DeckCheck checked = check_deck(text, loaded(), db);
        Json entries = Json::array();
        for (const DeckEntry& entry : checked.deck.entries) {
            entries.push_back(Json{{"count", entry.count}, {"name", entry.name}, {"set", entry.set_code}, {"number", entry.number}});
        }
        return Json{{"legal", checked.legal()},
                    {"unreadable", checked.unreadable},
                    {"problems", checked.problems},
                    {"format_checked", checked.format_checked},
                    {"cards", checked.cards},
                    {"ready", checked.ready},
                    {"translated", checked.translated},
                    {"to_import", checked.to_import},
                    {"needs", checked.needs},
                    {"entries", entries}};
    }

    std::shared_ptr<const protocol::Cards> DeckLab::import_cards(const std::vector<std::string>& ids, Json& report) {
        std::vector<DeckEntry> entries;
        Json imported = Json::array();
        Json failed = Json::array();
        for (const std::string& id : ids) {
            if (const std::optional<DeckEntry> entry = entry_of(id)) {
                entries.push_back(*entry);
            } else {
                failed.push_back(Json{{"id", id}, {"error", "not a card id"}});
            }
        }
        TcgdexClient tcgdex(http_, options_);
        DeckImporter importer(tcgdex, corrections_, CardPlaces{data_ / "cards" / "generated", data_ / "cards" / "effects"});
        for (const ImportedCard& card : importer.add(Decklist{entries})) {
            if (card.error.empty()) {
                imported.push_back(Json{{"id", card.id}, {"name", card.name}});
            } else {
                failed.push_back(Json{{"id", card.id}, {"error", card.error}});
            }
        }
        std::filesystem::create_directories(data_ / "cards" / "generated");
        importer.finish();
        report["imported"] = imported;
        report["failed"] = failed;
        report["network_requests"] = tcgdex.network_requests();
        if (!failed.empty()) {
            return nullptr;
        }
        return protocol::load_cards(data_);
    }

} // namespace pokebot::import
