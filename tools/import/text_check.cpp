#include "text_check.hpp"

#include <algorithm>
#include <cctype>
#include <exception>
#include <set>
#include <string_view>

#include "cards/db/card_db.hpp"
#include "cards/text/card_text.hpp"
#include "translate.hpp"

namespace pokebot::import {

    namespace {

        char base_letter(unsigned char second) {
            static constexpr std::string_view kLetters =
                "aaaaaaaceeeeiiiidnooooo ouuuuyts"
                "aaaaaaaceeeeiiiidnooooo ouuuuyty";
            const std::size_t at = static_cast<std::size_t>(second) - 0x80U;
            return at < kLetters.size() ? kLetters[at] : ' ';
        }

        std::string folded(const std::string& text) {
            std::string out;
            for (std::size_t i = 0; i < text.size(); ++i) {
                const auto c = static_cast<unsigned char>(text[i]);
                if (c < 0x80U) {
                    if (std::isalnum(c) != 0) {
                        out += static_cast<char>(std::tolower(c));
                    } else if (c != '\'') {
                        out += ' ';
                    }
                    continue;
                }
                if (c == 0xC3U && i + 1 < text.size()) {
                    out += base_letter(static_cast<unsigned char>(text[++i]));
                    continue;
                }
                std::size_t length = 1;
                if (c >= 0xF0U) {
                    length = 4;
                } else if (c >= 0xE0U) {
                    length = 3;
                } else if (c >= 0xC0U) {
                    length = 2;
                }
                const bool apostrophe = length == 3 && i + 2 < text.size() && text.compare(i, 3, "\xE2\x80\x99") == 0;
                if (!apostrophe) {
                    out += ' ';
                }
                i += length - 1;
            }
            return out;
        }

        std::vector<std::string> words_of(const std::string& text) {
            std::vector<std::string> out;
            std::string word;
            for (const char c : folded(text) + " ") {
                if (c == ' ') {
                    if (!word.empty()) {
                        out.push_back(word);
                    }
                    word.clear();
                } else {
                    word += c;
                }
            }
            return out;
        }

        std::string without_reminders(const std::string& text) {
            std::string out;
            int depth = 0;
            for (const char c : text) {
                if (c == '(') {
                    ++depth;
                } else if (c == ')' && depth > 0) {
                    --depth;
                } else if (depth == 0) {
                    out += c;
                }
            }
            return out;
        }

        std::vector<std::string> sentences_of(const std::string& text) {
            std::vector<std::string> out;
            std::string sentence;
            for (const char c : without_reminders(text) + ".") {
                if (c == '.' || c == '\n') {
                    if (!words_of(sentence).empty()) {
                        out.push_back(sentence);
                    }
                    sentence.clear();
                } else {
                    sentence += c;
                }
            }
            return out;
        }

        struct Facts {
            std::set<std::string> numbers;
            std::set<std::string> sides;
            std::set<std::string> places;
        };

        Facts facts_of(const std::string& text) {
            Facts facts;
            const std::vector<std::string> words = words_of(text);
            for (std::size_t i = 0; i < words.size(); ++i) {
                const std::string& word = words[i];
                if (std::all_of(word.begin(), word.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; })) {
                    facts.numbers.insert(word);
                }
                if (word.starts_with("opponent")) {
                    facts.sides.insert("your opponent's");
                }
                if (word == "your" && (i + 1 == words.size() || !words[i + 1].starts_with("opponent"))) {
                    facts.sides.insert("yours");
                }
                if (word == "active") {
                    facts.places.insert("Active");
                }
                if (word.starts_with("bench")) {
                    facts.places.insert("Bench");
                }
                if (word == "hand") {
                    facts.places.insert("hand");
                }
                if (word == "deck") {
                    facts.places.insert("deck");
                }
                if (word == "discard" && i + 1 < words.size() && words[i + 1] == "pile") {
                    facts.places.insert("discard pile");
                }
            }
            return facts;
        }

