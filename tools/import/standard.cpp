#include "standard.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <set>
#include <string_view>

#include "cards/db/card_db.hpp"
#include "convert.hpp"
#include "translate.hpp"

namespace pokebot::import {
    namespace {

        using nlohmann::json;

        std::string clean(std::string_view text) {
            std::string out;
            bool in_tag = false;
            bool space = false;
            for (const char c : text) {
                if (c == '<') {
                    in_tag = true;
                } else if (c == '>' && in_tag) {
                    in_tag = false;
                } else if (!in_tag) {
                    if (std::isspace(static_cast<unsigned char>(c))) {
                        space = !out.empty();
                    } else {
                        if (space) {
                            out += ' ';
                            space = false;
                        }
                        out += c;
                    }
                }
            }
            return out;
        }

        json read_effects(const std::filesystem::path& file) {
            std::ifstream in(file, std::ios::binary);
            try {
                return json::parse(in);
            } catch (const json::parse_error& e) {
                throw CardDataError(file.filename().string() + ": " + e.what());
            }
        }

        void check_effects(StandardCard& entry, const std::filesystem::path& effects_dir) {
            json effects;
            for (const std::string& id : entry.printings) {
                const auto file = card_file(effects_dir, id);
                if (std::filesystem::exists(file)) {
                    effects = read_effects(file);
                    entry.effects_from = id;
                    entry.translated = effects.value("source", "") == "translator";
                    break;
                }
            }
            if (!effects.is_object()) {
                json overlay = translate_card(entry.card).overlay;
                if (!overlay.empty()) {
                    effects = std::move(overlay);
                    entry.translated = true;
                }
            }
            if (entry.card.rules.ex && !entry.card.rules.mega && !(effects.is_object() && effects.contains("rules"))) {
                entry.tera_unchecked = true;
            }
            try {
                CardDB db;
                db.add(effects.is_object() ? merge_effects(json(entry.card), effects).get<CardDef>() : entry.card);
                entry.card = db.at(entry.card.id);
                entry.missing = readiness_gaps(entry.card);
            } catch (const std::exception& e) {
                entry.problems.push_back(std::string(entry.translated ? "its translation doesn't load: " : "its effects don't load: ") + e.what());
            }
        }

    } // namespace

    std::string printing_id(const std::string& set_code, const std::string& local_id) {
        int number = 0;
        const auto [ptr, ec] = std::from_chars(local_id.data(), local_id.data() + local_id.size(), number);
        if (ec != std::errc{} || ptr != local_id.data() + local_id.size() || number <= 0) {
            return "";
        }
        return set_code + "-" + std::to_string(number);
    }

    bool standard_legal(const json& tcgdex) {
        const auto it = tcgdex.find("legal");
        if (it == tcgdex.end() || !it->is_object()) {
            return false;
        }
        const auto standard = it->find("standard");
        return standard != it->end() && standard->is_boolean() && standard->get<bool>();
    }

    std::string expand_energy_symbols(std::string name) {
        static const std::map<char, std::string> kTypes = {{'G', "Grass"}, {'R', "Fire"}, {'W', "Water"}, {'L', "Lightning"}, {'P', "Psychic"}, {'F', "Fighting"}, {'D', "Darkness"}, {'M', "Metal"}, {'N', "Dragon"}, {'C', "Colorless"}};
        for (std::size_t at = name.find('{'); at != std::string::npos && at + 2 < name.size(); at = name.find('{', at + 1)) {
            const auto type = kTypes.find(name[at + 1]);
            if (name[at + 2] == '}' && type != kTypes.end()) {
                name.replace(at, 3, type->second);
            }
        }
        return name;
    }

    std::string card_signature(const CardDef& card) {
        std::string s = card.name + '|' + std::to_string(static_cast<int>(card.kind)) + '|' + std::to_string(static_cast<int>(card.stage)) + '|' +
                        std::to_string(card.hp) + '|' + clean(card.text);
        for (const Ability& a : card.abilities) {
            s += "|A:" + a.name + ':' + clean(a.text);
        }
        for (const Attack& a : card.attacks) {
            s += "|T:" + a.name + ':' + std::to_string(a.damage) + std::to_string(static_cast<int>(a.damage_mod)) + ':' + clean(a.text);
        }
        return s;
    }

