#include "cards/card/card.hpp"

#include <array>

namespace pokebot {
    namespace {

        using nlohmann::json;

        constexpr std::array<std::string_view, 11> kEnergyTypes{"grass", "fire", "water", "lightning", "psychic", "fighting", "darkness", "metal", "fairy", "dragon", "colorless"};
        constexpr std::array<std::string_view, 3> kCardKinds{"pokemon", "trainer", "energy"};
        constexpr std::array<std::string_view, 4> kStages{"none", "basic", "stage1", "stage2"};
        constexpr std::array<std::string_view, 5> kTrainerKinds{"none", "item", "supporter", "stadium", "tool"};
        constexpr std::array<std::string_view, 3> kEnergyKinds{"none", "basic", "special"};
        constexpr std::array<std::string_view, 4> kDamageMods{"none", "plus", "minus", "times"};

        template <class E, std::size_t N>
        std::string_view name_of(const std::array<std::string_view, N>& names, E value) {
            return names.at(static_cast<std::size_t>(value));
        }

        template <class E, std::size_t N>
        E parse_enum(const std::array<std::string_view, N>& names, std::string_view s, const char* what) {
            for (std::size_t i = 0; i < N; ++i) {
                if (names[i] == s) {
                    return static_cast<E>(i);
                }
            }
            throw CardDataError(std::string("unknown ") + what + " '" + std::string(s) + "'");
        }

        template <class T>
        T required(const json& j, const char* key) {
            if (!j.contains(key)) {
                throw CardDataError(std::string("missing field '") + key + "'");
            }
            return j.at(key).get<T>();
        }

        json energy_list(const std::vector<EnergyType>& types) {
            json out = json::array();
            for (const auto t : types) {
                out.push_back(to_string(t));
            }
            return out;
        }

        std::vector<EnergyType> parse_energy_list(const json& j) {
            std::vector<EnergyType> out;
            for (const auto& t : j) {
                out.push_back(energy_type_from_string(t.get<std::string>()));
            }
            return out;
        }

        json effects_or_empty(const json& j) {
            return j.contains("effects") ? j.at("effects") : json::array();
        }

        json abilities_json(const CardDef& c) {
            json abilities = json::array();
            for (const auto& a : c.abilities) {
                json ability = {{"name", a.name}, {"text", a.text}, {"effects", a.effects}};
                if (!a.passive.empty()) {
                    ability["passive"] = a.passive;
                }
                if (!a.requirements.empty()) {
                    ability["requires"] = a.requirements;
                }
                if (!a.once_per_turn) {
                    ability["once_per_turn"] = false;
                }
                if (a.one_per_name) {
                    ability["one_per_name"] = true;
                }
                if (a.active_only) {
                    ability["active_only"] = true;
                }
                if (a.bench_only) {
                    ability["bench_only"] = true;
                }
                if (a.no_stack) {
                    ability["no_stack"] = true;
                }
                if (a.trigger != Trigger::None) {
                    ability["trigger"] = to_string(a.trigger);
                }
                if (!a.no_effect.empty()) {
                    ability["no_effect"] = a.no_effect;
                }
                if (a.from_hand) {
                    ability["from_hand"] = true;
                }
                if (a.setup_active) {
                    ability["setup_active"] = true;
                }
                if (a.also_on_knock_out) {
                    ability["also_on_knock_out"] = true;
                }
                if (!a.rule.empty()) {
                    ability["rule"] = a.rule;
                }
                abilities.push_back(ability);
            }
            return abilities;
        }

        json attacks_json(const CardDef& c) {
            json attacks = json::array();
            for (const auto& a : c.attacks) {
                attacks.push_back({{"name", a.name},
                                   {"cost", energy_list(a.cost)},
                                   {"damage", a.damage},
                                   {"damage_mod", name_of(kDamageMods, a.damage_mod)},
                                   {"text", a.text},
                                   {"effects", a.effects}});
                if (a.first_turn) {
                    attacks.back()["first_turn"] = true;
                }
                if (!a.cost_change.empty()) {
                    attacks.back()["cost_change"] = a.cost_change;
                }
                if (!a.requirements.empty()) {
                    attacks.back()["requires"] = a.requirements;
                }
            }
            return attacks;
        }

        void read_abilities(const json& j, CardDef& c) {
            for (const auto& a : j.value("abilities", json::array())) {
                Ability ability;
                ability.name = required<std::string>(a, "name");
                ability.text = a.value("text", "");
                ability.effects = effects_or_empty(a);
                ability.passive = a.value("passive", json::array());
                ability.requirements = a.value("requires", json::array());
                ability.once_per_turn = a.value("once_per_turn", true);
                ability.one_per_name = a.value("one_per_name", false);
                ability.active_only = a.value("active_only", false);
                ability.bench_only = a.value("bench_only", false);
                ability.no_stack = a.value("no_stack", false);
                ability.trigger = trigger_from_string(a.value("trigger", "none"));
                ability.no_effect = a.value("no_effect", "");
                ability.from_hand = a.value("from_hand", false);
                ability.setup_active = a.value("setup_active", false);
                ability.also_on_knock_out = a.value("also_on_knock_out", false);
                ability.rule = a.value("rule", "");
                c.abilities.push_back(std::move(ability));
            }
        }

