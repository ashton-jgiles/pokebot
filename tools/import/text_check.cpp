#include "text_check.hpp"

#include <algorithm>
#include <exception>

#include "cards/db/card_db.hpp"
#include "cards/text/card_text.hpp"
#include "translate.hpp"

namespace pokebot::import {

    std::vector<TextCheck> check_card_text(const CardDef& card) {
        using nlohmann::json;
        const std::vector<WrittenPart> parts = write_card_text(card);
        CardDef copy = card;
        for (Attack& attack : copy.attacks) {
            attack.text.clear();
            attack.effects = json::array();
            attack.first_turn = false;
        }
        for (Ability& ability : copy.abilities) {
            ability.text.clear();
        }
        copy.text.clear();
        std::vector<TextCheck> out;
        for (const WrittenPart& part : parts) {
            TextCheck check{part.label, "", part.text, "", ""};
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