    Coverage standard_coverage(const std::vector<std::pair<std::string, json>>& sets, const json& corrections, const std::filesystem::path& effects_dir) {
        Coverage out;
        std::map<std::string, std::size_t> by_signature;
        for (const auto& [code, cards] : sets) {
            for (const json& tcgdex : cards) {
                ++out.printings;
                const json corrected = apply_corrections(tcgdex, corrections);
                if (!standard_legal(corrected)) {
                    ++out.not_legal[code];
                    continue;
                }
                const std::string id = printing_id(code, tcgdex.value("localId", ""));
                if (id.empty()) {
                    ++out.unnumbered;
                    continue;
                }
                StandardCard entry;
                std::string signature;
                try {
                    Conversion conversion = convert_card(corrected, id);
                    entry.card = std::move(conversion.card);
                    entry.problems = std::move(conversion.problems);
                    signature = card_signature(entry.card);
                } catch (const std::exception& e) {
                    entry.card.id = id;
                    entry.card.name = tcgdex.value("name", "");
                    entry.problems.push_back(e.what());
                    signature = "unreadable " + id;
                }
                const auto [it, added] = by_signature.emplace(signature, out.cards.size());
                if (added) {
                    entry.printings.push_back(id);
                    out.cards.push_back(std::move(entry));
                } else {
                    out.cards[it->second].printings.push_back(id);
                }
            }
        }

        std::map<std::string, std::set<Stage>> stages;
        for (const StandardCard& entry : out.cards) {
            if (entry.card.kind == CardKind::Pokemon) {
                stages[entry.card.name].insert(entry.card.stage);
            }
        }
        for (StandardCard& entry : out.cards) {
            if (entry.card.kind == CardKind::Pokemon && entry.card.stage == Stage::Basic && stages[entry.card.name].size() > 1) {
                entry.problems.push_back("a Basic, but another printing with this name is an evolution; check the card and add it to corrections.json");
            }
            std::erase(entry.problems, std::string("Trainer with no rules text"));
            if (entry.problems.empty()) {
                check_effects(entry, effects_dir);
            }
        }

        const auto textless = [](const CardDef& card) {
            return (card.kind == CardKind::Trainer || (card.kind == CardKind::Energy && card.energy_kind == EnergyKind::Special)) && card.text.empty() &&
                   card.abilities.empty() && card.attacks.empty();
        };
        const auto named = [](const CardDef& card) { return std::to_string(static_cast<int>(card.kind)) + ":" + card.name; };
        std::map<std::string, std::size_t> written;
        for (std::size_t i = 0; i < out.cards.size(); ++i) {
            if (!out.cards[i].effects_from.empty() && out.cards[i].card.kind != CardKind::Pokemon) {
                written.emplace(named(out.cards[i].card), i);
            }
        }
        for (StandardCard& entry : out.cards) {
            const auto it = written.find(named(entry.card));
            if (entry.effects_from.empty() && entry.problems.empty() && textless(entry.card) && it != written.end()) {
                entry.effects_from = out.cards[it->second].effects_from;
                entry.translated = out.cards[it->second].translated;
                entry.missing.clear();
            }
        }
        return out;
    }

    int commit_translations(const Coverage& coverage, const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir) {
        int written = 0;
        for (const StandardCard& entry : coverage.cards) {
            if (!entry.translated || !entry.problems.empty() || !entry.missing.empty() || !entry.effects_from.empty() || entry.printings.empty()) {
                continue;
            }
            const std::string& id = entry.printings.front();
            const std::filesystem::path generated_file = card_file(generated_dir, id);
            const std::filesystem::path effects_file = card_file(effects_dir, id);
            if (!std::filesystem::exists(generated_file) || std::filesystem::exists(effects_file)) {
                continue;
            }
            json plain;
            {
                std::ifstream in(generated_file, std::ios::binary);
                plain = json::parse(in);
            }
            plain.erase("translation");
            plain.erase("same_as");
            const CardTranslation read = translate_card(plain.get<CardDef>());
            if (read.overlay.empty() || !read.unread.empty()) {
                continue;
            }
            try {
                CardDB db;
                db.add(merge_effects(plain, read.overlay).get<CardDef>());
            } catch (const std::exception&) {
                continue;
            }
            json committed = read.overlay;
            committed["source"] = "translator";
            std::filesystem::create_directories(effects_file.parent_path());
            std::ofstream(effects_file, std::ios::binary) << committed.dump(2) << '\n';
            ++written;
        }
        return written;
    }