        void read_attacks(const json& j, CardDef& c) {
            for (const auto& a : j.value("attacks", json::array())) {
                Attack atk;
                atk.name = required<std::string>(a, "name");
                atk.cost = parse_energy_list(a.value("cost", json::array()));
                atk.damage = a.value("damage", 0);
                atk.damage_mod = parse_enum<DamageMod>(kDamageMods, a.value("damage_mod", "none"), "damage modifier");
                atk.text = a.value("text", "");
                atk.effects = effects_or_empty(a);
                atk.first_turn = a.value("first_turn", false);
                atk.cost_change = a.value("cost_change", json::array());
                atk.requirements = a.value("requires", json::array());
                c.attacks.push_back(std::move(atk));
            }
        }

    } // namespace

    std::string_view to_string(EnergyType type) {
        return name_of(kEnergyTypes, type);
    }

    std::string_view to_string(CardKind kind) {
        return name_of(kCardKinds, kind);
    }

    std::string_view to_string(Stage stage) {
        return name_of(kStages, stage);
    }

    std::string_view to_string(TrainerKind kind) {
        return name_of(kTrainerKinds, kind);
    }

    std::string_view to_string(EnergyKind kind) {
        return name_of(kEnergyKinds, kind);
    }

    EnergyType energy_type_from_string(std::string_view name) {
        return parse_enum<EnergyType>(kEnergyTypes, name, "energy type");
    }

    CardKind card_kind_from_string(std::string_view name) {
        return parse_enum<CardKind>(kCardKinds, name, "card kind");
    }

    int CardDef::prize_value() const {
        if (rules.ex && rules.mega) {
            return 3;
        }
        return rules.ex ? 2 : 1;
    }

    void to_json(json& j, const CardDef& c) {
        j = json{{"id", c.id}, {"tcgdex_id", c.tcgdex_id}, {"name", c.name}, {"kind", name_of(kCardKinds, c.kind)}};

        json rules = json::array();
        if (c.rules.ex) {
            rules.push_back("ex");
        }
        if (c.rules.mega) {
            rules.push_back("mega");
        }
        if (c.rules.tera) {
            rules.push_back("tera");
        }
        if (c.rules.ace_spec) {
            rules.push_back("ace_spec");
        }
        j["rules"] = rules;
        if (c.ancient || c.future) {
            j["tags"] = json::array({c.ancient ? "ancient" : "future"});
        }

        if (c.kind == CardKind::Pokemon) {
            j["stage"] = name_of(kStages, c.stage);
            if (!c.evolves_from.empty()) {
                j["evolves_from"] = c.evolves_from;
            }
            j["hp"] = c.hp;
            j["types"] = energy_list(c.types);
            j["weakness"] = c.weakness ? json{{"type", to_string(c.weakness->type)}, {"multiplier", c.weakness->multiplier}} : json(nullptr);
            j["resistance"] = c.resistance ? json{{"type", to_string(c.resistance->type)}, {"amount", c.resistance->amount}} : json(nullptr);
            j["retreat"] = c.retreat;

            j["abilities"] = abilities_json(c);
            j["attacks"] = attacks_json(c);

        } else {
            if (c.kind == CardKind::Trainer) {
                j["trainer_kind"] = name_of(kTrainerKinds, c.trainer_kind);
            }
            if (c.kind == CardKind::Energy) {
                j["energy_kind"] = name_of(kEnergyKinds, c.energy_kind);
                j["provides"] = energy_list(c.provides);
            }
            j["text"] = c.text;
            j["effects"] = c.effects;

            if (!c.requirements.empty()) {
                j["requires"] = c.requirements;
            }
            if (!c.passive.empty()) {
                j["passive"] = c.passive;
            }
            if (c.trigger != Trigger::None) {
                j["trigger"] = to_string(c.trigger);
            }
            if (!c.provides_when.empty()) {
                j["provides_when"] = c.provides_when;
            }
            if (c.discard_at_end_of_turn) {
                j["discard_at_end_of_turn"] = true;
            }
            if (c.stays_in_discard) {
                j["stays_in_discard"] = true;
            }
            if (!c.replaces.empty()) {
                j["replaces"] = c.replaces;
            }
            if (c.prize_cut_once) {
                j["prize_cut_once"] = true;
            }
            if (!c.returns.empty()) {
                j["returns"] = c.returns;
            }
            if (c.first_turn) {
                j["first_turn"] = true;
            }
            if (c.two_halves) {
                j["two_halves"] = true;
            }
            if (!c.abilities.empty()) {
                j["abilities"] = abilities_json(c);
            }
            if (!c.attacks.empty()) {
                j["attacks"] = attacks_json(c);
            }
            if (!c.as_pokemon.empty()) {
                j["as_pokemon"] = c.as_pokemon;
            }
            if (!c.attack_holder.is_null()) {
                j["attack_holder"] = c.attack_holder;
            }
            if (!c.reflip.is_null()) {
                j["reflip"] = c.reflip;
            }
            if (!c.attach_only.is_null()) {
                j["attach_only"] = c.attach_only;
            }
        }
        if (!c.only_swapped_in.empty()) {
            j["only_swapped_in"] = c.only_swapped_in;
        }
    }

