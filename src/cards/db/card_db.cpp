#include "cards/db/card_db.hpp"

#include <fstream>
#include <utility>

namespace pokebot {

    namespace {
        using nlohmann::json;

        json read_json(const std::filesystem::path& path) {
            std::ifstream in(path, std::ios::binary);
            if (!in) {
                throw CardDataError("cannot open " + path.string());
            }
            try {
                return json::parse(in);
            } catch (const json::parse_error& e) {
                throw CardDataError(path.string() + ": " + e.what());
            }
        }

        void merge_named(json& list, const json& overrides, const std::string& what) {
            for (const auto& [name, patch] : overrides.items()) {
                bool found = false;
                for (auto& entry : list) {
                    if (entry.at("name") == name) {
                        entry.update(patch);
                        found = true;
                    }
                }
                if (!found) {
                    throw CardDataError("effects file names unknown " + what + " '" + name + "'");
                }
            }
        }
    } // namespace

    std::string card_id(const DeckEntry& entry) {
        return entry.set_code + "-" + std::to_string(entry.number);
    }

    json merge_effects(json generated, const json& overrides) {
        for (const auto& [key, value] : overrides.items()) {
            if (key == "attacks") {
                merge_named(generated["attacks"], value, "attack");
            } else if (key == "abilities") {
                merge_named(generated["abilities"], value, "ability");
            } else if (key != "note") {
                generated[key] = value;
            }
        }
        return generated;
    }

    json card_with_effects(const std::filesystem::path& generated_file, const std::filesystem::path& effects_dir) {
        json card = read_json(generated_file);
        const auto effects_file = effects_dir / generated_file.filename();
        if (std::filesystem::exists(effects_file)) {
            return merge_effects(std::move(card), read_json(effects_file));
        }
        if (const std::string same_as = card.value("same_as", ""); !same_as.empty()) {
            const auto linked = effects_dir / (same_as + ".json");
            if (!std::filesystem::exists(linked)) {
                throw CardDataError("same_as names " + same_as + ", which has no effects file");
            }
            return merge_effects(std::move(card), read_json(linked));
        }
        if (card.contains("translation")) {
            const json translation = card.at("translation");
            return merge_effects(std::move(card), translation);
        }
        return card;
    }

    CardDB CardDB::load(const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir) {
        CardDB db;
        for (const auto& file : std::filesystem::directory_iterator(generated_dir)) {
            if (file.path().extension() != ".json") {
                continue;
            }
            try {
                db.add(card_with_effects(file.path(), effects_dir).get<CardDef>());
            } catch (const CardDataError& e) {
                throw CardDataError(file.path().filename().string() + ": " + e.what());
            }
        }

        if (std::filesystem::exists(effects_dir)) {
            for (const auto& file : std::filesystem::directory_iterator(effects_dir)) {
                if (file.path().extension() == ".json" && !db.find(file.path().stem().string()) &&
                    read_json(file.path()).value("source", "") != "translator") {
                    throw CardDataError("effects file " + file.path().filename().string() + " has no matching card");
                }
            }
        }
        return db;
    }

    CardDB CardDB::from(std::vector<CardDef> cards) {
        CardDB db;
        for (CardDef& card : cards) {
            db.add(std::move(card));
        }
        return db;
    }

    void CardDB::add(CardDef card) {
        for (Attack& attack : card.attacks) {
            try {
                attack.program = compile_attack(attack.effects);
                attack.cost_changes = compile_passive(attack.cost_change);
                attack.conditions = compile_conditions(attack.requirements);
                for (const Modifier& m : attack.cost_changes) {
                    if (m.what != Modifies::AttackCost || m.to != AppliesTo::Holder) {
                        throw CardDataError("an attack's cost_change is an attack_cost on this Pokemon");
                    }
                }
            } catch (const CardDataError& e) {
                throw CardDataError(card.id + " attack '" + attack.name + "': " + e.what());
            }
        }
        try {
            if (card.trainer_kind == TrainerKind::Item || card.trainer_kind == TrainerKind::Supporter || card.trainer_kind == TrainerKind::Stadium ||
                (card.kind == CardKind::Energy && card.trigger != Trigger::None) || (card.trainer_kind == TrainerKind::Tool && card.trigger != Trigger::None)) {
                card.program = compile_trainer(card.effects);
            }
            card.conditions = compile_conditions(card.requirements);
            card.modifiers = compile_passive(card.passive);
            card.conditional_provides = compile_provides_when(card.provides_when);
            if (!card.returns.empty()) {
                const std::string to = card.returns.value("to", "");
                if (to != "hand" && to != "self") {
                    throw CardDataError("\"returns\" goes \"to\" \"hand\" or \"self\"");
                }
                card.returns_to = to == "hand" ? Zone::Hand : Zone::Self;
                card.returns_holder = compile_filter(card.returns.value("holder", json::object()));
            }
            if (!card.attack_holder.is_null()) {
                card.attack_holder_filter = compile_filter(card.attack_holder);
            }
            if (!card.reflip.is_null()) {
                card.reflip_holder = compile_filter(card.reflip);
            }
            if (!card.attach_only.is_null()) {
                card.attach_filter = compile_filter(card.attach_only);
            }
            if (card.is_fossil() && (card.hp <= 0 || card.trainer_kind != TrainerKind::Item)) {
                throw CardDataError("\"as_pokemon\" is for an Item, with an \"hp\"");
            }
        } catch (const CardDataError& e) {
            throw CardDataError(card.id + ": " + e.what());
        }
        for (Ability& ability : card.abilities) {
            try {
                ability.modifiers = compile_passive(ability.passive);
                ability.program = compile_trainer(ability.effects);
                ability.conditions = compile_conditions(ability.requirements);
            } catch (const CardDataError& e) {
                throw CardDataError(card.id + " ability '" + ability.name + "': " + e.what());
            }
        }
        card.modifier_kinds = 0;
        const auto note = [&card](const std::vector<Modifier>& modifiers) {
            for (const Modifier& m : modifiers) {
                card.modifier_kinds |= std::uint64_t{1} << static_cast<unsigned>(m.what);
            }
        };
        note(card.modifiers);
        for (const Ability& ability : card.abilities) {
            note(ability.modifiers);
        }
        const std::string id = card.id;
        cards_.insert_or_assign(id, std::move(card));
    }

