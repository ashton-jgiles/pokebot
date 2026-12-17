#include "cards/text/card_text.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <functional>
#include <string_view>
#include <utility>

namespace pokebot {
    namespace {

        using json = nlohmann::json;

        constexpr int kAll = 60;

        constexpr std::array<std::pair<std::string_view, std::string_view>, 11> kSymbols = {{
            {"grass", "{G}"},
            {"fire", "{R}"},
            {"water", "{W}"},
            {"lightning", "{L}"},
            {"psychic", "{P}"},
            {"fighting", "{F}"},
            {"darkness", "{D}"},
            {"metal", "{M}"},
            {"fairy", "{Y}"},
            {"dragon", "{N}"},
            {"colorless", "{C}"},
        }};

        constexpr std::array<std::pair<std::string_view, std::string_view>, 5> kConditions = {{
            {"asleep", "Asleep"},
            {"burned", "Burned"},
            {"confused", "Confused"},
            {"paralyzed", "Paralyzed"},
            {"poisoned", "Poisoned"},
        }};

        struct Context {
            bool attack = false;
            std::string attack_name;
            bool deals_damage = false;
            json requirements;
            json active_filter;
        };

        json implied_requirements(const json& blocks);

        std::string unwritten(const std::string& what) {
            return "[no text for " + what + "]";
        }

        std::string symbol(const json& type) {
            const std::string name = type.is_string() ? type.get<std::string>() : std::string();
            for (const auto& [key, value] : kSymbols) {
                if (key == name) {
                    return std::string(value);
                }
            }
            return unwritten("type " + name);
        }

        std::string condition_word(const std::string& name) {
            for (const auto& [key, value] : kConditions) {
                if (key == name) {
                    return std::string(value);
                }
            }
            return unwritten("Special Condition " + name);
        }

        std::string article(const std::string& noun) {
            const char first = noun.empty() ? ' ' : noun.front();
            const bool vowel = std::string_view("AEIOUaeiou").find(first) != std::string_view::npos;
            return (vowel ? "an " : "a ") + noun;
        }

        std::string listed(const std::vector<std::string>& items) {
            std::string out;
            for (std::size_t i = 0; i < items.size(); ++i) {
                if (i > 0) {
                    if (items.size() == 2) {
                        out += " and ";
                    } else {
                        out += i + 1 == items.size() ? ", and " : ", ";
                    }
                }
                out += items[i];
            }
            return out;
        }