    void from_json(const json& j, CardDef& c) {
        try {
            c = CardDef{};
            c.id = required<std::string>(j, "id");
            c.tcgdex_id = j.value("tcgdex_id", "");
            c.name = required<std::string>(j, "name");
            c.kind = parse_enum<CardKind>(kCardKinds, required<std::string>(j, "kind"), "card kind");

            for (const auto& r : j.value("rules", json::array())) {
                const auto rule = r.get<std::string>();
                if (rule == "ex") {
                    c.rules.ex = true;
                } else if (rule == "mega") {
                    c.rules.mega = true;
                } else if (rule == "tera") {
                    c.rules.tera = true;
                } else if (rule == "ace_spec") {
                    c.rules.ace_spec = true;
                } else {
                    throw CardDataError("unknown rule '" + rule + "'");
                }
            }
            for (const auto& t : j.value("tags", json::array())) {
                const auto tag = t.get<std::string>();
                if (tag == "ancient") {
                    c.ancient = true;
                } else if (tag == "future") {
                    c.future = true;
                } else {
                    throw CardDataError("unknown tag '" + tag + "'");
                }
            }

            if (c.kind == CardKind::Pokemon) {
                c.stage = parse_enum<Stage>(kStages, required<std::string>(j, "stage"), "stage");
                c.evolves_from = j.value("evolves_from", "");
                c.hp = required<int>(j, "hp");
                c.types = parse_energy_list(required<json>(j, "types"));
                if (const auto& w = j.value("weakness", json(nullptr)); !w.is_null()) {
                    c.weakness = Weakness{energy_type_from_string(required<std::string>(w, "type")), required<int>(w, "multiplier")};
                }
                if (const auto& r = j.value("resistance", json(nullptr)); !r.is_null()) {
                    c.resistance = Resistance{energy_type_from_string(required<std::string>(r, "type")), required<int>(r, "amount")};
                }
                c.retreat = j.value("retreat", 0);
                read_abilities(j, c);
                read_attacks(j, c);

            } else {
                if (c.kind == CardKind::Trainer) {
                    c.trainer_kind = parse_enum<TrainerKind>(kTrainerKinds, required<std::string>(j, "trainer_kind"), "trainer kind");
                } else {
                    c.energy_kind = parse_enum<EnergyKind>(kEnergyKinds, required<std::string>(j, "energy_kind"), "energy kind");
                    c.provides = parse_energy_list(j.value("provides", json::array()));
                }
                c.text = j.value("text", "");
                c.effects = effects_or_empty(j);
                c.requirements = j.value("requires", json::array());
                c.passive = j.value("passive", json::array());
                c.trigger = trigger_from_string(j.value("trigger", "none"));
                c.provides_when = j.value("provides_when", json::array());
                c.discard_at_end_of_turn = j.value("discard_at_end_of_turn", false);
                c.stays_in_discard = j.value("stays_in_discard", false);
                c.replaces = j.value("replaces", "");
                c.prize_cut_once = j.value("prize_cut_once", false);
                c.returns = j.value("returns", json::object());
                c.first_turn = j.value("first_turn", false);
                c.two_halves = j.value("two_halves", false);
                read_abilities(j, c);
                read_attacks(j, c);
                c.as_pokemon = j.value("as_pokemon", json::object());
                c.attack_holder = j.value("attack_holder", json());
                c.reflip = j.value("reflip", json());
                c.attach_only = j.value("attach_only", json());
                if (c.is_fossil()) {
                    c.stage = Stage::Basic;
                    c.hp = c.as_pokemon.value("hp", 0);
                    c.types = {energy_type_from_string(c.as_pokemon.value("type", "colorless"))};
                }
            }
            c.only_swapped_in = j.value("only_swapped_in", "");
        } catch (const json::exception& e) {
            throw CardDataError(std::string("bad card data: ") + e.what());
        }
    }
} // namespace pokebot
