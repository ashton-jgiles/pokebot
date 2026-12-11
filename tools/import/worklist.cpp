#include "worklist.hpp"

#include <algorithm>
#include <charconv>
#include <map>
#include <tuple>
#include <utility>

#include "standard.hpp"
#include "translate.hpp"

namespace pokebot::import {

    namespace {

        using nlohmann::json;

        std::pair<std::string, int> split_id(const std::string& id) {
            const auto dash = id.rfind('-');
            if (dash == std::string::npos) {
                return {id, 0};
            }
            int number = 0;
            std::from_chars(id.data() + dash + 1, id.data() + id.size(), number);
            return {id.substr(0, dash), number};
        }

        std::string kind_of(const CardDef& card) {
            if (card.kind == CardKind::Pokemon) {
                return "pokemon";
            }
            if (card.kind == CardKind::Trainer) {
                return std::string(to_string(card.trainer_kind));
            }
            return card.energy_kind == EnergyKind::Special ? "special energy" : "basic energy";
        }

        std::string part_kind(const CardDef& card, const std::string& part) {
            if (part.starts_with("attack ")) {
                return "attack";
            }
            if (part.starts_with("ability ")) {
                return "Ability";
            }
            switch (card.trainer_kind) {
                case TrainerKind::Item:
                    return "Item";
                case TrainerKind::Supporter:
                    return "Supporter";
                case TrainerKind::Stadium:
                    return "Stadium";
                case TrainerKind::Tool:
                    return "Tool";
                case TrainerKind::None:
                    break;
            }
            return card.kind == CardKind::Energy ? "Special Energy" : "card";
        }

        void collect_ops(const json& value, std::set<std::string>& ops) {
            if (value.is_object()) {
                if (const auto op = value.find("op"); op != value.end() && op->is_string() && !op->get<std::string>().starts_with("_")) {
                    ops.insert(op->get<std::string>());
                }
            }
            if (value.is_object() || value.is_array()) {
                for (const json& item : value) {
                    collect_ops(item, ops);
                }
            }
        }

        std::string cost_text(const Attack& attack) {
            std::string out;
            for (const EnergyType type : attack.cost) {
                out += (out.empty() ? "" : " ") + std::string(to_string(type));
            }
            return out;
        }

        std::string damage_text(const Attack& attack) {
            if (attack.damage == 0 && attack.damage_mod == DamageMod::None) {
                return "";
            }
            const std::string damage = std::to_string(attack.damage);
            switch (attack.damage_mod) {
                case DamageMod::Plus:
                    return damage + "+";
                case DamageMod::Minus:
                    return damage + "-";
                case DamageMod::Times:
                    return damage + "×";
                case DamageMod::None:
                    break;
            }
            return damage;
        }

        WorkPart work_part(const CardDef& card, const std::string& gap, const CardTranslation& translation) {
            const std::string label = card.id + " " + card.name;
            const std::string rest = gap.size() > label.size() + 2 ? gap.substr(label.size() + 2) : "";
            WorkPart out;
            out.part = rest.empty() || rest == "no text to play it by" ? "card" : rest;
            if (rest == "no text to play it by") {
                out.why = rest;
                return out;
            }
            AttackContext context{card.name, DamageMod::None};
            if (rest.starts_with("attack ")) {
                for (const Attack& attack : card.attacks) {
                    if ("attack " + attack.name == rest) {
                        out.text = attack.text;
                        out.cost = cost_text(attack);
                        out.damage = damage_text(attack);
                        context = AttackContext{attack.name, attack.damage_mod};
                    }
                }
            } else if (rest.starts_with("ability ")) {
                for (const Ability& ability : card.abilities) {
                    if ("ability " + ability.name == rest) {
                        out.text = ability.text;
                        context.name = ability.name;
                    }
                }
            } else {
                out.text = card.text;
            }
            PartialRead read = read_what_it_can(out.text, context);
            out.read = std::move(read.blocks);
            out.unread = std::move(read.unread);
            for (const auto& [part, why] : translation.unread) {
                if (part == gap) {
                    out.why = why;
                }
            }
            return out;
        }

    } // namespace