    PoolWrite write_pool(const std::vector<std::pair<std::string, json>>& sets, const json& corrections, const std::filesystem::path& generated_dir) {
        PoolWrite out;
        std::filesystem::create_directories(generated_dir);
        for (const auto& [code, cards] : sets) {
            for (const json& tcgdex : cards) {
                const json corrected = apply_corrections(tcgdex, corrections);
                const std::string id = printing_id(code, tcgdex.value("localId", ""));
                if (!standard_legal(corrected) || id.empty()) {
                    continue;
                }
                const std::filesystem::path file = card_file(generated_dir, id);
                if (std::filesystem::exists(file)) {
                    ++out.kept;
                    json kept = json::parse(std::ifstream(file, std::ios::binary), nullptr, false);
                    const json tags = corrected.value("pokebot_tags", json::array());
                    if (kept.is_object() && kept.value("tags", json::array()) != tags) {
                        if (tags.empty()) {
                            kept.erase("tags");
                        } else {
                            kept["tags"] = tags;
                        }
                        std::ofstream(file, std::ios::binary) << kept.dump(2) << '\n';
                    }
                    continue;
                }
                try {
                    const Conversion conversion = convert_card(corrected, id);
                    std::filesystem::create_directories(file.parent_path());
                    std::ofstream(file, std::ios::binary) << json(conversion.card).dump(2) << '\n';
                    ++out.written;
                } catch (const std::exception& e) {
                    out.failed.push_back(id + " " + tcgdex.value("name", "") + ": " + e.what());
                }
            }
        }
        return out;
    }

    std::map<std::string, std::string> link_reprints(const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir) {
        std::vector<std::pair<std::filesystem::path, json>> cards;
        for (const std::filesystem::path& file : card_files(generated_dir)) {
            std::ifstream in(file, std::ios::binary);
            cards.emplace_back(file, json::parse(in));
        }
        std::sort(cards.begin(), cards.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        const auto by_name_only = [](const json& card) {
            const std::string kind = card.value("kind", "");
            return (kind == "trainer" || (kind == "energy" && card.value("energy_kind", "") == "special")) && card.value("text", "").empty() &&
                   card.value("abilities", json::array()).empty() && card.value("attacks", json::array()).empty();
        };
        std::map<std::string, std::string> written;
        std::map<std::string, std::string> written_names;
        for (const auto& [path, card] : cards) {
            if (std::filesystem::exists(card_file(effects_dir, path.stem().string()))) {
                written.emplace(card_signature(card.get<CardDef>()), card.at("id").get<std::string>());
                if (card.value("kind", "") != "pokemon") {
                    written_names.emplace(card.value("kind", "") + ":" + card.value("name", ""), card.at("id").get<std::string>());
                }
            }
        }
        std::map<std::string, std::string> links;
        for (auto& [path, card] : cards) {
            std::string target;
            if (!std::filesystem::exists(card_file(effects_dir, path.stem().string()))) {
                if (const auto it = written.find(card_signature(card.get<CardDef>())); it != written.end()) {
                    target = it->second;
                } else if (const auto named = written_names.find(card.value("kind", "") + ":" + card.value("name", ""));
                           by_name_only(card) && named != written_names.end()) {
                    target = named->second;
                }
                if (!target.empty()) {
                    links.emplace(card.at("id").get<std::string>(), target);
                }
            }
            if (card.value("same_as", "") == target) {
                continue;
            }
            if (target.empty()) {
                card.erase("same_as");
            } else {
                card["same_as"] = target;
            }
            std::ofstream(path, std::ios::binary) << card.dump(2) << '\n';
        }
        return links;
    }

    StoredTranslations translate_generated(const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir) {
        const std::vector<std::filesystem::path> files = card_files(generated_dir);
        StoredTranslations out;
        for (const auto& path : files) {
            json card;
            {
                std::ifstream in(path, std::ios::binary);
                card = json::parse(in);
            }
            json translation;
            if (!std::filesystem::exists(card_file(effects_dir, path.stem().string())) && card.value("same_as", "").empty()) {
                json plain = card;
                plain.erase("translation");
                const CardDef def = plain.get<CardDef>();
                const CardTranslation read = translate_card(def);
                if (!read.overlay.empty()) {
                    try {
                        CardDB db;
                        db.add(merge_effects(plain, read.overlay).get<CardDef>());
                        translation = read.overlay;
                        out.cards.insert(def.id);
                        out.complete += read.unread.empty() ? 1 : 0;
                    } catch (const std::exception& e) {
                        out.problems.push_back(def.id + " " + def.name + ": its translation doesn't load: " + e.what());
                    }
                }
            }
            if (translation.is_null() ? !card.contains("translation") : card.contains("translation") && card.at("translation") == translation) {
                continue;
            }
            if (translation.is_null()) {
                card.erase("translation");
            } else {
                card["translation"] = translation;
            }
            std::ofstream(path, std::ios::binary) << card.dump(2) << '\n';
        }
        return out;
    }

} // namespace pokebot::import