        std::string capitalize(std::string text) {
            if (!text.empty() && std::islower(static_cast<unsigned char>(text.front()))) {
                text.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(text.front())));
            }
            return text;
        }

        std::string text_of(int n) {
            return std::to_string(n);
        }

        bool uses(const json& block, std::string_view op) {
            if (block.is_array()) {
                return std::any_of(block.begin(), block.end(), [&](const json& item) { return uses(item, op); });
            }
            if (!block.is_object()) {
                return false;
            }
            if (block.value("op", "") == op) {
                return true;
            }
            for (const char* list : {"effects", "then", "else"}) {
                if (block.contains(list) && uses(block.at(list), op)) {
                    return true;
                }
            }
            if (block.contains("options")) {
                return std::any_of(block.at("options").begin(), block.at("options").end(), [&](const json& option) { return uses(option, op); });
            }
            return false;
        }

        bool any_step(const json& block, const std::function<bool(const json&)>& test) {
            if (block.is_array()) {
                return std::any_of(block.begin(), block.end(), [&](const json& item) { return any_step(item, test); });
            }
            if (!block.is_object()) {
                return false;
            }
            if (test(block)) {
                return true;
            }
            for (const char* list : {"effects", "then", "else"}) {
                if (block.contains(list) && any_step(block.at(list), test)) {
                    return true;
                }
            }
            if (block.contains("options")) {
                return std::any_of(block.at("options").begin(), block.at("options").end(), [&](const json& option) { return any_step(option, test); });
            }
            return false;
        }

        constexpr const char* kFaceUpReminder = "(That Prize card remains face up for the rest of the game.)";

        std::string reminders(const json& effects) {
            std::string out;
            if (any_step(effects, [](const json& b) { return b.value("op", "") == "damage_to" && b.value("on", "any") != "active" && !b.contains("repeat"); })) {
                out += " (Don't apply Weakness and Resistance for Benched Pokémon.)";
            }
            if (any_step(effects, [](const json& b) {
                    return b.value("op", "") == "switch_active" && b.value("player", "you") == "opponent" && b.value("chooser", "you") == "opponent";
                })) {
                out += " (Your opponent chooses the new Active Pokémon.)";
            }
            return out;
        }

        bool changes_damage(const json& block) {
            return uses(block, "set_damage") || uses(block, "add_damage") || uses(block, "ignore_defender_effects") || uses(block, "ignore_weakness") ||
                   uses(block, "ignore_resistance");
        }

        std::string noun(const json& filter, bool plural);
        std::string colorless(int count);
        std::string condition_text(const json& condition);
        std::string energy_noun(json filter, bool plural, bool card_word);

        std::string requirement_text(const json& requirement) {
            std::string text = condition_text(requirement);
            if (requirement.contains("supporter_played") && text.ends_with(" during this turn")) {
                text.replace(text.size() - std::string(" during this turn").size(), std::string(" during").size(), "");
            }
            return text;
        }

        std::string options_noun(const json& options, bool plural) {
            std::string out;
            for (const json& option : options) {
                out += (out.empty() ? "" : " or ") + noun(option, plural);
            }
            return out;
        }

        std::string names_and(const json& filter) {
            if (!filter.contains("any_of") || filter.size() != 1) {
                return "";
            }
            std::string out;
            for (const json& option : filter.at("any_of")) {
                if (option.value("kind", "pokemon") != "pokemon" || !option.contains("name") || option.size() > 2) {
                    return "";
                }
                out += (out.empty() ? "" : " and ") + option.at("name").get<std::string>();
            }
            return out;
        }

        std::string pokemon_noun(json filter, bool plural) {
            filter.erase("kind");
            if (filter.contains("any_of") && filter.size() == 1) {
                return options_noun(filter.at("any_of"), plural);
            }
            for (const auto& [key, value] : filter.items()) {
                const bool known = key == "name_prefix" || key == "name_has" || key == "ancient" || key == "future" || key == "hp_left_at_most" || key == "damage_counters" || key == "damaged" || key == "stage" || key == "not_type" || key == "type" || key == "rule_box" || key == "max_hp" || key == "tera" ||
                                   key == "name" || key == "not_name" || key == "has_attack" || key == "has_ability" || key == "has_any_ability" || key == "mega" || key == "burned" || key == "has_tool" || key == "tool_name" || key == "has_energy" || key == "resistance" || key == "has_special_energy" || key == "energy_at_least" || key == "energy_at_most" || key == "poisoned" || key == "not_name_prefix" || key == "evolves_from" ||
                                   (key == "basic" && value == true);
                if (!known) {
                    return unwritten("the filter " + key);
                }
            }
            std::string words;
            if (filter.contains("name_prefix")) {
                words += filter.at("name_prefix").get<std::string>() + " ";
            }
            if (filter.value("burned", false)) {
                words += "Burned ";
            }
            if (filter.value("poisoned", false)) {
                words += "Poisoned ";
            }
            if (filter.contains("mega")) {
                words += filter.at("mega") == true ? "Mega Evolution " : "non-Mega Evolution ";
            }
            if (filter.value("ancient", false)) {
                words += "Ancient ";
            }
            if (filter.value("future", false)) {
                words += "Future ";
            }
            const std::string stage = filter.value("basic", false) ? "basic" : filter.value("stage", "");
            if (stage == "basic") {
                words += "Basic ";
            } else if (stage == "stage1") {
                words += "Stage 1 ";
            } else if (stage == "stage2") {
                words += "Stage 2 ";
            } else if (stage == "evolution") {
                words += "Evolution ";
            } else if (!stage.empty()) {
                return unwritten("the stage " + stage);
            }
            if (filter.contains("tera")) {
                words += filter.at("tera") == true ? "Tera " : "non-Tera ";
            }
            if (filter.contains("not_type")) {
                words += "non-" + symbol(filter.at("not_type")) + " ";
            }
            if (filter.contains("type")) {
                words += symbol(filter.at("type")) + " ";
            }
            words += filter.contains("name") ? filter.at("name").get<std::string>() : std::string("Pokémon");
            if ((filter.contains("rule_box") && filter.at("rule_box") == true) || filter.value("mega", false)) {
                words += " ex";
            }
            if (filter.contains("max_hp")) {
                words += " with " + text_of(filter.at("max_hp").get<int>()) + " HP or less";
            }
            if (filter.contains("resistance")) {
                words += " with " + symbol(filter.at("resistance")) + " Resistance";
            }
            const std::string has = plural ? " that have" : " that has";
            if (filter.contains("rule_box") && filter.at("rule_box") == false) {
                words += plural ? " that don't have a Rule Box" : " that doesn't have a Rule Box";
            }
            if (filter.value("has_tool", false)) {
                words += has + " a Pokémon Tool attached";
            }
            if (filter.contains("tool_name")) {
                words += has + " " + article(filter.at("tool_name").get<std::string>()) + " attached";
            }
            if (filter.value("has_special_energy", false)) {
                words += has + " any Special Energy attached";
            }
            if (filter.contains("energy_at_most")) {
                words += has + " " + text_of(filter.at("energy_at_most").get<int>()) + " or less Energy attached";
            }
            if (filter.contains("energy_at_least")) {
                words += has + " " + text_of(filter.at("energy_at_least").get<int>()) + " or more Energy attached";
            }
            if (filter.contains("has_energy")) {
                words += has + " any " + energy_noun(filter.at("has_energy"), false, false) + " attached";
            }
            if (filter.contains("has_attack")) {
                words += has + " the " + filter.at("has_attack").get<std::string>() + " attack";
            }
            if (filter.contains("name_has")) {
                words += has + " \"" + filter.at("name_has").get<std::string>() + (plural ? "\" in their name" : "\" in its name");
            }
            if (filter.contains("hp_left_at_most")) {
                words += has + " " + text_of(filter.at("hp_left_at_most").get<int>()) + " HP or less remaining";
            }
            if (filter.value("damaged", false)) {
                words += has + (plural ? " any damage counters on them" : " any damage counters on it");
            }
            if (filter.contains("damage_counters")) {
                words += has + " exactly " + text_of(filter.at("damage_counters").get<int>()) + (plural ? " damage counters on them" : " damage counters on it");
            }
            if (filter.contains("has_ability")) {
                words += has + " the " + filter.at("has_ability").get<std::string>() + " Ability";
            }
            if (filter.contains("has_any_ability")) {
                words += filter.at("has_any_ability") == true ? has + " an Ability" : has + " no Abilities";
            }
            if (filter.contains("evolves_from")) {
                words += (plural ? " that evolve from " : " that evolves from ") + filter.at("evolves_from").get<std::string>();
            }
            if (filter.contains("not_name")) {
                words += " other than " + filter.at("not_name").get<std::string>();
            }
            if (filter.contains("not_name_prefix")) {
                words += ", except for " + filter.at("not_name_prefix").get<std::string>() + " Pokémon";
            }
            return words;
        }

        std::string energy_noun(json filter, bool plural, bool card_word) {
            filter.erase("kind");
            for (const auto& [key, value] : filter.items()) {
                if (key != "basic" && key != "special" && key != "type" && key != "name") {
                    return unwritten("the Energy filter " + key);
                }
            }
            if (filter.contains("name")) {
                return filter.at("name").get<std::string>() + (card_word ? (plural ? " cards" : " card") : "");
            }
            std::string words;
            if (filter.contains("basic")) {
                words += filter.at("basic") == true ? "Basic " : "non-Basic ";
            }
            if (filter.contains("special")) {
                words += filter.at("special") == true ? "Special " : "non-Special ";
            }
            if (filter.contains("type")) {
                words += symbol(filter.at("type")) + " ";
            }
            words += "Energy";
            if (card_word) {
                words += plural ? " cards" : " card";
            }
            return words;
        }

        bool pokemon_keys(const json& filter) {
            for (const char* key : {"stage", "rule_box", "max_hp", "name_prefix", "name_has", "hp_left_at_most", "damage_counters", "damaged", "tera", "not_type", "has_attack", "has_ability", "has_any_ability", "mega", "poisoned", "not_name_prefix", "evolves_from"}) {
                if (filter.contains(key)) {
                    return true;
                }
            }
            return false;
        }

        std::string noun(const json& filter, bool plural) {
            const std::string cards = plural ? " cards" : " card";
            if (filter.contains("any_of")) {
                return filter.size() == 1 ? options_noun(filter.at("any_of"), plural) : unwritten("any_of beside other filters");
            }
            const std::string kind = filter.value("kind", "");
            if ((filter.value("ancient", false) || filter.value("future", false)) && filter.size() == 1) {
                return (filter.value("ancient", false) ? "Ancient" : "Future") + cards;
            }
            if (filter.contains("trainer")) {
                const std::string trainer = filter.at("trainer").get<std::string>();
                std::string base;
                if (trainer == "item") {
                    base = "Item";
                } else if (trainer == "supporter") {
                    base = "Supporter";
                } else if (trainer == "stadium") {
                    base = "Stadium";
                } else if (trainer == "tool") {
                    base = "Pokémon Tool";
                } else {
                    return unwritten("the Trainer kind " + trainer);
                }
                if (filter.contains("name")) {
                    return filter.at("name").get<std::string>();
                }
                if ((filter.value("ancient", false) || filter.value("future", false)) && filter.size() == (filter.contains("kind") ? 3U : 2U)) {
                    return (filter.value("ancient", false) ? "Ancient " : "Future ") + base + cards;
                }
                for (const char* part : {"name_prefix", "name_has"}) {
                    if (filter.contains(part) && filter.size() == (filter.contains("kind") ? 3U : 2U)) {
                        return base + cards + (plural ? " that have \"" : " that has \"") + filter.at(part).get<std::string>() + (plural ? "\" in their name" : "\" in its name");
                    }
                }
                if (filter.size() > (filter.contains("kind") ? 2U : 1U)) {
                    return unwritten("a Trainer filter with more than its kind");
                }
                return base + cards;
            }
            if (kind == "energy" || (kind.empty() && (filter.contains("special") || (filter.contains("basic") && !pokemon_keys(filter) && !filter.contains("type"))))) {
                return energy_noun(filter, plural, true);
            }
            if (kind == "pokemon" || pokemon_keys(filter) || (kind.empty() && filter.contains("type"))) {
                return pokemon_noun(filter, plural);
            }
            if (filter.contains("name") && (kind.empty() || kind == "trainer") && filter.size() <= 2U) {
                return filter.at("name").get<std::string>() + (kind == "trainer" ? (plural ? " cards" : " card") : "");
            }
            if (filter.contains("not_name") && kind.empty() && filter.size() == 1) {
                return (plural ? "cards other than " : "card other than ") + filter.at("not_name").get<std::string>();
            }
            if (kind == "trainer" && filter.size() == 1) {
                return "Trainer" + cards;
            }
            if (filter.empty()) {
                return plural ? "cards" : "card";
            }
            return unwritten("the filter " + filter.dump());
        }

        std::string quantity(int count, bool up_to, const std::string& singular, const std::string& plural) {
            if (count >= kAll && up_to) {
                return "any number of " + plural;
            }
            if (up_to) {
                return "up to " + text_of(count) + " " + (count == 1 ? singular : plural);
            }
            if (count == 1) {
                return article(singular);
            }
            return text_of(count) + " " + plural;
        }

        std::string card_list(const json& filter, int count, bool up_to) {
            if (filter.contains("any_of")) {
                std::string out;
                const json& options = filter.at("any_of");
                if (count == 1 && !up_to) {
                    for (const json& option : options) {
                        out += (out.empty() ? "" : " or ") + article(noun(option, false));
                    }
                    return out;
                }
                out = (up_to ? "up to " : "") + text_of(count) + " in any combination of ";
                bool first = true;
                for (const json& option : options) {
                    out += (first ? "" : " and ") + noun(option, true);
                    first = false;
                }
                return out;
            }
            return quantity(count, up_to, noun(filter, false), noun(filter, true));
        }

        std::string attached_energy(int count, bool up_to, const json& filter) {
            const std::string words = energy_noun(filter, false, false);
            if (count >= kAll) {
                return (up_to ? "any amount of " : "all ") + words;
            }
            if (up_to) {
                return "up to " + text_of(count) + " " + words;
            }
            if (count == 1) {
                return article(words);
            }
            return text_of(count) + " " + words;
        }

        std::string count_text(const json& count) {
            const std::string of = count.value("of", "");
            const std::string player = count.value("player", "you");
            const json filter = count.value("filter", json::object());
            const bool opponent = player == "opponent";
            if (of == "heads" || of == "tails") {
                return of;
            }
            if (of == "found") {
                return "card you find there";
            }
            if (of == "damage_counters") {
                return "damage counter on this Pokémon";
            }
            if (of == "target_damage_counters") {
                return "damage counter on that Pokémon";
            }
            if (of == "retreat_cost") {
                return opponent ? "{C} in your opponent's Active Pokémon's Retreat Cost" : "{C} in your Active Pokémon's Retreat Cost";
            }
            if (of == "hand") {
                if (opponent && !filter.empty()) {
                    return noun(filter, false) + " you find there";
                }
                return opponent ? "card in your opponent's hand" : "card in your hand";
            }
            if (of == "prizes_taken") {
                return opponent ? "Prize card your opponent has taken" : "Prize card you have taken";
            }
            if (of == "benched") {
                if (player == "each") {
                    return "Benched Pokémon (both yours and your opponent's)";
                }
                if (filter.contains("name") && filter.size() == (filter.contains("kind") ? 2U : 1U)) {
                    return (opponent ? "of your opponent's Benched " : "of your Benched ") + filter.at("name").get<std::string>();
                }
                if (!filter.empty()) {
                    return pokemon_noun(filter, false) + (opponent ? " on your opponent's Bench" : " on your Bench");
                }
                return opponent ? "of your opponent's Benched Pokémon" : "of your Benched Pokémon";
            }
            if (of == "active_energy") {
                if (player == "each") {
                    return "Energy attached to both Active Pokémon";
                }
                return opponent ? "Energy attached to your opponent's Active Pokémon" : "Energy attached to this Pokémon";
            }
            if (of == "self_energy") {
                if (filter.contains("type") && filter.size() == 1) {
                    return symbol(filter.at("type")) + " Energy attached to this Pokémon";
                }
                if (filter.value("basic", false) && filter.size() == 1) {
                    return "Basic Energy attached to this Pokémon";
                }
                if (filter == json{{"special", true}}) {
                    return "Special Energy card attached to this Pokémon";
                }
                return energy_noun(filter, false, false) + " attached to this Pokémon";
            }
            if (of == "deck") {
                return opponent ? "card in your opponent's deck" : "card in your deck";
            }
            if (of == "hand_above") {
                return std::string(opponent ? "card in your opponent's hand" : "card in your hand") + " beyond the first " + text_of(count.value("size", 0));
            }
            if (of == "prizes_left") {
                return opponent ? "Prize card your opponent has remaining" : "Prize card you have remaining";
            }
            if (of == "special_conditions") {
                return "Special Condition affecting your opponent's Active Pokémon";
            }
            if (of == "damage_counters_in_play") {
                return opponent ? "damage counter on all of your opponent's Pokémon" : "damage counter on all of your Pokémon";
            }
            if (of == "discarded") {
                return (filter.empty() ? std::string("card") : noun(filter, false)) + " you discarded in this way";
            }
            if (of == "energy_types") {
                return "type of " + energy_noun(filter, false, false) + " attached to all of your Pokémon";
            }
            if (of == "prizes_taken_last_turn") {
                return opponent ? "Prize card your opponent took during their last turn" : "Prize card you took during your last turn";
            }
            if (of == "damage_taken_last_turn") {
                return "damage done to this Pokémon by attacks during your opponent's last turn";
            }
            if (of == "in_play") {
                if (player == "each" && filter.contains("any_of") && filter.size() == 1) {
                    std::string names;
                    const json& options = filter.at("any_of");
                    for (std::size_t i = 0; i < options.size(); ++i) {
                        if (!options[i].contains("name_has") || options[i].size() != 1) {
                            return unwritten("this count in play");
                        }
                        names += (i == 0 ? "" : (i + 1 == options.size() ? " or " : ", ")) + std::string("\"") + options[i].at("name_has").get<std::string>() + "\"";
                    }
                    return "Pokémon in play that has " + names + " in its name (both yours and your opponent's)";
                }
                if (filter.contains("has_attack") && filter.size() == 1 && !opponent) {
                    return "of your Pokémon in play that has the " + filter.at("has_attack").get<std::string>() + " attack";
                }
                if (filter.empty()) {
                    return opponent ? "of your opponent's Pokémon in play" : "of your Pokémon in play";
                }
                if (filter == json{{"has_any_ability", true}}) {
                    return opponent ? "of your opponent's Pokémon in play that has an Ability" : "of your Pokémon in play that has an Ability";
                }
                if (const std::string names = names_and(filter); !names.empty()) {
                    return (opponent ? "of your opponent's " : "of your ") + names + " in play";
                }
                return (opponent ? "of your opponent's " : "of your ") + pokemon_noun(filter, true) + " in play";
            }
            if (of == "active_damage_counters") {
                return opponent ? "damage counter on your opponent's Active Pokémon" : "damage counter on your Active Pokémon";
            }
            if (of == "tools_in_play" && player == "each") {
                return "Pokémon Tool attached to all Pokémon";
            }
            if (of == "tools_in_play") {
                return opponent ? "Pokémon Tool attached to all of your opponent's Pokémon" : "Pokémon Tool attached to all of your Pokémon";
            }
            if (of == "energy_in_play") {
                if (count.contains("holder")) {
                    return energy_noun(filter, false, false) + " attached to all of " + (opponent ? "your opponent's " : "your ") + pokemon_noun(count.at("holder"), true);
                }
                if (player == "each") {
                    return (filter.empty() ? std::string("Energy") : energy_noun(filter, false, false)) + " attached to all Pokémon";
                }
                if (filter.empty()) {
                    return opponent ? "Energy attached to all of your opponent's Pokémon" : "Energy attached to all of your Pokémon";
                }
                if (filter.contains("any_of") && filter.size() == 1) {
                    std::string kinds;
                    for (const json& option : filter.at("any_of")) {
                        kinds += (kinds.empty() ? "" : " and each ") + energy_noun(option, false, false);
                    }
                    return kinds + (opponent ? " attached to all of your opponent's Pokémon" : " attached to all of your Pokémon");
                }
                return energy_noun(filter, false, false) + (opponent ? " attached to all of your opponent's Pokémon" : " attached to all of your Pokémon");
            }
            if (of == "moved") {
                return "card you discarded in this way";
            }
            if (of == "benched_damage_counters" && player == "you") {
                return "damage counter on all of your Benched " + pokemon_noun(filter, true);
            }
            if (of == "discard") {
                return noun(filter, false) + (opponent ? " in your opponent's discard pile" : " in your discard pile");
            }
            return unwritten("the count " + of);
        }

        std::string condition_text(const json& condition) {
            if (!condition.is_object() || condition.size() != 1) {
                return unwritten("the condition " + condition.dump());
            }
            const std::string key = condition.begin().key();
            const json& value = condition.begin().value();
            const std::string n = value.is_number_integer() ? text_of(value.get<int>()) : unwritten(key);
            if (key == "heads_at_least") {
                if (value == 1) {
                    return "heads";
                }
                if (value == 2) {
                    return "both of them are heads";
                }
                return "at least " + n + " of them are heads";
            }
            if (key == "knocked_out_by_attack_last_turn") {
                return "any of your Pokémon were Knocked Out by damage from an attack during your opponent's last turn";
            }
            if (key == "knocked_out_last_turn") {
                return "any of your Pokémon were Knocked Out during your opponent's last turn";
            }
            if (key == "moved_at_least") {
                return value == 1 ? "you attached Energy to a Pokémon in this way" : "you moved at least " + n + " cards in this way";
            }
            if (key == "drew_at_least") {
                return value == 1 ? "you drew any cards in this way" : "you drew at least " + n + " cards in this way";
            }
            if (key == "in_play_has") {
                if (value == json{{"tera", true}}) {
                    return "you have any Tera Pokémon in play";
                }
                if (value.is_object() && value.size() == 1 && value.contains("name")) {
                    return "you have " + value.at("name").get<std::string>() + " in play";
                }
                return "you have any " + pokemon_noun(value, false) + " in play";
            }
            if (key == "stadium_in_play") {
                if (value.is_object() && value.size() == 1 && value.contains("name")) {
                    return value.at("name").get<std::string>() + " is in play";
                }
                if (value.is_object() && value.size() == 1 && value.contains("name_has")) {
                    return "a Stadium that has \"" + value.at("name_has").get<std::string>() + "\" in its name is in play";
                }
                return value.is_object() ? unwritten("stadium_in_play with this filter") : std::string("a Stadium is in play");
            }
            if (key == "more_prizes_than_opponent") {
                return "you have more Prize cards remaining than your opponent";
            }
            if (key == "shares_type") {
                return "any of your Pokémon in play are the same type as any of your opponent's Pokémon in play";
            }
            if (key == "opponent_active_is") {
                if (value == json{{"rule_box", true}}) {
                    return "your opponent's Active Pokémon is a Pokémon ex";
                }
                if (value == json{{"has_special_energy", true}}) {
                    return "your opponent's Active Pokémon has any Special Energy attached";
                }
                if (value.size() == 1 && value.contains("damage_counters")) {
                    return "your opponent's Active Pokémon has exactly " + text_of(value.at("damage_counters").get<int>()) + " damage counters on it";
                }
                return "your opponent's Active Pokémon is " + article(pokemon_noun(value, false));
            }
            if (key == "opponent_active_damaged") {
                return "your opponent's Active Pokémon has any damage counters on it";
            }
            if (key == "opponent_discard_has") {
                if (value.is_object() && value.size() == 1 && value.contains("name_prefix")) {
                    return "your opponent has any cards in their discard pile that have \"" + value.at("name_prefix").get<std::string>() + "\" in the name";
                }
                return "your opponent has any " + noun(value, true) + " in their discard pile";
            }
            if (key == "opponent_hand_at_most") {
                return "your opponent has " + n + " or fewer cards in their hand";
            }
            if (key == "opponent_hand_exactly") {
                return "your opponent has exactly " + n + (value == 1 ? " card" : " cards") + " in their hand";
            }
            if (key == "hands_equal") {
                return "you have the same number of cards in your hand as your opponent";
            }
            if (key == "self_affected") {
                return "this Pokémon is affected by a Special Condition";
            }
            if (key == "supporter_played") {
                if (value.is_object() && value.size() == 1 && value.contains("name")) {
                    return "you played " + value.at("name").get<std::string>() + " from your hand during this turn";
                }
                if (value.is_object() && value.size() == 1 && value.contains("name_prefix")) {
                    return "you played a Supporter card that has \"" + value.at("name_prefix").get<std::string>() + "\" in its name from your hand during this turn";
                }
                if (value == json{{"ancient", true}} || value == json{{"future", true}}) {
                    return std::string(value.contains("ancient") ? "you played an Ancient" : "you played a Future") + " Supporter card from your hand during this turn";
                }
                return value.empty() ? "you played a Supporter card from your hand during this turn" : unwritten("this Supporter filter");
            }
            if (key == "opponent_retreat_at_least") {
                return "the Retreat Cost of your opponent's Active Pokémon is " + colorless(value.get<int>()) + " or more";
            }
            if (key == "opponent_retreat_at_most") {
                return value == 0 ? std::string("your opponent's Active Pokémon has no Retreat Cost")
                                  : "the Retreat Cost of your opponent's Active Pokémon is " + colorless(value.get<int>()) + " or less";
            }
            if (key == "opponent_in_play_has") {
                if (value == json{{"rule_box", true}}) {
                    return "your opponent has any Pokémon ex in play";
                }
                return "your opponent has any " + pokemon_noun(value, false) + " in play";
            }
            if (key == "self_no_energy") {
                return "this Pokémon has no Energy attached";
            }
            if (key == "count_at_least") {
                const std::string of = value.value("of", "");
                const json filter = value.value("filter", json::object());
                const int least = value.at("at_least").get<int>();
                if (of == "energy_in_play" && value.value("player", "you") == "you") {
                    return "you have at least " + text_of(least) + " " + energy_noun(filter, false, false) + " in play";
                }
                if (of == "discard" && value.value("player", "you") == "you") {
                    return "you have " + text_of(least) + " or more " + noun(filter, true) + " in your discard pile";
                }
                if (of == "hand" && value.value("player", "you") == "you") {
                    return "you have " + text_of(least) + " or more " + noun(filter, true) + " in your hand";
                }
                if (of == "benched") {
                    return std::string(value.value("player", "you") == "opponent" ? "your opponent has " : "you have ") + text_of(least) + " or more Benched " +
                           (filter.empty() ? std::string("Pokémon") : pokemon_noun(filter, true));
                }
                if (of == "self_energy") {
                    return "this Pokémon has " + text_of(least) + " or more " + energy_noun(filter, false, false) + " attached";
                }
                if (of == "damage_counters") {
                    return "this Pokémon has " + text_of(least) + " or more damage counters on it";
                }
                if (of == "deck" && value.value("player", "you") == "you") {
                    return least == 1 ? std::string("there are any cards in your deck") : "there are " + text_of(least) + " or more cards in your deck";
                }
                if (of == "in_play" && value.value("player", "you") == "you") {
                    return "you have " + text_of(least) + " or more " + (filter.empty() ? std::string("Pokémon") : pokemon_noun(filter, true)) + " in play";
                }
                return unwritten("count_at_least of " + of);
            }
            if (key == "energy_vs_opponent_active") {
                return value == "same" ? "this Pokémon and your opponent's Active Pokémon have the same amount of Energy attached"
                                       : "this Pokémon has more Energy attached than your opponent's Active Pokémon";
            }
            if (key == "opponent_active_affected") {
                return "your opponent's Active Pokémon is affected by a Special Condition";
            }
            if (key == "self_healed") {
                return "this Pokémon was healed during this turn";
            }
            if (key == "self_used_last_turn") {
                return "this Pokémon used " + value.get<std::string>() + " during your last turn";
            }
            if (key == "count_in") {
                const int least = value.value("at_least", -1);
                const int most = value.value("at_most", -1);
                std::string amount;
                if (most == 0 && value.value("of", "") == "hand" && value.value("player", "you") == "you") {
                    return "you have no cards in your hand";
                }
                if (least >= 0 && least == most) {
                    amount = "exactly " + text_of(least);
                } else if (least >= 0 && most >= 0) {
                    amount = text_of(least) + " to " + text_of(most);
                } else if (most >= 0) {
                    amount = text_of(most) + " or fewer";
                } else {
                    amount = text_of(least) + " or more";
                }
                const std::string of = value.value("of", "");
                const bool opponent = value.value("player", "you") == "opponent";
                const std::string owner = opponent ? "your opponent has " : "you have ";
                if (of == "hand") {
                    return owner + amount + " cards in " + (opponent ? "their" : "your") + " hand";
                }
                if (of == "deck") {
                    return "there are " + amount + " cards in " + std::string(opponent ? "your opponent's" : "your") + " deck";
                }
                if (of == "benched") {
                    return owner + amount + " Benched Pokémon";
                }
                if (of == "prizes_left") {
                    return owner + amount + " Prize cards remaining";
                }
                if (of == "in_play") {
                    const std::string kind = pokemon_noun(value.value("filter", json::object()), true);
                    return owner + (most == 0 ? std::string("no ") : amount + " ") + kind + " in play";
                }
                return unwritten("count_in of " + of);
            }
            if (key == "self_affected_by") {
                std::string words;
                for (std::size_t i = 0; i < value.size(); ++i) {
                    words += (i == 0 ? "" : (i + 1 == value.size() ? " or " : ", ")) + condition_word(value[i].get<std::string>());
                }
                return "this Pokémon is " + words;
            }
            if (key == "own_stadium_in_play") {
                return "you have a Stadium in play";
            }
            if (key == "all_benched") {
                return "all of your Benched Pokémon " + (value == json{{"damaged", true}} ? std::string("have at least 1 damage counter on them") : "are " + pokemon_noun(value, true));
            }
            if (key == "not_first_turn") {
                return "it isn't your first turn";
            }
            if (key == "all_in_play") {
                return "all of your Pokémon in play are " + pokemon_noun(value, true);
            }
            if (key == "not_used_last_turn") {
                return "none of your Pokémon used " + value.get<std::string>() + " during your last turn";
            }
            if (key == "second_players_first_turn") {
                return value == false ? "it isn't your first turn after going second" : "you go second, and only during your first turn";
            }
            if (key == "promoted_this_turn") {
                return "this Pokémon moved from your Bench to the Active Spot this turn";
            }
            if ((key == "knocked_out_last_turn" || key == "knocked_out_by_attack_last_turn") && value.is_object()) {
                return "any of your " + pokemon_noun(value, true) + " were Knocked Out" + (key == "knocked_out_by_attack_last_turn" ? " by damage from an attack" : "") +
                       " during your opponent's last turn";
            }
            if (key == "opponent_active_knocked_out") {
                return "your opponent's Pokémon is Knocked Out by damage from this attack";
            }
            if (key == "other_used_last_turn") {
                return "1 of your other " + pokemon_noun(value, false) + " used an attack during your last turn";
            }
            if (key == "self_evolved_from") {
                return "this Pokémon evolved from " + value.get<std::string>() + " during this turn";
            }
            if (key == "self_hp_at_most") {
                return "this Pokémon's remaining HP is " + n + " or less";
            }
            if (key == "opponent_active_has") {
                if (value == "any") {
                    return "your opponent's Active Pokémon is affected by a Special Condition";
                }
                return "your opponent's Active Pokémon is " + condition_word(value.get<std::string>());
            }
            if (key == "self_damaged") {
                return value == true ? "this Pokémon has any damage counters on it" : "this Pokémon has no damage counters on it";
            }
            if (key == "bench_damaged") {
                return "your Benched Pokémon have any damage counters on them";
            }
            if (key == "extra_energy_at_least") {
                return "this Pokémon has at least " + n + " extra Energy attached (in addition to this attack's cost)";
            }
            if (key == "bench_has") {
                if (value.contains("name") && value.size() == 1) {
                    return value.at("name").get<std::string>() + " is on your Bench";
                }
                if (value.contains("name_has") && value.size() == 1) {
                    return "a Pokémon that has \"" + value.at("name_has").get<std::string>() + "\" in its name is on your Bench";
                }
                return "you have any " + pokemon_noun(value, false) + " on your Bench";
            }
            if (key == "self_has_tool" && value.is_object() && value.size() == 1 && value.contains("name")) {
                return "this Pokémon has " + article(value.at("name").get<std::string>()) + " attached";
            }
            if (key == "self_has_tool") {
                return "this Pokémon has a Pokémon Tool attached";
            }
            if (key == "opponent_prizes_at_most") {
                return "your opponent has " + n + " or fewer Prize cards remaining";
            }
            if (key == "opponent_prizes_exactly") {
                return "your opponent has exactly " + n + (value == 1 ? " Prize card remaining" : " Prize cards remaining");
            }
            if (key == "prizes_exactly") {
                return "you have exactly " + n + (value == 1 ? " Prize card remaining" : " Prize cards remaining");
            }
            if (key == "self_has_energy") {
                return "this Pokémon has any " + energy_noun(value, false, false) + " attached";
            }
            if (key == "hand_besides") {
                return "you have at least " + n + " other cards in your hand";
            }
            if (key == "hand_besides_at_most") {
                return value == 0 ? "this is the last card in your hand" : "you have " + n + " or fewer other cards in your hand";
            }
            if (key == "hand_has") {
                return "you have " + article(noun(value, false)) + " in your hand";
            }
            if (key == "has_benched") {
                return "you have a Benched Pokémon";
            }
            if (key == "opponent_has_benched") {
                return "your opponent has a Benched Pokémon";
            }
            if (key == "bench_not_full") {
                return "your Bench isn't full";
            }
            if (key == "discard_has") {
                return "your discard pile has " + article(noun(value, false));
            }
            if (key == "active_is") {
                if (value.is_object() && value.contains("has_ability") && value.size() <= 2 && value.value("kind", "pokemon") == "pokemon") {
                    return "your Active Pokémon has the " + value.at("has_ability").get<std::string>() + " Ability";
                }
                return "your Active Pokémon is " + article(pokemon_noun(value, false));
            }
            if (key == "has_damaged") {
                if (value.is_object() && !value.empty()) {
                    return "any of your " + pokemon_noun(value, true) + " have damage counters on them";
                }
                return "any of your Pokémon have damage counters on them";
            }
            if (key == "active_damaged") {
                return "your Active Pokémon has damage counters on it";
            }
            if (key == "self_is") {
                return "this Pokémon is " + article(pokemon_noun(value, false));
            }
            if (key == "your_energy_has") {
                return "any of your Pokémon have " + article(energy_noun(value, false, false)) + " attached";
            }
            if (key == "attached_to_active") {
                return "you attached Energy to your Active Pokémon in this way";
            }
            if (key == "self_energy_at_least") {
                if (value == 1) {
                    return "this Pokémon has any Energy attached";
                }
                return "this Pokémon has at least " + n + " Energy attached";
            }
            if (key == "that_is") {
                return "that Pokémon is " + article(pokemon_noun(value, false));
            }
            if (key == "that_is_self") {
                return "that Pokémon is this Pokémon";
            }
            if (key == "that_active") {
                return "that Pokémon is in the Active Spot";
            }
            if (key == "active_affected_by") {
                std::string words;
                for (std::size_t i = 0; i < value.size(); ++i) {
                    words += (i == 0 ? "" : (i + 1 == value.size() ? " or " : ", ")) + condition_word(value[i].get<std::string>());
                }
                return "your Active Pokémon is " + words;
            }
            if (key == "opponent_stadium_in_play") {
                return "your opponent has a Stadium in play";
            }
            if (key == "weak_to_opponent_active") {
                return "this Pokémon has Weakness to your opponent's Active Pokémon's type";
            }
            if (key == "damage_taken_at_least") {
                return "this Pokémon took " + n + " or more damage from that attack";
            }
            if (key == "self_active") {
                return "this Pokémon is in the Active Spot";
            }
            if (key == "self_retreat_exactly") {
                return "this Pokémon has a Retreat Cost of exactly " + n;
            }
            if (key == "your_first_turn") {
                return "it is your first turn";
            }
            if (key == "healed_any") {
                return "you healed any damage in this way";
            }
            if (key == "custom" && value == "rare_candy") {
                return "you have a Stage 2 card in your hand that can evolve 1 of your Basic Pokémon in play";
            }
            if (key == "custom" && value == "tyme") {
                return "you have a Pokémon in your hand";
            }
            if (key == "custom" && value == "transformation_tome") {
                return "you have a Basic Pokémon in your discard pile to put in place of 1 of your Basic Pokémon in play";
            }
            return unwritten("the condition " + key);
        }

        std::string lasting_turn(const std::string& until) {
            if (until == "this_turn") {
                return "during this turn, ";
            }
            return until == "your_next_turn" ? "during your next turn, " : "during your opponent's next turn, ";
        }

        std::string lasting_who(const json& block, const std::string& on) {
            if (on == "defending") {
                return "the Defending Pokémon";
            }
            if (on == "player") {
                return block.value("player", "you") == "opponent" ? "your opponent" : "you";
            }
            return "this Pokémon";
        }

        std::string lasting_text(const json& block, const Context& context) {
            const std::string effect = block.value("effect", "");
            const std::string until = block.value("until", "");
            const std::string on = block.value("on", "self");
            const std::string amount = text_of(block.value("amount", 0));
            if (effect == "no_stadiums" && until == "opponents_next_turn") {
                return "your opponent can't play any Stadium cards from their hand during their next turn";
            }
            if ((effect == "cant_attack" || effect == "cant_retreat") && on == "player" && block.value("player", "you") == "opponent" && block.contains("target") &&
                until == "opponents_next_turn") {
                const json target = block.at("target");
                if (target == json{{"poisoned", true}}) {
                    return std::string("during your opponent's next turn, their Poisoned Pokémon ") + (effect == "cant_attack" ? "can't attack" : "can't retreat") +
                           ". (This includes newly Poisoned Pokémon.)";
                }
                return "during your opponent's next turn, " + pokemon_noun(target, true) + (effect == "cant_attack" ? " can't attack" : " can't retreat") +
                       ". (This includes new Pokémon that come into play.)";
            }
            if (effect == "attack_cost_more" && on == "defending") {
                return lasting_turn(until) + "attacks used by the Defending Pokémon cost " + colorless(block.value("amount", 0)) + " more";
            }
            if (effect == "retreat_cost_more" && on == "defending") {
                return lasting_turn(until) + "the Defending Pokémon's Retreat Cost is " + colorless(block.value("amount", 0)) + " more";
            }
            if (effect == "base_damage") {
                return lasting_turn(until) + "this Pokémon's " + block.value("attack", "") + " attack's base damage is " + amount;
            }
            if (effect == "cant_use_attack" && until == "leaves_active") {
                return "this Pokémon can't use " + context.attack_name + " again until it leaves the Active Spot";
            }
            if (effect == "end_of_turn_discard_hand") {
                return "at the end of this turn, if you have " + amount + " or more cards in your hand, discard your hand";
            }
            if (effect == "prevent_damage" && on == "target") {
                return lasting_turn(until) + "prevent all damage " + (block.value("prevent_effects", false) ? "from and effects of attacks " : "") + "done to that Pokémon" +
                       (block.value("prevent_effects", false) ? "" : " by attacks") + " by your opponent's Pokémon" + (block.value("only_ex", false) ? " ex" : "");
            }
            if (effect == "cant_attack" && until == "your_next_turn" && on == "self") {
                return "during your next turn, this Pokémon can't attack";
            }
            if (effect == "cant_attack" && until == "your_next_turn" && on == "player" && block.value("player", "you") == "you") {
                return "during your next turn, your Pokémon can't attack. (This includes new Pokémon that come into play.)";
            }
            if (effect == "takes_less" && on == "player" && until == "opponents_next_turn") {
                return "during your opponent's next turn, all of your " + pokemon_noun(block.value("target", json::object()), true) + " take " + amount +
                       " less damage from attacks from your opponent's Pokémon (after applying Weakness and Resistance). (This includes new Pokémon that come into play.)";
            }
            if (effect == "takes_less" && block.contains("from") && until == "opponents_next_turn") {
                return "during your opponent's next turn, this Pokémon takes " + amount + " less damage from attacks from " + pokemon_noun(block.at("from"), true) +
                       " (after applying Weakness and Resistance)";
            }
            if (effect == "prevent_damage" && block.contains("from") && until == "opponents_next_turn") {
                return "during your opponent's next turn, prevent all damage done to this Pokémon by attacks from " + pokemon_noun(block.at("from"), true);
            }
            if (effect == "takes_more" && on == "self" && until == "opponents_next_turn") {
                return "during your opponent's next turn, this Pokémon takes " + amount + " more damage from attacks (after applying Weakness and Resistance)";
            }
            if (effect == "damage_bonus" && block.value("this_attack", false) && until == "your_next_turn") {
                return "during your next turn, this Pokémon's " + context.attack_name + " attack does " + amount + " more damage (before applying Weakness and Resistance)";
            }
            if (effect == "no_weakness" && until == "opponents_next_turn") {
                return "during your opponent's next turn, this Pokémon has no Weakness";
            }
            if (effect == "no_evolving" && until == "opponents_next_turn" && block.value("player", "") == "opponent") {
                return "during your opponent's next turn, they can't play any Pokémon from their hand to evolve their Pokémon";
            }
            if (effect == "no_energy_from_hand" && until == "opponents_next_turn") {
                return "during your opponent's next turn, Energy can't be attached from your opponent's hand to the Defending Pokémon";
            }
            if (effect == "attack_flip" && block.value("coins", 1) == 2 && until == "opponents_next_turn") {
                return "during your opponent's next turn, if the Defending Pokémon tries to use an attack, your opponent flips 2 coins. If either of them is tails, that attack "
                       "doesn't happen";
            }
            if (effect == "end_of_turn_counters") {
                const int counters = block.value("amount", 0) / 10;
                return "at the end of your opponent's next turn, put " + text_of(counters) + (counters == 1 ? " damage counter" : " damage counters") +
                       " on the Defending Pokémon";
            }
            if (effect == "end_of_turn_knock_out") {
                return "at the end of your opponent's next turn, the Defending Pokémon will be Knocked Out";
            }
            if (effect == "cant_use_attack" && until == "your_next_turn") {
                return "during your next turn, this Pokémon can't use " + context.attack_name;
            }
            if (effect == "cant_retreat" && until == "opponents_next_turn" && on == "defending") {
                return "during your opponent's next turn, the Defending Pokémon can't retreat";
            }
            if (effect == "cant_retreat" && until == "your_next_turn" && on == "self") {
                return "during your next turn, this Pokémon can't retreat";
            }
            if (effect == "cant_attack" && until == "opponents_next_turn" && on == "defending") {
                return "during your opponent's next turn, the Defending Pokémon can't attack";
            }
            if (effect == "no_items" && until == "opponents_next_turn" && block.value("player", "") == "opponent") {
                return "during your opponent's next turn, they can't play any Item cards from their hand";
            }
            if (effect == "takes_less" && until == "opponents_next_turn") {
                return "during your opponent's next turn, this Pokémon takes " + amount + " less damage from attacks (after applying Weakness and Resistance)";
            }
            if (effect == "prevent_damage" && until == "opponents_next_turn" && on != "player") {
                if (block.value("prevent_effects", false)) {
                    return "during your opponent's next turn, prevent all damage from and effects of attacks done to this Pokémon";
                }
                std::string out = "during your opponent's next turn, prevent all damage done to this Pokémon by attacks";
                if (block.value("from_basic", false)) {
                    out += " from Basic Pokémon";
                } else if (block.contains("amount")) {
                    out += " if that damage is " + amount + " or less";
                }
                return out;
            }
            if (effect == "deals_less" && until == "opponents_next_turn") {
                return "during your opponent's next turn, attacks used by the Defending Pokémon do " + amount + " less damage (before applying Weakness and Resistance)";
            }
            if (effect == "takes_more" && until == "your_next_turn") {
                return "during your next turn, the Defending Pokémon takes " + amount + " more damage from attacks (after applying Weakness and Resistance)";
            }
            if (effect == "damage_bonus" && until == "your_next_turn" && on == "self") {
                return "during your next turn, attacks used by this Pokémon do " + amount +
                       " more damage to your opponent's Active Pokémon (before applying Weakness and Resistance)";
            }
            if (effect == "damage_bonus" && until == "this_turn" && on == "player") {
                std::string attackers = "your Pokémon";
                if (block.contains("attacker")) {
                    const json attacker = block.at("attacker");
                    attackers = attacker.contains("type") ? "your " + symbol(attacker.at("type")) + " Pokémon" : "your Pokémon that don't have a Rule Box";
                }
                return "during this turn, attacks used by " + attackers + " do " + amount + " more damage to your opponent's Active Pokémon" +
                       (block.value("only_ex", false) ? " ex" : "") + " (before applying Weakness and Resistance)";
            }
            if (effect == "extra_prizes" && on == "player" && block.contains("target") && until == "this_turn") {
                const int more = block.value("amount", 0);
                return "during this turn, if your opponent's Active Pokémon is Knocked Out by damage from an attack used by your " +
                       pokemon_noun(block.at("target"), true) + ", take " + text_of(more) + (more == 1 ? " more Prize card" : " more Prize cards");
            }
            if (effect == "trainer_flip" && on == "player" && block.value("player", "you") == "opponent" && until == "opponents_next_turn") {
                return "during your opponent's next turn, whenever they try to use a Trainer card from their hand, they flip a coin. If tails, your opponent "
                       "discards that Trainer card instead of using it";
            }
            if (effect == "prevent_damage" && on == "player" && block.contains("target") && until == "opponents_next_turn") {
                std::string out = "during your opponent's next turn, prevent all damage done to each of your " + pokemon_noun(block.at("target"), true) + " by attacks" +
                                  (block.value("only_ex", false) ? " from Pokémon ex" : "");
                if (block.value("while_active", false)) {
                    out += ". If this Pokémon is no longer your Active Pokémon, this effect ends";
                }
                return out;
            }
            const std::string turn = lasting_turn(until);
            const std::string who = lasting_who(block, on);
            if (effect == "cant_attack" || effect == "cant_retreat") {
                return turn + who + (effect == "cant_attack" ? " can't attack" : " can't retreat");
            }
            if (effect == "cant_use_attack") {
                return turn + who + " can't use " + context.attack_name;
            }
            if (effect == "no_items") {
                return turn + who + " can't play any Item cards from " + (who == "you" ? "your" : "their") + " hand";
            }
            if (effect == "damage_bonus") {
                return turn + "attacks used by " + who + " do " + amount + " more damage to your opponent's Active Pokémon (before applying Weakness and Resistance)";
            }
            if (effect == "takes_less" || effect == "takes_more") {
                return turn + who + " takes " + amount + (effect == "takes_less" ? " less" : " more") + " damage from attacks (after applying Weakness and Resistance)";
            }
            if (effect == "deals_less") {
                return turn + "attacks used by " + who + " do " + amount + " less damage (before applying Weakness and Resistance)";
            }
            if (effect == "prevent_damage") {
                return turn + "prevent all damage done to " + who + " by attacks";
            }
            if (effect == "attack_flip") {
                return turn + "if " + who + " tries to use an attack, your opponent flips a coin. If tails, that attack doesn't happen";
            }
            if (effect == "retaliate") {
                const std::string counters = block.value("amount", 0) > 0 ? text_of(block.value("amount", 0) / 10) + " damage counters on the Attacking Pokémon"
                                                                          : "damage counters on the Attacking Pokémon equal to the damage done to " + who;
                return turn + "if " + who + " is damaged by an attack (even if " + who + " is Knocked Out), put " + counters;
            }
            if (effect == "weakness" && until == "end_of_your_next_turn") {
                return who + "'s Weakness is now " + symbol(block.value("type", json())) + " until the end of your next turn";
            }
            if (effect == "extra_prizes") {
                const int more = block.value("amount", 0);
                return turn + "if " + who + " is Knocked Out, take " + text_of(more) + (more == 1 ? " more Prize card" : " more Prize cards");
            }
            return unwritten("the lasting effect " + effect);
        }

        std::string their(const std::string& text) {
            std::string out;
            std::size_t at = 0;
            while (at < text.size()) {
                const std::size_t end = std::min(text.find(' ', at), text.size());
                std::string word = text.substr(at, end - at);
                std::string tail;
                while (!word.empty() && (word.back() == ',' || word.back() == ')')) {
                    tail.insert(tail.begin(), word.back());
                    word.pop_back();
                }
                if (word == "your") {
                    word = "their";
                } else if (word == "you") {
                    word = "they";
                }
                out += word + tail;
                if (end < text.size()) {
                    out += ' ';
                }
                at = end + 1;
            }
            return out;
        }

        class Writer {
        public:
            explicit Writer(Context context) : context_(std::move(context)) {}

            std::vector<std::string> clauses(const json& list) const {
                std::vector<std::string> out;
                for (std::size_t i = 0; i < list.size(); ++i) {
                    const json& b = list[i];
                    const std::string op = b.value("op", "");
                    if (((op == "move_attached_energy" && (b.value("to", "") == "discard" || b.value("to", "") == "deck") && b.value("from", "self") == "self" &&
                          !b.value("up_to", false)) ||
                         op == "discard_all_attached_energy") &&
                        !context_.deals_damage) {
                        std::size_t next = i + 1;
                        if (b.value("to", "") == "deck" && next < list.size() && list[next].value("op", "") == "shuffle_deck") {
                            ++next;
                        }
                        if (next < list.size() && list[next].value("op", "") == "damage_to" && !list[next].contains("for_each")) {
                            const std::vector<std::string> moved = block(b);
                            const std::vector<std::string> hit = block(list[next]);
                            if (moved.size() == 1 && hit.size() == 1) {
                                out.push_back(moved[0] + ", and " + hit[0]);
                                i = next;
                                continue;
                            }
                        }
                    }
                    if (op == "if" && i > 0 && list[i - 1].value("op", "") == "opponent_discards" && b.value("then", json::array()).size() == 1 &&
                        b.at("then")[0].value("op", "") == "opponent_discards" && !b.contains("else")) {
                        const int more = b.at("then")[0].value("count", 1);
                        const std::string plain = "your opponent discards " + (more == 1 ? std::string("a card") : text_of(more) + " cards") + " from their hand";
                        for (std::string part : block(b)) {
                            if (const std::size_t at = part.find(plain); at != std::string::npos) {
                                part.replace(at, plain.size(), "your opponent discards " + text_of(more) + (more == 1 ? " more card" : " more cards"));
                            }
                            out.push_back(std::move(part));
                        }
                        continue;
                    }
                    if (op == "from_discard" && b.value("to", "hand") == "deck" && b.value("count", 1) >= 60 && !b.value("up_to", false) && i + 1 < list.size() &&
                        list[i + 1].value("op", "") == "shuffle_deck" &&
                        std::any_of(list.begin(), list.begin() + static_cast<std::ptrdiff_t>(i), [&](const json& earlier) {
                            return earlier.contains("for_each") && earlier.at("for_each").value("of", "") == "discard" &&
                                   earlier.at("for_each").value("filter", json::object()) == b.value("filter", json::object());
                        })) {
                        out.emplace_back("then, shuffle those cards into your deck");
                        ++i;
                        continue;
                    }
                    if (op == "from_discard" && b.value("to", "hand") == "deck") {
                        std::size_t last = i;
                        while (last + 1 < list.size() && list[last + 1].value("op", "") == "from_discard" && list[last + 1].value("to", "hand") == "deck") {
                            ++last;
                        }
                        if (last + 1 < list.size() && list[last + 1].value("op", "") == "shuffle_deck") {
                            for (; i <= last; ++i) {
                                out.push_back("shuffle " + card_list(list[i].value("filter", json::object()), list[i].value("count", 1), list[i].value("up_to", false)) +
                                              " from your discard pile into your deck");
                            }
                            continue;
                        }
                    }
                    if (op == "special_condition" && !b.contains("count") && !b.contains("choose")) {
                        const std::string player = b.value("player", "opponent");
                        const bool switched = i > 0 && list[i - 1].value("op", "") == "switch_active";
                        std::vector<std::string> words{condition_word(b.value("condition", ""))};
                        while (i + 1 < list.size() && list[i + 1].value("op", "") == "special_condition" && !list[i + 1].contains("count") &&
                               list[i + 1].value("player", "opponent") == player) {
                            words.push_back(condition_word(list[++i].value("condition", "")));
                        }
                        const std::string joined_words = listed(words);
                        if (player == "each") {
                            out.push_back("both Active " + pokemon_noun(b.value("target", json::object()), true) + " are now " + joined_words);
                        } else if (player == "opponent" && switched && list[i - 1].value("player", "you") == "opponent") {
                            out.push_back("the new Active Pokémon is now " + joined_words);
                        } else if (player == "opponent") {
                            out.push_back("your opponent's Active Pokémon is now " + joined_words);
                        } else if (player == "you") {
                            out.push_back(std::string(switched ? "the new Active Pokémon" : "this Pokémon") + " is now " + joined_words);
                        } else {
                            out.push_back(unwritten("a Special Condition for " + player));
                        }
                        continue;
                    }
                    if (op == "ignore_weakness" || op == "ignore_resistance" || op == "ignore_defender_effects") {
                        bool weakness = false;
                        bool resistance = false;
                        bool defender = false;
                        std::size_t j = i;
                        for (; j < list.size(); ++j) {
                            const std::string next = list[j].value("op", "");
                            if (next == "ignore_weakness" && !weakness) {
                                weakness = true;
                            } else if (next == "ignore_resistance" && !resistance) {
                                resistance = true;
                            } else if (next == "ignore_defender_effects" && !defender) {
                                defender = true;
                            } else {
                                break;
                            }
                        }
                        i = j - 1;
                        std::string what;
                        if (weakness || resistance) {
                            what = weakness ? "Weakness" : "Resistance";
                            if (weakness && resistance) {
                                what = "Weakness or Resistance";
                            }
                        }
                        if (defender) {
                            what += what.empty() ? "any effects on your opponent's Active Pokémon" : ", or by any effects on your opponent's Active Pokémon";
                        }
                        if (j < list.size() && list[j].value("op", "") == "if" && !list[j].contains("else") &&
                            list[j].value("condition", json::object()) == json{{"opponent_active_is", {{"rule_box", true}}}} && list[j].value("then", json::array()) == json::array({{{"op", "damage"}}})) {
                            for (std::string& sentence : block(list[j])) {
                                out.push_back(std::move(sentence));
                            }
                            i = j;
                        }
                        out.push_back("this attack's damage isn't affected by " + what);
                        continue;
                    }
                    if (simple_search(b)) {
                        std::size_t j = i + 1;
                        while (j < list.size() && simple_search(list[j]) && list[j].value("reveal", false) == b.value("reveal", false) &&
                               !list[j - 1].value("shuffle", true)) {
                            ++j;
                        }
                        if (j - i >= 2) {
                            std::vector<std::string> items;
                            for (std::size_t k = i; k < j; ++k) {
                                items.push_back(article(noun(list[k].value("filter", json::object()), false)));
                            }
                            const std::string found = listed(items);
                            out.push_back("search your deck for " + found + (b.value("reveal", false) ? ", reveal them, and put them" : " and put them") + " into your hand");
                            if (list[j - 1].value("shuffle", true)) {
                                out.emplace_back("shuffle your deck");
                            }
                            i = j - 1;
                            continue;
                        }
                    }
                    if (op == "may" && i + 1 < list.size()) {
                        const json& next = list[i + 1];
                        const json then = next.value("then", json::array());
                        if (next.value("op", "") == "if" && next.value("condition", json()) == json{{"moved_at_least", 1}} && !next.contains("else") && then.size() == 1 &&
                            then[0].value("op", "") == "add_damage" && then[0].contains("amount") && !then[0].contains("per")) {
                            if (b.at("effects") == json::array({{{"op", "prize_face_up"}}})) {
                                out.emplace_back("you may turn 1 of your face-down Prize cards face up");
                                out.push_back("if you do, this attack does " + text_of(then[0].at("amount").get<int>()) + " more damage");
                                out.emplace_back(kFaceUpReminder);
                                ++i;
                                continue;
                            }
                            out.push_back("you may " + joined(b.at("effects")) + " and have this attack do " + text_of(then[0].at("amount").get<int>()) + " more damage");
                            ++i;
                            continue;
                        }
                    }
                    if (op == "if" && i > 0 && b.value("condition", json()) == json{{"moved_at_least", 1}} && b.value("else", json::array()).empty()) {
                        const std::string before = list[i - 1].value("op", "");
                        std::string phrase;
                        if (before == "discard_from_hand") {
                            phrase = "if you do, ";
                        } else if (before == "heal_to" || before == "heal_self") {
                            phrase = "if you healed any damage in this way, ";
                        } else if (before == "discard_tools") {
                            phrase = "if you discarded a Pokémon Tool in this way, ";
                        } else if (before == "hand_to_deck_bottom" && list[i - 1].value("player", "you") == "opponent") {
                            phrase = "if they put any cards on the bottom of their deck in this way, ";
                        } else if (before == "hand_to_deck_bottom" && list[i - 1].value("player", "you") == "each") {
                            phrase = "if either player put any cards on the bottom of their deck in this way, ";
                        }
                        if (!phrase.empty()) {
                            const json then = b.value("then", json::array());
                            if (uses(then, "flip_coins")) {
                                std::vector<std::string> parts = clauses(then);
                                if (!parts.empty()) {
                                    parts.front() = phrase + in_this_way(before, parts.front());
                                }
                                for (std::string& part : parts) {
                                    out.push_back(std::move(part));
                                }
                                continue;
                            }
                            out.push_back(phrase + in_this_way(before, joined(then)));
                            continue;
                        }
                    }
                    if (op == "if" && i > 0 && b.value("condition", json::object()).contains("moved_at_least") && b.value("else", json::array()).empty()) {
                        const json& before = list[i - 1];
                        const std::string was = before.value("op", "");
                        const int n = b.at("condition").at("moved_at_least").get<int>();
                        std::string phrase;
                        if (was == "hand_to_deck" && n > 1 && before.value("to", "deck") == "bottom") {
                            phrase = "if you put " + text_of(n) + " cards on the bottom of your deck in this way, ";
                        } else if (was == "hand_to_deck" || was == "discard_deck_top" || (was == "evolve_from_deck" && before.value("from", "deck") == "hand")) {
                            phrase = "if you do, ";
                        } else if (was == "search_deck" && before.value("to", "hand") == "bench") {
                            phrase = "if you put any Pokémon onto your Bench in this way, ";
                        } else if (was == "evolve_from_deck") {
                            phrase = "if that Pokémon was evolved in this way, ";
                        }
                        if (!phrase.empty()) {
                            const json then = b.value("then", json::array());
                            std::vector<std::string> parts = clauses(then);
                            if (!parts.empty()) {
                                parts.front() = phrase + parts.front();
                            }
                            for (std::string& part : parts) {
                                out.push_back(std::move(part));
                            }
                            continue;
                        }
                    }
                    if (op == "if" && i > 0 && list[i - 1].value("op", "") == "switch_active" && list[i - 1].value("player", "you") == "you" &&
                        b.value("condition", json::object()).contains("that_is") && b.value("condition", json::object()).size() == 1 && b.value("else", json::array()).empty()) {
                        out.push_back("if you moved " + article(pokemon_noun(b.at("condition").at("that_is"), false)) + " to your Bench in this way, " + joined(b.value("then", json::array())));
                        continue;
                    }
                    std::vector<std::string> written = block(b);
                    if (i > 0 && list[i - 1].value("op", "") == "switch_active" && !written.empty() && if_you_do(b)) {
                        written.front() = "if you do, " + written.front();
                    }
                    for (std::string& clause : written) {
                        out.push_back(std::move(clause));
                    }
                }
                return out;
            }

            static std::string in_this_way(const std::string& before, std::string then) {
                const std::string draws = "your opponent draws ";
                const std::string owner = "into its owner's hand";
                if (before == "hand_to_deck_bottom" && then.starts_with(draws)) {
                    then.replace(0, draws.size(), "they draw ");
                }
                if (before == "heal_to" || before == "heal_self") {
                    if (const std::size_t at = then.find(owner); at != std::string::npos) {
                        then.replace(at, owner.size(), "into your hand");
                    }
                }
                return then;
            }

            std::string joined(const json& list) const {
                std::string out;
                bool split = false;
                for (const std::string& clause : clauses(list)) {
                    split = split || clause.starts_with("any attached cards, damage counters");
                    out += out.empty() ? clause : (split ? ". " + capitalize(clause) : " and " + clause);
                }
                return out;
            }

            std::vector<std::string> sentences(const json& list) const {
                std::vector<std::string> out;
                for (const std::string& clause : clauses(list)) {
                    if (clause.starts_with("draw ") && !out.empty() && out.back() == "shuffle your hand into your deck") {
                        out.push_back("then, " + clause);
                        continue;
                    }
                    if (clause == "discard a Stadium in play" && !out.empty() && out.back().starts_with("if a Stadium is in play, ")) {
                        out.emplace_back("then, discard that Stadium");
                        continue;
                    }
                    if (!out.empty() && clause.starts_with("if ") && out.back().starts_with("discard the top ")) {
                        const std::size_t of = out.back().find(" of ");
                        const std::string whose = of == std::string::npos ? std::string() : out.back().substr(of);
                        const std::size_t comma = clause.find(", discard the top ");
                        if (!whose.empty() && comma != std::string::npos && clause.ends_with(" cards" + whose)) {
                            const std::size_t start = comma + std::string(", discard the top ").size();
                            const std::string n = clause.substr(start, clause.size() - whose.size() - std::string(" cards").size() - start);
                            out.push_back(clause.substr(0, comma) + ", discard " + n + " more cards in this way");
                            continue;
                        }
                    }
                    out.push_back(clause == "shuffle your deck" && !out.empty() ? "then, shuffle your deck" : clause);
                }
                return out;
            }

        private:
            static bool simple_search(const json& b) {
                const json filter = b.value("filter", json::object());
                return b.value("op", "") == "search_deck" && b.value("count", 1) == 1 && !filter.contains("any_of") && b.value("to", "hand") == "hand";
            }

            bool if_you_do(const json& b) const {
                if (!context_.requirements.is_array()) {
                    return true;
                }
                const json implied = implied_requirements(json::array({b}));
                return implied.empty() || std::any_of(implied.begin(), implied.end(), [&](const json& condition) {
                           return std::find(context_.requirements.begin(), context_.requirements.end(), condition) == context_.requirements.end();
                       });
            }

            std::string when(const json& condition) const {
                if (context_.attack && condition == json{{"hand_besides_at_most", 0}}) {
                    return "you have no cards in your hand";
                }
                if (flips_ > 2 && condition.size() == 1 && condition.contains("heads_at_least")) {
                    const int heads = condition.at("heads_at_least").get<int>();
                    if (heads == 1) {
                        return "1 of them is heads";
                    }
                    if (heads == flips_) {
                        return "all of them are heads";
                    }
                    return "at least " + text_of(heads) + " of them are heads";
                }
                return condition_text(condition);
            }

            std::string also_does() const {
                return context_.deals_damage ? "this attack also does " : "this attack does ";
            }

            std::vector<std::string> block(const json& b) const {
                const std::string op = b.value("op", "");
                const int count = b.value("count", 1);
                const bool up_to = b.value("up_to", false);
                const json filter = b.value("filter", json::object());
                const std::string player = b.value("player", "you");
                const std::string on = b.value("on", "any");
                const auto shuffled = [&](std::string clause) {
                    std::vector<std::string> out{std::move(clause)};
                    if (b.value("shuffle", true)) {
                        out.emplace_back("shuffle your deck");
                    }
                    return out;
                };
                if (op == "damage") {
                    return {};
                }
                if (const std::vector<std::string> words = sixth_part_words(b); !words.empty()) {
                    return words;
                }
                if (const std::vector<std::string> words = fifth_part_words(b); !words.empty()) {
                    return words;
                }
                if (const std::vector<std::string> words = third_part_words(b); !words.empty()) {
                    return words;
                }
                if (const std::vector<std::string> words = final_slice_words(b); !words.empty()) {
                    return words;
                }
                if (op == "draw") {
                    if (b.contains("until")) {
                        return {"draw cards until you have " + text_of(b.at("until").get<int>()) + " cards in your hand"};
                    }
                    if (b.contains("for_each") && b.at("for_each").value("of", "") == "moved") {
                        return {player == "opponent" ? "if they do, they draw that many cards" : "draw that many cards"};
                    }
                    if (b.contains("for_each") && player == "you") {
                        return {"draw a card for each " + count_text(b.at("for_each"))};
                    }
                    const std::string cards = count == 1 ? "a card" : text_of(count) + " cards";
                    if (player == "opponent") {
                        return {"your opponent draws " + (count == 1 ? std::string("1 card") : cards)};
                    }
                    if (player == "each") {
                        return {"each player draws " + (count == 1 ? std::string("a card") : cards)};
                    }
                    return {"draw " + cards};
                }
                if (op == "discard_hand") {
                    return {"discard your hand"};
                }
                if (op == "shuffle_deck") {
                    return {"shuffle your deck"};
                }
                if (op == "shuffle_hand_into_deck") {
                    if (player == "each") {
                        return {"each player shuffles their hand into their deck"};
                    }
                    if (player == "opponent") {
                        return {"your opponent shuffles their hand into their deck"};
                    }
                    return {"shuffle your hand into your deck"};
                }
                if (op == "hand_to_deck_bottom") {
                    if (player == "opponent") {
                        return {"your opponent shuffles their hand and puts it on the bottom of their deck"};
                    }
                    if (player == "each") {
                        return {"each player shuffles their hand and puts it on the bottom of their deck"};
                    }
                    return {"shuffle your hand and put it on the bottom of your deck"};
                }
                if (op == "search_deck") {
                    const bool any = filter.contains("any_of");
                    std::string what = card_list(filter, count, true);
                    if (count == 1) {
                        what = any ? card_list(filter, 1, false) : article(noun(filter, false));
                    }
                    const std::string it = count == 1 ? "it" : "them";
                    const std::string to = b.value("to", "hand");
                    if (b.contains("for_each") && b.at("for_each").value("of", "") == "heads") {
                        if (to == "self") {
                            return shuffled("search your deck for an amount of " + energy_noun(filter, false, false) + " up to the number of heads and attach it to this Pokémon");
                        }
                        if (to == "hand" && filter.empty()) {
                            return shuffled("search your deck for a number of cards up to the number of heads and put them into your hand");
                        }
                        return {unwritten("a search counted by heads")};
                    }
                    if (b.contains("for_each") && b.at("for_each").value("of", "") == "benched" && to == "hand" && filter.empty()) {
                        return shuffled("search your deck for a number of cards up to the number of your Benched Pokémon and put them into your hand");
                    }
                    if (to == "discard" && !b.value("reveal", false)) {
                        return shuffled("search your deck for " + what + " and discard " + it);
                    }
                    if (to == "self" && !b.value("reveal", false)) {
                        return shuffled("search your deck for " + what + " and attach " + it + " to this Pokémon");
                    }
                    std::string where = unwritten("a search to " + to);
                    if (to == "hand" || to == "bench") {
                        where = to == "hand" ? "into your hand" : "onto your Bench";
                    }
                    const std::string put = b.value("reveal", false) ? ", reveal " + it + ", and put " + it : " and put " + it;
                    return shuffled("search your deck for " + what + put + " " + where);
                }
                if (op == "search_to_top") {
                    if (!filter.empty()) {
                        return {unwritten("search_to_top with a filter")};
                    }
                    if (count == 1) {
                        return {"search your deck for a card", "shuffle your deck, then put that card on top of it"};
                    }
                    return {"search your deck for " + text_of(count) + " cards, shuffle your deck, then put those cards on top of it in any order"};
                }
                if (op == "discard_from_hand" && b.contains("until")) {
                    return {"discard cards from your hand until you have " + text_of(b.at("until").get<int>()) + " cards in your hand"};
                }
                if (op == "opponent_discards" && b.contains("until") && player == "each") {
                    const std::string size = text_of(b.at("until").get<int>());
                    return {"each player discards cards from their hand until they have " + size + " cards in their hand", "your opponent discards first"};
                }
                if (op == "opponent_discards" && b.contains("until")) {
                    return {"your opponent discards cards from their hand until they have " + text_of(b.at("until").get<int>()) + " cards in their hand"};
                }
                if (op == "return_to_hand") {
                    return {"put " + targets_text(b, "you") + " and all attached cards into your hand"};
                }
                if (op == "discard_from_hand") {
                    if (filter.empty() && count == 1 && !up_to) {
                        return {"discard a card from your hand"};
                    }
                    if (up_to && count >= kAll) {
                        return {"discard any number of " + noun(filter, true) + " from your hand"};
                    }
                    return {"discard " + quantity(count, up_to, noun(filter, false), noun(filter, true)) + " from your hand"};
                }
                if (op == "from_discard") {
                    const std::string to = b.value("to", "hand");
                    if (to == "bench") {
                        return {"put " + card_list(filter, count, up_to) + " from your discard pile onto your Bench"};
                    }
                    if (to == "self") {
                        return {"attach " + card_list(filter, count, up_to) + " from your discard pile to this Pokémon"};
                    }
                    if (to != "hand") {
                        return {unwritten("from_discard to " + to)};
                    }
                    return {"put " + card_list(filter, count, up_to) + " from your discard pile into your hand"};
                }
                if (op == "attach_to") {
                    const std::string from = b.value("from", "discard");
                    const int targets = b.value("targets", 1);
                    const json target = b.value("target", json::object());
                    const std::string energy = quantity(count, up_to, energy_noun(filter, false, true), energy_noun(filter, true, true));
                    const std::string bench = on == "bench" ? "Benched " : "";
                    const std::string it = count == 1 && !up_to ? "it" : "them";
                    if (from == "deck" && targets == 1) {
                        const std::string other = b.value("other_types", false) ? " of a different type" : "";
                        return shuffled("search your deck for " + energy + other + " and attach " + it + " to 1 of your " + bench + pokemon_noun(target, false));
                    }
                    if (from == "discard" && targets == 1) {
                        return {"attach " + energy + " from your discard pile to 1 of your " + bench + pokemon_noun(target, false)};
                    }
                    if (from == "hand" && targets == 1 && on == "active") {
                        return {"attach " + energy + " from your hand to your Active " + pokemon_noun(target, false)};
                    }
                    if (from == "hand" && targets == 1) {
                        return {"attach " + energy + " from your hand to 1 of your " + bench + pokemon_noun(target, false)};
                    }
                    if (from == "deck" && on == "bench" && targets >= 5 && count == 1 && target.empty() && !b.value("up_to_targets", false)) {
                        return shuffled("for each of your Benched Pokémon, search your deck for " + article(energy_noun(filter, false, true)) + " and attach it to that Pokémon");
                    }
                    if (from == "discard" && b.value("up_to_targets", false)) {
                        return {"choose up to " + text_of(targets) + " of your " + bench + pokemon_noun(target, true) + " and attach " + energy + " from your discard pile to each of them"};
                    }
                    return {unwritten("attach_to from " + from)};
                }
                if (op == "attach_spread") {
                    const std::string from = b.value("from", "discard");
                    const json target = b.value("target", json::object());
                    const std::string energy = quantity(count, up_to, energy_noun(filter, false, true), energy_noun(filter, true, true));
                    const std::string to = "to your " + std::string(on == "bench" ? "Benched " : "") + pokemon_noun(target, true) + " in any way you like";
                    if (from == "deck") {
                        return shuffled("search your deck for " + energy + " and attach " + (count == 1 && !up_to ? "it " : "them ") + to);
                    }
                    if (from == "discard" || from == "hand") {
                        return {"attach " + energy + " from your " + (from == "discard" ? "discard pile " : "hand ") + to};
                    }
                    return {unwritten("attach_spread from " + from)};
                }
                if (op == "attach_from_hand") {
                    return {"attach " + quantity(count, false, energy_noun(filter, false, true), energy_noun(filter, true, true)) + " from your hand to this Pokémon"};
                }
                if (op == "move_energy") {
                    const std::string energy = article(energy_noun(filter, false, false));
                    if (player == "opponent") {
                        const std::string from = on == "active" ? "your opponent's Active Pokémon" : "1 of your opponent's Pokémon";
                        const std::string to = b.value("to", "any") == "bench" ? "1 of their Benched Pokémon" : "another of their Pokémon";
                        return {"move " + energy + " from " + from + " to " + to};
                    }
                    if (b.value("to", "any") == "active") {
                        return {"move " + energy + " from 1 of your " + (on == "bench" ? "Benched " : "") + "Pokémon to your Active Pokémon"};
                    }
                    if (b.value("to", "any") == "self") {
                        return {"move " + energy + " from 1 of your other Pokémon to this Pokémon"};
                    }
                    return {"move " + energy + " from 1 of your Pokémon to another of your Pokémon"};
                }
                if (op == "move_attached_energy") {
                    const std::string to = b.value("to", "hand");
                    const std::string from = b.value("from", "self");
                    const std::string energy = attached_energy(count, up_to, filter);
                    if (to == "discard") {
                        return {"discard " + energy + (from == "your_pokemon" ? " from your Pokémon" : " from this Pokémon")};
                    }
                    if (to == "hand" && from == "self") {
                        return {"put " + energy + " attached to this Pokémon into your hand"};
                    }
                    if (to == "self" && from == "your_pokemon") {
                        return {"move " + energy + " from your other Pokémon to this Pokémon"};
                    }
                    if (to == "deck" && from == "self") {
                        return {"shuffle " + energy + " attached to this Pokémon into your deck"};
                    }
                    if (to == "bench" && from == "self") {
                        return {"move " + energy + " from this Pokémon to 1 of your Benched Pokémon"};
                    }
                    return {unwritten("moving Energy from " + from + " to " + to)};
                }
                if (op == "discard_all_attached_energy") {
                    return {"discard all Energy from this Pokémon"};
                }
                if (op == "discard_target_energy") {
                    if (b.contains("for_each")) {
                        if (b.at("for_each").value("of", "") == "heads" && on == "active") {
                            return {"for each heads, discard an Energy from your opponent's Active Pokémon"};
                        }
                        return {unwritten("discarding Energy for each " + b.at("for_each").value("of", ""))};
                    }
                    std::string from = "1 of your opponent's Pokémon";
                    if (on == "bench") {
                        from = "1 of your opponent's Benched Pokémon";
                    } else if (on == "active") {
                        from = "your opponent's Active Pokémon";
                    }
                    return {"discard " + attached_energy(count, false, filter) + " from " + from};
                }
                if (op == "set_damage" || op == "add_damage") {
                    return {damage_change(b)};
                }
                if (op == "damage_to" && b.value("player", "") == "each" && b.value("on", "any") == "any") {
                    const std::string except = b.value("except_self", false) ? ", except for this Pokémon" : "";
                    return {also_does() + text_of(b.value("amount", 0)) + " damage to each " + pokemon_noun(b.value("target", json::object()), false) +
                            " (both yours and your opponent's)" + except};
                }
                if (op == "counters_to" && b.value("player", "") == "each") {
                    return {"put " + text_of(count) + (count == 1 ? " damage counter on each " : " damage counters on each ") + pokemon_noun(b.value("target", json::object()), false) +
                            " (both yours and your opponent's)"};
                }
                if (op == "damage_to" && b.value("flip_each", false)) {
                    return {"for each of " + std::string(b.value("on", "any") == "bench" ? "your opponent's Benched Pokémon" : "your opponent's Pokémon") +
                                ", flip a coin",
                            "if heads, this attack does " + text_of(b.value("amount", 0)) + " damage to that Pokémon"};
                }
                if (op == "shuffle_into_deck") {
                    const bool mine = b.value("player", "opponent") == "you";
                    return {"choose " + targets_text(b, "opponent"), "shuffle " + std::string(b.value("targets", 1) == 1 ? "that Pokémon" : "those Pokémon") + " and all attached cards into " +
                                                                         (mine ? "your" : "their") + " deck"};
                }
                if (op == "devolve") {
                    const std::string to = b.value("to", "hand") == "deck" ? "shuffling the highest Stage Evolution card on it into your opponent's deck"
                                                                           : "putting the highest Stage Evolution card on it into your opponent's hand";
                    if (b.value("on", "any") == "active") {
                        return {"devolve your opponent's Active Pokémon by " + to};
                    }
                    return {"devolve " + std::string(b.value("each", false) ? "each of your opponent's evolved Pokémon" : "1 of your opponent's evolved Pokémon") + " by " + to};
                }
                if (op == "take_prizes") {
                    return {"take " + (count == 1 ? std::string("a Prize card") : text_of(count) + " Prize cards")};
                }
                if (op == "damage_to" && b.value("player", "") == "each") {
                    json shown = b.value("target", json::object());
                    const std::string which = shown.empty() ? "each Benched Pokémon" : "each Benched " + pokemon_noun(shown, false);
                    return {also_does() + text_of(b.value("amount", 0)) + " damage to " + which + " (both yours and your opponent's)"};
                }
                if (op == "damage_to" && b.contains("flip_for_each")) {
                    const json flips = b.at("flip_for_each");
                    const json filter_of = flips.value("filter", json::object());
                    std::string each = "for each " + count_text(flips);
                    if (flips.value("of", "") == "in_play" && flips.value("player", "you") == "you" && filter_of.size() == 1 && filter_of.contains("name_has")) {
                        each = "for each of your Pokémon in play that has \"" + filter_of.at("name_has").get<std::string>() + "\" in its name";
                    }
                    return {"choose " + targets_text(b, "opponent") + " and flip a coin " + each,
                            "this attack does " + text_of(b.value("per", 0)) + " damage to the chosen Pokémon for each heads"};
                }
                if (op == "discard_chosen_tools") {
                    return {"choose " + (count == 1 ? std::string("a Pokémon Tool") : "up to " + text_of(count) + " Pokémon Tools") +
                            " attached to Pokémon (yours or your opponent's) and discard " + (count == 1 ? "it" : "them")};
                }
                if (op == "damage_to") {
                    std::string target = targets_text(b, "opponent");
                    std::string amount;
                    if (b.contains("for_each")) {
                        amount = text_of(b.value("per", 0)) + " damage to " + target + " for each " + count_text(b.at("for_each"));
                    } else {
                        amount = text_of(b.value("amount", 0)) + " damage to " + target;
                    }
                    return {also_does() + amount};
                }
                if (op == "counters_to") {
                    const bool active = on == "active" && b.value("player", "opponent") == "opponent";
                    const std::string whom = active ? std::string("your opponent's Active Pokémon") : targets_text(b, "opponent");
                    if (b.contains("until_hp")) {
                        return {"put damage counters on " + whom + " until its remaining HP is " + text_of(b.at("until_hp").get<int>())};
                    }
                    if (b.contains("for_each")) {
                        const int per = b.value("per", 1);
                        return {"put " + text_of(per) + (per == 1 ? " damage counter on " : " damage counters on ") + whom + " for each " + count_text(b.at("for_each"))};
                    }
                    return {"put " + text_of(count) + (count == 1 ? " damage counter on " : " damage counters on ") + whom};
                }
                if (op == "place_counters") {
                    if (b.value("player", "opponent") != "opponent" || on == "active") {
                        return {unwritten("place_counters here")};
                    }
                    return {"put " + text_of(count) + (count == 1 ? " damage counter on " : " damage counters on ") + (on == "bench" ? "your opponent's Benched Pokémon" : "your opponent's Pokémon") +
                            " in any way you like"};
                }
                if (op == "flip_coins") {
                    flips_ = b.contains("for_each") ? 0 : count;
                    if (b.contains("for_each") && b.at("for_each").value("of", "") == "in_play" && b.at("for_each").value("player", "you") == "you") {
                        return {"flip a coin for each " + pokemon_noun(b.at("for_each").value("filter", json::object()), false) + " you have in play"};
                    }
                    if (b.contains("for_each")) {
                        return {"flip a coin for each " + count_text(b.at("for_each"))};
                    }
                    return {count == 1 ? std::string("flip a coin") : "flip " + text_of(count) + " coins"};
                }
                if (op == "flip_until_tails") {
                    return {"flip a coin until you get tails"};
                }
                if (op == "special_condition" && b.value("player", "") == "each") {
                    return {"both Active " + pokemon_noun(b.value("target", json::object()), true) + " are now " + condition_word(b.value("condition", ""))};
                }
                if (op == "special_condition") {
                    const std::string who = b.value("player", "opponent") == "opponent" ? "your opponent's Active Pokémon" : "this Pokémon";
                    std::string out = who + " is now " + condition_word(b.value("condition", ""));
                    if (b.value("count", 1) != 1) {
                        return {out, "during Pokémon Checkup, put " + text_of(count) + " damage counters on that Pokémon instead of 1"};
                    }
                    return {out};
                }
                if (op == "lasting") {
                    if (b.value("effect", "") == "attack_flip" && b.value("until", "") == "opponents_next_turn" && b.value("coins", 1) == 2) {
                        return {"during your opponent's next turn, if the Defending Pokémon tries to use an attack, your opponent flips 2 coins",
                                "if either of them is tails, that attack doesn't happen"};
                    }
                    if (b.value("effect", "") == "attack_flip" && b.value("until", "") == "opponents_next_turn") {
                        return {"during your opponent's next turn, if the Defending Pokémon tries to use an attack, your opponent flips a coin", "if tails, that attack doesn't happen"};
                    }
                    return {lasting_text(b, context_)};
                }
                if (op == "switch_self") {
                    return {"switch this Pokémon with 1 of your Benched " + (filter.empty() ? std::string("Pokémon") : pokemon_noun(filter, false))};
                }
                if (op == "switch_active") {
                    const std::string chooser = b.value("chooser", "you");
                    if (player == "opponent" && filter.empty()) {
                        return {chooser == "opponent" ? "switch out your opponent's Active Pokémon to the Bench" : "switch in 1 of your opponent's Benched Pokémon to the Active Spot"};
                    }
                    if (player == "opponent" && chooser == "you") {
                        return {"switch in 1 of your opponent's Benched " + pokemon_noun(filter, false) + " to the Active Spot"};
                    }
                    if (player == "you" && filter.empty()) {
                        return {"switch your Active Pokémon with 1 of your Benched Pokémon"};
                    }
                    if (player == "you" && !context_.active_filter.is_null() && filter == context_.active_filter) {
                        const std::string kind = pokemon_noun(filter, false);
                        return {"switch your Active " + kind + " with 1 of your Benched " + kind};
                    }
                    if (player == "you") {
                        json shown = filter;
                        const std::string except = shown.value("not_name", "");
                        shown.erase("not_name");
                        return {"switch 1 of your Benched " + pokemon_noun(shown, false) + (except.empty() ? "" : ", except any " + except + ",") + " with your Active Pokémon"};
                    }
                    return {unwritten("this switch")};
                }
                if (op == "switch_to_active") {
                    return {"switch it with your Active Pokémon"};
                }
                if (op == "return_self_to_hand") {
                    return {"put this Pokémon and all attached cards into your hand"};
                }
                if (op == "shuffle_self_into_deck") {
                    return {"shuffle this Pokémon and all attached cards into your deck"};
                }
                if (op == "evolve_from_deck") {
                    return evolve_from_deck(b);
                }
                if (op == "knock_out") {
                    return {knock_out(b)};
                }
                if (op == "reveal_hand") {
                    return {"your opponent reveals their hand"};
                }
                if (op == "from_opponent_hand") {
                    return {from_opponent_hand(b)};
                }
                if (op == "opponent_discards") {
                    return {"your opponent discards " + (count == 1 ? std::string("a card") : text_of(count) + " cards") + " from their hand"};
                }
                if (op == "use_attack" && b.value("from", "") == "opponent_in_play") {
                    return {"choose an attack from 1 of your opponent's Pokémon in play and use it as this attack"};
                }
                if (op == "use_attack" && b.value("from", "") == "opponent_active") {
                    json shown = b.value("filter", json::object());
                    return {"choose 1 of your opponent's Active " + pokemon_noun(shown, false) + "'s attacks and use it as this attack"};
                }
                if (op == "use_attack") {
                    const std::string owner = filter.value("name_prefix", "");
                    if (filter.size() > (owner.empty() ? 0U : 1U)) {
                        return {unwritten("use_attack with this filter")};
                    }
                    return {"choose 1 of your Benched " + (owner.empty() ? "" : owner + " ") + "Pokémon's attacks and use it as this attack"};
                }
                if (op == "heal_self") {
                    if (b.value("same_as_damage", false)) {
                        return {"heal from this Pokémon the same amount of damage you did to your opponent's Active Pokémon"};
                    }
                    return {"heal " + heal_amount(b) + " from this Pokémon"};
                }
                if (op == "heal_to") {
                    if (b.value("player", "you") != "you" || b.value("targets", 1) != 1 || up_to) {
                        return {unwritten("this heal")};
                    }
                    if (on == "active") {
                        return {"heal " + heal_amount(b) + " from your Active " + (b.contains("target") ? pokemon_noun(b.at("target"), false) : std::string("Pokémon"))};
                    }
                    const std::string bench = on == "bench" ? "Benched " : "";
                    const std::string kind = b.contains("target") ? pokemon_noun(b.at("target"), false) : std::string("Pokémon");
                    return {"heal " + heal_amount(b) + (b.value("each", false) ? " from each of your " : " from 1 of your ") + bench + kind};
                }
                if (op == "damage_self") {
                    return {std::string(context_.deals_damage ? "this Pokémon also does " : "this Pokémon does ") + text_of(b.value("amount", 0)) + " damage to itself"};
                }
                if (op == "discard_tools") {
                    return {"discard all Pokémon Tools from your opponent's Active Pokémon"};
                }
                if (op == "discard_random" && b.value("to", "discard") == "deck") {
                    if (b.value("player", "opponent") != "opponent") {
                        return {unwritten("shuffling your own random cards away")};
                    }
                    if (b.contains("for_each") && b.at("for_each").value("of", "") == "heads") {
                        return {"for each heads, choose a random card from your opponent's hand",
                                "your opponent reveals those cards and shuffles them into their deck"};
                    }
                    if (count != 1 || b.contains("for_each")) {
                        return {unwritten("shuffling several random cards away")};
                    }
                    return {"choose a random card from your opponent's hand", "your opponent reveals that card and shuffles it into their deck"};
                }
                if (op == "discard_random") {
                    const std::string whose = b.value("player", "opponent") == "opponent" ? "your opponent's hand" : "your hand";
                    if (b.contains("for_each")) {
                        if (b.at("for_each").value("of", "") == "heads") {
                            return {"for each heads, discard a random card from " + whose};
                        }
                        if (b.at("for_each").value("of", "") == "hand_above") {
                            const std::string size = text_of(b.at("for_each").value("size", 0));
                            return {"discard random cards from " + whose + " until " + (whose == "your hand" ? "you have " : "they have ") + size + " cards in " +
                                    (whose == "your hand" ? "your" : "their") + " hand"};
                        }
                        return {unwritten("discard_random for each " + b.at("for_each").value("of", ""))};
                    }
                    return {count == 1 ? "discard a random card from " + whose : "discard " + text_of(count) + " random cards from " + whose};
                }
                if (op == "discard_deck_top") {
                    const std::string whose = player == "opponent" ? "your opponent's deck" : "your deck";
                    if (b.contains("for_each")) {
                        if (b.at("for_each").value("of", "") == "heads") {
                            return {"for each heads, discard the top card of " + whose};
                        }
                        return {unwritten("discard_deck_top for each " + b.at("for_each").value("of", ""))};
                    }
                    return {count == 1 ? "discard the top card of " + whose : "discard the top " + text_of(count) + " cards of " + whose};
                }
                if (op == "discard_stadium") {
                    return {"discard a Stadium in play"};
                }
                if (op == "recover") {
                    return {b.value("on", "self") == "self" ? "this Pokémon recovers from all Special Conditions" : "it recovers from all Special Conditions"};
                }
                if (op == "opponent_energy_to_hand") {
                    const std::string energy = count == 1 ? std::string("an Energy") : text_of(count) + " Energy";
                    const json target = b.value("target", json::object());
                    std::string whose = targets_text(b, "opponent");
                    if (on == "active") {
                        whose = "your opponent's Active " + (target.empty() ? std::string("Pokémon") : pokemon_noun(target, false));
                    }
                    return {"put " + energy + " attached to " + whose + " into their hand"};
                }
                if (op == "discard_this_card") {
                    return {"discard this card"};
                }
                if (op == "extra_prizes") {
                    return {"if your opponent's Pokémon is Knocked Out by damage from this attack, take " + text_of(count) + (count == 1 ? " more Prize card" : " more Prize cards")};
                }
                if (op == "lock_attack") {
                    return {"choose 1 of your opponent's Active Pokémon's attacks", "during your opponent's next turn, that Pokémon can't use that attack"};
                }
                if (op == "end_turn") {
                    return {"your turn ends"};
                }
                if (op == "look_at_top" && b.value("rest", "bottom") == "top") {
                    if (b.value("to", "hand") != "discard" || count != 1 || b.value("take", 1) != 1 || !up_to || !filter.empty()) {
                        return {unwritten("look_at_top that leaves the rest with these choices")};
                    }
                    return {"look at the top card of your deck", "you may discard that card"};
                }
                if (op == "look_at_top" && b.value("rest", "") == "discard" && filter.empty() && !b.value("up_to", false) && b.value("to", "hand") == "hand") {
                    const int take = b.value("take", 1);
                    return {"look at the top " + text_of(count) + " cards of your deck and put " + text_of(take) + " of them into your hand", "discard the other cards"};
                }
                if (op == "look_at_top" && b.value("to", "hand") == "self" && !filter.empty() && !b.value("up_to", false) && b.value("take", 1) == 1) {
                    const std::string rest = b.value("rest", "bottom");
                    return {"look at the top " + text_of(count) + " cards of your deck and attach " + article(noun(filter, false)) + " you find there to this Pokémon",
                            rest == "shuffle" ? "shuffle the other cards back into your deck"
                                              : (rest == "shuffle_bottom" ? "shuffle the other cards and put them on the bottom of your deck" : "put the other cards on the bottom of your deck")};
                }
                if (op == "look_at_top") {
                    const std::string where = b.value("bottom", false) ? "bottom" : "top";
                    const int take = b.value("take", 1);
                    const std::string to = b.value("to", "hand");
                    const std::string rest = b.value("rest", "bottom");
                    const bool reveal = b.value("reveal", false);
                    if ((to != "hand" && to != "bench") || (to == "bench" && filter.empty()) || (rest != "bottom" && rest != "shuffle" && rest != "shuffle_bottom") ||
                        (reveal && (to != "hand" || filter.empty() || (!up_to && take != 1)))) {
                        return {unwritten("look_at_top with these choices")};
                    }
                    if (reveal) {
                        std::string found = article(noun(filter, false));
                        if (take > 1) {
                            found = (take >= count ? std::string("any number of ") : "up to " + text_of(take) + " ") + noun(filter, true);
                        }
                        const std::string back =
                            rest == "shuffle" ? "shuffle the other cards back into your deck" : (rest == "shuffle_bottom" ? "shuffle the other cards and put them on the bottom of your deck" : "put the other cards on the bottom of your deck");
                        if (!up_to) {
                            return {"look at the " + where + " " + text_of(count) + " cards of your deck, reveal " + found + " you find there, and put it into your hand", back};
                        }
                        return {"look at the " + where + " " + text_of(count) + " cards of your deck",
                                "you may reveal " + found + " you find there and put " + (take > 1 ? "them" : "it") + " into your hand", back};
                    }
                    std::string put = std::string(up_to ? "up to " : "") + text_of(take) + " of them";
                    if (!filter.empty()) {
                        put = take == 1 ? article(noun(filter, false)) + " you find there" : std::string(up_to ? "up to " : "") + text_of(take) + " " + noun(filter, true) + " you find there";
                        if (up_to && take >= count && take > 1) {
                            return {"look at the " + where + " " + text_of(count) + " cards of your deck, and you may put any number of " + noun(filter, true) + " you find there" +
                                        (to == "bench" ? " onto your Bench" : " into your hand"),
                                    rest == "shuffle" ? "shuffle the other cards back into your deck" : (rest == "shuffle_bottom" ? "shuffle the other cards and put them on the bottom of your deck" : "put the other cards on the bottom of your deck")};
                        }
                    }
                    std::string other = take + 1 == count ? "put the other card on the bottom of your deck" : "put the other cards on the bottom of your deck";
                    if (rest == "shuffle") {
                        other = "shuffle the other cards back into your deck";
                    } else if (rest == "shuffle_bottom") {
                        other = "shuffle the other cards and put them on the bottom of your deck";
                    }
                    return {"look at the " + where + " " + text_of(count) + " cards of your deck and put " + put + (to == "bench" ? " onto your Bench" : " into your hand"), other};
                }
                if (op == "target_energy_to_hand") {
                    return {"put all Energy attached to that Pokémon into its owner's hand"};
                }
                if (op == "move_counters" && b.value("all", false)) {
                    const std::string from = b.contains("source") ? pokemon_noun(b.at("source"), false) : std::string("Pokémon");
                    return {"move all damage counters from 1 of your " + std::string(b.value("source_bench", false) ? "Benched " : "") + from + " to " +
                            (on == "active" ? "your opponent's Active Pokémon" : "1 of your opponent's Pokémon")};
                }
                if (op == "move_counters") {
                    return {"move up to " + text_of(count) + " damage counters from 1 of your Pokémon to 1 of your opponent's " + (on == "bench" ? "Benched Pokémon" : "Pokémon")};
                }
                if (op == "counters_on_self") {
                    return {"put " + text_of(count) + (count == 1 ? " damage counter on this Pokémon" : " damage counters on this Pokémon")};
                }
                if (op == "custom") {
                    const std::string name = b.value("name", "");
                    if (name == "rare_candy") {
                        return {"choose 1 of your Basic Pokémon in play and evolve it into a Stage 2 card from your hand that evolves from its Stage 1, skipping the Stage 1",
                                "you can't use this card during your first turn or on a Basic Pokémon put into play this turn"};
                    }
                    if (name == "transformation_tome") {
                        return {
                            "put a Basic Pokémon from your discard pile in place of 1 of your Basic Pokémon in play, keeping its damage counters and the cards attached to it, and "
                            "put the Pokémon it replaces into your discard pile",
                            "if the new Pokémon has as much damage as its HP or more, it is Knocked Out"};
                    }
                    return {unwritten("the custom effect " + name)};
                }
                if (op == "choose_one") {
                    const json options = b.value("options", json::array());
                    if (options.size() != 2) {
                        return {unwritten("choose_one without two options")};
                    }
                    return {"choose 1: " + joined(options[0]) + "; or " + joined(options[1])};
                }
                if (op == "may") {
                    const json effects = b.value("effects", json::array());
                    if (effects.size() == 1 && effects[0].value("op", "") == "add_damage" && effects[0].contains("amount") && !effects[0].contains("per")) {
                        return {"you may do " + text_of(effects[0].at("amount").get<int>()) + " more damage"};
                    }
                    return may_clauses(effects);
                }
                if (op == "if") {
                    const json condition = b.value("condition", json::object());
                    const json then = b.value("then", json::array());
                    if (condition.size() == 1 && condition.contains("opponent_active_is") && !b.contains("else") && then.size() == 1 &&
                        then[0] == json{{"op", "lasting"}, {"effect", "cant_attack"}, {"on", "defending"}, {"until", "opponents_next_turn"}}) {
                        return {"if the Defending Pokémon is " + article(pokemon_noun(condition.at("opponent_active_is"), false)) +
                                ", it can't attack during your opponent's next turn"};
                    }
                    return if_clauses(b);
                }
                return {unwritten("the op " + op)};
            }

        public:
            std::vector<std::string> may_clauses(const json& effects) const {
                if (effects.size() == 2 && effects[0] == json{{"op", "discard_stadium"}} && effects[1].value("op", "") == "add_damage" && effects[1].contains("amount") &&
                    effects[1].size() == 2) {
                    return {"you may discard a Stadium in play", "if you do, this attack does " + text_of(effects[1].at("amount").get<int>()) + " more damage"};
                }
                if (!effects.empty() && effects[0].value("op", "") == "add_damage" && effects[0].contains("amount") && !effects[0].contains("per")) {
                    return {"you may " + joined(effects)};
                }
                std::vector<std::string> parts;
                bool acts = false;
                for (std::size_t i = 0; i < effects.size(); ++i) {
                    const json& e = effects[i];
                    const std::string op = e.value("op", "");
                    if (op == "shuffle_deck" && i > 0 && effects[i - 1].value("op", "") == "move_attached_energy" && effects[i - 1].value("to", "") == "deck") {
                        continue;
                    }
                    if (op == "special_condition" && e.value("player", "opponent") == "opponent" && !e.contains("count")) {
                        parts.push_back("make your opponent's Active Pokémon " + condition_word(e.value("condition", "")));
                        acts = true;
                    } else if (op == "from_opponent_hand" && from_opponent_hand(e).starts_with("your opponent reveals their hand, and you ")) {
                        parts.push_back("have your opponent reveal their hand and you " + from_opponent_hand(e).substr(std::string("your opponent reveals their hand, and you ").size()));
                        acts = true;
                    } else if (op == "damage_self") {
                        parts.push_back("have this Pokémon also do " + text_of(e.value("amount", 0)) + " damage to itself");
                        acts = true;
                    } else if (op == "add_damage" && e.contains("amount") && !e.contains("per") && !e.contains("for_each")) {
                        parts.push_back("have this attack do " + text_of(e.at("amount").get<int>()) + " more damage");
                        acts = true;
                    } else {
                        for (std::string& sentence : block(e)) {
                            parts.push_back(std::move(sentence));
                        }
                    }
                }
                const bool shuffle_after = parts.size() >= 2 && (parts.back() == "shuffle your deck" || parts.back() == "then, shuffle your deck");
                if (!acts && !shuffle_after) {
                    return {"you may " + joined(effects)};
                }
                if (shuffle_after) {
                    parts.pop_back();
                }
                std::string out = "you may ";
                bool split = false;
                for (std::size_t i = 0; i < parts.size(); ++i) {
                    const bool to_hand = i > 0 && effects[0].value("op", "") == "move_attached_energy" && effects[0].value("to", "") == "hand" && parts[i].starts_with("have this attack do");
                    split = split || parts[i].starts_with("any attached cards, damage counters");
                    if (i > 0 && split) {
                        out += ". " + capitalize(parts[i]);
                        continue;
                    }
                    out += (i == 0 ? "" : (to_hand ? " to " : " and ")) + parts[i];
                }
                std::vector<std::string> result{out};
                if (shuffle_after) {
                    result.emplace_back("then, shuffle your deck");
                }
                return result;
            }

        private:
            static std::string from_opponent_hand(const json& b) {
                const json filter = b.value("filter", json::object());
                const std::string to = b.value("to", "discard");
                const bool all = b.value("all", false);
                const bool any = b.value("any", false);
                const bool up_to = any || b.value("up_to", false);
                const int count = any ? kAll : b.value("count", 1);
                std::string what;
                if (all && filter.contains("any_of") && filter.size() == 1) {
                    for (const json& option : filter.at("any_of")) {
                        what += (what.empty() ? "all " : " and ") + noun(option, true);
                    }
                } else if (all) {
                    what = "all " + noun(filter, true);
                } else {
                    what = quantity(count, up_to, noun(filter, false), noun(filter, true));
                }
                const std::string reveal = "your opponent reveals their hand, and you ";
                if (to == "discard") {
                    return reveal + "discard " + what + " you find there";
                }
                if (to == "bench") {
                    return reveal + "put " + what + " you find there onto their Bench";
                }
                if (to == "deck_bottom" && !all && !up_to && count == 1) {
                    return reveal + "choose " + what + " you find there and put it on the bottom of their deck";
                }
                if (to == "deck_bottom") {
                    return reveal + "put " + what + " you find there on the bottom of their deck";
                }
                return unwritten("from_opponent_hand to " + to);
            }

            std::string knock_out(const json& b) const {
                const std::string on = b.value("on", "any");
                if (on == "self") {
                    return context_.attack ? "this Pokémon is Knocked Out" : "if you use this Ability, this Pokémon is Knocked Out";
                }
                if (b.value("player", "opponent") != "opponent") {
                    return unwritten("knock_out on your own Pokémon");
                }
                if (on == "both_active") {
                    return "both Active Pokémon are Knocked Out";
                }
                if (on == "active") {
                    if (b.contains("target")) {
                        return "Knock Out your opponent's Active " + pokemon_noun(b.at("target"), false);
                    }
                    return "your opponent's Active Pokémon is Knocked Out";
                }
                return "Knock Out " + targets_text(b, "opponent");
            }

            std::vector<std::string> evolve_from_deck(const json& b) const {
                const std::string on = b.value("on", "any");
                const json target = b.value("target", json::object());
                const std::string evolve = " and put it onto that Pokémon to evolve it";
                std::vector<std::string> out;
                if (on == "self") {
                    out.emplace_back("search your deck for a card that evolves from this Pokémon and put it onto this Pokémon to evolve it");
                } else if (b.value("each", false) && target.empty()) {
                    out.push_back(std::string(on == "bench" ? "for each of your Benched Pokémon" : "for each of your Pokémon") +
                                  ", search your deck for a card that evolves from that Pokémon" + evolve);
                } else if (b.value("targets", 1) == 1 && !b.value("up_to", false) && !b.value("each", false) && on == "any") {
                    out.push_back("search your deck for a card that evolves from 1 of your " + pokemon_noun(target, false) + evolve);
                } else if (!b.value("each", false) && on == "any") {
                    const int n = b.value("targets", 1);
                    out.push_back("choose " + std::string(b.value("up_to", false) ? "up to " : "") + text_of(n) + " of your " + pokemon_noun(target, true));
                    out.push_back("for each of those Pokémon, search your deck for a card that evolves from that Pokémon" + evolve);
                } else {
                    return {unwritten("these evolve_from_deck targets")};
                }
                if (b.value("shuffle", true)) {
                    out.emplace_back("then, shuffle your deck");
                }
                return out;
            }

            std::string spread_to(const json& b) const {
                const json target = b.value("target", json::object());
                std::string whom;
                if (target.size() == 1 && target.contains("any_of")) {
                    for (const json& option : target.at("any_of")) {
                        whom += (whom.empty() ? "" : " and ") + (option.contains("name") ? option.at("name").get<std::string>() : pokemon_noun(option, true));
                    }
                } else {
                    whom = std::string(b.value("on", "any") == "bench" ? "Benched " : "") + pokemon_noun(target, true);
                }
                return "to your " + whom + " in any way you like";
            }

            std::vector<std::string> spread_words(const json& b) const {
                const std::string from = b.value("from", "discard");
                const json filter = b.value("filter", json::object());
                const int count = b.value("count", 1);
                const bool any = b.value("any", false);
                const std::string plural = energy_noun(filter, true, true);
                std::string what = any ? "any number of " + plural : quantity(count, b.value("up_to", false), energy_noun(filter, false, true), plural);
                if (b.value("different_types", false) && filter.contains("any_of") && filter.at("any_of").size() == 2 && count == 2) {
                    const json& options = filter.at("any_of");
                    what = article(energy_noun(options[0], false, true)) + ", " + article(energy_noun(options[1], false, true)) + ", or 1 of each";
                } else if (b.value("different_types", false)) {
                    what = "up to " + text_of(count) + " " + plural + " of different types";
                }
                const std::string to = spread_to(b);
                if (from == "deck_top") {
                    const json target = b.value("target", json::object());
                    std::vector<std::string> out{"look at the top " + text_of(b.value("look", 0)) + " cards of your deck and attach " + what + " you find there " +
                                                 (count == 1 && !any ? "to 1 of your " + pokemon_noun(target, true) : to)};
                    out.emplace_back(b.value("rest", "shuffle") == "shuffle" ? "shuffle the other cards back into your deck"
                                                                             : "shuffle the other cards and put them on the bottom of your deck");
                    return out;
                }
                if (b.contains("for_each")) {
                    const json each = b.at("for_each");
                    const std::string of = each.value("of", "");
                    if (of == "heads" && from == "deck") {
                        return {"for each heads, search your deck for up to " + text_of(b.value("per", 1)) + " " + plural + " and attach them " + to, "then, shuffle your deck"};
                    }
                    if (of == "heads") {
                        return {"attach a number of " + plural + " up to the number of heads from your " + (from == "hand" ? "hand " : "discard pile ") + to};
                    }
                    if (of == "energy_in_play" && each.value("player", "you") == "opponent" && from == "discard") {
                        return {"choose " + plural + " from your discard pile up to the amount of Energy attached to all of your opponent's Pokémon and attach them " + to};
                    }
                    return {unwritten("attach_spread for each " + of)};
                }
                if (from == "hand") {
                    return {"attach " + what + " from your hand " + to};
                }
                if (from == "discard") {
                    return {"attach " + what + " from your discard pile " + to};
                }
                return {"search your deck for " + what + " and attach them " + to, "then, shuffle your deck"};
            }

            static std::string attached_card(const json& filter) {
                const json tool = json{{"kind", "trainer"}, {"trainer", "tool"}};
                const json special = json{{"kind", "energy"}, {"special", true}};
                if (filter == tool) {
                    return "a Pokémon Tool";
                }
                if (filter == special) {
                    return "a Special Energy";
                }
                if (filter == json{{"any_of", json::array({tool, special})}}) {
                    return "a Pokémon Tool or Special Energy card";
                }
                return article(noun(filter, false));
            }

            static std::string from_target(const json& b) {
                std::string cards;
                const json list = b.value("cards", json::array());
                for (std::size_t i = 0; i < list.size(); ++i) {
                    cards += (i == 0 ? "" : (i + 1 == list.size() ? " and " : ", ")) + attached_card(list[i]);
                }
                return "discard " + cards + " from 1 of your opponent's Pokémon";
            }

            static std::string in_place(std::string noun, const std::string& where) {
                const std::size_t at = noun.find(" that ");
                return at == std::string::npos ? noun + " " + where : noun.insert(at, " " + where);
            }

            std::vector<std::string> sixth_part_words(const json& b) const {
                const std::string op = b.value("op", "");
                const json filter = b.value("filter", json::object());
                const int count = b.value("count", 1);
                const std::string keep = "any attached cards, damage counters, Special Conditions, turns in play, and any other effects remain on the new Pokémon";
                if (op == "swap_in") {
                    json kind = filter;
                    kind.erase("kind");
                    const std::string incoming = kind.size() == 1 && kind.contains("name") ? kind.at("name").get<std::string>() : pokemon_noun(kind, false);
                    if (b.value("from", "deck") == "deck" && b.value("on", "self") == "self" && b.value("old_to", "deck") == "deck") {
                        return {"search your deck for " + article(incoming) + " and switch it with this Pokémon", keep,
                                "if you switched a Pokémon in this way, put this card into your deck", "then, shuffle your deck"};
                    }
                    if (b.value("from", "deck") == "discard" && b.value("on", "self") == "chosen" && b.value("old_to", "discard") == "discard") {
                        return {"choose " + article(in_place(incoming, "in your discard pile")) + ", and switch it with 1 of your " +
                                    in_place(pokemon_noun(b.value("target", json::object()), false), "in play"),
                                keep};
                    }
                    return {unwritten("this swap_in")};
                }
                if (op == "use_attack" && b.value("from", "") == "opponent_deck_top") {
                    return {"reveal the top " + text_of(count) + " cards of your opponent's deck",
                            std::string(b.value("may", false) ? "you may choose" : "choose") + " an attack from a Pokémon you find there and use it as this attack",
                            "shuffle the revealed cards into your opponent's deck"};
                }
                if (op == "use_supporter" && b.value("from", "") == "opponent_hand") {
                    return {"you may use the effect of a Supporter card you find there as the effect of this attack"};
                }
                if (op == "bench_self") {
                    return {"put this Pokémon onto your Bench"};
                }
                if (op == "each_attach_from_hand") {
                    return {"each player may attach up to " + text_of(count) + " " + energy_noun(filter, count > 1, true) + " from their hand to their Pokémon in any way they like",
                            "your opponent does this first"};
                }
                if (op == "attach_spread" && b.value("player", "you") == "opponent" && b.value("from", "discard") == "discard" && b.value("on", "any") == "any") {
                    return {"attach " + std::string(b.value("up_to", false) ? "up to " : "") + text_of(count) + " " + energy_noun(filter, count > 1, true) +
                            " from your opponent's discard pile to their Pokémon in any way you like"};
                }
                if (op == "move_attached_energy" && b.value("source", "") == "that" && b.value("all", false)) {
                    return {"put all " + energy_noun(filter, false, false) + " attached to that Pokémon into your hand"};
                }
                if (op == "if" && b.value("condition", json()) == json{{"drew_at_least", 1}} && !b.contains("else") && b.value("then", json::array()).size() == 1) {
                    const json& inner = b.at("then")[0];
                    if (inner.value("op", "") == "if" && !inner.contains("else") && inner.value("then", json::array()) == json::array({{{"op", "this_to_hand"}}})) {
                        return {"if you drew any cards in this way, and if " + condition_text(inner.at("condition")) +
                                ", put this card into your hand instead of the discard pile"};
                    }
                }
                if (op == "this_to_hand") {
                    return {"put this card into your hand instead of the discard pile"};
                }
                if (op == "move_energy" && b.value("on", "") == "that" && b.value("to", "") == "active" && b.value("player", "you") == "you") {
                    return {"move " + article(energy_noun(filter, false, false)) + " from the Pokémon you moved to your Bench to the new Active Pokémon"};
                }
                if (op == "attach_to" && b.value("from", "") == "deck" && b.value("each", false) && b.value("target", json::object()).contains("tool_name") &&
                    b.value("target", json::object()).size() == 1 && count == 1) {
                    const std::string tool = b.at("target").at("tool_name").get<std::string>();
                    return {"for each of your Pokémon that has " + article(tool) + " attached, search your deck for " + article(energy_noun(filter, false, true)) +
                                " and attach it to that Pokémon",
                            "then, shuffle your deck"};
                }
                if (op == "heal_to" && b.contains("per") && b.value("on", "") == "active" && b.value("player", "you") == "you") {
                    return {"heal " + text_of(b.value("amount", 0)) + " damage from your Active Pokémon",
                            "for each " + count_text(b.at("for_each")) + ", heal " + text_of(b.value("per", 0)) + " more damage"};
                }
                if (op == "look_at_prize") {
                    return {"look at 1 of your opponent's face-down Prize cards"};
                }
                if (op == "prize_face_up") {
                    return {std::string(b.value("player", "you") == "opponent" ? "turn 1 of your opponent's face-down Prize cards face up" : "turn 1 of your face-down Prize cards face up"),
                            kFaceUpReminder};
                }
                if (op == "prize_hand_swap") {
                    return {"turn 1 of your opponent's face-down Prize cards face up and choose a random card from your opponent's hand", "your opponent reveals that card",
                            "you may have your opponent switch those cards", kFaceUpReminder};
                }
                if (op == "custom" && b.value("name", "") == "tyme") {
                    return {"tell your opponent the name of a Pokémon in your hand and put that Pokémon face down in front of you",
                            "your opponent guesses that Pokémon's HP, and then you reveal it", "if your opponent guessed right, they draw 4 cards",
                            "if they guessed wrong, you draw 4 cards", "then, return the Pokémon to your hand"};
                }
                return {};
            }

            std::vector<std::string> fifth_part_words(const json& b) const {
                const std::string op = b.value("op", "");
                if (op == "discard_from_target" && b.value("player", "opponent") == "opponent") {
                    return {from_target(b)};
                }
                if (op == "choose_one" && b.value("chooser", "you") == "you") {
                    const json options = b.value("options", json::array());
                    if (options.size() == 2 && options[0].size() == 1 && options[0][0].value("op", "") == "discard_from_target" &&
                        options[1] == json::array({json{{"op", "discard_stadium"}}})) {
                        return {from_target(options[0][0]) + ", or discard a Stadium in play"};
                    }
                }
                if (op == "knock_out_least_hp") {
                    return {std::string("choose a Pokémon in play (yours or your opponent's) that has the least HP remaining") +
                            (b.value("except_self", false) ? ", except for this Pokémon," : "") + " and it is Knocked Out"};
                }
                if (op == "devolve" && b.value("player", "") == "you" && b.value("any_number", false) && b.value("to", "hand") == "hand") {
                    json target = b.value("target", json::object());
                    target.erase("stage");
                    return {"devolve 1 of your evolved " + pokemon_noun(target, false) +
                            " by putting any number of Evolution cards on it into your hand. (That Pokémon can't evolve this turn.)"};
                }
                if (op == "counters_on_self" && b.value("up_to", false)) {
                    return {"put up to " + text_of(b.value("count", 1)) + " damage counters on this Pokémon"};
                }
                return {};
            }

            std::vector<std::string> third_part_words(const json& b) const {
                const std::string op = b.value("op", "");
                const json filter = b.value("filter", json::object());
                const std::string on = b.value("on", "any");
                const std::string player = b.value("player", "you");
                const bool opponent = player == "opponent";
                const int count = b.value("count", 1);
                const bool up_to = b.value("up_to", false);
                const std::string deck = opponent ? "your opponent's deck" : "your deck";
                const auto shuffled = [&](std::vector<std::string> out) {
                    if (b.value("shuffle", true)) {
                        out.emplace_back("then, shuffle your deck");
                    }
                    return out;
                };
                if (op == "hand_to_deck") {
                    const std::string where = b.value("to", "deck");
                    const std::string cards = card_list(filter, count, up_to);
                    const bool one = count == 1 && !up_to;
                    if (b.value("swap", false)) {
                        return {"switch a card from your hand with the top card of your deck"};
                    }
                    if (opponent) {
                        return {"your opponent chooses " + cards + " from their hand and " + (where == "deck" ? "shuffles " : "puts ") + (one ? "that card" : "those cards") +
                                (where == "deck" ? " into their deck" : (where == "top" ? " on top of their deck" : " on the bottom of their deck"))};
                    }
                    if (where == "bottom") {
                        return {"put " + cards + " from your hand on the bottom of your deck" + (count > 1 ? " in any order" : "")};
                    }
                    if (where == "top") {
                        return {"put " + cards + " from your hand on top of your deck"};
                    }
                    if (b.value("reveal", false)) {
                        return shuffled({"reveal " + cards + " in your hand and put " + (one ? "it" : "them") + " into your deck"});
                    }
                    return {"shuffle " + cards + " from your hand into your deck"};
                }
                if (op == "reorder_top") {
                    if (count == 1) {
                        return {"look at the top card of " + deck};
                    }
                    std::string out = "look at the top " + text_of(count) + " cards of " + deck + " and put them back in any order";
                    if (b.value("or_bottom", false)) {
                        out += ", or shuffle them and put them on the bottom of your deck";
                    }
                    return {out};
                }
                if (op == "shuffle_deck" && opponent) {
                    return {"have your opponent shuffle their deck"};
                }
                if (op == "multiply_counters") {
                    const int factor = b.value("factor", 2);
                    std::string verb = "multiply by " + text_of(factor);
                    if (factor == 2) {
                        verb = "double";
                    } else if (factor == 3) {
                        verb = "triple";
                    } else if (factor == 4) {
                        verb = "quadruple";
                    }
                    if (on == "self") {
                        return {verb + " the number of damage counters on this Pokémon"};
                    }
                    if (b.value("each", false)) {
                        return {verb + " the number of damage counters on each of your opponent's Pokémon"};
                    }
                    const int targets = b.value("targets", 1);
                    return {"choose " + text_of(targets) + " of your opponent's Pokémon and " + verb + " the number of damage counters on " + (targets == 1 ? "it" : "each of them")};
                }
                if (op == "prizes_to_deck") {
                    return {"count your Prize cards, shuffle them, and put them on the bottom of your deck",
                            "then, take that many cards from the top of your deck and put them face down as your Prize cards"};
                }
                if (op == "shuffle_this_into_deck") {
                    return {"shuffle this card into your deck instead of discarding it"};
                }
                if (op == "self_to_deck_top") {
                    return {"discard all cards from this Pokémon and put this Pokémon on top of your deck"};
                }
                if (op == "discard_from_your_pokemon") {
                    return {"discard " + attached_energy(count, up_to, filter) + (b.value("source", "any") == "bench" ? " from your Benched Pokémon" : " from your Pokémon")};
                }
                if (op == "reveal_from_hand") {
                    revealed_hand_ = b.value("count_types", false) ? 2 : 1;
                    return {"reveal any number of " + noun(filter, true) + " from your hand"};
                }
                if ((op == "set_damage" || op == "add_damage") && revealed_hand_ != 0 && b.value("for_each", json::object()).value("of", "") == "moved") {
                    return {"this attack does " + text_of(b.value("per", 0)) + (op == "add_damage" ? " more" : "") + " damage for each " +
                            (revealed_hand_ == 2 ? "different type of Pokémon you revealed in this way" : "card you revealed in this way")};
                }
                if (op == "draw" && b.value("bottom", false)) {
                    return {"draw " + (count == 1 ? std::string("a card") : text_of(count) + " cards") + " from the bottom of your deck"};
                }
                if (op == "draw" && b.contains("until_count")) {
                    const json until = b.at("until_count");
                    if (until.value("of", "") != "in_play") {
                        return {unwritten("draw until this count")};
                    }
                    return {"draw cards until you have as many cards in your hand as you have " + pokemon_noun(until.value("filter", json::object()), true) + " in play"};
                }
                if (op == "discard_deck_top" && b.value("bottom", false)) {
                    return {count == 1 ? "discard the bottom card of " + deck : "discard the bottom " + text_of(count) + " cards of " + deck};
                }
                if (op == "move_attached_energy" && b.value("to", "") == "that") {
                    return {"move " + attached_energy(count, up_to, filter) + " from this Pokémon to the new Benched Pokémon"};
                }
                if (op == "special_condition" && b.contains("choose")) {
                    const json& choices = b.at("choose");
                    if (choices.size() == 5) {
                        return {"choose a Special Condition", "your opponent's Active Pokémon is now affected by that Special Condition"};
                    }
                    std::string names;
                    for (std::size_t i = 0; i < choices.size(); ++i) {
                        names += (i == 0 ? "" : (i + 1 == choices.size() ? ", or " : ", ")) + condition_word(choices[i].get<std::string>());
                    }
                    return {"choose " + names, "your opponent's Active Pokémon is now affected by that Special Condition"};
                }
                if (op == "search_deck" && b.value("opponent_names", false)) {
                    return shuffled({"search your deck for a Pokémon with the same name as 1 of your opponent's Pokémon in play, reveal it, and put it into your hand"});
                }
                if (op == "search_deck" && b.value("self_energy_types", false)) {
                    return shuffled({"search your deck for up to " + text_of(count) + " " + noun(filter, true) +
                                     " that are the same type as any Basic Energy attached to this Pokémon, reveal them, and put them into your hand"});
                }
                if (op == "search_deck" && b.value("for_each", json::object()).value("of", "") == "moved") {
                    return shuffled({"search your deck for up to that many " + noun(filter, true) +
                                     (b.value("reveal", false) ? ", reveal them, and put them into your hand" : " and put them into your hand")});
                }
                if (op == "search_deck" && b.value("any_stage", false)) {
                    const bool one = count == 1 && !up_to;
                    return shuffled({"search your deck for " + card_list(filter, count, up_to) + " and put " + (one ? "it" : "them") + " onto your Bench"});
                }
                if (op == "return_self_to_hand" && b.value("discard_attached", false)) {
                    return {"put this Pokémon into your hand and discard all cards attached to it"};
                }
                if (op == "recover" && b.value("one", false)) {
                    return {"remove a Special Condition from your Active Pokémon"};
                }
                if (op == "shuffle_into_deck" && b.value("others", false)) {
                    return {"choose " + text_of(b.value("targets", 1)) + " of your opponent's Benched Pokémon",
                            "if you do, shuffle all of your opponent's Benched Pokémon that you didn't choose, and all cards attached to those Pokémon, into their deck"};
                }
                if (op == "take_prizes" && player == "each") {
                    return {count == 1 ? std::string("each player takes a Prize card") : "each player takes " + text_of(count) + " Prize cards"};
                }
                if (op == "choose_one" && b.value("chooser", "you") == "opponent") {
                    const json options = b.value("options", json::array());
                    if (options.size() == 2 && options[0] == json::array({{{"op", "take_prizes"}, {"player", "each"}}})) {
                        return {"ask your opponent if each player may take a Prize card", "if yes, each player takes a Prize card", "if no, " + joined(options[1])};
                    }
                    return {unwritten("this choice made by the opponent")};
                }
                if (op == "look_at_top" && opponent && b.value("any", false) && b.value("to", "hand") == "bench") {
                    return {"reveal the top " + text_of(count) + " cards of your opponent's deck",
                            "you may choose any number of " + noun(filter, true) + " you find there and put those Pokémon onto their Bench",
                            "your opponent shuffles the other cards back into their deck"};
                }
                if (op == "look_at_top" && b.value("different_kinds", false) && filter.contains("any_of")) {
                    std::string kinds;
                    for (const json& option : filter.at("any_of")) {
                        kinds += (kinds.empty() ? "" : " and ") + article(noun(option, false));
                    }
                    return {"look at the top " + text_of(count) + " cards of your deck", "you may reveal " + kinds + " you find there and put them into your hand",
                            "shuffle the other cards back into your deck"};
                }
                if (op == "look_at_top" && b.value("rest", "") == "discard" && b.contains("take") && !up_to && !b.contains("filter") && b.value("to", "hand") == "hand" && !opponent) {
                    return {"discard the top " + text_of(count) + " cards of your deck and put " + text_of(b.value("take", 1)) + " of them into your hand"};
                }
                if (op == "heal_to" && b.value("discard_energy", false)) {
                    json plain = b;
                    plain.erase("discard_energy");
                    std::vector<std::string> out = block(plain);
                    out.push_back(std::string("if you healed any damage in this way, discard all Energy from ") + (b.value("each", false) ? "those Pokémon" : "that Pokémon"));
                    return out;
                }
                if (op == "heal_to" && player == "each") {
                    return {"heal " + heal_amount(b) + (b.value("each", false) ? " from each Pokémon (both yours and your opponent's)" : unwritten(" from a Pokémon of either player"))};
                }
                if (op == "damage_self" && b.contains("for_each")) {
                    return {std::string(context_.deals_damage ? "this Pokémon also does " : "this Pokémon does ") + text_of(b.value("per", 0)) + " damage to itself for each " +
                            count_text(b.at("for_each"))};
                }
                if (op == "from_opponent_hand" && b.value("to", "hand") == "deck") {
                    if (b.value("for_each", json::object()).value("of", "") == "heads") {
                        return {"your opponent reveals their hand", "for each heads, choose a card you find there and shuffle it into your opponent's deck"};
                    }
                    return {"your opponent reveals their hand", "choose " + (count == 1 ? std::string("a card") : text_of(count) + " cards") + " you find there and shuffle " +
                                                                    (count == 1 ? "it" : "them") + " into your opponent's deck"};
                }
                if (op == "evolve_from_deck" && (b.contains("filter") || b.value("from", "deck") == "hand" || on == "that" || (b.value("early", false) && on != "self"))) {
                    const bool hand = b.value("from", "deck") == "hand";
                    std::string what = filter.empty() ? std::string("a card") : card_list(filter, 1, false);
                    if (filter == json{{"has_any_ability", false}}) {
                        what = "a card that has no Abilities and";
                    }
                    std::string from = "1 of your " + pokemon_noun(b.value("target", json::object()), false);
                    std::string onto = "that Pokémon";
                    if (on == "self") {
                        from = "this Pokémon";
                        onto = "this Pokémon";
                    } else if (on == "that") {
                        from = "that Pokémon";
                    }
                    const std::string source = hand ? "choose " + what + " in your hand" : "search your deck for " + what;
                    const std::string link = what.ends_with(" and") ? " evolves from " : " that evolves from ";
                    std::vector<std::string> out{source + link + from + (what.ends_with(" and") ? "," : "") + " and put it onto " + onto + " to evolve it"};
                    if (!hand && b.value("shuffle", true)) {
                        out.emplace_back("then, shuffle your deck");
                    }
                    if (b.value("early", false) && on == "any") {
                        out.emplace_back("you can use this card on a Pokémon you put down when you were setting up to play or on a Pokémon that was put into play this turn");
                    }
                    return out;
                }
                if (op == "move_counters" && b.value("spread", false)) {
                    return {"move any number of damage counters from your opponent's Pokémon to their other Pokémon in any way you like"};
                }
                if (op == "move_counters" && b.value("any", false)) {
                    const std::string source = b.value("source_player", "you") == "opponent" ? "your opponent's " : "your ";
                    const std::string to = on == "active" ? (opponent ? "their Active Pokémon" : "your Active Pokémon") : (opponent ? "their other Pokémon" : "your other Pokémon");
                    return {"you may move any number of damage counters from " + source + (b.value("source_bench", false) ? "Benched Pokémon" : "Pokémon") + " to " + to};
                }
                if (op == "move_counters" && player == "you" && !b.value("all", false)) {
                    const std::string from = b.contains("source") ? pokemon_noun(b.at("source"), false) : std::string("Pokémon");
                    return {"move " + (count == 1 ? std::string("1 damage counter") : text_of(count) + " damage counters") + " from 1 of your " + from + " to another of your Pokémon"};
                }
                if (op == "attach_spread" && b.value("from", "") == "your_pokemon") {
                    const std::string kind = energy_noun(filter, false, false);
                    std::string energy = attached_energy(count, up_to, filter);
                    if (b.value("all", false)) {
                        energy = "all " + kind;
                    } else if (b.value("any", false)) {
                        energy = "any amount of " + kind;
                    }
                    const std::string source = b.value("source", "any");
                    std::string from = "your Pokémon";
                    if (source == "bench") {
                        from = "your Benched Pokémon";
                    } else if (source == "self") {
                        from = "this Pokémon";
                    } else if (source == "that") {
                        from = "the Pokémon you moved to your Bench";
                    } else if (source == "other") {
                        from = "your other Pokémon";
                    }
                    std::string to = "your other Pokémon in any way you like";
                    if (on == "self") {
                        to = "this Pokémon";
                    } else if (on == "active") {
                        to = source == "that" ? "the new Active Pokémon" : "your Active Pokémon";
                    } else if (on == "bench") {
                        to = "your Benched Pokémon in any way you like";
                    } else if (source != "any") {
                        to = "your Pokémon in any way you like";
                    }
                    return {"move " + energy + " from " + from + " to " + to};
                }
                if (op == "attach_spread" && b.contains("per_type") && filter.contains("any_of")) {
                    const int each = b.value("per_type", 1);
                    std::string kinds;
                    for (const json& option : filter.at("any_of")) {
                        kinds += (kinds.empty() ? "" : " and ") + std::string("up to ") + text_of(each) + " " + energy_noun(option, each != 1, true);
                    }
                    const std::string to = on == "bench" ? "your Benched Pokémon" : "your Pokémon";
                    return shuffled({"search your deck for " + kinds + " and attach them to " + to + " in any way you like"});
                }
                if (op == "damage_to" && b.value("ignore_effects", false)) {
                    const int targets = b.value("targets", 1);
                    return {"this attack does " + text_of(b.value("amount", 0)) + " damage to " + text_of(targets) + " of your opponent's Pokémon",
                            "this attack's damage isn't affected by Weakness or Resistance, or by any effects on those Pokémon"};
                }
                if (op == "attach_to" && on == "self" && b.value("from", "discard") == "deck") {
                    const bool one = count == 1 && !up_to;
                    return shuffled({"search your deck for " + quantity(count, up_to, energy_noun(filter, false, true), energy_noun(filter, true, true)) + " and attach " +
                                     (one ? "it" : "them") + " to this Pokémon"});
                }
                if (op == "discard_target_energy" && on == "that") {
                    return {count == 1 ? std::string("discard an Energy from that Pokémon") : "discard " + text_of(count) + " Energy from that Pokémon"};
                }
                if (op == "lasting" && b.value("on", "") == "target") {
                    return {"choose 1 of your Pokémon in play", lasting_text(b, context_)};
                }
                return {};
            }

            std::vector<std::string> final_slice_words(const json& b) const {
                const std::string op = b.value("op", "");
                const json filter = b.value("filter", json::object());
                const std::string on = b.value("on", "any");
                const int count = b.value("count", 1);
                if (op == "discard_attached") {
                    const json tool = {{"kind", "trainer"}, {"trainer", "tool"}};
                    const json special = {{"kind", "energy"}, {"special", true}};
                    std::string what = unwritten("these attached cards");
                    if (filter == tool) {
                        what = "Pokémon Tools";
                    } else if (filter == special) {
                        what = "Special Energy";
                    } else if (filter == json{{"any_of", json::array({tool, special})}}) {
                        what = "Pokémon Tools and Special Energy";
                    }
                    if (on == "self") {
                        return {"discard all " + what + " from this Pokémon"};
                    }
                    if (on == "active") {
                        return {"discard all " + what + " from your opponent's Active Pokémon"};
                    }
                    if (b.value("each", false)) {
                        return {"discard all " + what + " from all of your opponent's Pokémon"};
                    }
                    return {"discard " + std::string(b.value("up_to", false) ? "up to " : "") + text_of(b.value("targets", 1)) + " " + what + " from your opponent's Pokémon"};
                }
                if (op == "reveal_deck") {
                    revealed_ = b;
                    return {"reveal the " + std::string(b.value("bottom", false) ? "bottom " : "top ") + text_of(count) + " cards of your deck"};
                }
                if (op == "set_damage" && b.value("for_each", json::object()).value("of", "") == "found" && revealed_.is_object()) {
                    const json found = revealed_.value("filter", json::object());
                    const bool attack = found.contains("has_attack");
                    std::vector<std::string> out{"this attack does " + text_of(b.value("per", 0)) + " damage for each " +
                                                 (attack ? "Pokémon you find there that has the " + found.at("has_attack").get<std::string>() + " attack" : noun(found, false) + " you find there")};
                    if (revealed_.value("found_to", "discard") == "deck") {
                        out.emplace_back("then, shuffle any revealed Pokémon back into your deck");
                        out.emplace_back("discard the other cards");
                    } else {
                        out.push_back("then, discard those " + noun(found, true) + " and shuffle the other cards back into your deck");
                    }
                    return out;
                }
                if (op == "attach_spread" && (b.contains("look") || b.contains("for_each") || b.contains("any") || b.contains("different_types"))) {
                    return spread_words(b);
                }
                if (op == "search_deck" && b.value("different_types", false)) {
                    const std::string what = (count >= kAll ? std::string("any number of ") : "up to " + text_of(count) + " ") + noun(filter, true) + " of different types";
                    std::vector<std::string> out{"search your deck for " + what + (b.value("reveal", false) ? ", reveal them, and put them into your hand" : " and put them into your hand")};
                    out.emplace_back("then, shuffle your deck");
                    return out;
                }
                if (op == "flip_coins" && b.value("player", "you") == "opponent" && b.value("for_each", json::object()) == json{{"of", "benched"}, {"player", "opponent"}}) {
                    flips_ = 0;
                    return {"your opponent flips a coin for each of their Benched Pokémon"};
                }
                if (op == "move_attached_energy" && b.contains("for_each") && b.value("to", "hand") == "discard") {
                    return {"for each " + count_text(b.at("for_each")) + ", discard " + article(energy_noun(filter, false, false)) + " from this Pokémon"};
                }
                if (op == "from_discard" && b.value("for_each", json::object()) == json{{"of", "heads"}} && b.value("to", "hand") == "hand") {
                    return {"put a number of " + noun(filter, true) + " up to the number of heads from your discard pile into your hand"};
                }
                if (op == "discard_deck_top" && b.contains("for_each") && b.value("per", 1) > 1 && b.at("for_each").value("of", "") == "heads") {
                    return {"for each heads, discard the top " + text_of(b.value("per", 1)) + " cards of " + (b.value("player", "you") == "opponent" ? "your opponent's deck" : "your deck")};
                }
                if (op == "attach_to" && b.value("each", false)) {
                    return {"attach " + article(energy_noun(filter, false, true)) + " from your discard pile to each of your " + (on == "bench" ? "Benched " : "") +
                            pokemon_noun(b.value("target", json::object()), true)};
                }
                if (op == "attach_from_hand" && (b.value("up_to", false) || count >= kAll)) {
                    const std::string what = count >= kAll ? "any number of " + energy_noun(filter, true, true) : "up to " + text_of(count) + " " + energy_noun(filter, true, true);
                    return {"attach " + what + " from your hand to this Pokémon"};
                }
                if (op == "heal_to" && on == "that") {
                    return {"heal " + heal_amount(b) + " from that Pokémon"};
                }
                if (op == "counters_to" && on == "that") {
                    return {"put " + text_of(count) + (count == 1 ? " damage counter on that Pokémon" : " damage counters on that Pokémon")};
                }
                if (op == "lasting") {
                    const std::string effect = b.value("effect", "");
                    if (effect == "attach_counters") {
                        return {"during your opponent's next turn, whenever they attach an Energy card from their hand to the Defending Pokémon, place " + text_of(b.value("amount", 0)) +
                                " damage counters on that Pokémon"};
                    }
                    if (effect == "attach_ends_turn") {
                        return {"during your opponent's next turn, if they attach an Energy card from their hand to the Defending Pokémon, their turn ends"};
                    }
                    if (effect == "end_of_turn_discard") {
                        return {"at the end of your opponent's next turn, discard the Defending Pokémon and all attached cards"};
                    }
                    if (effect == "no_supporters") {
                        return {"your opponent can't play any Supporter cards from their hand during their next turn"};
                    }
                }
                if (op == "discard_from_play") {
                    return {on == "self" ? "discard this Pokémon and all attached cards" : "discard your opponent's Active Pokémon and all attached cards"};
                }
                if (op == "win_game") {
                    return {"you win this game"};
                }
                if (op == "special_condition" && b.value("condition", "") == "confused" && count != 1) {
                    return {"your opponent's Active Pokémon is now Confused", "put " + text_of(count) + " damage counters instead of 3 on that Pokémon for this Special Condition"};
                }
                return {};
            }

            std::string damage_change(const json& b) const {
                const std::string op = b.value("op", "");
                const int amount = b.value("amount", 0);
                const int per = b.value("per", 0);
                const bool counted = b.contains("for_each");
                if (op == "set_damage" && counted && amount == 0 && b.at("for_each").value("of", "") == "tails") {
                    return "this attack does " + text_of(per) + " damage to your opponent's Active Pokémon for each tails";
                }
                if (op == "set_damage" && counted && amount == 0) {
                    return "this attack does " + text_of(per) + " damage for each " + count_text(b.at("for_each"));
                }
                if (op == "add_damage" && counted && amount == 0 && per == 1 && b.at("for_each").value("of", "") == "damage_taken_last_turn") {
                    return "if this Pokémon was damaged by an attack during your opponent's last turn, this attack does that much more damage";
                }
                if (op == "add_damage" && counted && amount == 0) {
                    return "this attack does " + text_of(per < 0 ? -per : per) + (per < 0 ? " less damage for each " : " more damage for each ") + count_text(b.at("for_each"));
                }
                if (op == "add_damage" && !counted) {
                    return "this attack does " + text_of(amount) + " more damage";
                }
                if (op == "set_damage" && !counted && per == 0) {
                    return "this attack's base damage is " + text_of(amount);
                }
                return unwritten(op + " with both an amount and a count");
            }

            std::string targets_text(const json& b, const std::string& default_player) const {
                const std::string player = b.value("player", default_player);
                const std::string on = b.value("on", "any");
                if (b.value("each", false)) {
                    if (player == "you" && on == "bench") {
                        return "each of your Benched Pokémon";
                    }
                    if (const std::string names = names_and(b.value("target", json::object())); player == "you" && on == "any" && !names.empty()) {
                        return "each of your " + names;
                    }
                    if (player == "opponent" && b.contains("target")) {
                        return "each of your opponent's " + std::string(on == "bench" ? "Benched " : "") + pokemon_noun(b.at("target"), false);
                    }
                    if (player == "opponent") {
                        return on == "bench" ? "each of your opponent's Benched Pokémon" : "each of your opponent's Pokémon";
                    }
                    return unwritten("these targets");
                }
                if (on == "active") {
                    return player == "you" ? "your Active Pokémon" : "the new Active Pokémon";
                }
                if (player == "you" && !b.value("up_to", false) && !b.contains("target")) {
                    return text_of(b.value("targets", 1)) + (on == "bench" ? " of your Benched Pokémon" : " of your Pokémon");
                }
                if (player != "opponent" || b.value("up_to", false)) {
                    return unwritten("these targets");
                }
                if (b.contains("target")) {
                    return text_of(b.value("targets", 1)) + " of your opponent's " + (on == "bench" ? "Benched " : "") + pokemon_noun(b.at("target"), false);
                }
                return text_of(b.value("targets", 1)) + (on == "bench" ? " of your opponent's Benched Pokémon" : " of your opponent's Pokémon");
            }

            static std::string heal_amount(const json& b) {
                return b.value("all", false) ? std::string("all damage") : text_of(b.value("amount", 0)) + " damage";
            }

            std::vector<std::string> if_clauses(const json& b) const {
                const json condition = b.value("condition", json::object());
                const json then = b.value("then", json::array());
                const json otherwise = b.value("else", json::array());
                if (condition.contains("self_energy_at_least") && then.size() == 1 && then[0].value("op", "") == "may" && otherwise.empty()) {
                    const json body = then[0].value("effects", json::array());
                    const int n = condition.at("self_energy_at_least").get<int>();
                    if (body.size() >= 2 && body[0].value("op", "") == "move_attached_energy" && body[0].value("to", "") == "deck" && body[0].value("count", 1) == n &&
                        body[1].value("op", "") == "shuffle_deck") {
                        std::vector<std::string> out{"you may shuffle " + text_of(n) + " Energy attached to this Pokémon into your deck"};
                        json rest = json::array();
                        for (std::size_t i = 2; i < body.size(); ++i) {
                            rest.push_back(body[i]);
                        }
                        if (!rest.empty()) {
                            out.push_back("if you do, " + joined(rest));
                        }
                        return out;
                    }
                }
                if (context_.attack && otherwise.empty() && uses(then, "damage") && condition.contains("opponent_active_is") && condition.size() == 1 &&
                    condition.at("opponent_active_is") == json{{"rule_box", true}} && then.size() == 1) {
                    return {"if your opponent's Active Pokémon isn't a Pokémon ex, this attack does nothing"};
                }
                if (context_.attack && otherwise.empty() && condition.size() == 1 && condition.contains("opponent_active_has") && then == json::array({{{"op", "damage"}}})) {
                    return {"if your opponent's Active Pokémon isn't " + condition_word(condition.at("opponent_active_has").get<std::string>()) + ", this attack does nothing"};
                }
                if (otherwise.empty() && condition.size() == 1 && condition.contains("count_at_least") && !then.empty() && then[0].value("op", "") == "switch_active" &&
                    then[0].value("player", "you") == "opponent" && condition.at("count_at_least").value("of", "") == "benched" &&
                    condition.at("count_at_least").value("player", "you") == "opponent" && condition.at("count_at_least").value("at_least", 0) == 1 &&
                    condition.at("count_at_least").value("filter", json::object()) == then[0].value("filter", json::object())) {
                    return clauses(then);
                }
                if (context_.attack && otherwise.empty() && condition.size() == 1 && condition.contains("count_at_least") && !then.empty() &&
                    then[0].value("op", "") == "discard_from_hand" && condition.at("count_at_least").value("of", "") == "hand" &&
                    then[0].value("count", 1) == condition.at("count_at_least").value("at_least", 0)) {
                    json doing = json::array();
                    for (const json& step : then) {
                        if (step.value("op", "") != "damage") {
                            doing.push_back(step);
                        }
                    }
                    const int n = then[0].value("count", 1);
                    return {joined(doing), n == 1 ? std::string("if you can't, this attack does nothing")
                                                  : "if you can't discard " + text_of(n) + " cards in this way, this attack does nothing"};
                }
                if (context_.attack && otherwise.empty() && then == json::array({{{"op", "damage"}}}) && condition.size() == 1 && condition.contains("count_in") &&
                    !condition.at("count_in").contains("at_most") && condition.at("count_in").value("at_least", 0) > 0) {
                    json fewer = condition.at("count_in");
                    fewer["at_most"] = fewer.at("at_least").get<int>() - 1;
                    fewer.erase("at_least");
                    return {"if " + condition_text(json{{"count_in", fewer}}) + ", this attack does nothing"};
                }
                if (context_.attack && otherwise.empty() && uses(then, "damage") && !condition.contains("heads_at_least")) {
                    std::vector<std::string> out{"this attack does nothing unless " + when(condition)};
                    json rest = json::array();
                    for (const json& step : then) {
                        if (step.value("op", "") != "damage") {
                            rest.push_back(step);
                        }
                    }
                    if (!rest.empty()) {
                        out.push_back("if " + when(condition) + ", " + joined(rest));
                    }
                    return out;
                }
                const bool active_condition = condition.size() == 1 && (condition.contains("opponent_active_is") || condition.contains("opponent_active_has"));
                if (otherwise.empty() && active_condition && then.size() == 1 && then[0].value("op", "") == "knock_out" && then[0].value("on", "") == "active" &&
                    then[0].value("player", "opponent") == "opponent" && !then[0].contains("target")) {
                    return {"if " + when(condition) + ", it is Knocked Out"};
                }
                if (otherwise.empty() && flips_ > 2 && condition == json{{"heads_at_least", 1}} && !then.empty() && then[0].value("op", "") == "from_opponent_hand") {
                    std::vector<std::string> out = clauses(then);
                    if (!out.empty()) {
                        out.front() = "if any of them are heads, " + out.front();
                    }
                    return out;
                }
                if (otherwise.empty() && condition == json{{"opponent_stadium_in_play", true}} && !then.empty() && then[0].value("op", "") == "discard_stadium") {
                    std::vector<std::string> out{"if your opponent has a Stadium in play, discard it"};
                    json rest = json::array();
                    for (std::size_t i = 1; i < then.size(); ++i) {
                        rest.push_back(then[i]);
                    }
                    if (!rest.empty()) {
                        out.push_back("if you do, " + joined(rest));
                    }
                    return out;
                }
                if (otherwise.empty() && flips_ > 2 && condition == json{{"heads_at_least", flips_}}) {
                    return {"if all of them are heads, " + joined(then)};
                }
                if (then.empty() && !otherwise.empty() && condition == json{{"heads_at_least", 1}}) {
                    return {(flips_ == 2 ? "if both of them are tails, " : "if tails, ") + joined(otherwise)};
                }
                if (!then.empty() && !otherwise.empty() && condition == json{{"heads_at_least", 1}}) {
                    return {"if heads, " + joined(then), "if tails, " + joined(otherwise)};
                }
                if (otherwise.empty() && condition == json{{"opponent_active_is", {{"rule_box", true}}}} && then.size() == 1 && then[0].value("op", "") == "discard_target_energy" &&
                    then[0].value("on", "") == "active" && then[0].value("count", 1) == 1 && !then[0].contains("for_each") && !then[0].contains("filter")) {
                    return {"discard an Energy from your opponent's Active Pokémon ex"};
                }
                if (otherwise.empty() && condition.size() == 1 && condition.contains("opponent_active_is") && then.size() == 1 && then[0].value("op", "") == "special_condition" &&
                    then[0].value("player", "opponent") == "opponent" && !then[0].contains("count")) {
                    return {"if " + when(condition) + ", it is now " + condition_word(then[0].value("condition", ""))};
                }
                if (otherwise.empty()) {
                    return {"if " + when(condition) + ", " + joined(then)};
                }
                if (otherwise.size() == 1) {
                    std::vector<std::string> out = clauses(otherwise);
                    out.push_back("if " + when(condition) + ", " + joined(then) + " instead");
                    return out;
                }
                return {unwritten("an if whose else has more than one step")};
            }

            Context context_;
            mutable int flips_ = 1;
            mutable json revealed_;
            mutable int revealed_hand_ = 0;
        };

        std::string sentences_text(const std::vector<std::string>& sentences) {
            std::string out;
            for (const std::string& sentence : sentences) {
                if (sentence.empty()) {
                    continue;
                }
                out += (out.empty() ? "" : " ") + capitalize(sentence) + (sentence.ends_with(".)") ? "" : ".");
            }
            return out;
        }

        std::vector<std::string> attack_list(const json& list, const Writer& writer) {
            json kept = json::array();
            std::vector<std::string> out;
            std::size_t damage_at = list.size();
            std::size_t last_change = list.size();
            for (std::size_t i = 0; i < list.size(); ++i) {
                if (list[i].value("op", "") == "damage" && damage_at == list.size()) {
                    damage_at = i;
                }
                if (changes_damage(list[i])) {
                    last_change = i;
                }
            }
            std::size_t skip_until = 0;
            std::string after;
            if (damage_at != list.size()) {
                const std::size_t expected = last_change == list.size() ? 0 : last_change + 1;
                if (damage_at == 1 && last_change == list.size() && list[0].value("op", "") == "discard_tools") {
                    out.emplace_back("before doing damage, discard all Pokémon Tools from your opponent's Active Pokémon");
                    skip_until = 2;
                } else if (damage_at == 1 && last_change == list.size() && list[0].value("op", "") == "discard_attached") {
                    out.push_back("before doing damage, " + writer.joined(json::array({list[0]})));
                    skip_until = 2;
                } else if (damage_at == expected && last_change >= 1 && list[0].value("op", "") == "attach_from_hand" && !changes_damage(list[0])) {
                    after = "before doing damage, you may " + writer.joined(json::array({list[0]}));
                    skip_until = 1;
                } else if (damage_at != expected) {
                    out.push_back(unwritten("the damage at this point"));
                }
            }
            for (std::size_t i = skip_until; i < list.size(); ++i) {
                if (i != damage_at) {
                    kept.push_back(list[i]);
                }
            }
            for (std::string& sentence : writer.sentences(kept)) {
                out.push_back(std::move(sentence));
            }
            if (!after.empty()) {
                out.push_back(after);
            }
            return out;
        }

        json implied_requirements(const json& blocks) {
            json out = json::array();
            const auto add = [&](const json& condition) {
                if (std::find(out.begin(), out.end(), condition) == out.end()) {
                    out.push_back(condition);
                }
            };
            for (const json& block : blocks) {
                const std::string op = block.value("op", "");
                const json filter = block.value("filter", json::object());
                const json target = block.value("target", json::object());
                const bool bench = block.value("on", "any") == "bench";
                if (op == "may") {
                    for (const json& condition : implied_requirements(block.at("effects"))) {
                        add(condition);
                    }
                } else if (op == "from_discard") {
                    add({{"discard_has", filter}});
                } else if (op == "attach_to" && (block.value("from", "discard") == "discard" || block.value("from", "discard") == "hand")) {
                    add(block.value("from", "discard") == "hand" ? json{{"hand_has", filter}} : json{{"discard_has", filter}});
                    if (bench) {
                        add(target.empty() ? json{{"has_benched", true}} : json{{"bench_has", target}});
                    } else if (!target.empty()) {
                        add({{"in_play_has", target}});
                    }
                } else if (op == "switch_active") {
                    if (block.value("player", "you") == "opponent") {
                        add({{"opponent_has_benched", true}});
                    } else {
                        add(filter.empty() ? json{{"has_benched", true}} : json{{"bench_has", filter}});
                    }
                } else if (op == "move_energy" && block.value("player", "you") == "you") {
                    add({{"your_energy_has", filter}});
                    add({{"has_benched", true}});
                } else if (op == "search_deck" && block.value("to", "hand") == "bench") {
                    add({{"bench_not_full", true}});
                } else if (op == "attach_from_hand") {
                    add({{"hand_has", filter}});
                } else if (op == "discard_stadium") {
                    add({{"stadium_in_play", true}});
                } else if (op == "hand_to_deck" && block.value("player", "you") == "you") {
                    add({{"hand_besides", block.value("count", 1)}});
                    if (block.value("swap", false)) {
                        add({{"count_at_least", {{"of", "deck"}, {"at_least", 1}}}});
                    }
                } else if (op == "draw" && block.contains("until") && block.value("player", "you") == "you") {
                    add({{"count_at_least", {{"of", "deck"}, {"at_least", 1}}}});
                } else if (op == "move_counters" && block.value("player", "") == "you" && !block.value("all", false)) {
                    if (block.contains("source")) {
                        add({{"has_damaged", block.at("source")}});
                    }
                    add({{"count_at_least", {{"of", "in_play"}, {"at_least", 2}}}});
                } else if (op == "attach_spread") {
                    const std::string from = block.value("from", "discard");
                    if (from == "discard") {
                        add({{"discard_has", filter}});
                    } else if (from == "hand") {
                        add({{"hand_has", filter}});
                    }
                    if (bench) {
                        add(target.empty() ? json{{"has_benched", true}} : json{{"bench_has", target}});
                    } else if (!target.empty()) {
                        add({{"in_play_has", target}});
                    }
                } else if (op == "heal_to" && block.value("on", "any") == "any") {
                    add({{"has_damaged", target.empty() ? json(true) : target}});
                } else if (op == "heal_to" && block.value("on", "any") == "active") {
                    add({{"active_damaged", true}});
                    if (!target.empty()) {
                        add({{"active_is", target}});
                    }
                }
            }
            return out;
        }

        bool take(json& list, const json& item) {
            const auto found = std::find(list.begin(), list.end(), item);
            if (found == list.end()) {
                return false;
            }
            list.erase(found);
            return true;
        }

        enum class Holder : std::uint8_t {
            Ability,
            Attached,
            Stadium,
        };

        std::string holder_noun(Holder holder) {
            if (holder == Holder::Attached) {
                return "the Pokémon this card is attached to";
            }
            return holder == Holder::Stadium ? "each Pokémon in play" : "this Pokémon";
        }

        std::string colorless(int count) {
            std::string out;
            for (int i = 0; i < count; ++i) {
                out += "{C}";
            }
            return out;
        }

        std::string symbols(const json& units) {
            std::string out;
            for (const json& unit : units) {
                out += symbol(unit);
            }
            return out;
        }

        std::string energy_symbols(const std::vector<EnergyType>& types) {
            json units = json::array();
            for (const EnergyType type : types) {
                units.push_back(std::string(to_string(type)));
            }
            return symbols(units);
        }

        bool only_keys(const json& object, std::initializer_list<std::string_view> keys) {
            for (const auto& [key, value] : object.items()) {
                if (std::find(keys.begin(), keys.end(), key) == keys.end()) {
                    return false;
                }
            }
            return true;
        }

        std::string passive_subject(const json& modifier, Holder holder) {
            const std::string applies = modifier.value("applies_to", "holder");
            if (applies == "holder") {
                json filter = modifier.value("filter", json::object());
                if (filter.value("rule_box", true) == false) {
                    filter.erase("rule_box");
                }
                if (holder == Holder::Attached && !filter.empty()) {
                    return "the " + pokemon_noun(filter, false) + " this card is attached to";
                }
                return holder_noun(holder);
            }
            if (applies == "all" && modifier.value("target_active", false) && modifier.value("filter", json::object()).empty() && !modifier.contains("except") &&
                !modifier.value("if_energy_attached", false)) {
                return "both Active Pokémon";
            }
            std::string kind = pokemon_noun(modifier.value("filter", json::object()), false);
            if (modifier.value("target_active", false)) {
                kind = "Active " + kind;
            }
            if (modifier.value("target_benched", false)) {
                kind = "Benched " + kind;
            }
            std::string subject = "each " + kind + " in play (both yours and your opponent's)";
            if (applies == "yours") {
                subject = "each of your " + kind + " in play";
            } else if (applies == "opponents") {
                subject = "each of your opponent's " + kind + " in play";
            }
            if (modifier.value("if_energy_attached", false)) {
                subject += " that has any Energy attached";
            }
            if (modifier.contains("except")) {
                subject += " (except a Pokémon with the " + modifier.at("except").get<std::string>() + " Ability)";
            }
            return subject;
        }

        std::string more_or_less(int amount, const char* more, const char* less) {
            return text_of(amount < 0 ? -amount : amount) + (amount < 0 ? less : more);
        }

        std::string translator_modifier(const json& modifier, Holder holder) {
            const std::string what = modifier.value("modify", "");
            const std::string applies = modifier.value("applies_to", "holder");
            const int add = modifier.value("add", 0);
            const json filter = modifier.value("filter", json::object());
            if (holder == Holder::Ability && applies == "holder") {
                if (what == "damage_taken" && add < 0 && only_keys(modifier, {"modify", "add"})) {
                    return "this Pokémon takes " + text_of(-add) + " less damage from attacks (after applying Weakness and Resistance)";
                }
                if (what == "prevent_damage" && modifier.value("from", json()) == json{{"rule_box", true}} && only_keys(modifier, {"modify", "from"})) {
                    return "prevent all damage done to this Pokémon by attacks from your opponent's Pokémon ex";
                }
                if (what == "prevent_effects" && only_keys(modifier, {"modify"})) {
                    return "prevent all effects of attacks used by your opponent's Pokémon done to this Pokémon. (Damage is not an effect.)";
                }
            }
            if (holder == Holder::Ability && applies == "opponents" && what == "damage_dealt" && add < 0 && modifier.value("if_active", false) &&
                only_keys(modifier, {"modify", "add", "applies_to", "if_active"})) {
                return "as long as this Pokémon is in the Active Spot, attacks used by your opponent's Active Pokémon do " + text_of(-add) +
                       " less damage (before applying Weakness and Resistance)";
            }
            if (holder == Holder::Attached && applies == "holder") {
                if (what == "damage_taken" && add < 0 && only_keys(modifier, {"modify", "add"})) {
                    return "the Pokémon this card is attached to takes " + text_of(-add) + " less damage from attacks (after applying Weakness and Resistance)";
                }
                if (what == "max_hp" && add > 0 && only_keys(modifier, {"modify", "add"})) {
                    return "the Pokémon this card is attached to gets +" + text_of(add) + " HP";
                }
                if (what == "retreat_cost" && add < 0 && only_keys(modifier, {"modify", "add"})) {
                    return "the Retreat Cost of the Pokémon this card is attached to is " + colorless(-add) + " less";
                }
                if (what == "retreat_cost" && modifier.value("set", -1) == 0 && only_keys(modifier, {"modify", "set"})) {
                    return "the Pokémon this card is attached to has no Retreat Cost";
                }
                if (what == "damage_dealt" && add > 0 && only_keys(modifier, {"modify", "add", "if_poisoned"})) {
                    return std::string("attacks used by the ") + (modifier.value("if_poisoned", false) ? "Poisoned " : "") + "Pokémon this card is attached to do " + text_of(add) +
                           " more damage to your opponent's Active Pokémon (before applying Weakness and Resistance)";
                }
            }
            if (holder != Holder::Attached && what == "retreat_cost" && modifier.value("set", -1) == 0 && (applies == "yours" || applies == "all") &&
                only_keys(modifier, {"modify", "set", "applies_to", "filter"})) {
                const std::string kind = pokemon_noun(filter, true);
                return applies == "yours" ? "your " + kind + " in play have no Retreat Cost" : kind + " in play (both yours and your opponent's) have no Retreat Cost";
            }
            if (holder == Holder::Stadium && what == "weakness_type" && applies == "opponents" && only_keys(modifier, {"modify", "type", "applies_to", "filter"})) {
                return "the Weakness of each of your opponent's " + pokemon_noun(filter, false) + " in play is now " + symbol(modifier.value("type", json()));
            }
            return "";
        }

        std::string cost_conditions(const json& conditions) {
            if (!conditions.is_array() || conditions.empty()) {
                return "";
            }
            std::vector<std::string> names;
            for (const json& condition : conditions) {
                if (!condition.contains("in_play_has") || condition.at("in_play_has").size() != 1 || !condition.at("in_play_has").contains("name")) {
                    names.clear();
                    break;
                }
                names.push_back(condition.at("in_play_has").at("name").get<std::string>());
            }
            if (!names.empty()) {
                return "if you have " + listed(names) + " in play, ";
            }
            std::vector<std::string> parts;
            for (const json& condition : conditions) {
                parts.push_back(condition_text(condition));
            }
            return "if " + listed(parts) + ", ";
        }

        std::string attack_cost_text(const json& modifier, Holder holder, bool this_attack) {
            const std::string prefix = cost_conditions(modifier.value("if", json::array()));
            const std::string attack = modifier.value("attack", "");
            const std::string subject = passive_subject(modifier, holder);
            const std::string ignore = modifier.value("ignore", "none");
            if (modifier.contains("cost")) {
                const std::string cost = symbols(modifier.at("cost"));
                if (this_attack) {
                    return prefix + "this attack can be used for " + cost;
                }
                return attack.empty() ? unwritten("a new cost for every attack") : prefix + subject + " can use the " + attack + " attack for " + cost;
            }
            if (ignore != "none") {
                const std::string energy = ignore == "all" ? "all Energy" : "all Colorless Energy";
                if (this_attack) {
                    return prefix + "ignore " + energy + " in this attack's cost";
                }
                if (!attack.empty()) {
                    return prefix + "ignore " + energy + " in the cost of " + attack + " used by " + subject;
                }
                return prefix + "ignore " + energy + " in the costs of attacks used by " + subject;
            }
            if (modifier.value("less_any", 0) > 0) {
                const int n = modifier.value("less_any", 0);
                return prefix + "when " + subject + " uses an attack, that attack costs " + text_of(n) + " Energy less. (The Energy can be of any type.)";
            }
            const std::string used = attack.empty() ? "attacks used by " + subject + " cost " : attack + " used by " + subject + " costs ";
            if (modifier.contains("per") && modifier.contains("for_each")) {
                const int per = modifier.value("per", 0);
                return prefix + used + colorless(per < 0 ? -per : per) + (per < 0 ? " less" : " more") + " for each " + count_text(modifier.at("for_each"));
            }
            const int add = modifier.value("add", 0);
            if (add == 0) {
                return unwritten("an attack_cost that changes nothing");
            }
            return prefix + used + colorless(add < 0 ? -add : add) + (add < 0 ? " less" : " more");
        }

        std::string modifier_text(const json& modifier, Holder holder) {
            if (std::string read = translator_modifier(modifier, holder); !read.empty()) {
                return read;
            }
            if (modifier.value("modify", "") == "attack_cost") {
                return attack_cost_text(modifier, holder, false);
            }
            if (modifier.value("modify", "") == "survive_knock_out") {
                if (!only_keys(modifier, {"modify", "if_full_hp", "flip", "from_opponent", "discard"})) {
                    return unwritten("this survive_knock_out");
                }
                const std::string lead = "if " + holder_noun(holder) + (modifier.value("if_full_hp", false) ? " has full HP and would" : " would") +
                                         " be Knocked Out by damage from an attack" + (modifier.value("from_opponent", false) ? " from your opponent's Pokémon" : "") + ", ";
                std::string out = modifier.value("flip", false) ? lead + "flip a coin. If heads, this Pokémon is not Knocked Out, and its remaining HP becomes 10"
                                                                : lead + "it is not Knocked Out, and its remaining HP becomes 10";
                return modifier.value("discard", false) ? out + ". Then, discard this card" : out;
            }
            if (modifier.value("modify", "") == "extra_type" && modifier.contains("if") && modifier.at("if").size() == 1 &&
                modifier.at("if")[0].contains("self_has_tool") && only_keys(modifier, {"modify", "types", "if"})) {
                const json types = modifier.value("types", json::array());
                std::string listed;
                for (std::size_t i = 0; i < types.size(); ++i) {
                    listed += (i == 0 ? "" : (i + 1 == types.size() ? " and " : ", ")) + symbol(types[i]);
                }
                return "as long as " + condition_text(modifier.at("if")[0]) + ", it is " + listed + " type";
            }
            if (modifier.value("modify", "") == "no_return_to_hand" && modifier.value("applies_to", "") == "opponents" && only_keys(modifier, {"modify", "applies_to"})) {
                return "your opponent's Pokémon in play and all attached cards can't be put into your opponent's hand";
            }
            if (modifier.value("modify", "") == "prevent_damage" && modifier.value("applies_to", "") == "all" && modifier.value("filter", json::object()) == json{{"rule_box", false}} &&
                modifier.value("from", json::object()) == json{{"rule_box", true}} && only_keys(modifier, {"modify", "applies_to", "filter", "from"})) {
                return "prevent all damage done to Pokémon that don't have a Rule Box (both yours and your opponent's) by attacks from the opponent's Pokémon ex and "
                       "Pokémon V. (Pokémon ex, Pokémon V, etc. have Rule Boxes.)";
            }
            if (modifier.contains("if")) {
                const json conditions = modifier.at("if");
                if (modifier.value("modify", "") == "damage_taken" && modifier.value("add", 0) < 0 && modifier.value("applies_to", "") == "yours" &&
                    modifier.value("from_opponent", false) && conditions.size() == 1 && conditions[0].contains("self_has_energy") &&
                    only_keys(modifier, {"modify", "add", "applies_to", "from_opponent", "if"})) {
                    return "all of your Pokémon that have any " + energy_noun(conditions[0].at("self_has_energy"), false, false) + " attached take " +
                           text_of(-modifier.at("add").get<int>()) + " less damage from attacks from your opponent's Pokémon (after applying Weakness and Resistance)";
                }
                if (modifier.value("modify", "") == "cant_attack" && conditions.size() == 1 && conditions[0].contains("count_in") &&
                    conditions[0].at("count_in").value("at_most", 0) > 0 && !conditions[0].at("count_in").contains("at_least") && only_keys(modifier, {"modify", "if"})) {
                    json more = conditions[0].at("count_in");
                    more["at_least"] = more.at("at_most").get<int>() + 1;
                    more.erase("at_most");
                    return "this Pokémon can't use attacks unless " + condition_text(json{{"count_in", more}});
                }
                if (modifier.value("modify", "") == "retreat_cost" && modifier.value("set", -1) == 0 && modifier.value("applies_to", "") == "yours" && conditions.size() == 1 &&
                    conditions[0].contains("self_has_energy") && only_keys(modifier, {"modify", "set", "applies_to", "if"})) {
                    return "all of your Pokémon that have " + energy_noun(conditions[0].at("self_has_energy"), false, false) + " attached have no Retreat Cost";
                }
                if (modifier.value("modify", "") == "prevent_damage" && modifier.value("flip", false) && holder == Holder::Ability && conditions.size() == 1 &&
                    conditions[0].contains("self_has_energy") && only_keys(modifier, {"modify", "flip", "if"})) {
                    return "if this Pokémon has any " + energy_noun(conditions[0].at("self_has_energy"), false, false) +
                           " attached and is damaged by an attack, flip a coin. If heads, prevent that damage";
                }
                json rest = modifier;
                rest.erase("if");
                std::string prefix = cost_conditions(conditions);
                std::string body = modifier_text(rest, holder);
                const std::string mine = holder_noun(holder);
                const bool about_it = prefix.find("this Pokémon") != std::string::npos;
                if (about_it && holder == Holder::Attached) {
                    prefix.replace(prefix.find("this Pokémon"), std::string("this Pokémon").size(), "that Pokémon");
                }
                if (about_it && body.starts_with(mine)) {
                    body = "it" + body.substr(mine.size());
                }
                return prefix + body;
            }
            const std::string what = modifier.value("modify", "");
            const int add = modifier.value("add", 0);
            const bool has_set = modifier.contains("set");
            const int set = modifier.value("set", 0);
            const std::string holder_name = holder_noun(holder);
            std::string prefix;
            if (modifier.value("if_active", false)) {
                prefix += "as long as " + holder_name + " is in the Active Spot, ";
            }
            const bool own_holder = holder == Holder::Attached && modifier.value("applies_to", "holder") == "holder" && what == "prevent_damage" &&
                                    !modifier.value("filter", json::object()).empty() && !modifier.value("if_active", false);
            if (modifier.value("if_benched", false)) {
                prefix += "as long as " + (own_holder ? passive_subject(modifier, holder) : holder_name) + " is on your Bench, ";
            }
            if (modifier.value("if_holder_tool", false)) {
                prefix += "as long as " + holder_name + " has a Pokémon Tool attached, ";
            }
            if (modifier.value("if_poisoned", false)) {
                prefix += "as long as " + holder_name + " is Poisoned, ";
            }
            if (modifier.contains("if_stadium")) {
                prefix += "as long as " + modifier.at("if_stadium").get<std::string>() + " is in play, ";
            }
            if (holder == Holder::Attached && modifier.value("applies_to", "holder") == "holder" && modifier.value("filter", json::object()).value("rule_box", true) == false) {
                prefix += "if " + holder_name + " doesn't have a Rule Box, ";
            }
            const std::string subject = own_holder && modifier.value("if_benched", false) ? std::string("it") : passive_subject(modifier, holder);
            if (what == "max_hp") {
                return prefix + subject + (has_set ? " has " + text_of(set) + " HP" : " gets " + std::string(add < 0 ? "-" : "+") + text_of(add < 0 ? -add : add) + " HP");
            }
            if (what == "retreat_cost" && !has_set && modifier.value("applies_to", "holder") == "yours" && modifier.value("target_active", false) &&
                modifier.value("filter", json::object()).empty() && !modifier.contains("except")) {
                return prefix + "your Active Pokémon's Retreat Cost is " + colorless(add < 0 ? -add : add) + (add < 0 ? " less" : " more");
            }
            if (what == "retreat_cost" && !has_set && modifier.value("applies_to", "holder") == "opponents" && modifier.value("target_active", false) && !modifier.contains("except")) {
                const json filter = modifier.value("filter", json::object());
                return prefix + "your opponent's Active " + pokemon_noun(filter, false) + "'s Retreat Cost is " + colorless(add < 0 ? -add : add) + (add < 0 ? " less" : " more");
            }
            if (what == "retreat_cost") {
                if (has_set) {
                    return prefix + (set == 0 ? subject + " has no Retreat Cost" : "the Retreat Cost of " + subject + " is " + colorless(set));
                }
                return prefix + "the Retreat Cost of " + subject + " is " + colorless(add < 0 ? -add : add) + (add < 0 ? " less" : " more");
            }
            if (what == "weakness_type") {
                return prefix + "the Weakness of " + subject + " is now " + symbol(modifier.value("type", json()));
            }
            if (what == "damage_dealt" && modifier.value("applies_to", "holder") == "all" && add > 0 && only_keys(modifier, {"modify", "add", "applies_to", "filter"})) {
                return prefix + "attacks used by " + pokemon_noun(modifier.value("filter", json::object()), true) + " (both yours and your opponent's) do " + text_of(add) +
                       " more damage to the opponent's Active Pokémon (before applying Weakness and Resistance)";
            }
            if (what == "damage_taken" && modifier.value("applies_to", "holder") == "yours" && add < 0 && only_keys(modifier, {"modify", "add", "applies_to"})) {
                return prefix + "all of your Pokémon take " + text_of(-add) + " less damage from attacks from your opponent's Pokémon (after applying Weakness and Resistance)";
            }
            const std::string defending =
                modifier.contains("against") ? "your opponent's Active " + pokemon_noun(modifier.at("against"), false) : std::string("your opponent's Active Pokémon");
            if (what == "damage_dealt" && modifier.value("applies_to", "holder") == "yours" && add > 0 && only_keys(modifier, {"modify", "add", "applies_to", "filter", "against"})) {
                const json filter = modifier.value("filter", json::object());
                std::string who;
                if (filter.size() == 1 && filter.contains("any_of")) {
                    for (const json& option : filter.at("any_of")) {
                        who += (who.empty() ? "" : " and ") + pokemon_noun(option, false);
                    }
                } else {
                    who = pokemon_noun(filter, false);
                }
                return prefix + "attacks used by your " + who + " do " + text_of(add) + " more damage to " + defending + " (before applying Weakness and Resistance)";
            }
            if (what == "damage_dealt") {
                return prefix + "attacks used by " + subject + " do " + more_or_less(add, " more", " less") + " damage to " + defending +
                       (modifier.value("only_vs_ex", false) ? " ex" : "") + " (before applying Weakness and Resistance)";
            }
            if (what == "bench_size") {
                if (modifier.value("if_tera_in_play", false)) {
                    return prefix + "each player who has any Tera Pokémon in play can have " + text_of(set) + " Pokémon on their Bench";
                }
                return prefix + "the owner of " + subject + " can have " + text_of(set) + " Pokémon on their Bench";
            }
            const json from = modifier.value("from", json::object());
            std::string attackers = "Pokémon";
            if (from.size() == 1 && from.contains("any_of")) {
                const json& options = from.at("any_of");
                attackers.clear();
                for (std::size_t i = 0; i < options.size(); ++i) {
                    attackers += (i == 0 ? "" : (i + 1 == options.size() ? ", or " : ", ")) + symbol(options[i].value("type", json()));
                }
                attackers += " Pokémon";
            } else if (!from.empty()) {
                attackers = pokemon_noun(from, true);
            }
            if (what == "damage_taken" && modifier.value("discard", false)) {
                return prefix + "if " + subject + " is damaged by an attack from your opponent's " + attackers + ", it takes " + more_or_less(add, " more", " less") +
                       " damage (after applying Weakness and Resistance), and discard this card";
            }
            if (what == "damage_taken" && modifier.value("from_opponent", false) && modifier.value("applies_to", "holder") == "all") {
                return prefix + pokemon_noun(modifier.value("filter", json::object()), true) + " (both yours and your opponent's) take " + more_or_less(add, " more", " less") +
                       " damage from attacks from the opponent's Pokémon (after applying Weakness and Resistance)";
            }
            if (what == "damage_taken" && !from.empty()) {
                return prefix + subject + " takes " + more_or_less(add, " more", " less") + " damage from attacks from your opponent's " + attackers +
                       " (after applying Weakness and Resistance)";
            }
            if (what == "damage_taken") {
                return prefix + subject + " takes " + more_or_less(add, " more", " less") + " damage from attacks" +
                       (modifier.value("from_opponent", false) ? " from your opponent's Pokémon" : "") + " (after applying Weakness and Resistance)";
            }
            if (what == "prevent_damage" && modifier.value("flip", false)) {
                return prefix + "if any damage is done to " + subject + " by attacks, flip a coin. If heads, prevent that damage";
            }
            if (what == "prevent_effects" && modifier.value("only_abilities", false)) {
                return prefix + "prevent all effects of your opponent's Pokémon's Abilities done to " + subject;
            }
            if (what == "prevent_effects" && modifier.contains("trainers")) {
                const bool supporters = modifier.value("trainers", "") == "supporters";
                return prefix + "whenever your opponent plays " + (supporters ? "a Supporter card" : "an Item or Supporter card") +
                       " from their hand, prevent all effects of that card done to " + (modifier.value("applies_to", "holder") == "yours" ? std::string("all of your Pokémon") : subject);
            }
            if (what == "prevent_damage" && modifier.contains("at_least")) {
                return prefix + "prevent all damage done to " + subject + " by attacks from your opponent's Pokémon if that damage is " + text_of(modifier.value("at_least", 0)) +
                       " or more";
            }
            if (what == "prevent_effects" && modifier.value("abilities", false)) {
                return prefix + "prevent all effects of your opponent's Pokémon's attacks and Abilities done to " + subject + ". (Damage is not an effect.)";
            }
            if (what == "prevent_damage") {
                return prefix + "prevent all damage done to " + subject + " by attacks from your opponent's " + (from.empty() ? std::string("Pokémon") : pokemon_noun(from, true));
            }
            if (what == "prevent_effects" && !from.empty()) {
                return prefix + "prevent all effects of attacks done to " + subject + " by your opponent's " + pokemon_noun(from, true);
            }
            if (what == "prevent_effects") {
                return prefix + "prevent all effects of attacks used by your opponent's Pokémon done to " + subject;
            }
            if (what == "weakness_times") {
                return prefix + "apply Weakness for both Active Pokémon as ×" + text_of(set);
            }
            if (what == "ignore_defender_effects") {
                return prefix + "damage from attacks used by " + subject + " isn't affected by any effects on your opponent's Active Pokémon";
            }
            if (what == "attack_first_turn") {
                return prefix + "if you go first, " + subject + " can use attacks during your first turn";
            }
            if (what == "no_tools") {
                return prefix + "Pokémon Tools attached to each Pokémon (both yours and your opponent's) have no effect";
            }
            if (what == "keep_confusion") {
                return prefix + "Confused Pokémon (both yours and your opponent's) don't recover from that Special Condition when they evolve or devolve";
            }
            if (what == "no_counter_moves") {
                return prefix + "damage counters on each Pokémon (both yours and your opponent's) can't be moved to other Pokémon";
            }
            if (what == "extra_type" && holder == Holder::Ability && modifier.value("applies_to", "holder") == "holder") {
                const json types = modifier.value("types", json::array());
                std::string listed;
                for (std::size_t i = 0; i < types.size(); ++i) {
                    listed += (i == 0 ? "" : (i + 1 == types.size() ? " and " : ", ")) + symbol(types[i]);
                }
                return prefix + "as long as this Pokémon is in play, it is " + listed + " type";
            }
            if (what == "knock_out_flip_prize") {
                return prefix + "when your opponent's Active Pokémon is Knocked Out, flip a coin. If heads, take 1 more Prize card";
            }
            if (what == "to_hand_on_knock_out" && holder == Holder::Ability && modifier.value("applies_to", "holder") == "holder") {
                return prefix +
                       "if this Pokémon is Knocked Out by damage from an attack from your opponent's Pokémon, put it into your hand instead of the discard pile. "
                       "(Discard all attached cards.)";
            }
            if (what == "retreat_flip" && modifier.value("applies_to", "holder") == "opponents" && !modifier.contains("if_active")) {
                return prefix +
                       "when your opponent's Active Pokémon retreats, your opponent flips a coin. If tails, Energy for its Retreat Cost is not discarded, and "
                       "they don't switch Pokémon";
            }
            if (what == "evolve_any") {
                const json evolution = modifier.value("evolution", json::object());
                json kind = evolution;
                kind.erase("evolves_from");
                return prefix + subject + " can evolve into any " + pokemon_noun(kind, false) + " that evolves from " + evolution.value("evolves_from", "") +
                       " if you play it from your hand onto " + subject + ". (" + subject + " can't evolve during your first turn or the turn you play it.)";
            }
            if (what == "prevent_bench_counters") {
                return prefix + "prevent all damage counters from being placed on Benched Pokémon (both yours and your opponent's) by effects of attacks and Abilities from the opponent's Pokémon";
            }
            if (what == "no_abilities") {
                return prefix + subject + " has no Abilities";
            }
            if (what == "cant_attack") {
                return prefix + subject + " can't attack";
            }
            if (what == "no_play") {
                return prefix + "your opponent can't play any " + noun(modifier.at("cards"), true) + " from their hand";
            }
            if (what == "no_ace_spec") {
                return prefix + "your opponent can't play any ACE SPEC cards from their hand";
            }
            if (what == "prizes_given") {
                const int prizes = add < 0 ? -add : add;
                return prefix + "if " + subject + " is Knocked Out by damage from an attack, your opponent takes " + text_of(prizes) + (add < 0 ? " fewer" : " more") +
                       (prizes == 1 ? " Prize card" : " Prize cards");
            }
            if (what == "attacks_per_turn") {
                return prefix + subject + " can use " + text_of(set) + " attacks during each of your turns";
            }
            if (what == "special_condition_immune" && modifier.contains("condition")) {
                return prefix + subject + " can't be " + condition_word(modifier.at("condition").get<std::string>());
            }
            if (what == "special_condition_immune") {
                return prefix + subject + " recovers from all Special Conditions and can't be affected by any Special Conditions";
            }
            if (what == "evolve_early") {
                return prefix + subject + " can evolve during your first turn or the turn you play it";
            }
            if (what == "evolve_same_turn") {
                const json evolution = modifier.value("evolution", json::object());
                return prefix + subject + " can evolve into " + (evolution.empty() ? std::string("an Evolution Pokémon") : article(pokemon_noun(evolution, false))) +
                       " during the turn it's played, except during the first turns of the game";
            }
            if (what == "energy_provides") {
                const json energy = modifier.value("energy", json::object());
                const json unit = modifier.value("type", json());
                std::string provided;
                for (int i = 0; i < set; ++i) {
                    provided += symbol(unit);
                }
                return prefix + "each " + energy_noun(energy, false, true) + " attached to " + subject + " provides " + provided + " Energy";
            }
            return unwritten("the passive " + what);
        }

        std::string final_slice_passive(const json& m) {
            const std::string what = m.value("modify", "");
            const std::string applies = m.value("applies_to", "holder");
            const int add = m.value("add", 0);
            const json filter = m.value("filter", json::object());
            const json conditions = m.value("if", json::array());
            if (what == "damage_taken" && applies == "yours" && add < 0 && m.value("from_opponent", false) && m.value("if_active", false) && filter.empty() &&
                conditions.empty()) {
                return "as long as this Pokémon is in the Active Spot, all of your Pokémon take " + text_of(-add) +
                       " less damage from attacks from your opponent's Pokémon (after applying Weakness and Resistance)";
            }
            if (what == "attack_cost" && applies == "opponents" && add > 0 && m.value("if_active", false) && conditions.empty() &&
                only_keys(m, {"modify", "applies_to", "add", "if_active", "filter"})) {
                return "as long as this Pokémon is in the Active Spot, attacks used by your opponent's " + pokemon_noun(filter, true) + " cost " + colorless(add) + " more";
            }
            if (what == "heal_double" && applies == "all" && filter.empty() && conditions.empty()) {
                return "whenever a Pokémon (yours or your opponent's) is healed, double the amount of damage healed";
            }
            if (what == "prizes_given" && applies == "all" && add == -1 && conditions.empty() && !m.contains("from")) {
                return "whenever " + article(pokemon_noun(filter, false)) +
                       " (yours or your opponent's) is Knocked Out by damage from an attack from the opponent's Pokémon, that player takes 1 fewer Prize card";
            }
            if (what == "damage_taken" && applies == "holder" && add < 0 && m.value("from", json::object()) == json{{"mega", true}} &&
                filter == json{{"mega", false}} && conditions.empty()) {
                return "if the Pokémon this card is attached to isn't a Mega Evolution Pokémon ex, it takes " + text_of(-add) +
                       " less damage from attacks from your opponent's Mega Evolution Pokémon ex (after applying Weakness and Resistance)";
            }
            if (what == "bench_attacks" && applies == "holder" && filter.empty()) {
                return "this Pokémon can use the attacks of any of your Benched Pokémon. (You still need the necessary Energy to use each attack.)";
            }
            if (what == "earlier_attacks" && applies == "yours" && filter.empty()) {
                return "each of your evolved Pokémon can use any attack from its previous Evolutions. (You still need the necessary Energy to use each attack.)";
            }
            if (what == "extra_tool" && applies == "yours") {
                return "each of your " + pokemon_noun(filter, false) +
                       " may have up to 2 Pokémon Tool cards attached. If this Ability goes away, discard Pokémon Tools from those Pokémon until only 1 remains on each";
            }
            if (what == "no_knock_out_abilities" && applies == "all") {
                return "Pokémon in play (both yours and your opponent's) lose all Abilities that require those Pokémon to be Knocked Out";
            }
            if (what == "poison_counters" || what == "burn_counters") {
                const std::string condition = what == "poison_counters" ? "Poisoned" : "Burned";
                if (applies == "all") {
                    return "during Pokémon Checkup, put " + text_of(add) + " more damage counters on each " + condition + " " + pokemon_noun(filter, false) +
                           " (both yours and your opponent's)";
                }
                if (m.value("if_active", false)) {
                    return "as long as this Pokémon is in the Active Spot, put " + text_of(add) + " more damage counters on your opponent's " + condition +
                           " Pokémon during Pokémon Checkup";
                }
                return "during Pokémon Checkup, put " + text_of(add) + " more damage counters on your opponent's " + condition + " Pokémon";
            }
            if (what == "no_heal" && applies == "opponents" && m.value("target_active", false)) {
                return "your opponent's Active Pokémon can't be healed";
            }
            if (what == "max_hp" && m.contains("for_each")) {
                const json each = m.at("for_each");
                const std::string counted = each.value("of", "") == "self_energy" ? energy_noun(each.value("filter", json::object()), false, false) + " attached to it" : count_text(each);
                return "this Pokémon gets +" + text_of(m.value("per", 0)) + " HP for each " + counted;
            }
            if (what == "max_hp" && applies == "yours" && filter.empty() && add > 0 && conditions.empty()) {
                return "all of your Pokémon in play get +" + text_of(add) + " HP";
            }
            if (what == "damage_dealt" && m.contains("for_each")) {
                return "attacks used by this Pokémon do " + text_of(m.value("per", 0)) + " more damage to your opponent's Active Pokémon for each " + count_text(m.at("for_each")) +
                       " (before applying Weakness and Resistance)";
            }
            if (what == "damage_dealt" && applies == "opponents" && add < 0 && conditions == json::array({{{"self_has_tool", true}}})) {
                return "attacks used by your opponent's Active Pokémon that has a Pokémon Tool attached do " + text_of(-add) + " less damage (before applying Weakness and Resistance)";
            }
            if (what == "prizes_given") {
                const json from = m.value("from", json::object());
                if (m.value("set", -1) == 0 && from == json{{"rule_box", true}}) {
                    return "if this Pokémon is Knocked Out by damage from an attack from your opponent's Pokémon ex, your opponent can't take any Prize cards for it";
                }
                if (applies == "yours" && from == json{{"rule_box", true}} && add == -1) {
                    return "if 1 of your " + pokemon_noun(filter, false) + " is Knocked Out by damage from an attack from your opponent's Pokémon ex, that player takes 1 fewer Prize card";
                }
                if (applies == "opponents" && add > 0 && m.value("if_active", false)) {
                    return "if your opponent's " + pokemon_noun(filter, false) + " is Knocked Out by damage from an attack used by this Pokémon, take " + text_of(add) +
                           (add == 1 ? " more Prize card" : " more Prize cards");
                }
                if (applies == "holder" && add == -1 && conditions.size() == 1 && conditions[0].contains("in_play_has") && conditions[0].at("in_play_has").contains("name")) {
                    return "if this Pokémon is Knocked Out by damage from an attack from your opponent's Pokémon, and if you have any " +
                           conditions[0].at("in_play_has").at("name").get<std::string>() + " in play, your opponent takes 1 fewer Prize card";
                }
            }
            if (what == "damage_taken" && applies == "yours" && add < 0 && m.value("from_opponent", false) && !filter.empty()) {
                std::string prefix;
                if (m.value("if_benched", false)) {
                    prefix = "as long as this Pokémon is on your Bench, ";
                }
                if (conditions.size() == 1 && conditions[0].contains("count_at_least") && conditions[0].at("count_at_least").value("of", "") == "in_play" &&
                    conditions[0].at("count_at_least").value("at_least", 0) == 2) {
                    prefix = "as long as you have at least 1 other " + conditions[0].at("count_at_least").value("filter", json::object()).value("name", "") + " in play, ";
                }
                return prefix + "all of your " + pokemon_noun(filter, true) + " take " + text_of(-add) +
                       " less damage from attacks from your opponent's Pokémon (after applying Weakness and Resistance)";
            }
            return "";
        }

        std::vector<std::string> passive_sentences(const json& passive, Holder holder) {
            std::vector<std::string> out;
            if (!passive.is_array()) {
                return out;
            }
            for (std::size_t i = 0; i < passive.size(); ++i) {
                if (holder == Holder::Ability && i + 1 < passive.size() && passive[i] == json{{"modify", "prevent_damage"}, {"if_benched", true}} &&
                    passive[i + 1] == json{{"modify", "prevent_effects"}, {"if_benched", true}}) {
                    out.emplace_back("as long as this Pokémon is on your Bench, prevent all damage from and effects of attacks from your opponent's Pokémon done to this Pokémon");
                    ++i;
                    continue;
                }
                const json& m = passive[i];
                if (holder == Holder::Ability && i + 1 < passive.size() && m.value("modify", "") == "prevent_damage" && only_keys(m, {"modify", "from"}) && m.contains("from") &&
                    passive[i + 1] == json{{"modify", "prevent_effects"}, {"from", m.at("from")}}) {
                    out.push_back("prevent all damage from and effects of attacks done to this Pokémon by your opponent's " + pokemon_noun(m.at("from"), true));
                    ++i;
                    continue;
                }
                if (holder == Holder::Attached && i + 1 < passive.size() && m.value("modify", "") == "attack_cost" && only_keys(m, {"modify", "add", "filter"}) && m.value("add", 0) < 0 &&
                    passive[i + 1].value("modify", "") == "damage_dealt" && only_keys(passive[i + 1], {"modify", "add", "filter"}) && passive[i + 1].value("add", 0) > 0 &&
                    passive[i + 1].value("filter", json::object()) == m.value("filter", json::object())) {
                    out.push_back("attacks used by " + passive_subject(m, holder) + " cost " + colorless(-m.value("add", 0)) + " less and do " + text_of(passive[i + 1].value("add", 0)) +
                                  " more damage to your opponent's Active Pokémon (before applying Weakness and Resistance)");
                    ++i;
                    continue;
                }
                json plain = m;
                plain.erase("no_stack");
                const std::string extra = final_slice_passive(plain);
                out.push_back(extra.empty() ? modifier_text(plain, holder) : extra);
            }
            return out;
        }

        json without_implied(const json& requirements, const json& effects) {
            json out = requirements.is_array() ? requirements : json::array();
            for (const json& implied : implied_requirements(effects)) {
                take(out, implied);
            }
            return out;
        }

        std::string discard_cost(const json& effects, json& requirements, const std::string& lead, const std::string& tail) {
            if (!effects.empty() && effects[0].value("op", "") == "move_attached_energy" && effects[0].value("to", "") == "discard" &&
                effects[0].value("from", "self") == "self" && effects[0].value("count", 1) == 1 && effects[0].contains("filter") &&
                take(requirements, json{{"self_has_energy", effects[0].at("filter")}})) {
                return lead + article(energy_noun(effects[0].at("filter"), false, false)) + " from this Pokémon" + tail;
            }
            if (!effects.empty() && effects[0].value("op", "") == "hand_to_deck" && effects[0].value("to", "") == "bottom" && !effects[0].contains("filter") &&
                tail == " in order to use this Ability") {
                take(requirements, json{{"hand_besides", effects[0].value("count", 1)}});
                const int n = effects[0].value("count", 1);
                return "put " + (n == 1 ? std::string("a card") : text_of(n) + " cards") + " from your hand on the bottom of your deck" + tail;
            }
            if (effects.empty() || effects[0].value("op", "") != "discard_from_hand") {
                return "";
            }
            const int n = effects[0].value("count", 1);
            const json filter = effects[0].value("filter", json::object());
            if (filter.empty() && take(requirements, json{{"hand_besides", n}})) {
                const bool ability = tail == " in order to use this Ability";
                return lead + (n == 1 ? std::string("a card") : text_of(n) + (ability ? " cards" : " other cards")) + " from your hand" + tail;
            }
            if (!filter.empty() && n == 1 && take(requirements, json{{"hand_has", filter}})) {
                return lead + article(noun(filter, false)) + " from your hand" + tail;
            }
            return "";
        }

        json after_first(const json& effects) {
            json out = json::array();
            for (std::size_t i = 1; i < effects.size(); ++i) {
                out.push_back(effects[i]);
            }
            return out;
        }

        std::vector<std::string> attacking_pokemon(std::vector<std::string> steps) {
            const std::string active = "your opponent's Active Pokémon";
            for (std::string& step : steps) {
                for (std::size_t at = step.find(active); at != std::string::npos; at = step.find(active, at)) {
                    step.replace(at, active.size(), "the Attacking Pokémon");
                }
            }
            return steps;
        }

        std::string trigger_when(Trigger trigger) {
            switch (trigger) {
                case Trigger::PlayedToBench:
                    return "when you play this Pokémon from your hand onto your Bench during your turn, ";
                case Trigger::Evolved:
                    return "when you play this Pokémon from your hand to evolve 1 of your Pokémon during your turn, ";
                case Trigger::DamagedByAttack:
                    return "if this Pokémon is in the Active Spot and is damaged by an attack from your opponent's Pokémon (even if this Pokémon is Knocked Out), ";
                case Trigger::PutOnBench:
                    return "whenever any player puts a Pokémon onto their Bench during their turn, ";
                case Trigger::AttachedFromHand:
                    return "when you attach this card from your hand to a Pokémon, ";
                case Trigger::KnockedOutByAttack:
                    return "if this Pokémon is Knocked Out by damage from an attack from your opponent's Pokémon, ";
                case Trigger::Checkup:
                    return "during Pokémon Checkup, ";
                case Trigger::Promoted:
                    return "once during your turn, when this Pokémon moves from your Bench to the Active Spot, ";
                case Trigger::OtherPromoted:
                    return "once during your turn, when 1 of your Pokémon moves from your Bench to the Active Spot, ";
                case Trigger::ToBench:
                    return "once during your turn, when this Pokémon moves from the Active Spot to your Bench, ";
                case Trigger::OpponentToBench:
                    return "whenever your opponent's Active Pokémon moves to the Bench during their turn, ";
                case Trigger::Attached:
                    return "whenever you attach an Energy card from your hand to 1 of your Pokémon, ";
                case Trigger::OpponentAttached:
                    return "whenever your opponent attaches an Energy card from their hand to 1 of their Pokémon, ";
                case Trigger::OpponentEvolved:
                    return "whenever your opponent plays a Pokémon from their hand to evolve 1 of their Pokémon, ";
                case Trigger::AnyDamagedByAttack:
                    return "if 1 of your Pokémon is damaged by an attack from your opponent's Pokémon (even if it is Knocked Out), ";
                case Trigger::AnyKnockedOutByAttack:
                    return "when 1 of your Pokémon is Knocked Out by damage from an attack from your opponent's Pokémon, ";
                case Trigger::DiscardedFromDeck:
                    return "during your opponent's turn, if this Pokémon is discarded from your deck by an effect of an attack or Ability from your opponent's Pokémon, or by an "
                           "effect of your opponent's Item or Supporter cards, ";
                case Trigger::EndOfTurn:
                    return "at the end of your turn (after your attack), ";
                case Trigger::None:
                    break;
            }
            return "";
        }

        std::vector<std::string> sixth_part_ability(const Ability& ability) {
            const json effects = ability.effects.is_array() ? ability.effects : json::array();
            json requirements = ability.requirements.is_array() ? ability.requirements : json::array();
            const Writer writer(Context{});
            if (ability.setup_active && effects.empty()) {
                return {"if this Pokémon is in your hand when you are setting up to play, you may put it face down in the Active Spot"};
            }
            if (ability.from_hand && effects == json::array({{{"op", "bench_self"}}}) && requirements.size() == 1) {
                return {"once during your turn, if this Pokémon is in your hand and " + requirement_text(requirements[0]) + ", you may put this Pokémon onto your Bench"};
            }
            const bool wrapped = effects.size() == 1 && effects[0].value("op", "") == "may";
            if (ability.also_on_knock_out && ability.trigger == Trigger::Evolved && wrapped && requirements.empty()) {
                std::vector<std::string> out{"once during your turn, when you play this Pokémon from your hand to evolve 1 of your Pokémon, you may use this Ability",
                                             "you may also use this Ability if this Pokémon is in the Active Spot and is Knocked Out by damage from an attack from your opponent's Pokémon"};
                for (std::string& step : writer.sentences(effects[0].at("effects"))) {
                    out.push_back(std::move(step));
                }
                return out;
            }
            if (ability.trigger == Trigger::AnyKnockedOutByAttack && wrapped && requirements.size() == 1 && requirements[0].contains("that_is")) {
                const std::vector<std::string> steps = writer.sentences(effects[0].at("effects"));
                if (steps.size() == 1) {
                    return {"when 1 of your " + pokemon_noun(requirements[0].at("that_is"), false) +
                            " is Knocked Out by damage from an attack from your opponent's Pokémon, you may " + steps.front() + " instead of the discard pile"};
                }
            }
            if (ability.trigger == Trigger::DiscardedFromDeck && !effects.empty() && requirements.empty()) {
                return {trigger_when(ability.trigger) + writer.joined(effects)};
            }
            return {};
        }

        std::string ability_text(const Ability& ability) {
            std::vector<std::string> sentences = passive_sentences(ability.passive, Holder::Ability);
            if (ability.passive.is_array() &&
                std::any_of(ability.passive.begin(), ability.passive.end(), [](const json& m) { return m.is_object() && m.value("no_stack", false); })) {
                sentences.push_back("the effect of " + ability.name + " doesn't stack");
            }
            bool effects_done = false;
            const json effects = ability.effects.is_array() ? ability.effects : json::array();
            if (const std::vector<std::string> special = sixth_part_ability(ability); !special.empty()) {
                return sentences_text(special);
            }
            if (effects.empty() && sentences.empty()) {
                return ability.no_effect.empty() ? unwritten("an Ability with no effects") : unwritten("an Ability that does nothing with our cards");
            }
            json requirements = without_implied(ability.requirements, effects);
            Context context;
            context.requirements = ability.requirements.is_array() ? ability.requirements : json::array();
            const Writer writer(context);
            if (!effects.empty() && ability.trigger == Trigger::KnockedOutByAttack) {
                std::vector<std::string> steps = attacking_pokemon(writer.sentences(effects));
                if (!steps.empty()) {
                    sentences.push_back(std::string(ability.active_only ? "if this Pokémon is in the Active Spot and is Knocked Out by damage from an attack from your opponent's Pokémon, "
                                                                        : trigger_when(ability.trigger)) +
                                        steps.front());
                    sentences.insert(sentences.end(), steps.begin() + 1, steps.end());
                }
            } else if (!effects.empty() && (ability.trigger == Trigger::DamagedByAttack || ability.trigger == Trigger::AnyDamagedByAttack)) {
                std::string when = trigger_when(ability.trigger);
                if (take(requirements, json{{"that_is_self", true}})) {
                    when = "if this Pokémon is damaged by an attack from your opponent's Pokémon (even if this Pokémon is Knocked Out), ";
                } else {
                    const auto that = std::find_if(requirements.begin(), requirements.end(), [](const json& requirement) { return requirement.contains("that_is"); });
                    if (that != requirements.end() && std::find(requirements.begin(), requirements.end(), json{{"that_active", true}}) != requirements.end()) {
                        const json kind = *that;
                        when = "if your " + pokemon_noun(kind.at("that_is"), false) +
                               " is in the Active Spot and is damaged by an attack from your opponent's Pokémon (even if your Pokémon is Knocked Out), ";
                        take(requirements, kind);
                        take(requirements, json{{"that_active", true}});
                    }
                }
                const json& first = effects[0];
                std::string reaction = writer.joined(effects);
                if (effects.size() == 1 && first.value("op", "") == "special_condition" && first.value("player", "opponent") == "opponent" && !first.contains("count")) {
                    reaction = "the Attacking Pokémon is now " + condition_word(first.value("condition", ""));
                } else if (effects.size() == 1 && first.value("op", "") == "counters_to" && first.value("on", "") == "active" && !first.contains("for_each")) {
                    const int n = first.value("count", 1);
                    reaction = "put " + text_of(n) + (n == 1 ? " damage counter on the Attacking Pokémon" : " damage counters on the Attacking Pokémon");
                } else if (effects.size() == 1 && first.value("op", "") == "discard_target_energy" && first.value("on", "") == "active" && first.value("count", 1) == 1 &&
                           !first.contains("for_each")) {
                    reaction = "discard an Energy from the Attacking Pokémon";
                } else if (effects.size() == 1 && first.value("op", "") == "counters_to" && first.value("on", "") == "active" && first.contains("for_each")) {
                    const int per = first.value("per", 1);
                    reaction = "put " + text_of(per) + (per == 1 ? " damage counter" : " damage counters") + " on the Attacking Pokémon for each " + count_text(first.at("for_each"));
                } else if (const std::vector<std::string> steps = writer.sentences(effects); steps.size() > 1) {
                    sentences.push_back(when + steps.front());
                    sentences.insert(sentences.end(), steps.begin() + 1, steps.end());
                    reaction.clear();
                }
                if (!reaction.empty()) {
                    sentences.push_back(when + reaction);
                }
            } else if (!effects.empty() && ability.trigger != Trigger::None && requirements.size() == 1 && effects.size() == 1 && effects[0].value("op", "") == "may" &&
                       (ability.trigger == Trigger::Evolved || ability.trigger == Trigger::PlayedToBench)) {
                std::vector<std::string> steps = writer.sentences(effects[0].at("effects"));
                const std::string when = ability.trigger == Trigger::Evolved ? "when you play this Pokémon from your hand to evolve 1 of your Pokémon, "
                                                                             : "when you play this Pokémon from your hand onto your Bench, ";
                sentences.push_back("once during your turn, " + when + "if " + condition_text(requirements[0]) + ", you may " + (steps.empty() ? std::string() : steps.front()));
                for (std::size_t i = 1; i < steps.size(); ++i) {
                    sentences.push_back(std::move(steps[i]));
                }
                requirements = json::array();
            } else if (!effects.empty() && ability.trigger == Trigger::Checkup && requirements == json::array({{{"self_affected_by", json::array({"asleep"})}}})) {
                sentences.push_back("if this Pokémon remains Asleep during Pokémon Checkup, " + writer.joined(effects));
                requirements = json::array();
            } else if (!effects.empty() && ability.trigger == Trigger::Checkup && ability.active_only) {
                sentences.push_back("during Pokémon Checkup, if this Pokémon is in the Active Spot, " + writer.joined(effects));
            } else if (!effects.empty() && ability.trigger != Trigger::None) {
                std::string when = trigger_when(ability.trigger);
                if (ability.trigger == Trigger::OtherPromoted) {
                    const auto that = std::find_if(requirements.begin(), requirements.end(), [](const json& requirement) { return requirement.contains("that_is"); });
                    if (that != requirements.end()) {
                        const json kind = *that;
                        when = "once during your turn, when your " + pokemon_noun(kind.at("that_is"), false) + " moves from your Bench to the Active Spot, ";
                        take(requirements, kind);
                    }
                }
                const bool wrapped = effects.size() == 1 && effects[0].value("op", "") == "may";
                const bool watching = ability.active_only && (ability.trigger == Trigger::OpponentToBench || ability.trigger == Trigger::Attached);
                if (watching && !wrapped) {
                    sentences.push_back("as long as this Pokémon is in the Active Spot, " + when + writer.joined(effects));
                    effects_done = true;
                }
                if (wrapped) {
                    std::vector<std::string> steps = writer.may_clauses(effects[0].at("effects"));
                    sentences.push_back(when + steps.front());
                    for (std::size_t i = 1; i < steps.size(); ++i) {
                        sentences.push_back(std::move(steps[i]));
                    }
                } else {
                    if (!effects_done) {
                        sentences.push_back(when + writer.joined(effects));
                    }
                }
            } else if (!effects.empty()) {
                const std::string cost = discard_cost(effects, requirements, "discard ", " in order to use this Ability");
                const json body = cost.empty() ? effects : after_first(effects);
                const bool energy_cost = !cost.empty() && effects[0].value("op", "") == "move_attached_energy";
                if (!cost.empty() && (!ability.once_per_turn || energy_cost)) {
                    sentences.push_back("you must " + cost);
                }
                std::string condition;
                const bool named = requirements.size() > 1 && std::all_of(requirements.begin(), requirements.end(), [](const json& requirement) {
                                       return requirement.contains("in_play_has") && requirement.at("in_play_has").size() == 1 && requirement.at("in_play_has").contains("name");
                                   });
                if (named && !ability.active_only) {
                    std::vector<std::string> names;
                    for (const json& requirement : requirements) {
                        names.push_back(requirement.at("in_play_has").at("name").get<std::string>());
                    }
                    condition = "if you have " + listed(names) + " in play, ";
                    requirements = json::array();
                } else if (requirements.size() == 1 && !ability.active_only) {
                    condition = "if " + (requirements[0] == json{{"hand_besides_at_most", 0}} ? std::string("you have no cards in your hand") : requirement_text(requirements[0])) + ", ";
                    requirements = json::array();
                }
                for (const json& requirement : requirements) {
                    sentences.push_back("you can use this Ability only if " + condition_text(requirement));
                }
                if (ability.once_per_turn && ability.bench_only) {
                    std::vector<std::string> steps = writer.sentences(body);
                    const std::string lead = "once during your turn, if this Pokémon is on your Bench, " + (condition.empty() ? std::string() : "and " + condition);
                    if (condition.empty() && body.size() == 1 && body[0].value("op", "") == "switch_to_active") {
                        sentences.push_back(lead + "you may switch it with your Active Pokémon");
                    } else {
                        sentences.push_back(lead + "you may use this Ability");
                        for (std::string& step : steps) {
                            sentences.push_back(step == "switch it with your Active Pokémon" ? std::string("switch this Pokémon with your Active Pokémon") : std::move(step));
                        }
                    }
                } else if (ability.once_per_turn) {
                    std::vector<std::string> steps = writer.sentences(body);
                    if (!steps.empty() && !body.empty() && body[0].value("op", "") == "special_condition" && body[0].value("player", "opponent") == "opponent" && !body[0].contains("count")) {
                        steps.front() = "make your opponent's Active Pokémon " + condition_word(body[0].value("condition", ""));
                    }
                    std::size_t next = 1;
                    std::string first = steps.empty() ? std::string() : steps.front();
                    if (!cost.empty() && !energy_cost) {
                        first = cost;
                        next = 0;
                    } else if (first.starts_with("your opponent reveals their hand") || first.starts_with("each player ")) {
                        first = "use this Ability";
                        next = 0;
                    }
                    sentences.push_back("once during your turn, " + std::string(ability.active_only ? "if this Pokémon is in the Active Spot, " : "") + condition + "you may " + first);
                    for (std::size_t i = next; i < steps.size(); ++i) {
                        sentences.push_back(std::move(steps[i]));
                    }
                } else {
                    const std::vector<std::string> steps = writer.sentences(body);
                    if (cost.empty() && !ability.active_only && !steps.empty()) {
                        sentences.push_back("as often as you like during your turn, " + condition + "you may " + steps.front());
                        for (std::size_t i = 1; i < steps.size(); ++i) {
                            sentences.push_back(steps[i]);
                        }
                    } else {
                        sentences.push_back("as often as you like during your turn, " + condition + "you may use this Ability");
                        if (ability.active_only) {
                            sentences.emplace_back("you can use this Ability only if this Pokémon is in the Active Spot");
                        }
                        for (const std::string& sentence : steps) {
                            sentences.push_back(sentence);
                        }
                    }
                }
                requirements = json::array();
            }
            for (const json& requirement : requirements) {
                sentences.push_back("you can use this Ability only if " + condition_text(requirement));
            }
            if (ability.one_per_name) {
                sentences.push_back("you can't use more than 1 " + ability.name + " Ability each turn");
            }
            if (ability.no_stack) {
                sentences.push_back("the effect of " + ability.name + " doesn't stack");
            }
            return sentences_text(sentences);
        }

        std::string energy_text(const CardDef& card) {
            std::vector<std::string> sentences;
            if (!card.attach_only.is_null()) {
                const std::string who = article(pokemon_noun(card.attach_only, false));
                sentences.push_back("this card can only be attached to " + who);
                sentences.push_back("if this card is attached to anything other than " + who + ", discard this card");
            }
            if (!card.provides.empty()) {
                sentences.push_back("as long as this card is attached to a Pokémon, it provides " + energy_symbols(card.provides) + " Energy");
            }
            if (card.provides_when.is_array()) {
                for (const json& entry : card.provides_when) {
                    const std::string holder = article(pokemon_noun(entry.value("holder", json::object()), false));
                    const json units = entry.value("provides", json::array());
                    if (!units.empty() && units[0].is_array() && entry.value("holder", json::object()).empty() &&
                        std::all_of(units.begin(), units.end(), [&](const json& unit) { return unit == units[0]; })) {
                        std::string types;
                        for (std::size_t i = 0; i < units[0].size(); ++i) {
                            types += (i == 0 ? "" : (i + 1 == units[0].size() ? " and " : ", ")) + symbol(units[0][i]) + " Energy";
                        }
                        sentences.push_back("as long as this card is attached to a Pokémon, it provides " + text_of(static_cast<int>(units.size())) + " in any combination of " + types);
                        continue;
                    }
                    const bool any = !units.empty() && std::all_of(units.begin(), units.end(), [](const json& unit) { return unit == "any"; });
                    if (any && entry.value("holder", json::object()).empty()) {
                        sentences.push_back("as long as this card is attached to a Pokémon, it provides every type of Energy but provides only " +
                                            text_of(static_cast<int>(units.size())) + " Energy at a time");
                    } else if (any) {
                        sentences.push_back("if this card is attached to " + holder + ", this card provides every type of Energy but provides only " +
                                            text_of(static_cast<int>(units.size())) + " Energy at a time");
                    } else {
                        sentences.push_back("if this card is attached to " + holder + ", it provides " + symbols(units) + " Energy instead");
                    }
                }
            }
            if (card.discard_at_end_of_turn) {
                sentences.emplace_back("if this card is attached to 1 of your Pokémon, discard it at the end of your turn");
            }
            if (card.prize_cut_once) {
                sentences.emplace_back(
                    "if the Pokémon this card is attached to is Knocked Out by damage from an attack from your opponent's Pokémon, that player takes 1 "
                    "fewer Prize card");
                sentences.push_back("this effect of your " + card.name + " can't be applied more than once per game");
            }
            if (!card.returns.empty()) {
                const json holder = card.returns.value("holder", json::object());
                const std::string used_by = "if this card is discarded by an effect of an attack used by the " +
                                            (holder.empty() ? std::string("Pokémon") : pokemon_noun(holder, false)) + " this card is attached to, ";
                sentences.push_back(used_by + (card.returns.value("to", "") == "hand" ? "put this card into your hand after attack damage and effects"
                                                                                      : "attach this card from your discard pile to that Pokémon after attacking"));
            }
            for (std::string& sentence : passive_sentences(card.passive, Holder::Attached)) {
                sentences.push_back(std::move(sentence));
            }
            const json effects = card.effects.is_array() ? card.effects : json::array();
            if (!effects.empty()) {
                json requirements = without_implied(card.requirements, effects);
                std::string when = trigger_when(card.trigger);
                if (card.trigger == Trigger::AttachedFromHand) {
                    for (const json& requirement : requirements) {
                        if (requirement.contains("self_is")) {
                            when = "when you attach this card from your hand to " + article(pokemon_noun(requirement.at("self_is"), false)) + ", ";
                            take(requirements, json(requirement));
                            break;
                        }
                    }
                }
                for (const json& requirement : requirements) {
                    sentences.push_back("this card's effect happens only if " + condition_text(requirement));
                }
                Context context;
                context.requirements = card.requirements.is_array() ? card.requirements : json::array();
                std::vector<std::string> steps = Writer(context).sentences(effects);
                if (card.trigger == Trigger::DamagedByAttack) {
                    when = "if the Pokémon this card is attached to is in the Active Spot and is damaged by an attack from your opponent's Pokémon (even if this Pokémon is Knocked Out), ";
                    steps = attacking_pokemon(steps);
                }
                for (std::size_t i = 0; i < steps.size(); ++i) {
                    sentences.push_back(i == 0 ? when + steps[i] : steps[i]);
                }
            }
            return sentences_text(sentences);
        }

        std::string trainer_text(const CardDef& card) {
            std::vector<std::string> sentences;
            if (card.is_fossil()) {
                const json type = card.as_pokemon.value("type", "colorless");
                sentences.push_back("play this card as if it were a " + text_of(card.as_pokemon.value("hp", 0)) + "-HP Basic " + symbol(type) + " Pokémon");
                sentences.emplace_back("this card can't be affected by any Special Conditions and can't retreat");
                sentences.emplace_back("at any time during your turn, you may discard this card from play");
            }
            if (!card.attack_holder.is_null()) {
                const json holder = card.attack_holder;
                const std::string who = holder.size() == 1 && holder.contains("name") ? holder.at("name").get<std::string>() : pokemon_noun(holder, false);
                sentences.push_back("the " + who + " this card is attached to can use the attack on this card. (You still need the necessary Energy to use this attack.)");
            }
            if (card.trainer_kind == TrainerKind::Tool && card.discard_at_end_of_turn) {
                sentences.emplace_back("if this card is attached to 1 of your Pokémon, discard it at the end of your turn");
            }
            if (!card.reflip.is_null()) {
                sentences.push_back("once during your turn, after you flip any coins for an attack of the " + pokemon_noun(card.reflip, false) +
                                    " this card is attached to, you may ignore all results of those coin flips and begin flipping those coins again");
            }
            if (card.trigger == Trigger::EndOfTurn && card.requirements == json::array({{{"self_active", true}}}) && card.effects.is_array()) {
                std::string steps = Writer(Context{}).joined(card.effects);
                for (const std::string mine : {"this Pokémon", "the Pokémon this card is attached to"}) {
                    if (const std::size_t at = steps.find(mine); at != std::string::npos) {
                        steps.replace(at, mine.size(), "it");
                    }
                }
                sentences.push_back(trigger_when(card.trigger) + "if the Pokémon this card is attached to is in the Active Spot, " + steps);
                return sentences_text(sentences);
            }
            if (card.two_halves) {
                sentences.push_back("you can play this card only together with the other half of " + card.name +
                                    " from your hand. Both halves go into play together, and leave play together");
            }
            if (!card.replaces.empty()) {
                sentences.push_back("you can put this card into play only if you discard " + article(card.replaces) +
                                    " in play, and you can put this card into play during the same turn you play " + card.replaces);
            }
            const Holder holder = card.trainer_kind == TrainerKind::Tool ? Holder::Attached : Holder::Stadium;
            for (std::string& sentence : passive_sentences(card.passive, holder)) {
                sentences.push_back(std::move(sentence));
            }
            if (card.first_turn) {
                sentences.emplace_back("if you go first, you may use this card during your first turn");
            }
            const json effects = card.effects.is_array() ? card.effects : json::array();
            json requirements = without_implied(card.requirements, effects);
            for (const json& step : effects) {
                if (step.value("op", "") == "custom") {
                    take(requirements, json{{"custom", step.value("name", "")}});
                }
            }
            const bool tool_event = card.trigger == Trigger::DamagedByAttack || card.trigger == Trigger::KnockedOutByAttack;
            if (tool_event && std::any_of(requirements.begin(), requirements.end(), [](const json& requirement) {
                    return requirement.contains("self_retreat_exactly") || requirement.contains("self_active") || requirement.contains("weak_to_opponent_active") ||
                           requirement.contains("damage_taken_at_least");
                })) {
                std::vector<std::string> facts;
                json attacker = json::object();
                int taken = 0;
                bool active = card.trigger == Trigger::DamagedByAttack;
                for (const json& requirement : requirements) {
                    if (requirement.contains("self_retreat_exactly")) {
                        facts.push_back("has a Retreat Cost of exactly " + text_of(requirement.at("self_retreat_exactly").get<int>()));
                    } else if (requirement.contains("weak_to_opponent_active")) {
                        facts.emplace_back("has Weakness to your opponent's Active Pokémon's type");
                    } else if (requirement.contains("self_is") && requirement.at("self_is") == json{{"mega", false}}) {
                        facts.emplace_back("isn't a Mega Evolution Pokémon ex");
                    } else if (requirement.contains("self_is")) {
                        facts.push_back("is " + article(pokemon_noun(requirement.at("self_is"), false)));
                    } else if (requirement.contains("self_active")) {
                        active = true;
                    } else if (requirement.contains("opponent_active_is")) {
                        attacker = requirement.at("opponent_active_is");
                    } else if (requirement.contains("damage_taken_at_least")) {
                        taken = requirement.at("damage_taken_at_least").get<int>();
                    } else {
                        facts.push_back(unwritten("the Tool requirement " + requirement.dump()));
                    }
                }
                if (active) {
                    facts.emplace_back("is in the Active Spot");
                }
                const std::string from = attacker.empty() ? std::string("Pokémon") : pokemon_noun(attacker, false);
                if (card.trigger == Trigger::KnockedOutByAttack) {
                    facts.push_back("is Knocked Out by damage from an attack from your opponent's " + from);
                } else if (taken > 0) {
                    facts.push_back("takes " + text_of(taken) + " or more damage from an attack from your opponent's " + from + " (even if this Pokémon is Knocked Out)");
                } else {
                    facts.push_back("is damaged by an attack from your opponent's " + from + " (even if this Pokémon is Knocked Out)");
                }
                std::string lead = "if the Pokémon this card is attached to ";
                for (std::size_t i = 0; i < facts.size(); ++i) {
                    lead += (i == 0 ? "" : (i + 1 == facts.size() ? (facts.size() > 2 ? ", and " : " and ") : ", ")) + facts[i];
                }
                std::vector<std::string> steps = attacking_pokemon(Writer(Context{}).sentences(effects));
                if (card.trigger == Trigger::KnockedOutByAttack) {
                    for (std::string& step : steps) {
                        for (const std::string mine : {"from this Pokémon", "from the Pokémon this card is attached to"}) {
                            if (const std::size_t at = step.find(mine); at != std::string::npos) {
                                step.replace(at, mine.size(), "from that Pokémon");
                            }
                        }
                    }
                }
                if (!steps.empty()) {
                    sentences.push_back(lead + ", " + steps.front());
                    sentences.insert(sentences.end(), steps.begin() + 1, steps.end());
                }
                return sentences_text(sentences);
            }
            if (card.trigger != Trigger::None) {
                std::string holder_kind = "Pokémon ";
                if (card.trigger == Trigger::DamagedByAttack && requirements.size() == 1 && requirements[0].contains("self_is")) {
                    holder_kind = pokemon_noun(requirements[0].at("self_is"), false) + " ";
                    requirements = json::array();
                }
                for (const json& requirement : requirements) {
                    sentences.push_back("this card's effect happens only if " + condition_text(requirement));
                }
                const json first = effects.empty() ? json::object() : effects[0];
                const json then = first.value("then", json::array());
                const json condition = first.value("condition", json::object());
                if (card.trigger == Trigger::PutOnBench && effects.size() == 1 && first.value("op", "") == "if" && condition.contains("self_is") && !first.contains("else") &&
                    then.size() == 1 && then[0].value("op", "") == "counters_on_self") {
                    const int n = then[0].value("count", 1);
                    sentences.push_back("whenever any player puts " + article(pokemon_noun(condition.at("self_is"), false)) + " onto their Bench during their turn, place " +
                                        text_of(n) + (n == 1 ? " damage counter on that Pokémon" : " damage counters on that Pokémon"));
                } else if (card.trigger == Trigger::DamagedByAttack) {
                    std::vector<std::string> steps = attacking_pokemon(Writer(Context{}).sentences(effects));
                    if (!steps.empty()) {
                        sentences.push_back("if the " + holder_kind + "this card is attached to is in the Active Spot and is damaged by an attack from your opponent's Pokémon (even if this Pokémon is Knocked Out), " + steps.front());
                        sentences.insert(sentences.end(), steps.begin() + 1, steps.end());
                    }
                } else if (card.trigger == Trigger::KnockedOutByAttack) {
                    std::vector<std::string> steps = attacking_pokemon(Writer(Context{}).sentences(effects));
                    if (!steps.empty()) {
                        sentences.push_back("if the Pokémon this card is attached to is Knocked Out by damage from an attack from your opponent's Pokémon, " + steps.front());
                        sentences.insert(sentences.end(), steps.begin() + 1, steps.end());
                    }
                } else {
                    sentences.push_back(trigger_when(card.trigger) + their(Writer(Context{}).joined(effects)));
                }
                return sentences_text(sentences);
            }
            std::size_t start = 0;
            std::string stadium_cost;
            if (card.trainer_kind == TrainerKind::Stadium) {
                if (effects.size() > 1 && effects[0].value("op", "") == "discard_from_hand") {
                    const int n = effects[0].value("count", 1);
                    const json filter = effects[0].value("filter", json::object());
                    const json implied = filter.empty() ? json{{"hand_besides", n}} : json{{"hand_has", filter}};
                    if ((filter.empty() || n == 1) && take(requirements, implied)) {
                        std::string cards = article(noun(filter, false));
                        if (filter.empty()) {
                            cards = n == 1 ? std::string("a card") : text_of(n) + " cards";
                        }
                        stadium_cost = "discard " + cards + " from your hand in order to ";
                        start = 1;
                    }
                }
            } else if (const std::string cost = discard_cost(effects, requirements, "you can use this card only if you discard ", ""); !cost.empty()) {
                sentences.push_back(cost.find("you discard a card ") != std::string::npos ? "you can use this card only if you discard another card from your hand" : cost);
                start = 1;
            }
            json body = json::array();
            for (std::size_t i = start; i < effects.size(); ++i) {
                body.push_back(effects[i]);
            }
            Context context;
            context.requirements = card.requirements.is_array() ? card.requirements : json::array();
            for (const json& step : body) {
                const json filter = step.value("filter", json::object());
                if (step.value("op", "") == "switch_active" && step.value("player", "you") == "you" && !filter.empty() && !filter.contains("not_name") &&
                    take(requirements, json{{"active_is", filter}})) {
                    context.active_filter = filter;
                    break;
                }
            }
            std::string stadium_if;
            if (card.trainer_kind == TrainerKind::Stadium) {
                for (const json& requirement : requirements) {
                    if (requirement.contains("supporter_played")) {
                        stadium_if = "if " + their(requirement_text(requirement)) + ", ";
                        take(requirements, requirement);
                        break;
                    }
                }
            }
            std::vector<std::string> named;
            for (const json& requirement : requirements) {
                const json value = requirement.value("in_play_has", json::object());
                if (requirement.size() == 1 && value.size() == 1 && value.contains("name")) {
                    named.push_back(value.at("name").get<std::string>());
                }
            }
            if (named.size() > 1) {
                std::string listed;
                for (std::size_t i = 0; i < named.size(); ++i) {
                    listed += (i == 0 ? "" : (i + 1 == named.size() ? (named.size() > 2 ? ", and " : " and ") : ", ")) + named[i];
                    take(requirements, json{{"in_play_has", json{{"name", named[i]}}}});
                }
                sentences.push_back("you can use this card only if you have " + listed + " in play");
            }
            bool not_first_turn = false;
            for (const json& requirement : requirements) {
                if (requirement == json{{"not_first_turn", true}}) {
                    not_first_turn = true;
                } else {
                    sentences.push_back("you can use this card only if " + condition_text(requirement));
                }
            }
            const Writer writer(context);
            if (card.trainer_kind == TrainerKind::Stadium) {
                if (!body.empty()) {
                    std::vector<std::string> parts = writer.clauses(body);
                    const bool ends = !parts.empty() && parts.back() == "your turn ends";
                    if (ends) {
                        parts.pop_back();
                    }
                    const bool shuffle = !parts.empty() && (parts.back() == "shuffle your deck" || parts.back() == "then, shuffle your deck");
                    if (shuffle) {
                        parts.pop_back();
                    }
                    std::string done;
                    for (const std::string& part : parts) {
                        done += (done.empty() ? "" : " and ") + part;
                    }
                    sentences.push_back("once during each player's turn, " + (stadium_if.empty() ? std::string("that player may ") : stadium_if + "they may ") + their(stadium_cost + done));
                    if (shuffle) {
                        sentences.emplace_back("then, that player shuffles their deck");
                    }
                    if (ends) {
                        sentences.emplace_back(body[0].value("op", "") == "search_deck" ? "if a player searches their deck in this way, their turn ends" : "then, that player's turn ends");
                    }
                }
            } else {
                for (std::string& sentence : writer.sentences(body)) {
                    sentences.push_back(std::move(sentence));
                }
            }
            if (not_first_turn) {
                sentences.emplace_back("you can't use this card during your first turn");
            }
            if (card.stays_in_discard) {
                sentences.emplace_back("this card can't be put into your hand or deck from the discard pile");
            }
            return sentences_text(sentences);
        }

    } // namespace

    std::string write_effects_text(const nlohmann::json& effects) {
        const Writer writer(Context{});
        return sentences_text(writer.sentences(effects.is_array() ? effects : json::array()));
    }

    std::string write_attack_text(const Attack& attack) {
        Context context;
        context.attack = true;
        context.attack_name = attack.name;
        context.deals_damage = attack.damage > 0;
        const Writer writer(context);
        std::vector<std::string> sentences;
        if (attack.first_turn) {
            sentences.emplace_back("if you go first, you can use this attack during your first turn");
        }
        std::vector<std::string> barred;
        for (const json& requirement : attack.requirements) {
            if (requirement.contains("not_used_last_turn")) {
                barred.push_back("if 1 of your Pokémon used " + requirement.at("not_used_last_turn").get<std::string>() + " during your last turn, this attack can't be used");
            } else {
                sentences.push_back("you can use this attack only if " + condition_text(requirement));
            }
        }
        if (attack.cost_change.is_array()) {
            for (const json& change : attack.cost_change) {
                sentences.push_back(attack_cost_text(change, Holder::Ability, true));
            }
        }
        const json list = attack.effects.is_array() ? attack.effects : json::array();
        bool done = false;
        if (list.size() >= 2) {
            const json& last = list.back();
            const json& flip = list[list.size() - 2];
            const json condition = last.value("condition", json::object());
            json before = json::array();
            for (std::size_t i = 0; i + 1 < list.size(); ++i) {
                before.push_back(list[i]);
            }
            if (last.value("op", "") == "if" && last.value("else", json::array()).empty() && condition.contains("heads_at_least") && uses(last.value("then", json::array()), "damage") &&
                !uses(before, "damage") && flip.value("op", "") == "flip_coins" && !flip.contains("for_each")) {
                const int coins = flip.value("count", 1);
                const int heads = condition.at("heads_at_least").get<int>();
                std::string nothing;
                if (coins == 1 && heads == 1) {
                    nothing = "if tails, this attack does nothing";
                } else if (coins == 2 && heads == 2) {
                    nothing = "if either of them is tails, this attack does nothing";
                } else if (coins > 2 && heads == coins) {
                    nothing = "if any of them are tails, this attack does nothing";
                } else if (coins == 2 && heads == 1) {
                    nothing = "if both of them are tails, this attack does nothing";
                }
                if (!nothing.empty()) {
                    for (std::string& sentence : writer.sentences(before)) {
                        sentences.push_back(std::move(sentence));
                    }
                    sentences.push_back(nothing);
                    for (std::string& sentence : attack_list(last.at("then"), writer)) {
                        sentences.push_back(std::move(sentence));
                    }
                    done = true;
                }
            }
        }
        if (!done && list.size() == 5 && list[4] == json{{"op", "damage"}}) {
            const auto discards = [](const json& b, const char* side) {
                return b.value("op", "") == "discard_deck_top" && b.value("player", "you") == side && b.value("count", 1) == 1 && b.size() == (b.contains("player") ? 2U : 1U);
            };
            const auto adds = [](const json& b, const char* side) {
                const json each = b.value("for_each", json::object());
                return b.value("op", "") == "add_damage" && b.size() == 3 && b.contains("per") && each.value("of", "") == "discarded" && each.value("player", "you") == side;
            };
            if (discards(list[0], "you") && adds(list[1], "you") && discards(list[2], "opponent") && adds(list[3], "opponent") && list[1].at("per") == list[3].at("per") &&
                list[1].at("for_each").value("filter", json::object()) == list[3].at("for_each").value("filter", json::object())) {
                sentences.emplace_back("discard the top card of each player's deck");
                sentences.push_back("this attack does " + text_of(list[1].at("per").get<int>()) + " more damage for each " +
                                    noun(list[1].at("for_each").value("filter", json::object()), false) + " discarded in this way");
                done = true;
            }
        }
        if (!done && list.size() == 3 && list[0].value("op", "") == "counters_on_self" && list[0].value("up_to", false) && list[1].value("op", "") == "set_damage" &&
            list[1].value("for_each", json::object()) == json{{"of", "moved"}} && list[2] == json{{"op", "damage"}}) {
            sentences.push_back("put up to " + text_of(list[0].value("count", 1)) + " damage counters on this Pokémon");
            sentences.push_back("this attack does " + text_of(list[1].value("per", 0)) + " damage for each damage counter you placed in this way");
            done = true;
        }
        if (!done && list.size() == 3 && list[0] == json{{"op", "ignore_weakness"}} && list[1] == json{{"op", "ignore_resistance"}} &&
            list[2].value("op", "") == "damage_to" && list[2].value("repeat", 1) > 1 && list[2].value("player", "opponent") == "opponent" &&
            list[2].value("on", "any") == "any") {
            sentences.push_back("choose 1 of your opponent's Pokémon " + text_of(list[2].value("repeat", 1)) + " times. (You can choose the same Pokémon more than once.)");
            sentences.push_back("for each time you chose a Pokémon, do " + text_of(list[2].value("amount", 0)) + " damage to it");
            sentences.emplace_back("this damage isn't affected by Weakness or Resistance");
            done = true;
        }
        if (!done && list.size() == 2 && list[0] == json{{"op", "discard_deck_top"}, {"count", 1}} && list[1].value("from", "") == "discard_top") {
            const std::string op = list[1].value("op", "");
            const json filter = list[1].value("filter", json::object());
            if (op == "use_attack") {
                std::string sentence = "discard the top card of your deck, and if that card is " + article(pokemon_noun(filter, false)) +
                                       ", choose 1 of its attacks and use it as this attack";
                if (filter.contains("rule_box") && filter.at("rule_box") == false) {
                    sentence += ". (Pokémon ex, Pokémon V, etc. have Rule Boxes.)";
                }
                sentences.push_back(sentence);
                done = true;
            } else if (op == "use_supporter") {
                sentences.emplace_back("discard the top card of your deck, and if that card is a Supporter card, use the effect of that card as the effect of this attack");
                done = true;
            }
        }
        if (!done) {
            for (std::string& sentence : attack_list(list, writer)) {
                sentences.push_back(std::move(sentence));
            }
        }
        for (std::string& sentence : barred) {
            sentences.push_back(std::move(sentence));
        }
        return sentences_text(sentences) + reminders(list);
    }

    std::string write_card_rules_text(const CardDef& card) {
        if (card.kind == CardKind::Trainer) {
            return trainer_text(card);
        }
        if (card.kind == CardKind::Energy && card.energy_kind == EnergyKind::Special) {
            return energy_text(card);
        }
        return "";
    }

    std::vector<WrittenPart> write_card_text(const CardDef& card) {
        std::vector<WrittenPart> out;
        const std::string label = card.id + " " + card.name;
        for (const Attack& attack : card.attacks) {
            if ((attack.effects.is_array() && !attack.effects.empty()) || attack.first_turn || !attack.cost_change.empty() || !attack.requirements.empty()) {
                out.push_back({label + ": attack " + attack.name, attack.name, "", write_attack_text(attack)});
            }
        }
        for (const Ability& ability : card.abilities) {
            if (ability.rule == "only_swapped_in" && !card.only_swapped_in.empty()) {
                out.push_back({label + ": ability " + ability.name, "", ability.name,
                               sentences_text({"put this Pokémon into play only with the effect of " + card.only_swapped_in + " Ability"})});
            } else if (!ability.text.empty() || !ability.effects.empty() || !ability.passive.empty()) {
                out.push_back({label + ": ability " + ability.name, "", ability.name, ability_text(ability)});
            }
        }
        const bool trainer_part = card.kind == CardKind::Trainer && (!card.effects.empty() || !card.requirements.empty() || !card.passive.empty() || card.first_turn ||
                                                                     card.trigger != Trigger::None || card.two_halves || !card.as_pokemon.empty() ||
                                                                     !card.attack_holder.is_null() || !card.reflip.is_null());
        const bool energy_part = card.kind == CardKind::Energy && card.energy_kind == EnergyKind::Special;
        if (trainer_part || energy_part) {
            out.push_back({label, "", "", write_card_rules_text(card)});
        }
        return out;
    }

    std::string write_rule_box(const CardDef& card) {
        std::vector<std::string> sentences;
        if (card.rules.mega) {
            sentences.emplace_back("Mega Evolution Pokémon ex: when it's Knocked Out, your opponent takes 3 Prize cards");
        } else if (card.rules.ex) {
            sentences.emplace_back("Pokémon ex: when it's Knocked Out, your opponent takes 2 Prize cards");
        }
        if (card.rules.tera) {
            sentences.emplace_back("Tera: as long as this Pokémon is on the Bench, attacks do no damage to it");
        }
        if (card.rules.ace_spec) {
            sentences.emplace_back("ACE SPEC: a deck can have only 1 ACE SPEC card");
        }
        return sentences_text(sentences);
    }

    bool fully_written(const std::string& text) {
        return text.find("[no text for ") == std::string::npos;
    }

} // namespace pokebot