    std::vector<WorkCard> build_worklist(const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir, const CardDB& db,
                                         const CardLists& lists, const std::vector<std::string>& sets_newest_first, const std::set<std::string>& deck_ids) {
        std::map<std::string, std::size_t> set_rank;
        for (std::size_t i = 0; i < sets_newest_first.size(); ++i) {
            set_rank.emplace(sets_newest_first[i], i);
        }
        const auto place = [&](const std::string& id) {
            const auto [set, number] = split_id(id);
            const auto rank = set_rank.find(set);
            return std::tuple{rank == set_rank.end() ? sets_newest_first.size() : rank->second, number, id};
        };

        std::map<std::string, std::vector<std::string>> by_signature;
        for (const auto& file : std::filesystem::directory_iterator(generated_dir)) {
            if (file.path().extension() != ".json") {
                continue;
            }
            const std::string id = file.path().stem().string();
            if (const CardDef* card = db.find(id)) {
                by_signature[card_signature(*card)].push_back(id);
            }
        }

        std::vector<WorkCard> out;
        for (auto& [signature, printings] : by_signature) {
            std::sort(printings.begin(), printings.end(), [&](const std::string& a, const std::string& b) { return place(a) < place(b); });
            if (std::any_of(printings.begin(), printings.end(), [&](const std::string& id) { return lists.listed(id); })) {
                continue;
            }
            const auto with_effects = std::find_if(printings.begin(), printings.end(), [&](const std::string& id) { return std::filesystem::exists(effects_dir / (id + ".json")); });
            const auto in_decks = std::find_if(printings.begin(), printings.end(), [&](const std::string& id) { return deck_ids.contains(id); });
            std::string chosen = printings.front();
            if (with_effects != printings.end()) {
                chosen = *with_effects;
            } else if (in_decks != printings.end()) {
                chosen = *in_decks;
            }
            const CardDef& card = db.at(chosen);
            WorkCard work;
            work.missing = readiness_gaps(card);
            if (work.missing.empty()) {
                continue;
            }
            work.id = card.id;
            work.name = card.name;
            work.kind = kind_of(card);
            work.in_decks = in_decks != printings.end();
            work.printings = printings;
            const CardTranslation translation = translate_card(card);
            std::vector<std::string> kinds;
            std::set<std::string> ops;
            for (const std::string& gap : work.missing) {
                work.parts.push_back(work_part(card, gap, translation));
                const std::string kind = part_kind(card, work.parts.back().part);
                if (std::find(kinds.begin(), kinds.end(), kind) == kinds.end()) {
                    kinds.push_back(kind);
                }
                collect_ops(work.parts.back().read, ops);
            }
            for (std::size_t i = 0; i < kinds.size(); ++i) {
                work.group += (i == 0 ? "" : " and ") + kinds[i];
            }
            work.group += ": ";
            if (ops.empty()) {
                work.group += "nothing read";
            }
            for (auto op = ops.begin(); op != ops.end(); ++op) {
                work.group += (op == ops.begin() ? "" : ", ") + *op;
            }
            out.push_back(std::move(work));
        }
        std::sort(out.begin(), out.end(), [&](const WorkCard& a, const WorkCard& b) { return std::tuple{!a.in_decks, place(a.id)} < std::tuple{!b.in_decks, place(b.id)}; });
        return out;
    }

    json worklist_json(const std::vector<WorkCard>& cards) {
        json list = json::array();
        for (const WorkCard& card : cards) {
            json parts = json::array();
            for (const WorkPart& part : card.parts) {
                json item = {{"part", part.part}, {"text", part.text}};
                if (!part.cost.empty()) {
                    item["cost"] = part.cost;
                }
                if (!part.damage.empty()) {
                    item["damage"] = part.damage;
                }
                item["read"] = part.read;
                item["unread"] = part.unread;
                if (!part.why.empty()) {
                    item["why"] = part.why;
                }
                parts.push_back(std::move(item));
            }
            list.push_back({{"id", card.id},
                            {"name", card.name},
                            {"kind", card.kind},
                            {"group", card.group},
                            {"in_decks", card.in_decks},
                            {"printings", card.printings},
                            {"missing", card.missing},
                            {"parts", std::move(parts)}});
        }
        return {{"cards", std::move(list)}};
    }

} // namespace pokebot::import
