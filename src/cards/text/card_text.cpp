#include "cards/text/card_text.hpp"

#include <algorithm>
#include <array>
#include <cctype>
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

        bool changes_damage(const json& block) {
            return uses(block, "set_damage") || uses(block, "add_damage") || uses(block, "ignore_defender_effects") || uses(block, "ignore_weakness") ||
                   uses(block, "ignore_resistance");
        }

        std::string pokemon_noun(json filter, bool plural) {
            filter.erase("kind");
            for (const auto& [key, value] : filter.items()) {
                const bool known = key == "name_prefix" || key == "stage" || key == "not_type" || key == "type" || key == "rule_box" || key == "max_hp" ||
                                   (key == "tera" && value == true);
                if (!known) {
                    return unwritten("the filter " + key);
                }
            }
            std::string words;
            if (filter.contains("name_prefix")) {
                words += filter.at("name_prefix").get<std::string>() + " ";
            }
            const std::string stage = filter.value("stage", "");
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
            if (filter.value("tera", false)) {
                words += "Tera ";
            }
            if (filter.contains("not_type")) {
                words += "non-" + symbol(filter.at("not_type")) + " ";
            }
            if (filter.contains("type")) {
                words += symbol(filter.at("type")) + " ";
            }
            words += "Pokémon";
            if (filter.contains("rule_box") && filter.at("rule_box") == true) {
                words += " ex";
            }
            if (filter.contains("max_hp")) {
                words += " with " + text_of(filter.at("max_hp").get<int>()) + " HP or less";
            }
            if (filter.contains("rule_box") && filter.at("rule_box") == false) {
                words += plural ? " that don't have a Rule Box" : " that doesn't have a Rule Box";
            }
            return words;
        }

        std::string energy_noun(json filter, bool plural, bool card_word) {
            filter.erase("kind");
            for (const auto& [key, value] : filter.items()) {
                if (!((key == "basic" || key == "special") && value == true) && key != "type") {
                    return unwritten("the Energy filter " + key);
                }
            }
            std::string words;
            if (filter.value("basic", false)) {
                words += "Basic ";
            }
            if (filter.value("special", false)) {
                words += "Special ";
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
            for (const char* key : {"stage", "rule_box", "max_hp", "name_prefix", "tera", "not_type"}) {
                if (filter.contains(key)) {
                    return true;
                }
            }
            return false;
        }

        std::string noun(const json& filter, bool plural) {
            const std::string cards = plural ? " cards" : " card";
            if (filter.contains("any_of")) {
                return unwritten("any_of here");
            }
            if (filter.contains("trainer")) {
                if (filter.size() > (filter.contains("kind") ? 2U : 1U)) {
                    return unwritten("a Trainer filter with more than its kind");
                }
                const std::string kind = filter.at("trainer").get<std::string>();
                if (kind == "item") {
                    return "Item" + cards;
                }
                if (kind == "supporter") {
                    return "Supporter" + cards;
                }
                if (kind == "stadium") {
                    return "Stadium" + cards;
                }
                if (kind == "tool") {
                    return "Pokémon Tool" + cards;
                }
                return unwritten("the Trainer kind " + kind);
            }
            const std::string kind = filter.value("kind", "");
            if (kind == "energy") {
                return energy_noun(filter, plural, true);
            }
            if (kind == "pokemon" || pokemon_keys(filter) || (kind.empty() && filter.contains("type"))) {
                return pokemon_noun(filter, plural);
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
            if (of == "heads") {
                return "heads";
            }
            if (of == "damage_counters") {
                return "damage counter on this Pokémon";
            }
            if (of == "target_damage_counters") {
                return "damage counter on that Pokémon";
            }
            if (of == "hand") {
                return opponent ? "card in your opponent's hand" : "card in your hand";
            }
            if (of == "prizes_taken") {
                return opponent ? "Prize card your opponent has taken" : "Prize card you have taken";
            }
            if (of == "benched") {
                if (player == "each") {
                    return "Benched Pokémon (both yours and your opponent's)";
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
                return unwritten("this count of Energy");
            }
            if (of == "in_play") {
                if (filter.contains("has_attack") && filter.size() == 1 && !opponent) {
                    return "of your Pokémon in play that has the " + filter.at("has_attack").get<std::string>() + " attack";
                }
                if (filter.empty()) {
                    return opponent ? "of your opponent's Pokémon in play" : "of your Pokémon in play";
                }
                return unwritten("this count of Pokémon in play");
            }
            if (of == "active_damage_counters" && opponent) {
                return "damage counter on your opponent's Active Pokémon";
            }
            if (of == "tools_in_play" && !opponent) {
                return "Pokémon Tool attached to all of your Pokémon";
            }
            if (of == "energy_in_play" && filter.empty()) {
                return opponent ? "Energy attached to all of your opponent's Pokémon" : "Energy attached to all of your Pokémon";
            }
            if (of == "moved") {
                return "card you discarded in this way";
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
                return "you have any " + pokemon_noun(value, false) + " in play";
            }
            if (key == "stadium_in_play") {
                return "a Stadium is in play";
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
                return "your opponent's Active Pokémon is " + article(pokemon_noun(value, false));
            }
            if (key == "opponent_active_damaged") {
                return "your opponent's Active Pokémon has any damage counters on it";
            }
            if (key == "opponent_active_has") {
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
                return "you have any " + pokemon_noun(value, false) + " on your Bench";
            }
            if (key == "self_has_tool") {
                return "this Pokémon has a Pokémon Tool attached";
            }
            if (key == "opponent_prizes_at_most") {
                return "your opponent has " + n + " or fewer Prize cards remaining";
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
                return "your Active Pokémon is " + article(pokemon_noun(value, false));
            }
            if (key == "has_damaged") {
                return "any of your Pokémon have damage counters on them";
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
                return "this Pokémon has at least " + n + " Energy attached";
            }
            return unwritten("the condition " + key);
        }

        std::string lasting_text(const json& block, const Context& context) {
            const std::string effect = block.value("effect", "");
            const std::string until = block.value("until", "");
            const std::string on = block.value("on", "self");
            const std::string amount = text_of(block.value("amount", 0));
            if (effect == "cant_attack" && until == "your_next_turn" && on == "self") {
                return "during your next turn, this Pokémon can't attack";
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
            if (effect == "prevent_damage" && until == "opponents_next_turn") {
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
            if (effect == "damage_bonus" && until == "this_turn" && on == "player" && !block.contains("attacker")) {
                return "during this turn, attacks used by your Pokémon do " + amount + " more damage to your opponent's Active Pokémon" +
                       (block.value("only_ex", false) ? " ex" : "") + " (before applying Weakness and Resistance)";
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
                    if (op == "special_condition" && !b.contains("count")) {
                        const std::string player = b.value("player", "opponent");
                        std::vector<std::string> words{condition_word(b.value("condition", ""))};
                        while (i + 1 < list.size() && list[i + 1].value("op", "") == "special_condition" && !list[i + 1].contains("count") &&
                               list[i + 1].value("player", "opponent") == player) {
                            words.push_back(condition_word(list[++i].value("condition", "")));
                        }
                        const std::string joined_words = listed(words);
                        if (player == "opponent") {
                            out.push_back("your opponent's Active Pokémon is now " + joined_words);
                        } else if (player == "you") {
                            out.push_back("this Pokémon is now " + joined_words);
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
                            out.push_back("you may " + joined(b.at("effects")) + " and have this attack do " + text_of(then[0].at("amount").get<int>()) + " more damage");
                            ++i;
                            continue;
                        }
                    }
                    if (op == "if" && i > 0 && list[i - 1].value("op", "") == "discard_from_hand" && b.value("condition", json()) == json{{"moved_at_least", 1}} &&
                        b.value("else", json::array()).empty()) {
                        out.push_back("if you do, " + joined(b.value("then", json::array())));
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

            std::string joined(const json& list) const {
                std::string out;
                for (const std::string& clause : clauses(list)) {
                    out += (out.empty() ? "" : " and ") + clause;
                }
                return out;
            }

            std::vector<std::string> sentences(const json& list) const {
                std::vector<std::string> out;
                for (const std::string& clause : clauses(list)) {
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
                if (op == "draw") {
                    if (b.contains("until")) {
                        return {"draw cards until you have " + text_of(b.at("until").get<int>()) + " cards in your hand"};
                    }
                    const std::string cards = count == 1 ? "a card" : text_of(count) + " cards";
                    if (player == "opponent") {
                        return {"your opponent draws " + (count == 1 ? std::string("1 card") : cards)};
                    }
                    if (player == "each") {
                        return {"each player draws " + (count == 1 ? std::string("1 card") : cards)};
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
                    return {"search your deck for " + text_of(count) + " cards, shuffle your deck, then put those cards on top of it in any order"};
                }
                if (op == "discard_from_hand") {
                    if (filter.empty() && count == 1) {
                        return {"discard a card from your hand"};
                    }
                    return {"discard " + quantity(count, false, noun(filter, false), noun(filter, true)) + " from your hand"};
                }
                if (op == "from_discard") {
                    const std::string to = b.value("to", "hand");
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
                        return shuffled("search your deck for " + energy + " and attach " + it + " to 1 of your " + bench + pokemon_noun(target, false));
                    }
                    if (from == "discard" && targets == 1) {
                        return {"attach " + energy + " from your discard pile to 1 of your " + bench + pokemon_noun(target, false)};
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
                    return {"move " + article(energy_noun(filter, false, false)) + " from 1 of your Pokémon to another of your Pokémon"};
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
                    if (b.contains("for_each")) {
                        return {unwritten("counters_to for each " + b.at("for_each").value("of", ""))};
                    }
                    return {"put " + text_of(count) + (count == 1 ? " damage counter on " : " damage counters on ") + targets_text(b, "opponent")};
                }
                if (op == "place_counters") {
                    if (b.value("player", "opponent") != "opponent" || on == "active") {
                        return {unwritten("place_counters here")};
                    }
                    return {"put " + text_of(count) + (count == 1 ? " damage counter on " : " damage counters on ") + (on == "bench" ? "your opponent's Benched Pokémon" : "your opponent's Pokémon") +
                            " in any way you like"};
                }
                if (op == "flip_coins") {
                    if (b.contains("for_each")) {
                        return {"flip a coin for each " + count_text(b.at("for_each"))};
                    }
                    return {count == 1 ? std::string("flip a coin") : "flip " + text_of(count) + " coins"};
                }
                if (op == "flip_until_tails") {
                    return {"flip a coin until you get tails"};
                }
                if (op == "special_condition") {
                    const std::string who = b.value("player", "opponent") == "opponent" ? "your opponent's Active Pokémon" : "this Pokémon";
                    std::string out = who + " is now " + condition_word(b.value("condition", ""));
                    if (b.value("count", 1) != 1) {
                        return {out, "put " + text_of(count) + " damage counters instead of 1 on that Pokémon during Pokémon Checkup"};
                    }
                    return {out};
                }
                if (op == "lasting") {
                    if (b.value("effect", "") == "attack_flip" && b.value("until", "") == "opponents_next_turn") {
                        return {"during your opponent's next turn, if the Defending Pokémon tries to use an attack, your opponent flips a coin", "if tails, that attack doesn't happen"};
                    }
                    return {lasting_text(b, context_)};
                }
                if (op == "switch_self") {
                    return {"switch this Pokémon with 1 of your Benched Pokémon"};
                }
                if (op == "switch_active") {
                    const std::string chooser = b.value("chooser", "you");
                    if (player == "opponent" && filter.empty()) {
                        return {chooser == "opponent" ? "switch out your opponent's Active Pokémon to the Bench" : "switch in 1 of your opponent's Benched Pokémon to the Active Spot"};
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
                if (op == "use_attack") {
                    const std::string owner = filter.value("name_prefix", "");
                    if (filter.size() > (owner.empty() ? 0U : 1U)) {
                        return {unwritten("use_attack with this filter")};
                    }
                    return {"choose 1 of your Benched " + (owner.empty() ? "" : owner + " ") + "Pokémon's attacks and use it as this attack"};
                }
                if (op == "heal_self") {
                    return {"heal " + heal_amount(b) + " from this Pokémon"};
                }
                if (op == "heal_to") {
                    if (b.value("player", "you") != "you" || b.value("targets", 1) != 1 || up_to) {
                        return {unwritten("this heal")};
                    }
                    if (on == "active") {
                        return {"heal " + heal_amount(b) + " from your Active Pokémon"};
                    }
                    const std::string bench = on == "bench" ? "Benched " : "";
                    return {"heal " + heal_amount(b) + (b.value("each", false) ? " from each of your " : " from 1 of your ") + bench + "Pokémon"};
                }
                if (op == "damage_self") {
                    return {"this Pokémon also does " + text_of(b.value("amount", 0)) + " damage to itself"};
                }
                if (op == "discard_tools") {
                    return {"discard all Pokémon Tools from your opponent's Active Pokémon"};
                }
                if (op == "discard_random") {
                    const std::string whose = b.value("player", "opponent") == "opponent" ? "your opponent's hand" : "your hand";
                    if (b.contains("for_each")) {
                        if (b.at("for_each").value("of", "") == "heads") {
                            return {"for each heads, discard a random card from " + whose};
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
                if (op == "look_at_top") {
                    const int take = b.value("take", 1);
                    if (!filter.empty() || b.value("to", "hand") != "hand" || b.value("rest", "bottom") != "bottom" || b.value("reveal", false)) {
                        return {unwritten("look_at_top with these choices")};
                    }
                    return {"look at the top " + text_of(count) + " cards of your deck and put " + (up_to ? "up to " : "") + text_of(take) + " of them into your hand",
                            take + 1 == count ? "put the other card on the bottom of your deck" : "put the other cards on the bottom of your deck"};
                }
                if (op == "target_energy_to_hand") {
                    return {"put all Energy attached to that Pokémon into its owner's hand"};
                }
                if (op == "move_counters") {
                    return {"move up to " + text_of(count) + " damage counters from 1 of your Pokémon to 1 of your opponent's " + (on == "bench" ? "Benched Pokémon" : "Pokémon")};
                }
                if (op == "counters_on_self") {
                    return {"put " + text_of(count) + (count == 1 ? " damage counter on this Pokémon" : " damage counters on this Pokémon")};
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
                    return {"you may " + joined(effects)};
                }
                if (op == "if") {
                    return if_clauses(b);
                }
                return {unwritten("the op " + op)};
            }

            std::string damage_change(const json& b) const {
                const std::string op = b.value("op", "");
                const int amount = b.value("amount", 0);
                const int per = b.value("per", 0);
                const bool counted = b.contains("for_each");
                if (op == "set_damage" && counted && amount == 0) {
                    return "this attack does " + text_of(per) + " damage for each " + count_text(b.at("for_each"));
                }
                if (op == "add_damage" && counted && amount == 0) {
                    return "this attack does " + text_of(per < 0 ? -per : per) + (per < 0 ? " less damage for each " : " more damage for each ") + count_text(b.at("for_each"));
                }
                if (op == "add_damage" && !counted) {
                    return "this attack does " + text_of(amount) + " more damage";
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
                    if (player == "opponent") {
                        return on == "bench" ? "each of your opponent's Benched Pokémon" : "each of your opponent's Pokémon";
                    }
                    return unwritten("these targets");
                }
                if (on == "active") {
                    return "the new Active Pokémon";
                }
                if (player != "opponent" || b.value("up_to", false)) {
                    return unwritten("these targets");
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
                if (condition.contains("self_energy_at_least") && then.size() == 1 && then[0].value("op", "") == "may") {
                    const json body = then[0].value("effects", json::array());
                    const int n = condition.at("self_energy_at_least").get<int>();
                    if (body.size() == 2 && body[0].value("op", "") == "move_attached_energy" && body[0].value("to", "") == "deck" && body[0].value("count", 1) == n &&
                        body[1].value("op", "") == "shuffle_deck") {
                        return {"you may shuffle " + text_of(n) + " Energy attached to this Pokémon into your deck"};
                    }
                }
                if (then.empty() && !otherwise.empty() && condition == json{{"heads_at_least", 1}}) {
                    return {"if tails, " + joined(otherwise)};
                }
                if (otherwise.empty()) {
                    return {"if " + condition_text(condition) + ", " + joined(then)};
                }
                if (otherwise.size() == 1) {
                    std::vector<std::string> out = clauses(otherwise);
                    out.push_back("if " + condition_text(condition) + ", " + joined(then) + " instead");
                    return out;
                }
                return {unwritten("an if whose else has more than one step")};
            }

            Context context_;
        };

        std::string sentences_text(const std::vector<std::string>& sentences) {
            std::string out;
            for (const std::string& sentence : sentences) {
                if (sentence.empty()) {
                    continue;
                }
                out += (out.empty() ? "" : " ") + capitalize(sentence) + ".";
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
            if (damage_at != list.size()) {
                const std::size_t expected = last_change == list.size() ? 0 : last_change + 1;
                if (damage_at == 1 && last_change == list.size() && list[0].value("op", "") == "discard_tools") {
                    out.emplace_back("before doing damage, discard all Pokémon Tools from your opponent's Active Pokémon");
                    skip_until = 2;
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
                } else if (op == "attach_to" && block.value("from", "discard") == "discard") {
                    add({{"discard_has", filter}});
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
                } else if (op == "move_energy") {
                    add({{"your_energy_has", filter}});
                    add({{"has_benched", true}});
                } else if (op == "search_deck" && block.value("to", "hand") == "bench") {
                    add({{"bench_not_full", true}});
                } else if (op == "attach_from_hand") {
                    add({{"hand_has", filter}});
                } else if (op == "discard_stadium") {
                    add({{"stadium_in_play", true}});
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
                    add({{"has_damaged", true}});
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

        std::string trainer_text(const CardDef& card) {
            std::vector<std::string> sentences;
            if (card.two_halves) {
                sentences.push_back(unwritten("a Stadium in two halves"));
            }
            if (card.trigger != Trigger::None) {
                sentences.push_back(unwritten("a Stadium's trigger"));
            }
            if (!card.passive.empty()) {
                sentences.push_back(unwritten("always-on effects"));
            }
            if (card.first_turn) {
                sentences.emplace_back("if you go first, you may use this card during your first turn");
            }
            const json effects = card.effects.is_array() ? card.effects : json::array();
            json requirements = card.requirements.is_array() ? card.requirements : json::array();
            for (const json& implied : implied_requirements(effects)) {
                take(requirements, implied);
            }
            std::size_t start = 0;
            if (!effects.empty() && effects[0].value("op", "") == "discard_from_hand") {
                const int n = effects[0].value("count", 1);
                const json filter = effects[0].value("filter", json::object());
                if (filter.empty() && take(requirements, json{{"hand_besides", n}})) {
                    sentences.push_back("you can use this card only if you discard " + (n == 1 ? std::string("another card") : text_of(n) + " other cards") + " from your hand");
                    start = 1;
                } else if (!filter.empty() && n == 1 && take(requirements, json{{"hand_has", filter}})) {
                    sentences.push_back("you can use this card only if you discard " + article(noun(filter, false)) + " from your hand");
                    start = 1;
                }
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
            for (const json& requirement : requirements) {
                sentences.push_back("you can use this card only if " + condition_text(requirement));
            }
            const Writer writer(context);
            if (card.trainer_kind == TrainerKind::Stadium && card.trigger == Trigger::None) {
                if (!body.empty()) {
                    sentences.push_back("once during each player's turn, that player may " + their(writer.joined(body)));
                }
            } else {
                for (std::string& sentence : writer.sentences(body)) {
                    sentences.push_back(std::move(sentence));
                }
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
        if (!done) {
            for (std::string& sentence : attack_list(list, writer)) {
                sentences.push_back(std::move(sentence));
            }
        }
        return sentences_text(sentences);
    }

    std::string write_card_rules_text(const CardDef& card) {
        if (card.kind == CardKind::Trainer) {
            return trainer_text(card);
        }
        if (card.kind == CardKind::Energy && card.energy_kind == EnergyKind::Special) {
            return unwritten("Special Energy");
        }
        return "";
    }

    std::vector<WrittenPart> write_card_text(const CardDef& card) {
        std::vector<WrittenPart> out;
        const std::string label = card.id + " " + card.name;
        for (const Attack& attack : card.attacks) {
            if ((attack.effects.is_array() && !attack.effects.empty()) || attack.first_turn) {
                out.push_back({label + ": attack " + attack.name, attack.name, "", write_attack_text(attack)});
            }
        }
        for (const Ability& ability : card.abilities) {
            if (!ability.text.empty() || !ability.effects.empty() || !ability.passive.empty()) {
                out.push_back({label + ": ability " + ability.name, "", ability.name, unwritten("Abilities")});
            }
        }
        const bool trainer_part = card.kind == CardKind::Trainer && (!card.effects.empty() || !card.requirements.empty() || !card.passive.empty() || card.first_turn ||
                                                                     card.trigger != Trigger::None || card.two_halves);
        const bool energy_part = card.kind == CardKind::Energy && card.energy_kind == EnergyKind::Special;
        if (trainer_part || energy_part) {
            out.push_back({label, "", "", write_card_rules_text(card)});
        }
        return out;
    }

    bool fully_written(const std::string& text) {
        return text.find("[no text for ") == std::string::npos;
    }

} // namespace pokebot