    const CardDef* CardDB::find(std::string_view id) const {
        const auto it = cards_.find(id);
        return it == cards_.end() ? nullptr : &it->second;
    }

    const CardDef& CardDB::at(std::string_view id) const {
        if (const auto* card = find(id)) {
            return *card;
        }
        throw CardDataError("unknown card '" + std::string(id) + "'");
    }

    std::vector<std::string> missing_effects(const CardDef& c) {
        std::vector<std::string> missing;
        const std::string label = c.id + " " + c.name;
        const bool card_rules = !c.returns.empty() || c.prize_cut_once || !c.replaces.empty() || !c.as_pokemon.empty() || !c.attack_holder.is_null() ||
                                !c.reflip.is_null() || !c.attach_only.is_null() || !c.only_swapped_in.empty();
        if (!c.text.empty() && c.effects.empty() && c.passive.empty() && c.provides_when.empty() && !card_rules) {
            missing.push_back(label);
        }
        for (const auto& a : c.abilities) {
            if (!a.text.empty() && a.effects.empty() && a.passive.empty() && a.no_effect.empty() && a.rule.empty() && !a.setup_active) {
                missing.push_back(label + ": ability " + a.name);
            }
        }
        for (const auto& a : c.attacks) {
            if (!a.text.empty() && a.effects.empty() && a.cost_change.empty() && a.requirements.empty()) {
                missing.push_back(label + ": attack " + a.name);
            }
        }
        return missing;
    }

    std::vector<std::string> readiness_gaps(const CardDef& c) {
        std::vector<std::string> gaps = missing_effects(c);
        const bool needs_text = c.kind == CardKind::Trainer || (c.kind == CardKind::Energy && c.energy_kind == EnergyKind::Special);
        if (needs_text && c.text.empty() && c.effects.empty() && c.passive.empty() && c.provides_when.empty() && c.attacks.empty()) {
            gaps.push_back(c.id + " " + c.name + ": no text to play it by");
        }
        return gaps;
    }

    CardLists load_card_lists(const std::filesystem::path& engine_file, const std::filesystem::path& text_file, const CardDB& db) {
        CardLists lists;
        const auto in_pool = [&db](const std::filesystem::path& file, const std::string& id) {
            if (db.find(id) == nullptr) {
                throw CardDataError(file.filename().string() + ": " + id + " isn't a card in the pool");
            }
        };
        if (std::filesystem::exists(engine_file)) {
            const json engine = read_json(engine_file);
            if (!engine.is_object()) {
                throw CardDataError(engine_file.filename().string() + ": not an object of card ids and what the engine needs");
            }
            for (const auto& [id, need] : engine.items()) {
                in_pool(engine_file, id);
                if (!need.is_string() || need.get<std::string>().empty()) {
                    throw CardDataError(engine_file.filename().string() + ": " + id + " doesn't say what the engine needs");
                }
                lists.engine.emplace(id, need.get<std::string>());
            }
        }
        if (std::filesystem::exists(text_file)) {
            const json text = read_json(text_file);
            if (!text.is_array()) {
                throw CardDataError(text_file.filename().string() + ": not a list of card ids");
            }
            for (const json& item : text) {
                if (!item.is_string()) {
                    throw CardDataError(text_file.filename().string() + ": " + item.dump() + " isn't a card id");
                }
                const std::string id = item.get<std::string>();
                in_pool(text_file, id);
                if (!lists.text.insert(id).second) {
                    throw CardDataError(text_file.filename().string() + ": " + id + " is on it twice");
                }
                if (lists.engine.contains(id)) {
                    throw CardDataError(id + " is on both the engine list and the text list");
                }
            }
        }
        return lists;
    }

    std::vector<std::string> CardDB::ids() const {
        std::vector<std::string> out;
        out.reserve(cards_.size());
        for (const auto& entry : cards_) {
            out.push_back(entry.first);
        }
        return out;
    }

    std::vector<std::string> CardDB::missing_effects() const {
        std::vector<std::string> missing;
        for (const auto& entry : cards_) {
            for (std::string& item : pokebot::missing_effects(entry.second)) {
                missing.push_back(std::move(item));
            }
        }
        return missing;
    }

} // namespace pokebot