        void compare(const std::string& what, const std::set<std::string>& real, const std::set<std::string>& written, const std::string& where,
                     std::vector<std::string>& out) {
            for (const std::string& item : real) {
                if (!written.contains(item)) {
                    out.push_back(where + "the real text has " + what + " " + item + ", the written one doesn't");
                }
            }
            for (const std::string& item : written) {
                if (!real.contains(item)) {
                    out.push_back(where + "the written text has " + what + " " + item + ", the real one doesn't");
                }
            }
        }

    } // namespace

    std::vector<std::string> fact_differences(const std::string& real, const std::string& written) {
        std::vector<std::string> out;
        compare("the number", facts_of(without_reminders(real)).numbers, facts_of(without_reminders(written)).numbers, "", out);
        const std::vector<std::string> real_sentences = sentences_of(real);
        const std::vector<std::string> written_sentences = sentences_of(written);
        if (real_sentences.size() != written_sentences.size()) {
            const Facts real_facts = facts_of(without_reminders(real));
            const Facts written_facts = facts_of(without_reminders(written));
            compare("the side", real_facts.sides, written_facts.sides, "", out);
            compare("the place", real_facts.places, written_facts.places, "", out);
            return out;
        }
        for (std::size_t i = 0; i < real_sentences.size(); ++i) {
            const Facts real_facts = facts_of(real_sentences[i]);
            const Facts written_facts = facts_of(written_sentences[i]);
            const std::string where = "sentence " + std::to_string(i + 1) + ": ";
            compare("the side", real_facts.sides, written_facts.sides, where, out);
            compare("the place", real_facts.places, written_facts.places, where, out);
        }
        return out;
    }

    bool same_wording(const std::string& real, const std::string& written) {
        return words_of(real) == words_of(written);
    }

    std::vector<TextCheck> check_card_text(const CardDef& card) {
        using nlohmann::json;
        const std::vector<WrittenPart> parts = write_card_text(card);
        CardDef copy = card;
        for (Attack& attack : copy.attacks) {
            attack.text.clear();
            attack.effects = json::array();
            attack.first_turn = false;
            attack.cost_change = json::array();
            attack.requirements = json::array();
        }
        for (Ability& ability : copy.abilities) {
            ability.text.clear();
        }
        copy.text.clear();
        std::vector<TextCheck> out;
        for (const WrittenPart& part : parts) {
            TextCheck check;
            check.label = part.label;
            check.written = part.text;
            const bool written = fully_written(part.text);
            if (!part.attack.empty()) {
                for (std::size_t i = 0; i < card.attacks.size(); ++i) {
                    if (card.attacks[i].name == part.attack) {
                        check.real = card.attacks[i].text;
                        if (written) {
                            copy.attacks[i].text = part.text;
                        }
                    }
                }
            } else if (!part.ability.empty()) {
                for (std::size_t i = 0; i < card.abilities.size(); ++i) {
                    if (card.abilities[i].name == part.ability) {
                        check.real = card.abilities[i].text;
                        if (written) {
                            Ability& ability = copy.abilities[i];
                            ability.text = part.text;
                            ability.effects = json::array();
                            ability.passive = json::array();
                            ability.requirements = json::array();
                            ability.once_per_turn = true;
                            ability.one_per_name = false;
                            ability.active_only = false;
                            ability.trigger = Trigger::None;
                            ability.from_hand = false;
                            ability.setup_active = false;
                            ability.also_on_knock_out = false;
                            ability.rule.clear();
                        }
                    }
                }
            } else {
                check.real = card.text;
                if (written) {
                    copy.text = part.text;
                    copy.effects = json::array();
                    copy.requirements = json::array();
                    copy.passive = json::array();
                    copy.provides_when = json::array();
                    copy.trigger = Trigger::None;
                    copy.first_turn = false;
                    copy.discard_at_end_of_turn = false;
                    copy.stays_in_discard = false;
                    copy.replaces.clear();
                    copy.prize_cut_once = false;
                    copy.returns = json::object();
                    copy.as_pokemon = json::object();
                    copy.attack_holder = json();
                    copy.reflip = json();
                    copy.attach_only = json();
                    copy.only_swapped_in.clear();
                    if (copy.kind == CardKind::Energy) {
                        copy.provides.clear();
                    }
                }
            }
            out.push_back(std::move(check));
        }

        const CardTranslation translation = translate_card(copy);
        std::vector<std::string> differences;
        std::string failure;
        try {
            CardDB db;
            db.add(merge_effects(json(copy), translation.overlay).get<CardDef>());
            differences = translation_differences(card, db.at(card.id), translation.overlay);
        } catch (const std::exception& e) {
            failure = e.what();
        }
        for (TextCheck& check : out) {
            if (!fully_written(check.written)) {
                check.result = "not written";
                continue;
            }
            if (!check.real.empty()) {
                check.facts = fact_differences(check.real, check.written);
                check.same_wording = same_wording(check.real, check.written);
            }
            const auto unread = std::find_if(translation.unread.begin(), translation.unread.end(), [&](const auto& item) { return item.first == check.label; });
            if (unread != translation.unread.end()) {
                check.result = "not read";
                check.why = unread->second;
            } else if (!failure.empty()) {
                check.result = "doesn't load";
                check.why = failure;
            } else if (std::find(differences.begin(), differences.end(), check.label) != differences.end()) {
                check.result = "different";
            } else {
                check.result = "same";
            }
        }
        return out;
    }

} // namespace pokebot::import
