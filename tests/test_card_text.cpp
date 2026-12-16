#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include "cards/db/card_db.hpp"
#include "cards/effects/program.hpp"
#include "cards/text/card_text.hpp"
#include "text_check.hpp"

using nlohmann::json;
using pokebot::CardDB;
using pokebot::CardDef;
using pokebot::import::check_card_text;
using pokebot::import::TextCheck;

namespace {

    json pokemon(const json& effects, const std::string& damage_mod = "none", int damage = 30) {
        return json{{"id", "TST-1"},
                    {"name", "Testmon"},
                    {"kind", "pokemon"},
                    {"rules", json::array()},
                    {"stage", "basic"},
                    {"hp", 100},
                    {"types", {"fire"}},
                    {"weakness", nullptr},
                    {"resistance", nullptr},
                    {"retreat", 1},
                    {"abilities", json::array()},
                    {"attacks", {{{"name", "Hit"}, {"cost", {"fire"}}, {"damage", damage}, {"damage_mod", damage_mod}, {"text", "The real text."}, {"effects", effects}}}}};
    }

    json trainer(const std::string& kind, const json& effects, const json& requirements) {
        json card = {{"id", "TST-2"}, {"name", "Testcard"}, {"kind", "trainer"}, {"trainer_kind", kind}, {"rules", json::array()}, {"text", "The real text."}, {"effects", effects}};
        if (!requirements.empty()) {
            card["requires"] = requirements;
        }
        return card;
    }

    json ability(json fields) {
        json card = pokemon(json::array());
        card["attacks"] = json::array();
        fields["name"] = "Power";
        fields["text"] = "The real text.";
        if (!fields.contains("effects")) {
            fields["effects"] = json::array();
        }
        card["abilities"] = json::array({fields});
        return card;
    }

    json with(json card, const json& fields) {
        for (const auto& [key, value] : fields.items()) {
            card[key] = value;
        }
        return card;
    }

    json special_energy(const json& fields) {
        return with(json{{"id", "TST-3"},
                         {"name", "Test Energy"},
                         {"kind", "energy"},
                         {"energy_kind", "special"},
                         {"rules", json::array()},
                         {"provides", {"colorless"}},
                         {"text", "The real text."}},
                    fields);
    }

    CardDef compiled(const json& card) {
        CardDB db;
        db.add(card.get<CardDef>());
        return db.at(card.at("id").get<std::string>());
    }

    std::string attack_text(const json& effects, const std::string& damage_mod = "none", int damage = 30) {
        return pokebot::write_attack_text(compiled(pokemon(effects, damage_mod, damage)).attacks[0]);
    }

    std::string round_trip(const json& card) {
        std::string out;
        for (const TextCheck& check : check_card_text(compiled(card))) {
            if (check.result != "same") {
                out += "\n  " + check.label + ": " + check.result + " " + check.why + "\n    " + check.written;
            }
        }
        return out;
    }

} // namespace

TEST_CASE("attacks are written in the current sets' words", "[card_text]") {
    CHECK(attack_text(json::parse(R"([{"op": "draw", "count": 1}])")) == "Draw a card.");
    CHECK(attack_text(json::parse(R"([{"op": "search_deck", "count": 2, "reveal": true, "filter": {"kind": "energy", "basic": true, "type": "fire"}}])")) ==
          "Search your deck for up to 2 Basic {R} Energy cards, reveal them, and put them into your hand. Then, shuffle your deck.");
    CHECK(attack_text(json::parse(R"([{"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "damage"}, {"op": "special_condition", "condition": "paralyzed"}]}])")) ==
          "Flip a coin. If tails, this attack does nothing. Your opponent's Active Pokémon is now Paralyzed.");
    CHECK(attack_text(json::parse(R"([{"op": "set_damage", "per": 20, "for_each": {"of": "hand", "player": "opponent"}}, {"op": "damage"}])"), "times", 20) ==
          "This attack does 20 damage for each card in your opponent's hand.");
    CHECK(attack_text(json::parse(R"([{"op": "damage_to", "targets": 2, "on": "bench", "amount": 20}])")) == "This attack also does 20 damage to 2 of your opponent's Benched Pokémon. (Don't apply Weakness and Resistance for Benched Pokémon.)");
    CHECK(attack_text(json::parse(R"([{"op": "special_condition", "condition": "burned"}, {"op": "special_condition", "condition": "confused"}])")) ==
          "Your opponent's Active Pokémon is now Burned and Confused.");
    CHECK(pokebot::write_card_rules_text(compiled(trainer("item", json::parse(R"([{"op": "switch_active", "player": "opponent"}, {"op": "switch_active"}])"),
                                                          json::parse(R"([{"opponent_has_benched": true}])")))) ==
          "Switch in 1 of your opponent's Benched Pokémon to the Active Spot. If you do, switch your Active Pokémon with 1 of your Benched Pokémon.");
}

TEST_CASE("written attacks and Trainers read back as the effects they were written from", "[card_text]") {
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "draw", "count": 2}])"))).empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "search_deck", "count": 2, "reveal": true, "filter": {"kind": "energy", "basic": true, "type": "fire"}}])"))).empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "damage"}, {"op": "special_condition", "condition": "paralyzed"}]}])")))
              .empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "set_damage", "per": 20, "for_each": {"of": "hand", "player": "opponent"}}, {"op": "damage"}])"), "times", 20)).empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "damage_to", "targets": 2, "on": "bench", "amount": 20}])"))).empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "may", "effects": [{"op": "move_attached_energy", "count": 2, "to": "discard"}]},
                                             {"op": "if", "condition": {"moved_at_least": 1}, "then": [{"op": "add_damage", "amount": 60}]}, {"op": "damage"}])"),
                             "plus"))
              .empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "add_damage", "amount": 30}]}, {"op": "damage"}])"), "plus"))
              .empty());
    CHECK(round_trip(pokemon(json::parse(R"([{"op": "lasting", "effect": "cant_attack", "until": "your_next_turn"}])"))).empty());
    CHECK(round_trip(trainer("item", json::parse(R"([{"op": "discard_from_hand", "count": 2}, {"op": "search_deck", "count": 1, "filter": {"kind": "pokemon"}}])"),
                             json::parse(R"([{"hand_besides": 2}])")))
              .empty());
    CHECK(round_trip(trainer("supporter", json::parse(R"([{"op": "draw", "count": 3}])"), json::array())).empty());
    CHECK(round_trip(trainer("item", json::parse(R"([{"op": "switch_active", "player": "opponent"}, {"op": "switch_active"}])"), json::parse(R"([{"opponent_has_benched": true}])")))
              .empty());
    CHECK(round_trip(trainer("supporter", json::parse(R"([{"op": "switch_active", "filter": {"kind": "pokemon", "name_prefix": "Team Rocket's"}}, {"op": "switch_active", "player": "opponent"}])"),
                             json::parse(R"([{"active_is": {"kind": "pokemon", "name_prefix": "Team Rocket's"}}, {"bench_has": {"kind": "pokemon", "name_prefix": "Team Rocket's"}}])")))
              .empty());
    CHECK(round_trip(trainer("stadium", json::parse(R"([{"op": "search_deck", "count": 1, "to": "bench", "filter": {"kind": "pokemon", "stage": "basic"}}])"),
                             json::parse(R"([{"bench_not_full": true}])")))
              .empty());
}

TEST_CASE("Abilities, always-on effects, Stadiums and Special Energy read back as the effects they were written from", "[card_text]") {
    CHECK(round_trip(ability(json::parse(R"({"effects": [{"op": "draw", "count": 2}]})"))).empty());
    CHECK(round_trip(ability(json::parse(R"({"effects": [{"op": "discard_from_hand", "filter": {"kind": "energy", "basic": true}}, {"op": "draw", "count": 3}],
                                             "requires": [{"hand_has": {"kind": "energy", "basic": true}}]})")))
              .empty());
    CHECK(round_trip(ability(json::parse(R"({"once_per_turn": false, "effects": [{"op": "draw", "count": 1}]})"))).empty());
    CHECK(round_trip(ability(json::parse(R"({"trigger": "played_to_bench", "effects": [{"op": "may", "effects": [{"op": "draw", "count": 2}]}]})"))).empty());
    CHECK(round_trip(ability(json::parse(R"({"trigger": "damaged_by_attack", "once_per_turn": false, "effects": [{"op": "counters_to", "count": 3, "on": "active"}]})"))).empty());
    CHECK(round_trip(ability(json::parse(R"({"passive": [{"modify": "prevent_damage", "if_benched": true}, {"modify": "prevent_effects", "if_benched": true}]})"))).empty());
    CHECK(round_trip(ability(json::parse(R"({"passive": [{"modify": "damage_taken", "add": -30}]})"))).empty());
    CHECK(round_trip(with(trainer("tool", json::array(), json::array()), json::parse(R"({"passive": [{"modify": "max_hp", "add": 50}]})"))).empty());
    CHECK(round_trip(with(trainer("stadium", json::array(), json::array()), json::parse(R"({"passive": [{"modify": "retreat_cost", "set": 0, "applies_to": "yours", "filter": {"stage": "basic"}}]})")))
              .empty());
    CHECK(round_trip(special_energy(json::parse(R"({"provides_when": [{"holder": {"stage": "evolution"}, "provides": ["colorless", "colorless"]}]})"))).empty());
    CHECK(pokebot::write_card_rules_text(compiled(special_energy(json::parse(R"({"provides_when": [{"holder": {"stage": "evolution"}, "provides": ["colorless", "colorless"]}]})")))) ==
          "As long as this card is attached to a Pokémon, it provides {C} Energy. If this card is attached to an Evolution Pokémon, it provides {C}{C} Energy instead.");
}

TEST_CASE("the writer says what the decks' cards do, in their printed words", "[card_text]") {
    CHECK(attack_text(json::parse(R"([{"op": "counters_to", "on": "active", "per": 2, "for_each": {"of": "hand"}}])")) ==
          "Put 2 damage counters on your opponent's Active Pokémon for each card in your hand.");
    const json red_card = trainer("item", json::parse(R"([{"op": "hand_to_deck_bottom", "player": "opponent"},
                                                         {"op": "if", "condition": {"moved_at_least": 1}, "then": [{"op": "draw", "count": 3, "player": "opponent"}]}])"),
                                  json::parse(R"([{"opponent_prizes_at_most": 3}])"));
    CHECK(pokebot::write_card_rules_text(compiled(red_card)) ==
          "You can use this card only if your opponent has 3 or fewer Prize cards remaining. Your opponent shuffles their hand and puts it on the bottom of their deck. If they put any "
          "cards on the bottom of their deck in this way, they draw 3 cards.");
    CHECK(round_trip(red_card).empty());
    CHECK(pokebot::write_card_rules_text(compiled(trainer("supporter", json::parse(R"([{"op": "heal_to", "all": true, "target": {"mega": true}},
                                                                                   {"op": "if", "condition": {"moved_at_least": 1}, "then": [{"op": "target_energy_to_hand"}]}])"),
                                                          json::parse(R"([{"has_damaged": {"mega": true}}])")))) ==
          "Heal all damage from 1 of your Mega Evolution Pokémon ex. If you healed any damage in this way, put all Energy attached to that Pokémon into your hand.");
    const json chains = ability(json::parse(R"({"requires": [{"bench_has": {"kind": "pokemon", "type": "darkness"}}],
                                                "effects": [{"op": "switch_active", "filter": {"kind": "pokemon", "type": "darkness"}},
                                                            {"op": "special_condition", "condition": "poisoned", "player": "you"}]})"));
    CHECK(pokebot::write_card_text(compiled(chains))[0].text.find("The new Active Pokémon is now Poisoned.") != std::string::npos);
    CHECK(round_trip(chains).empty());
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"requires": [{"in_play_has": {"name": "Solrock"}}], "effects": [{"op": "draw", "count": 3}]})"))))[0].text ==
          "Once during your turn, if you have Solrock in play, you may draw 3 cards.");
    CHECK(pokebot::write_card_rules_text(compiled(with(trainer("tool", json::array(), json::array()),
                                                       json::parse(R"({"passive": [{"modify": "damage_dealt", "add": 30, "filter": {"rule_box": false}, "only_vs_ex": true}]})")))) ==
          "If the Pokémon this card is attached to doesn't have a Rule Box, attacks used by the Pokémon this card is attached to do 30 more damage to your opponent's Active Pokémon ex "
          "(before applying Weakness and Resistance).");
    CHECK(pokebot::write_card_rules_text(compiled(special_energy(json::parse(R"({"provides": ["grass"], "passive": [{"modify": "max_hp", "add": 20, "filter": {"type": "grass"}}]})")))) ==
          "As long as this card is attached to a Pokémon, it provides {G} Energy. The {G} Pokémon this card is attached to gets +20 HP.");
    CHECK(pokebot::write_card_rules_text(compiled(with(trainer("stadium", json::array(), json::array()), json::parse(R"({"passive": [{"modify": "prevent_bench_counters"}]})")))) ==
          "Prevent all damage counters from being placed on Benched Pokémon (both yours and your opponent's) by effects of attacks and Abilities from the opponent's Pokémon.");
    CHECK(pokebot::write_card_rules_text(compiled(with(trainer("stadium", json::array(), json::array()),
                                                       json::parse(R"({"passive": [{"modify": "special_condition_immune", "applies_to": "all", "if_energy_attached": true}]})")))) ==
          "Each Pokémon in play (both yours and your opponent's) that has any Energy attached recovers from all Special Conditions and can't be affected by any Special Conditions.");
}

TEST_CASE("batch 001's Supporters are written in their printed words: each player's hand to the bottom, and the top cards to the Bench or shuffled back", "[card_text]") {
    const json each_bottom = trainer("supporter", json::parse(R"([{"op": "hand_to_deck_bottom", "player": "each"}])"), json::array());
    CHECK(pokebot::write_card_rules_text(compiled(each_bottom)) == "Each player shuffles their hand and puts it on the bottom of their deck.");
    CHECK(round_trip(each_bottom).empty());

    const std::string lucian = pokebot::write_card_rules_text(compiled(trainer("supporter", json::parse(R"([{"op": "hand_to_deck_bottom", "player": "each"},
        {"op": "if", "condition": {"moved_at_least": 1}, "then": [{"op": "draw", "count": 3}]}])"),
                                                                               json::array())));
    CHECK(lucian == "Each player shuffles their hand and puts it on the bottom of their deck. If either player put any cards on the bottom of their deck in this way, draw 3 cards.");

    const std::string flips = pokebot::write_card_rules_text(compiled(trainer("supporter", json::parse(R"([{"op": "hand_to_deck_bottom", "player": "each"},
        {"op": "if", "condition": {"moved_at_least": 1}, "then": [
            {"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "draw", "count": 6}], "else": [{"op": "draw", "count": 3}]},
            {"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "draw", "count": 6, "player": "opponent"}],
                                   "else": [{"op": "draw", "count": 3, "player": "opponent"}]}]}])"),
                                                                              json::array())));
    CHECK(flips ==
          "Each player shuffles their hand and puts it on the bottom of their deck. If either player put any cards on the bottom of their deck in this way, flip a "
          "coin. If heads, draw 6 cards. If tails, draw 3 cards. Flip a coin. If heads, your opponent draws 6 cards. If tails, your opponent draws 3 cards.");

    const std::string hassel = pokebot::write_card_rules_text(
        compiled(trainer("supporter", json::parse(R"([{"op": "look_at_top", "count": 8, "take": 3, "up_to": true, "rest": "shuffle"}])"), json::array())));
    CHECK(hassel == "Look at the top 8 cards of your deck and put up to 3 of them into your hand. Shuffle the other cards back into your deck.");

    const std::string grimsley = pokebot::write_card_rules_text(compiled(trainer(
        "supporter", json::parse(R"([{"op": "look_at_top", "count": 7, "take": 1, "up_to": true, "to": "bench", "filter": {"kind": "pokemon", "stage": "basic", "type": "darkness"}}])"),
        json::array())));
    CHECK(grimsley.starts_with("Look at the top 7 cards of your deck and put a "));
    CHECK(grimsley.find(" you find there onto your Bench. Put the other cards on the bottom of your deck.") != std::string::npos);
    CHECK(grimsley.find("no text") == std::string::npos);
}

TEST_CASE(
    "batch 002's Items are written in their printed words: the top cards revealed, Trainers named by part of their name, cards shuffled back from "
    "the discard pile, a search that discards, and your own Active Pokemon",
    "[card_text]") {
    const auto item_text = [](const char* effects) {
        return pokebot::write_card_rules_text(compiled(trainer("item", json::parse(effects), json::array())));
    };
    CHECK(item_text(R"([{"op": "look_at_top", "count": 7, "take": 1, "up_to": true, "reveal": true, "filter": {"trainer": "supporter"}, "rest": "shuffle"}])") ==
          "Look at the top 7 cards of your deck. You may reveal a Supporter card you find there and put it into your hand. Shuffle the other cards back into your deck.");
    CHECK(item_text(R"([{"op": "look_at_top", "count": 4, "take": 4, "up_to": true, "reveal": true, "filter": {"trainer": "supporter"}, "rest": "shuffle"}])") ==
          "Look at the top 4 cards of your deck. You may reveal any number of Supporter cards you find there and put them into your hand. Shuffle the other cards back into "
          "your deck.");
    CHECK(item_text(R"([{"op": "search_deck", "count": 3, "reveal": true, "filter": {"trainer": "tool", "name_prefix": "Technical Machine"}}])") ==
          "Search your deck for up to 3 Pokémon Tool cards that have \"Technical Machine\" in their name, reveal them, and put them into your hand. Then, shuffle your deck.");
    CHECK(item_text(R"([{"op": "look_at_top", "count": 7, "take": 2, "reveal": true, "filter": {"trainer": "supporter"}}])").find("no text") != std::string::npos);
    CHECK(item_text(R"([{"op": "from_discard", "count": 5, "up_to": true, "to": "deck", "filter": {"kind": "energy", "basic": true}}, {"op": "shuffle_deck"}])") ==
          "Shuffle up to 5 Basic Energy cards from your discard pile into your deck.");
    CHECK(item_text(R"([{"op": "from_discard", "count": 5, "up_to": true, "to": "deck"}])").find("no text") != std::string::npos);
    const auto heal_text = [](const char* effects, const char* requirements) {
        return pokebot::write_card_rules_text(compiled(trainer("item", json::parse(effects), json::parse(requirements))));
    };
    CHECK(heal_text(R"([{"op": "heal_to", "on": "active", "amount": 60, "target": {"type": "dragon"}}])", R"([{"active_is": {"type": "dragon"}}, {"active_damaged": true}])") ==
          "Heal 60 damage from your Active {N} Pokémon.");
    CHECK(heal_text(R"([{"op": "heal_to", "amount": 150, "target": {"type": "psychic"}}])", R"([{"has_damaged": {"type": "psychic"}}])") ==
          "Heal 150 damage from 1 of your {P} Pokémon.");
    CHECK(heal_text(R"([{"op": "heal_to", "amount": 150, "target": {"type": "psychic"}}])", R"([{"has_damaged": true}])")
              .starts_with("You can use this card only if any of your Pokémon have damage counters on them."));
    CHECK(heal_text(R"([{"op": "if", "condition": {"active_is": {"name_prefix": "Arven's"}}, "then": [{"op": "heal_to", "on": "active", "amount": 100}],
        "else": [{"op": "heal_to", "on": "active", "amount": 30}]}])",
                    R"([{"active_damaged": true}])")
              .starts_with("You can use this card only if your Active Pokémon has damage counters on it. Heal 30 damage from your Active Pokémon."));
    CHECK(item_text(R"([{"op": "search_deck", "count": 5, "to": "discard"}])") == "Search your deck for up to 5 cards and discard them. Then, shuffle your deck.");
    CHECK(item_text(R"([{"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "counters_to", "count": 2}],
        "else": [{"op": "counters_to", "count": 2, "player": "you", "on": "active"}]}])") ==
          "Flip a coin. If heads, put 2 damage counters on 1 of your opponent's Pokémon. If tails, put 2 damage counters on your Active Pokémon.");
}

TEST_CASE("batch 003's Tools are written in their printed words, both Active Pokemon included", "[card_text]") {
    const auto tool_text = [](const char* passive) {
        return pokebot::write_card_rules_text(compiled(with(trainer("tool", json::array(), json::array()), json{{"passive", json::parse(passive)}})));
    };
    CHECK(tool_text(R"([{"modify": "max_hp", "add": 70, "filter": {"name_prefix": "Cynthia's"}}])") == "The Cynthia's Pokémon this card is attached to gets +70 HP.");
    CHECK(tool_text(R"([{"modify": "damage_dealt", "add": 50, "only_vs_ex": true}])") ==
          "Attacks used by the Pokémon this card is attached to do 50 more damage to your opponent's Active Pokémon ex (before applying Weakness and Resistance).");
    CHECK(tool_text(R"([{"modify": "damage_dealt", "add": 50, "filter": {"name": "Pikachu ex"}, "only_vs_ex": true}])") ==
          "Attacks used by the Pikachu ex this card is attached to do 50 more damage to your opponent's Active Pokémon ex (before applying Weakness and Resistance).");
    CHECK(tool_text(R"([{"modify": "retreat_cost", "add": 1, "applies_to": "all", "if_active": true, "target_active": true}])") ==
          "As long as the Pokémon this card is attached to is in the Active Spot, the Retreat Cost of both Active Pokémon is {C} more.");
}

TEST_CASE("Knock Out reactions are written in their printed words", "[card_text]") {
    const auto tool_text = [](const char* fields) {
        return pokebot::write_card_rules_text(compiled(with(trainer("tool", json::array(), json::array()), json::parse(fields))));
    };
    const auto ability_text = [](const char* fields) {
        return pokebot::write_card_text(compiled(ability(json::parse(fields))))[0].text;
    };
    CHECK(ability_text(R"({"passive": [{"modify": "survive_knock_out", "if_full_hp": true}]})") ==
          "If this Pokémon has full HP and would be Knocked Out by damage from an attack, it is not Knocked Out, and its remaining HP becomes 10.");
    CHECK(ability_text(R"({"passive": [{"modify": "survive_knock_out", "flip": true}]})") ==
          "If this Pokémon would be Knocked Out by damage from an attack, flip a coin. If heads, this Pokémon is not Knocked Out, and its remaining HP becomes 10.");
    CHECK(tool_text(R"({"passive": [{"modify": "survive_knock_out", "if_full_hp": true, "from_opponent": true, "discard": true}]})") ==
          "If the Pokémon this card is attached to has full HP and would be Knocked Out by damage from an attack from your opponent's Pokémon, it is not Knocked Out, "
          "and its remaining HP becomes 10. Then, discard this card.");
    CHECK(ability_text(R"({"trigger": "knocked_out_by_attack", "once_per_turn": false, "active_only": true, "effects": [{"op": "counters_to", "count": 6, "on": "active"}]})") ==
          "If this Pokémon is in the Active Spot and is Knocked Out by damage from an attack from your opponent's Pokémon, put 6 damage counters on the Attacking "
          "Pokémon.");
    CHECK(ability_text(R"({"trigger": "knocked_out_by_attack", "once_per_turn": false, "effects": [{"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1},
        "then": [{"op": "knock_out", "on": "active"}]}]})") ==
          "If this Pokémon is Knocked Out by damage from an attack from your opponent's Pokémon, flip a coin. If heads, the Attacking Pokémon is Knocked Out.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"stadium_in_play": true}, "then": [{"op": "add_damage", "amount": 140}]}, {"op": "damage"},
        {"op": "discard_stadium"}])"),
                      "plus", 120) == "If a Stadium is in play, this attack does 140 more damage. Then, discard that Stadium.");
    CHECK(attack_text(json::parse(R"([{"op": "attach_to", "from": "hand", "on": "active", "target": {"name_prefix": "Larry's"}, "filter": {"kind": "energy"}}])"), "none", 0) ==
          "Attach an Energy card from your hand to your Active Larry's Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "damage"}, {"op": "heal_self", "same_as_damage": true}])"), "none", 30) ==
          "Heal from this Pokémon the same amount of damage you did to your opponent's Active Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "damage"}, {"op": "may", "effects": [{"op": "move_energy", "player": "opponent", "on": "active", "to": "bench"}]}])"), "none", 30) ==
          "You may move an Energy from your opponent's Active Pokémon to 1 of their Benched Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "opponent_discards", "count": 2}])"), "none", 0) == "Your opponent discards 2 cards from their hand.");
    CHECK(attack_text(json::parse(R"([{"op": "damage"}, {"op": "damage_to", "each": true, "on": "bench", "player": "each", "amount": 20}])"), "none", 20) ==
          "This attack also does 20 damage to each Benched Pokémon (both yours and your opponent's). (Don't apply Weakness and Resistance for Benched Pokémon.)");
    CHECK(attack_text(json::parse(R"([{"op": "discard_random", "to": "deck"}])"), "none", 0) ==
          "Choose a random card from your opponent's hand. Your opponent reveals that card and shuffles it into their deck.");
    CHECK(attack_text(json::parse(R"([{"op": "look_at_top", "to": "discard", "up_to": true, "rest": "top"}])"), "none", 0) ==
          "Look at the top card of your deck. You may discard that card.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"count_at_least": {"of": "energy_in_play", "filter": {"type": "fire"}, "at_least": 4}}, "then": [{"op": "add_damage", "amount": 90}]}, {"op": "damage"}])"),
                      "plus", 30) == "If you have at least 4 {R} Energy in play, this attack does 90 more damage.");
    CHECK(attack_text(json::parse(R"([{"op": "opponent_discards"}, {"op": "if", "condition": {"self_evolved_from": "Salandit"}, "then": [{"op": "opponent_discards", "count": 2}]}])"),
                      "none", 0) == "Your opponent discards a card from their hand. If this Pokémon evolved from Salandit during this turn, your opponent discards 2 more cards.");
    CHECK(attack_text(json::parse(R"([{"op": "move_attached_energy", "to": "bench"}])"), "none", 0) ==
          "Move an Energy from this Pokémon to 1 of your Benched Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"self_evolved_from": "Wattrel"}, "then": [{"op": "add_damage", "amount": 90}]}, {"op": "damage"}])"),
                      "plus", 30) == "If this Pokémon evolved from Wattrel during this turn, this attack does 90 more damage.");
    CHECK(attack_text(json::parse(R"([{"op": "switch_active", "player": "opponent", "filter": {"hp_left_at_most": 90}}])"), "none", 0) ==
          "Switch in 1 of your opponent's Benched Pokémon that has 90 HP or less remaining to the Active Spot.");
    CHECK(attack_text(json::parse(R"([{"op": "counters_to", "until_hp": 50, "on": "active"}])"), "none", 0) ==
          "Put damage counters on your opponent's Active Pokémon until its remaining HP is 50.");
    CHECK(attack_text(json::parse(R"([{"op": "knock_out", "target": {"damage_counters": 6}}])"), "none", 0) ==
          "Knock Out 1 of your opponent's Pokémon that has exactly 6 damage counters on it.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"opponent_active_is": {"has_special_energy": true}}, "then": [{"op": "knock_out", "on": "active"}]}])"),
                      "none", 0) == "If your opponent's Active Pokémon has any Special Energy attached, it is Knocked Out.");
    CHECK(tool_text(R"({"trigger": "knocked_out_by_attack", "effects": [{"op": "search_deck", "count": 3}]})") ==
          "If the Pokémon this card is attached to is Knocked Out by damage from an attack from your opponent's Pokémon, search your deck for up to 3 cards and put "
          "them into your hand. Then, shuffle your deck.");
}

TEST_CASE("attack cost changes are written in their printed words", "[card_text]") {
    const auto tool_text = [](const char* passive) {
        return pokebot::write_card_rules_text(compiled(with(trainer("tool", json::array(), json::array()), json{{"passive", json::parse(passive)}})));
    };
    const auto ability_text = [](const char* passive) {
        return pokebot::write_card_text(compiled(ability(json{{"passive", json::parse(passive)}})))[0].text;
    };
    CHECK(tool_text(R"([{"modify": "attack_cost", "add": -1, "if": [{"more_prizes_than_opponent": true}]}])") ==
          "If you have more Prize cards remaining than your opponent, attacks used by the Pokémon this card is attached to cost {C} less.");
    CHECK(tool_text(R"([{"modify": "attack_cost", "add": -1, "filter": {"name_prefix": "Hop's"}}, {"modify": "damage_dealt", "add": 30, "filter": {"name_prefix": "Hop's"}}])") ==
          "Attacks used by the Hop's Pokémon this card is attached to cost {C} less and do 30 more damage to your opponent's Active Pokémon (before applying Weakness and "
          "Resistance).");
    CHECK(tool_text(R"([{"modify": "attack_cost", "less_any": 1, "filter": {"tera": true}}])") ==
          "When the Tera Pokémon this card is attached to uses an attack, that attack costs 1 Energy less. (The Energy can be of any type.)");
    CHECK(pokebot::write_card_rules_text(compiled(with(trainer("stadium", json::array(), json::array()),
                                                       json::parse(R"({"passive": [{"modify": "attack_cost", "add": 1, "applies_to": "all", "filter": {"tera": true}}]})")))) ==
          "Attacks used by each Tera Pokémon in play (both yours and your opponent's) cost {C} more.");
    CHECK(ability_text(R"([{"modify": "attack_cost", "per": -1, "for_each": {"of": "discard", "filter": {"kind": "trainer", "name": "Kofu"}}}])") ==
          "Attacks used by this Pokémon cost {C} less for each Kofu card in your discard pile.");
    CHECK(ability_text(R"([{"modify": "attack_cost", "attack": "Blood Moon", "per": -1, "for_each": {"of": "prizes_taken", "player": "opponent"}}])") ==
          "Blood Moon used by this Pokémon costs {C} less for each Prize card your opponent has taken.");
    CHECK(ability_text(R"([{"modify": "attack_cost", "ignore": "colorless", "if": [{"in_play_has": {"name": "Tornadus"}}, {"in_play_has": {"name": "Thundurus"}},
        {"in_play_has": {"name": "Landorus"}}, {"in_play_has": {"name": "Enamorus"}}]}])") ==
          "If you have Tornadus, Thundurus, Landorus, and Enamorus in play, ignore all Colorless Energy in the costs of attacks used by this Pokémon.");
    CHECK(ability_text(R"([{"modify": "attack_cost", "attack": "Frightening Howl", "ignore": "all", "if": [{"hands_equal": true}]}])") ==
          "If you have the same number of cards in your hand as your opponent, ignore all Energy in the cost of Frightening Howl used by this Pokémon.");
    CHECK(ability_text(R"([{"modify": "attack_cost", "attack": "Double-Edge", "cost": ["psychic"], "if": [{"in_play_has": {"tera": true}}]}])") ==
          "If you have any Tera Pokémon in play, this Pokémon can use the Double-Edge attack for {P}.");
    CHECK(ability_text(R"([{"modify": "retreat_cost", "set": 0, "if": [{"self_no_energy": true}]}])") == "If this Pokémon has no Energy attached, it has no Retreat Cost.");
    CHECK(ability_text(R"([{"modify": "retreat_cost", "set": 0, "if": [{"opponent_in_play_has": {"rule_box": true}}]}])") ==
          "If your opponent has any Pokémon ex in play, this Pokémon has no Retreat Cost.");
    CHECK(ability_text(R"([{"modify": "retreat_cost", "set": 0, "applies_to": "yours", "if": [{"self_has_energy": {"type": "metal"}}]}])") ==
          "All of your Pokémon that have {M} Energy attached have no Retreat Cost.");
    CHECK(ability_text(R"([{"modify": "retreat_cost", "add": 1, "applies_to": "opponents", "target_active": true, "filter": {"stage": "evolution"}}])") ==
          "Your opponent's Active Evolution Pokémon's Retreat Cost is {C} more.");
    CHECK(tool_text(R"([{"modify": "retreat_cost", "add": -1}, {"modify": "retreat_cost", "set": 0, "if": [{"self_hp_at_most": 30}]}])") ==
          "The Retreat Cost of the Pokémon this card is attached to is {C} less. If that Pokémon's remaining HP is 30 or less, it has no Retreat Cost.");
    CHECK(attack_text(json::parse(R"([{"op": "set_damage", "per": 30, "for_each": {"of": "retreat_cost", "player": "opponent"}}, {"op": "damage"}])"), "times", 30) ==
          "This attack does 30 damage for each {C} in your opponent's Active Pokémon's Retreat Cost.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"opponent_retreat_at_least": 2}, "then": [{"op": "add_damage", "amount": 110}]}, {"op": "damage"}])"), "plus", 110) ==
          "If the Retreat Cost of your opponent's Active Pokémon is {C}{C} or more, this attack does 110 more damage.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"supporter_played": {"name_prefix": "Team Rocket"}}, "then": [{"op": "add_damage", "amount": 100}]}, {"op": "damage"}])"),
                      "plus", 120) == "If you played a Supporter card that has \"Team Rocket\" in its name from your hand during this turn, this attack does 100 more damage.");
    CHECK(pokebot::write_card_rules_text(compiled(with(trainer("stadium", json::array(), json::array()),
                                                       json::parse(R"({"requires": [{"supporter_played": {}}], "effects": [{"op": "draw", "count": 2}]})")))) ==
          "Once during each player's turn, if they played a Supporter card from their hand this turn, they may draw 2 cards.");
    CHECK(attack_text(json::parse(R"([{"op": "set_damage", "per": 30, "for_each": {"of": "in_play", "filter": {"ancient": true}}}, {"op": "damage"}])"), "times", 30) ==
          "This attack does 30 damage for each of your Ancient Pokémon in play.");
    CHECK(attack_text(json::parse(R"([{"op": "add_damage", "per": 10, "for_each": {"of": "discard", "filter": {"ancient": true}}}, {"op": "damage"}])"), "plus", 70) ==
          "This attack does 10 more damage for each Ancient card in your discard pile.");
    CHECK(attack_text(json::parse(R"([{"op": "add_damage", "per": 40, "for_each": {"of": "benched", "filter": {"stage": "stage2"}}}, {"op": "damage"}])"), "plus", 180) ==
          "This attack does 40 more damage for each Stage 2 Pokémon on your Bench.");
    CHECK(attack_text(json::parse(R"([{"op": "add_damage", "per": 80, "for_each": {"of": "benched", "filter": {"name": "Charjabug"}}}, {"op": "damage"}])"), "plus", 120) ==
          "This attack does 80 more damage for each of your Benched Charjabug.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"bench_has": {"name_has": "Nidoking"}}, "then": [{"op": "add_damage", "amount": 120}]}, {"op": "damage"}])"), "plus", 60) ==
          "If a Pokémon that has \"Nidoking\" in its name is on your Bench, this attack does 120 more damage.");
    CHECK(attack_text(json::parse(R"([{"op": "set_damage", "per": 40, "for_each": {"of": "in_play", "player": "each", "filter": {"any_of": [{"name_has": "Koffing"}, {"name_has": "Weezing"}]}}}, {"op": "damage"}])"),
                      "times", 40) == "This attack does 40 damage for each Pokémon in play that has \"Koffing\" or \"Weezing\" in its name (both yours and your opponent's).");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"opponent_in_play_has": {"future": true}}, "then": [{"op": "add_damage", "amount": 120}]}, {"op": "damage"}])"), "plus", 20) ==
          "If your opponent has any Future Pokémon in play, this attack does 120 more damage.");
    CHECK(attack_text(json::parse(R"([{"op": "discard_deck_top", "count": 1, "player": "opponent"}, {"op": "if", "condition": {"supporter_played": {"ancient": true}},
                                    "then": [{"op": "discard_deck_top", "count": 3, "player": "opponent"}]}])"),
                      "none", 0) ==
          "Discard the top card of your opponent's deck. If you played an Ancient Supporter card from your hand during this turn, discard 3 more cards in "
          "this way.");
    json card = pokemon(json::array(), "none", 130);
    card["attacks"][0]["cost_change"] = json::parse(R"([{"modify": "attack_cost", "cost": ["darkness"], "if": [{"self_damaged": true}]}])");
    CHECK(pokebot::write_attack_text(compiled(card).attacks[0]) == "If this Pokémon has any damage counters on it, this attack can be used for {D}.");
    card["attacks"][0]["cost_change"] = json::parse(R"([{"modify": "attack_cost", "ignore": "all", "if": [{"self_affected": true}]}])");
    CHECK(pokebot::write_attack_text(compiled(card).attacks[0]) == "If this Pokémon is affected by a Special Condition, ignore all Energy in this attack's cost.");
}

TEST_CASE("batch 004's Stadiums are written in their printed words: a discard in order to, the shuffle on its own, and Hop's Pokemon on both sides",
          "[card_text]") {
    const auto stadium_text = [](const json& fields) {
        return pokebot::write_card_rules_text(compiled(with(trainer("stadium", json::array(), json::array()), fields)));
    };
    CHECK(stadium_text(json::parse(R"({"requires": [{"hand_besides": 2}], "effects": [{"op": "discard_from_hand", "count": 2}, {"op": "draw", "count": 1}]})")) ==
          "Once during each player's turn, that player may discard 2 cards from their hand in order to draw a card.");
    CHECK(stadium_text(json::parse(R"({"effects": [{"op": "search_deck", "count": 1, "reveal": true, "filter": {"kind": "pokemon", "name_prefix": "Marnie's"}}]})")) ==
          "Once during each player's turn, that player may search their deck for a Marnie's Pokémon, reveal it, and put it into their hand. Then, that player shuffles "
          "their deck.");
    CHECK(stadium_text(json::parse(R"({"passive": [{"modify": "damage_dealt", "add": 30, "applies_to": "all", "filter": {"name_prefix": "Hop's"}}]})")) ==
          "Attacks used by Hop's Pokémon (both yours and your opponent's) do 30 more damage to the opponent's Active Pokémon (before applying Weakness and Resistance).");
}

TEST_CASE("batch 005's Special Energy is written in its printed words, prevention on the Bench included", "[card_text]") {
    const auto energy_text = [](const char* fields) {
        return pokebot::write_card_rules_text(compiled(special_energy(json::parse(fields))));
    };
    CHECK(energy_text(R"({"provides": ["darkness"], "passive": [{"modify": "prevent_damage", "filter": {"type": "darkness"}, "if_benched": true}]})") ==
          "As long as this card is attached to a Pokémon, it provides {D} Energy. As long as the {D} Pokémon this card is attached to is on your Bench, prevent all "
          "damage done to it by attacks from your opponent's Pokémon.");
    CHECK(energy_text(R"({"provides": ["lightning"], "passive": [{"modify": "damage_dealt", "add": 20, "filter": {"type": "lightning"}}]})") ==
          "As long as this card is attached to a Pokémon, it provides {L} Energy. Attacks used by the {L} Pokémon this card is attached to do 20 more damage to your "
          "opponent's Active Pokémon (before applying Weakness and Resistance).");
    CHECK(energy_text(R"({"provides": ["metal"], "passive": [{"modify": "retreat_cost", "set": 0, "filter": {"type": "metal"}}]})") ==
          "As long as this card is attached to a Pokémon, it provides {M} Energy. The {M} Pokémon this card is attached to has no Retreat Cost.");
}

TEST_CASE("batch 006's Pokemon are written in their printed words: Energy from the hand to a Benched Pokemon, and from the deck to each one", "[card_text]") {
    CHECK(attack_text(json::parse(R"([{"op": "attach_to", "from": "deck", "on": "bench", "targets": 5, "count": 1, "up_to": true,
        "filter": {"kind": "energy", "basic": true, "type": "psychic"}}])")) ==
          "For each of your Benched Pokémon, search your deck for a Basic {P} Energy card and attach it to that Pokémon. Then, shuffle your deck.");
    CHECK(attack_text(json::parse(R"([{"op": "attach_to", "from": "hand", "on": "bench", "target": {"type": "fire"}, "count": 1,
        "filter": {"kind": "energy", "basic": true, "type": "fire"}}])")) == "Attach a Basic {R} Energy card from your hand to 1 of your Benched {R} Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "set_damage", "per": 30, "for_each": {"of": "energy_in_play", "player": "each"}}, {"op": "damage"}])"), "times", 30) ==
          "This attack does 30 damage for each Energy attached to all Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"hand_besides_at_most": 0}, "then": [{"op": "add_damage", "amount": 160}]}, {"op": "damage"}])"), "plus", 50) ==
          "If you have no cards in your hand, this attack does 160 more damage.");
    const json moltres = ability(json::parse(R"({"requires": [{"in_play_has": {"name": "Articuno"}}, {"in_play_has": {"name": "Zapdos"}},
        {"hand_has": {"kind": "energy", "basic": true, "type": "fire"}}], "effects": [{"op": "attach_from_hand", "count": 1, "filter": {"kind": "energy", "basic": true, "type": "fire"}}]})"));
    CHECK(pokebot::write_card_text(compiled(moltres))[0].text ==
          "Once during your turn, if you have Articuno and Zapdos in play, you may attach a Basic {R} Energy card from your hand to this Pokémon.");
    CHECK(round_trip(moltres).empty());
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"active_only": true, "effects": [{"op": "search_to_top", "count": 1}]})"))))[0].text ==
          "Once during your turn, if this Pokémon is in the Active Spot, you may search your deck for a card. Shuffle your deck, then put that card on top of it.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"once_per_turn": false, "requires": [{"in_play_has": {"type": "fire", "mega": true}}],
        "effects": [{"op": "attach_to", "from": "hand", "on": "bench", "target": {"type": "fire"}, "count": 1, "filter": {"kind": "energy", "basic": true, "type": "fire"}}]})"))))[0]
              .text.starts_with("As often as you like during your turn, if you have any "));
}

TEST_CASE("batch 007's Pokemon are written in their printed words: searches that attach, Bench from the discard pile, stronger Poison and costs", "[card_text]") {
    CHECK(attack_text(json::parse(R"([{"op": "search_deck", "count": 1, "to": "self", "filter": {"kind": "energy", "basic": true, "type": "metal"}}])")) ==
          "Search your deck for a Basic {M} Energy card and attach it to this Pokémon. Then, shuffle your deck.");
    CHECK(attack_text(json::parse(R"([{"op": "from_discard", "count": 3, "up_to": true, "to": "bench", "filter": {"kind": "pokemon", "type": "water"}}])")) ==
          "Put up to 3 {W} Pokémon from your discard pile onto your Bench.");
    CHECK(attack_text(json::parse(R"([{"op": "special_condition", "condition": "poisoned", "count": 8}])")) ==
          "Your opponent's Active Pokémon is now Poisoned. During Pokémon Checkup, put 8 damage counters on that Pokémon instead of 1.");
    CHECK(attack_text(json::parse(R"([{"op": "set_damage", "per": 30, "for_each": {"of": "discard", "filter": {"kind": "energy", "basic": true, "type": "fire"}}}, {"op": "damage"},
        {"op": "from_discard", "count": 60, "to": "deck", "filter": {"kind": "energy", "basic": true, "type": "fire"}}, {"op": "shuffle_deck"}])"),
                      "times", 30) ==
          "This attack does 30 damage for each Basic {R} Energy card in your discard pile. Then, shuffle those cards into your deck.");
    CHECK(attack_text(json::parse(R"([{"op": "add_damage", "per": 50, "for_each": {"of": "in_play", "player": "opponent", "filter": {"has_any_ability": true}}}, {"op": "damage"}])"), "plus", 10) ==
          "This attack does 50 more damage for each of your opponent's Pokémon in play that has an Ability.");
    const std::string drift = R"({"any_of": [{"kind": "pokemon", "name": "Drifloon"}, {"kind": "pokemon", "name": "Drifblim"}]})";
    CHECK(attack_text(json::parse(R"([{"op": "set_damage", "per": 50, "for_each": {"of": "in_play", "filter": )" + drift + R"(}}, {"op": "damage"},
        {"op": "damage_to", "player": "you", "each": true, "amount": 30, "target": )" +
                                  drift + "}]"),
                      "times", 50) ==
          "This attack does 50 damage for each of your Drifloon and Drifblim in play. This attack also does 30 damage to each of your Drifloon and Drifblim. (Don't apply Weakness and Resistance for Benched Pokémon.)");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"active_only": true, "effects": [{"op": "look_at_top", "count": 6, "take": 1, "reveal": true,
        "filter": {"trainer": "supporter"}, "rest": "shuffle"}]})"))))[0]
              .text ==
          "Once during your turn, if this Pokémon is in the Active Spot, you may look at the top 6 cards of your deck, reveal a Supporter card you find there, and put it "
          "into your hand. Shuffle the other cards back into your deck.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"requires": [{"self_has_energy": {"kind": "energy", "basic": true, "type": "lightning"}}],
        "effects": [{"op": "move_attached_energy", "count": 1, "to": "discard", "filter": {"kind": "energy", "basic": true, "type": "lightning"}}, {"op": "draw", "until": 6}]})"))))[0]
              .text == "You must discard a Basic {L} Energy from this Pokémon in order to use this Ability. Once during your turn, you may draw cards until you have 6 cards in your hand.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"trigger": "evolved", "requires": [{"in_play_has": {"tera": true}}],
        "effects": [{"op": "may", "effects": [{"op": "search_deck", "count": 2, "reveal": true, "filter": {"kind": "trainer"}}]}]})"))))[0]
              .text ==
          "Once during your turn, when you play this Pokémon from your hand to evolve 1 of your Pokémon, if you have any Tera Pokémon in play, you may search your "
          "deck for up to 2 Trainer cards, reveal them, and put them into your hand. Then, shuffle your deck.");
}

TEST_CASE("batch 008's Pokemon are written in their printed words: each Pokemon ex, discarding all then damage, the Bench from the top, and an empty hand", "[card_text]") {
    CHECK(attack_text(json::parse(R"([{"op": "damage_to", "each": true, "amount": 50, "target": {"rule_box": true}}])"), "none", 0) ==
          "This attack does 50 damage to each of your opponent's Pokémon ex. (Don't apply Weakness and Resistance for Benched Pokémon.)");
    CHECK(attack_text(json::parse(R"([{"op": "move_attached_energy", "count": 60, "to": "discard", "filter": {"kind": "energy", "type": "lightning"}}, {"op": "damage_to", "amount": 90}])"),
                      "none", 0) == "Discard all {L} Energy from this Pokémon, and this attack does 90 damage to 1 of your opponent's Pokémon. (Don't apply Weakness and Resistance for Benched Pokémon.)");
    CHECK(attack_text(json::parse(R"([{"op": "look_at_top", "count": 9, "take": 9, "up_to": true, "to": "bench", "filter": {"kind": "pokemon"}, "rest": "shuffle"}])")) ==
          "Look at the top 9 cards of your deck, and you may put any number of Pokémon you find there onto your Bench. Shuffle the other cards back into your deck.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"passive": [{"modify": "retreat_cost", "applies_to": "yours", "add": -2, "if_benched": true, "target_active": true}]})"))))[0]
              .text == "As long as this Pokémon is on your Bench, your Active Pokémon's Retreat Cost is {C}{C} less.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"trigger": "damaged_by_attack", "once_per_turn": false,
        "effects": [{"op": "counters_to", "on": "active", "per": 3, "for_each": {"of": "self_energy", "filter": {"type": "grass"}}}]})"))))[0]
              .text.ends_with("put 3 damage counters on the Attacking Pokémon for each {G} Energy attached to this Pokémon."));
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"requires": [{"hand_besides_at_most": 0}], "effects": [{"op": "search_deck", "count": 1, "reveal": true,
        "filter": {"trainer": "supporter"}}]})"))))[0]
              .text.starts_with("Once during your turn, if you have no cards in your hand, you may search your deck for a Supporter card"));
    CHECK(attack_text(json::parse(R"([{"op": "from_discard", "count": 2, "up_to": true, "to": "self", "filter": {"kind": "energy", "basic": true, "type": "water"}}])")) ==
          "Attach up to 2 Basic {W} Energy cards from your discard pile to this Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "set_damage", "per": 40, "for_each": {"of": "tools_in_play", "player": "each"}}, {"op": "damage"}])"), "times", 40) ==
          "This attack does 40 damage for each Pokémon Tool attached to all Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "damage_to", "player": "you", "on": "bench", "amount": 40}])"), "none", 120) ==
          "This attack also does 40 damage to 1 of your Benched Pokémon. (Don't apply Weakness and Resistance for Benched Pokémon.)");
    CHECK(attack_text(json::parse(R"([{"op": "damage_to", "on": "bench", "amount": 210, "target": {"rule_box": true}}])"), "none", 0) ==
          "This attack does 210 damage to 1 of your opponent's Benched Pokémon ex. (Don't apply Weakness and Resistance for Benched Pokémon.)");
    CHECK(attack_text(json::parse(R"([{"op": "discard_all_attached_energy"}, {"op": "damage_to", "on": "bench", "amount": 210, "target": {"rule_box": true}}])"), "none", 0) ==
          "Discard all Energy from this Pokémon, and this attack does 210 damage to 1 of your opponent's Benched Pokémon ex. (Don't apply Weakness and Resistance for Benched Pokémon.)");
    CHECK(attack_text(json::parse(R"([{"op": "ignore_weakness"}, {"op": "ignore_resistance"}, {"op": "if", "condition": {"opponent_active_is": {"rule_box": true}}, "then": [{"op": "damage"}]}])"),
                      "none", 90)
              .starts_with("If your opponent's Active Pokémon isn't a Pokémon ex, this attack does nothing."));
    CHECK(attack_text(json::parse(R"([{"op": "flip_coins", "for_each": {"of": "in_play", "filter": {"type": "darkness"}}}, {"op": "set_damage", "per": 60, "for_each": {"of": "heads"}}, {"op": "damage"}])"),
                      "times", 60) == "Flip a coin for each {D} Pokémon you have in play. This attack does 60 damage for each heads.");
    CHECK(attack_text(json::parse(R"([{"op": "damage"}, {"op": "flip_coins", "count": 2}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [], "else": [{"op": "damage_self", "amount": 90}]}])"),
                      "none", 90) == "Flip 2 coins. If both of them are tails, this Pokémon also does 90 damage to itself.");
    CHECK(attack_text(json::parse(R"([{"op": "add_damage", "per": 60, "for_each": {"of": "discard", "filter": {"kind": "trainer", "name": "Ethan's Adventure"}}}, {"op": "damage"}])"), "plus",
                      40) == "This attack does 60 more damage for each Ethan's Adventure card in your discard pile.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"passive": [{"modify": "damage_dealt", "applies_to": "yours", "add": 20, "filter": {"any_of": [{"type": "grass"}, {"type": "fire"}]}}]})"))))[0]
              .text == "Attacks used by your {G} Pokémon and {R} Pokémon do 20 more damage to your opponent's Active Pokémon (before applying Weakness and Resistance).");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"once_per_turn": false, "effects": [{"op": "draw", "count": 1}]})"))))[0].text ==
          "As often as you like during your turn, you may draw a card.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"passive": [{"modify": "damage_taken", "applies_to": "yours", "add": -10}]})"))))[0].text ==
          "All of your Pokémon take 10 less damage from attacks from your opponent's Pokémon (after applying Weakness and Resistance).");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"active_only": true, "effects": [{"op": "special_condition", "condition": "asleep"}]})"))))[0].text ==
          "Once during your turn, if this Pokémon is in the Active Spot, you may make your opponent's Active Pokémon Asleep.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"passive": [{"modify": "prevent_effects"}]})"))))[0].text ==
          "Prevent all effects of attacks used by your opponent's Pokémon done to this Pokémon. (Damage is not an effect.)");
    CHECK(attack_text(json::parse(R"([{"op": "damage"}, {"op": "if", "condition": {"opponent_active_is": {"type": "dragon"}}, "then": [{"op": "special_condition", "condition": "paralyzed"}]}])"),
                      "none", 90) == "If your opponent's Active Pokémon is a {N} Pokémon, it is now Paralyzed.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"opponent_active_is": {"rule_box": true}}, "then": [{"op": "discard_target_energy", "on": "active"}]}])")) ==
          "Discard an Energy from your opponent's Active Pokémon ex.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"opponent_active_has": "burned"}, "then": [{"op": "damage"}]}])"), "none", 180) ==
          "If your opponent's Active Pokémon isn't Burned, this attack does nothing.");
    CHECK(attack_text(json::parse(R"([{"op": "evolve_from_deck", "on": "self"}])")) ==
          "Search your deck for a card that evolves from this Pokémon and put it onto this Pokémon to evolve it. Then, shuffle your deck.");
    CHECK(attack_text(json::parse(R"([{"op": "evolve_from_deck"}])")) ==
          "Search your deck for a card that evolves from 1 of your Pokémon and put it onto that Pokémon to evolve it. Then, shuffle your deck.");
    CHECK(attack_text(json::parse(R"([{"op": "evolve_from_deck", "each": true, "on": "bench"}])")) ==
          "For each of your Benched Pokémon, search your deck for a card that evolves from that Pokémon and put it onto that Pokémon to evolve it. Then, shuffle "
          "your deck.");
    CHECK(attack_text(json::parse(R"([{"op": "evolve_from_deck", "targets": 2, "up_to": true, "target": {"type": "darkness"}}])")) ==
          "Choose up to 2 of your {D} Pokémon. For each of those Pokémon, search your deck for a card that evolves from that Pokémon and put it onto that Pokémon to "
          "evolve it. Then, shuffle your deck.");
    CHECK(attack_text(json::parse(R"([{"op": "knock_out", "on": "both_active"}])"), "none", 0) == "Both Active Pokémon are Knocked Out.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"opponent_active_is": {"stage": "basic"}}, "then": [{"op": "knock_out", "on": "active"}]}])"), "none", 0) ==
          "If your opponent's Active Pokémon is a Basic Pokémon, it is Knocked Out.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"opponent_active_has": "any"}, "then": [{"op": "knock_out", "on": "active"}]}])"), "none", 0) ==
          "If your opponent's Active Pokémon is affected by a Special Condition, it is Knocked Out.");
    CHECK(attack_text(json::parse(R"([{"op": "damage_self", "amount": 100}, {"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1},
        "then": [{"op": "knock_out", "on": "active"}]}])"),
                      "none", 0) == "This Pokémon does 100 damage to itself. Flip a coin. If heads, your opponent's Active Pokémon is Knocked Out.");
    CHECK(attack_text(json::parse(R"([{"op": "flip_coins", "count": 3}, {"op": "if", "condition": {"heads_at_least": 3}, "then": [{"op": "knock_out"}]}])"), "none", 0) ==
          "Flip 3 coins. If all of them are heads, Knock Out 1 of your opponent's Pokémon.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"effects": [{"op": "counters_to", "count": 5}, {"op": "knock_out", "on": "self"}]})"))))[0].text ==
          "Once during your turn, you may put 5 damage counters on 1 of your opponent's Pokémon. If you use this Ability, this Pokémon is Knocked Out.");
    CHECK(attack_text(json::parse(R"([{"op": "reveal_hand"}])"), "none", 0) == "Your opponent reveals their hand.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"effects": [{"op": "from_opponent_hand", "to": "bench", "filter": {"kind": "pokemon", "stage": "basic"}}]})"))))[0].text ==
          "Once during your turn, you may use this Ability. Your opponent reveals their hand, and you put a Basic Pokémon you find there onto their Bench.");
    CHECK(attack_text(json::parse(R"([{"op": "from_opponent_hand", "count": 2, "up_to": true, "filter": {"trainer": "item"}}])"), "none", 0) ==
          "Your opponent reveals their hand, and you discard up to 2 Item cards you find there.");
    CHECK(attack_text(json::parse(R"([{"op": "from_opponent_hand", "to": "deck_bottom", "filter": {"kind": "energy"}}])"), "none", 0) ==
          "Your opponent reveals their hand, and you choose an Energy card you find there and put it on the bottom of their deck.");
    CHECK(attack_text(json::parse(R"([{"op": "from_opponent_hand", "all": true, "filter": {"any_of": [{"trainer": "item"}, {"trainer": "tool"}]}}])"), "none", 0) ==
          "Your opponent reveals their hand, and you discard all Item cards and Pokémon Tool cards you find there.");
    CHECK(attack_text(json::parse(R"([{"op": "from_opponent_hand", "to": "bench", "count": 2, "up_to": true, "filter": {"kind": "pokemon", "stage": "basic"}}])"), "none", 0) ==
          "Your opponent reveals their hand, and you put up to 2 Basic Pokémon you find there onto their Bench.");
    CHECK(attack_text(json::parse(R"([{"op": "reveal_hand"}, {"op": "set_damage", "per": 80, "for_each": {"of": "hand", "player": "opponent", "filter": {"kind": "energy"}}},
        {"op": "damage"}])"),
                      "times", 80) == "Your opponent reveals their hand. This attack does 80 damage for each Energy card you find there.");
    CHECK(attack_text(json::parse(R"([{"op": "shuffle_hand_into_deck"}, {"op": "draw", "for_each": {"of": "hand", "player": "opponent"}}])"), "none", 0) ==
          "Shuffle your hand into your deck. Then, draw a card for each card in your opponent's hand.");
    CHECK(attack_text(json::parse(R"([{"op": "set_damage", "per": 70, "for_each": {"of": "self_energy", "filter": {"special": true}}}, {"op": "damage"}])"), "times", 70) ==
          "This attack does 70 damage for each Special Energy card attached to this Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "may", "effects": [{"op": "move_attached_energy", "count": 60, "to": "hand"}, {"op": "add_damage", "amount": 80}]}, {"op": "damage"}])"), "plus",
                      80) == "You may put all Energy attached to this Pokémon into your hand to have this attack do 80 more damage.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"requires": [{"hand_besides": 2}], "effects": [{"op": "discard_from_hand", "count": 2}, {"op": "draw", "count": 1}]})"))))[0]
              .text.starts_with("Once during your turn, you may discard 2 cards from your hand in order to use this Ability."));
    CHECK(attack_text(json::parse(R"([{"op": "damage"}, {"op": "may", "effects": [{"op": "damage_self", "amount": 60}, {"op": "special_condition", "condition": "paralyzed"}]}])"), "none",
                      130) == "You may have this Pokémon also do 60 damage to itself and make your opponent's Active Pokémon Paralyzed.");
    CHECK(attack_text(json::parse(R"([{"op": "may", "effects": [{"op": "move_attached_energy", "count": 60, "to": "deck"}, {"op": "shuffle_deck"}, {"op": "add_damage", "amount": 80}]},
        {"op": "damage"}])"),
                      "plus", 80) == "You may shuffle all Energy attached to this Pokémon into your deck and have this attack do 80 more damage.");
    CHECK(attack_text(json::parse(R"([{"op": "may", "effects": [{"op": "search_deck", "count": 3, "shuffle": false}, {"op": "shuffle_deck"}]}])")) ==
          "You may search your deck for up to 3 cards and put them into your hand. Then, shuffle your deck.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"trigger": "evolved", "effects": [{"op": "may", "effects": [{"op": "special_condition", "condition": "confused"}]}]})"))))[0]
              .text == "When you play this Pokémon from your hand to evolve 1 of your Pokémon during your turn, you may make your opponent's Active Pokémon Confused.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"passive": [{"modify": "damage_dealt", "applies_to": "yours", "add": 30, "filter": {"type": "fighting"}}]})"))))[0]
              .text == "Attacks used by your {F} Pokémon do 30 more damage to your opponent's Active Pokémon (before applying Weakness and Resistance).");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"requires": [{"self_energy_at_least": 1}], "effects": [{"op": "draw", "count": 1}]})"))))[0]
              .text.starts_with("Once during your turn, if this Pokémon has any Energy attached, you may draw a card"));
    CHECK(attack_text(json::parse(R"([{"op": "move_attached_energy", "count": 60, "to": "deck"}, {"op": "shuffle_deck"}, {"op": "damage_to", "amount": 220}])"), "none", 0) ==
          "Shuffle all Energy attached to this Pokémon into your deck, and this attack does 220 damage to 1 of your opponent's Pokémon. (Don't apply Weakness and Resistance for Benched Pokémon.)");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"trigger": "damaged_by_attack", "once_per_turn": false, "effects": [{"op": "discard_target_energy", "on": "active"}]})"))))[0]
              .text.ends_with("discard an Energy from the Attacking Pokémon."));
    CHECK(attack_text(json::parse(R"([{"op": "lasting", "effect": "retaliate", "amount": 80, "until": "opponents_next_turn"}])"), "none", 0) ==
          "During your opponent's next turn, if this Pokémon is damaged by an attack (even if this Pokémon is Knocked Out), put 8 damage counters on the Attacking Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "lasting", "effect": "weakness", "on": "defending", "type": "lightning", "until": "end_of_your_next_turn"}])"), "none", 0) ==
          "The Defending Pokémon's Weakness is now {L} until the end of your next turn.");
    CHECK(attack_text(json::parse(R"([{"op": "lock_attack"}])"), "none", 0) ==
          "Choose 1 of your opponent's Active Pokémon's attacks. During your opponent's next turn, that Pokémon can't use that attack.");
    CHECK(attack_text(json::parse(R"([{"op": "damage"}, {"op": "extra_prizes"}])"), "none", 0) ==
          "If your opponent's Pokémon is Knocked Out by damage from this attack, take 1 more Prize card.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"passive": [{"modify": "prevent_effects", "abilities": true}]})"))))[0]
              .text.starts_with("Prevent all effects of your opponent's Pokémon's attacks and Abilities done to this Pokémon."));
    CHECK(attack_text(json::parse(R"([{"op": "lasting", "effect": "prevent_damage", "from": {"stage": "evolution"}, "until": "opponents_next_turn"}])"), "none", 0) ==
          "During your opponent's next turn, prevent all damage done to this Pokémon by attacks from Evolution Pokémon.");
    CHECK(attack_text(json::parse(R"([{"op": "lasting", "effect": "takes_less", "amount": 100, "from": {"stage": "evolution"}, "until": "opponents_next_turn"}])"), "none", 0) ==
          "During your opponent's next turn, this Pokémon takes 100 less damage from attacks from Evolution Pokémon (after applying Weakness and Resistance).");
    CHECK(attack_text(json::parse(R"([{"op": "lasting", "effect": "end_of_turn_knock_out", "on": "defending", "until": "opponents_next_turn"}])"), "none", 0) ==
          "At the end of your opponent's next turn, the Defending Pokémon will be Knocked Out.");
    CHECK(attack_text(json::parse(R"([{"op": "lasting", "effect": "no_weakness", "until": "opponents_next_turn"}])"), "none", 0) ==
          "During your opponent's next turn, this Pokémon has no Weakness.");
    CHECK(attack_text(json::parse(R"([{"op": "lasting", "effect": "attack_flip", "on": "defending", "coins": 2, "until": "opponents_next_turn"}])"), "none", 0) ==
          "During your opponent's next turn, if the Defending Pokémon tries to use an attack, your opponent flips 2 coins. If either of them is tails, that attack doesn't "
          "happen.");
    CHECK(attack_text(json::parse(R"([{"op": "if", "condition": {"opponent_active_is": {"stage": "basic"}}, "then": [{"op": "lasting", "effect": "cant_attack", "on": "defending", "until": "opponents_next_turn"}]}])"), "none", 0) ==
          "If the Defending Pokémon is a Basic Pokémon, it can't attack during your opponent's next turn.");
    CHECK(attack_text(json::parse(R"([{"op": "damage"}, {"op": "if", "condition": {"opponent_active_knocked_out": true}, "then": [{"op": "lasting", "effect": "prevent_damage", "prevent_effects": true, "until": "opponents_next_turn"}]}])"), "none", 0) ==
          "If your opponent's Pokémon is Knocked Out by damage from this attack, during your opponent's next turn, prevent all damage from and effects of attacks done to this Pokémon.");
    CHECK(pokebot::write_card_text(compiled(ability(json::parse(R"({"passive": [{"modify": "prevent_damage", "flip": true}]})"))))[0]
              .text == "If any damage is done to this Pokémon by attacks, flip a coin. If heads, prevent that damage.");
}

TEST_CASE("a part the writer can't say says so", "[card_text]") {
    CHECK(pokebot::write_effects_text(json::parse(R"([{"op": "frobnicate"}])")) == "[no text for the op frobnicate].");
    const json damp = ability(json::parse(R"({"no_effect": "nothing it stops is in our pool"})"));
    const std::vector<TextCheck> checks = check_card_text(compiled(damp));
    REQUIRE(checks.size() == 1);
    CHECK(checks[0].result == "not written");
    CHECK(checks[0].real == "The real text.");
}

TEST_CASE("every name the effect language has is written, with an example of each", "[card_text]") {
    using Example = std::pair<std::string, json>;
    const auto attack = [](const char* effects, const std::string& mod = "none") {
        return pokemon(json::parse(effects), mod);
    };
    const auto item = [](const char* effects, const char* requirements = "[]") {
        return trainer("item", json::parse(effects), json::parse(requirements));
    };
    const auto powered = [](const char* fields) {
        return ability(json::parse(fields));
    };
    const auto stadium = [](const char* fields) {
        return with(trainer("stadium", json::array(), json::array()), json::parse(fields));
    };
    const auto tool = [](const char* passive) {
        return with(trainer("tool", json::array(), json::array()), json{{"passive", json::parse(passive)}});
    };
    const auto condition = [](const char* value) {
        return pokemon(json::array({json{{"op", "if"}, {"condition", json::parse(value)}, {"then", json::parse(R"([{"op": "draw", "count": 1}])")}}}));
    };
    const auto count = [](const char* value) {
        return pokemon(json::array({json{{"op", "add_damage"}, {"per", 10}, {"for_each", json::parse(value)}}, json{{"op", "damage"}}}), "plus");
    };
    const auto found = [](const char* filter) {
        return trainer("item", json::array({json{{"op", "search_deck"}, {"count", 1}, {"filter", json::parse(filter)}}}), json::array());
    };
    const auto lasting = [](const char* fields) {
        return pokemon(json::array({with(json{{"op", "lasting"}}, json::parse(fields))}));
    };

    const std::vector<std::pair<std::string, std::vector<Example>>> examples = {
        {"op",
         {{"damage", attack(R"([{"op": "damage"}, {"op": "draw", "count": 1}])")},
          {"draw", attack(R"([{"op": "draw", "count": 2}])")},
          {"discard_hand", item(R"([{"op": "discard_hand"}, {"op": "draw", "count": 7}])")},
          {"shuffle_deck", item(R"([{"op": "shuffle_deck"}])")},
          {"shuffle_hand_into_deck", item(R"([{"op": "shuffle_hand_into_deck", "player": "each"}, {"op": "draw", "count": 4, "player": "each"}])")},
          {"search_deck", item(R"([{"op": "search_deck", "count": 1, "filter": {"kind": "pokemon"}}])")},
          {"discard_from_hand", item(R"([{"op": "discard_from_hand", "count": 2}, {"op": "draw", "count": 3}])", R"([{"hand_besides": 2}])")},
          {"from_discard", item(R"([{"op": "from_discard", "count": 2, "up_to": true, "filter": {"kind": "pokemon"}}])", R"([{"discard_has": {"kind": "pokemon"}}])")},
          {"move_attached_energy", attack(R"([{"op": "move_attached_energy", "count": 2, "to": "discard"}])")},
          {"switch_self", attack(R"([{"op": "switch_self"}])")},
          {"switch_active", item(R"([{"op": "switch_active"}])")},
          {"discard_tools", attack(R"([{"op": "discard_tools"}, {"op": "damage"}])")},
          {"discard_random", attack(R"([{"op": "discard_random"}])")},
          {"discard_deck_top", attack(R"([{"op": "discard_deck_top", "player": "opponent"}])")},
          {"special_condition", attack(R"([{"op": "special_condition", "condition": "poisoned"}])")},
          {"set_damage", attack(R"([{"op": "set_damage", "per": 20, "for_each": {"of": "benched"}}, {"op": "damage"}])", "times")},
          {"add_damage", attack(R"([{"op": "add_damage", "amount": 30}, {"op": "damage"}])", "plus")},
          {"flip_coins", attack(R"([{"op": "flip_coins", "count": 2}, {"op": "add_damage", "per": 30, "for_each": {"of": "heads"}}, {"op": "damage"}])", "plus")},
          {"flip_until_tails", attack(R"([{"op": "flip_until_tails"}, {"op": "add_damage", "per": 30, "for_each": {"of": "heads"}}, {"op": "damage"}])", "plus")},
          {"hand_to_deck_bottom", item(R"([{"op": "hand_to_deck_bottom", "player": "opponent"}, {"op": "draw", "count": 3, "player": "opponent"}])")},
          {"search_to_top", item(R"([{"op": "search_to_top", "count": 2}])")},
          {"damage_to", attack(R"([{"op": "damage_to", "on": "bench", "amount": 20}])")},
          {"place_counters", attack(R"([{"op": "place_counters", "count": 6}])")},
          {"discard_all_attached_energy", attack(R"([{"op": "discard_all_attached_energy"}])")},
          {"return_self_to_hand", attack(R"([{"op": "return_self_to_hand"}])")},
          {"discard_target_energy", item(R"([{"op": "discard_target_energy"}])")},
          {"attach_spread", attack(R"([{"op": "attach_spread", "count": 3, "filter": {"kind": "energy", "basic": true}}])")},
          {"use_attack", attack(R"([{"op": "use_attack", "filter": {"name_prefix": "N's"}}])")},
          {"custom", item(R"([{"op": "custom", "name": "rare_candy"}])", R"([{"custom": "rare_candy"}])")},
          {"attach_to", item(R"([{"op": "attach_to", "from": "deck", "filter": {"kind": "energy", "basic": true}}])")},
          {"move_energy", item(R"([{"op": "move_energy", "filter": {"kind": "energy", "basic": true}}])")},
          {"counters_on_self",
           stadium(R"({"trigger": "put_on_bench", "effects": [{"op": "if", "condition": {"self_is": {"kind": "pokemon", "stage": "basic"}}, "then": [{"op": "counters_on_self", "count": 2}]}]})")},
          {"discard_stadium", attack(R"([{"op": "discard_stadium"}])")},
          {"opponent_discards", attack(R"([{"op": "opponent_discards"}])")},
          {"end_turn", item(R"([{"op": "draw", "count": 1}, {"op": "end_turn"}])")},
          {"recover", attack(R"([{"op": "recover"}])")},
          {"opponent_energy_to_hand", attack(R"([{"op": "opponent_energy_to_hand", "on": "active"}])")},
          {"discard_this_card",
           with(trainer("tool", json::parse(R"([{"op": "counters_to", "count": 12, "on": "active"}, {"op": "discard_this_card"}])"), json::array()),
                json{{"trigger", "damaged_by_attack"}})},
          {"extra_prizes", attack(R"([{"op": "damage"}, {"op": "extra_prizes"}])")},
          {"lock_attack", attack(R"([{"op": "damage"}, {"op": "lock_attack"}])")},
          {"shuffle_into_deck", attack(R"([{"op": "shuffle_into_deck", "on": "bench"}])")},
          {"devolve", attack(R"([{"op": "devolve", "target": {"stage": "evolution"}}])")},
          {"take_prizes", attack(R"([{"op": "discard_all_attached_energy"}, {"op": "take_prizes"}])")},
          {"return_to_hand", item(R"([{"op": "return_to_hand"}])")},
          {"switch_to_active", powered(R"({"trigger": "played_to_bench", "effects": [{"op": "may", "effects": [{"op": "switch_to_active"}]}]})")},
          {"counters_to", attack(R"([{"op": "counters_to", "count": 2, "targets": 2}])")},
          {"target_energy_to_hand",
           item(R"([{"op": "heal_to", "all": true}, {"op": "if", "condition": {"moved_at_least": 1}, "then": [{"op": "target_energy_to_hand"}]}])", R"([{"has_damaged": true}])")},
          {"choose_one", item(R"([{"op": "choose_one", "options": [[{"op": "draw", "count": 2}], [{"op": "switch_active"}]]}])")},
          {"shuffle_self_into_deck", attack(R"([{"op": "shuffle_self_into_deck"}])")},
          {"evolve_from_deck", attack(R"([{"op": "evolve_from_deck", "on": "self"}])")},
          {"knock_out", attack(R"([{"op": "knock_out", "on": "both_active"}])")},
          {"reveal_hand", attack(R"([{"op": "reveal_hand"}])")},
          {"from_opponent_hand", item(R"([{"op": "from_opponent_hand", "count": 2, "up_to": true, "filter": {"trainer": "item"}}])")},
          {"look_at_top", item(R"([{"op": "look_at_top", "count": 4, "take": 1}])")},
          {"attach_from_hand", attack(R"([{"op": "attach_from_hand", "count": 2, "filter": {"kind": "energy", "basic": true}}])")},
          {"move_counters", powered(R"({"effects": [{"op": "move_counters", "count": 2}]})")},
          {"ignore_defender_effects", attack(R"([{"op": "ignore_defender_effects"}, {"op": "damage"}])")},
          {"ignore_weakness", attack(R"([{"op": "ignore_weakness"}, {"op": "damage"}])")},
          {"ignore_resistance", attack(R"([{"op": "ignore_resistance"}, {"op": "damage"}])")},
          {"damage_self", attack(R"([{"op": "damage_self", "amount": 30}])")},
          {"heal_self", attack(R"([{"op": "heal_self", "amount": 30}])")},
          {"heal_to", item(R"([{"op": "heal_to", "amount": 60}])", R"([{"has_damaged": true}])")},
          {"lasting", attack(R"([{"op": "lasting", "effect": "cant_attack", "until": "your_next_turn"}])")},
          {"may", item(R"([{"op": "may", "effects": [{"op": "draw", "count": 1}]}])")},
          {"if", attack(R"([{"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "special_condition", "condition": "asleep"}]}])")},
          {"reveal_deck",
           attack(R"([{"op": "reveal_deck", "count": 5, "filter": {"future": true}, "found_to": "discard", "rest_to": "deck"}, {"op": "set_damage", "per": 70, "for_each": {"of": "found"}}, {"op": "damage"}])")},
          {"discard_from_play", attack(R"([{"op": "damage"}, {"op": "discard_from_play", "on": "self"}])")},
          {"win_game", attack(R"([{"op": "if", "condition": {"prizes_exactly": 1}, "then": [{"op": "win_game"}]}])")},
          {"discard_attached", attack(R"([{"op": "discard_attached", "each": true, "filter": {"kind": "energy", "special": true}}])")},
          {"hand_to_deck",
           item(R"([{"op": "hand_to_deck", "count": 2, "to": "bottom"}, {"op": "if", "condition": {"moved_at_least": 2}, "then": [{"op": "draw", "count": 4}]}])", R"([{"hand_besides": 2}])")},
          {"reorder_top", attack(R"([{"op": "reorder_top", "count": 5, "player": "opponent"}])")},
          {"multiply_counters", attack(R"([{"op": "multiply_counters", "each": true, "factor": 2}])")},
          {"prizes_to_deck", item(R"([{"op": "prizes_to_deck"}])")},
          {"shuffle_this_into_deck", item(R"([{"op": "draw", "count": 2}, {"op": "shuffle_this_into_deck"}])")},
          {"self_to_deck_top",
           powered(R"({"bench_only": true, "effects": [{"op": "discard_deck_top", "bottom": true}, {"op": "if", "condition": {"moved_at_least": 1}, "then": [{"op": "self_to_deck_top"}]}]})")},
          {"discard_from_your_pokemon",
           attack(R"([{"op": "discard_from_your_pokemon", "source": "bench", "count": 2, "up_to": true, "filter": {"kind": "energy", "basic": true}}, {"op": "add_damage", "per": 90, "for_each": {"of": "moved"}}, {"op": "damage"}])",
                  "plus")},
          {"reveal_from_hand",
           attack(R"([{"op": "reveal_from_hand", "filter": {"kind": "pokemon"}, "count_types": true}, {"op": "set_damage", "per": 30, "for_each": {"of": "moved"}}, {"op": "damage"}])", "times")},
          {"discard_chosen_tools", item(R"([{"op": "discard_chosen_tools", "count": 2, "up_to": true}])")},
          {"discard_from_target", item(R"([{"op": "discard_from_target", "cards": [{"kind": "trainer", "trainer": "tool"}, {"kind": "energy", "special": true}]}])")},
          {"knock_out_least_hp", attack(R"([{"op": "knock_out_least_hp", "except_self": true}])")},
          {"swap_in", attack(R"([{"op": "flip_coins"}, {"op": "if", "condition": {"heads_at_least": 1}, "then": [{"op": "swap_in", "from": "deck", "old_to": "deck", "filter": {"kind": "pokemon"}}]}])")},
          {"use_supporter", attack(R"([{"op": "reveal_hand"}, {"op": "use_supporter", "from": "opponent_hand"}])")},
          {"bench_self", powered(R"({"from_hand": true, "requires": [{"opponent_in_play_has": {"stage": "stage2"}}], "effects": [{"op": "bench_self"}]})")},
          {"each_attach_from_hand", attack(R"([{"op": "each_attach_from_hand", "count": 3, "filter": {"kind": "energy", "basic": true}}])")},
          {"prize_face_up",
           attack(R"([{"op": "may", "effects": [{"op": "prize_face_up"}]}, {"op": "if", "condition": {"moved_at_least": 1}, "then": [{"op": "add_damage", "amount": 80}]}, {"op": "damage"}])",
                  "plus")},
          {"look_at_prize", attack(R"([{"op": "look_at_prize"}])")},
          {"prize_hand_swap", item(R"([{"op": "prize_hand_swap"}])")},
          {"this_to_hand",
           with(trainer("supporter",
                        json::parse(R"([{"op": "draw", "count": 2}, {"op": "if", "condition": {"drew_at_least": 1}, "then": [{"op": "if", "condition": {"stadium_in_play": {"name_has": "Legendary"}}, "then": [{"op": "this_to_hand"}]}]}])"),
                        json::array()),
                json::object())}}},
        {"condition",
         {{"hand_besides", condition(R"({"hand_besides": 2})")},
          {"prizes_exactly", condition(R"({"prizes_exactly": 3})")},
          {"knocked_out_last_turn", condition(R"({"knocked_out_last_turn": true})")},
          {"knocked_out_by_attack_last_turn", condition(R"({"knocked_out_by_attack_last_turn": true})")},
          {"hand_has", condition(R"({"hand_has": {"kind": "trainer", "trainer": "item"}})")},
          {"bench_has", condition(R"({"bench_has": {"kind": "pokemon", "stage": "basic"}})")},
          {"active_is", condition(R"({"active_is": {"kind": "pokemon", "rule_box": true}})")},
          {"self_has_energy", condition(R"({"self_has_energy": {"type": "fire"}})")},
          {"has_damaged", condition(R"({"has_damaged": true})")},
          {"active_damaged", condition(R"({"active_damaged": true})")},
          {"self_is", condition(R"({"self_is": {"type": "fire"}})")},
          {"stadium_in_play", condition(R"({"stadium_in_play": true})")},
          {"more_prizes_than_opponent", condition(R"({"more_prizes_than_opponent": true})")},
          {"in_play_has", condition(R"({"in_play_has": {"tera": true}})")},
          {"your_energy_has", condition(R"({"your_energy_has": {"special": true}})")},
          {"attached_to_active", condition(R"({"attached_to_active": true})")},
          {"custom", condition(R"({"custom": "rare_candy"})")},
          {"has_benched", condition(R"({"has_benched": true})")},
          {"opponent_has_benched", condition(R"({"opponent_has_benched": true})")},
          {"bench_not_full", condition(R"({"bench_not_full": true})")},
          {"discard_has", condition(R"({"discard_has": {"kind": "energy", "basic": true}})")},
          {"heads_at_least", condition(R"({"heads_at_least": 2})")},
          {"moved_at_least", condition(R"({"moved_at_least": 1})")},
          {"drew_at_least", condition(R"({"drew_at_least": 1})")},
          {"opponent_prizes_at_most", condition(R"({"opponent_prizes_at_most": 2})")},
          {"shares_type", condition(R"({"shares_type": true})")},
          {"self_energy_at_least", condition(R"({"self_energy_at_least": 3})")},
          {"opponent_active_is", condition(R"({"opponent_active_is": {"rule_box": true}})")},
          {"opponent_active_damaged", condition(R"({"opponent_active_damaged": true})")},
          {"opponent_active_has", condition(R"({"opponent_active_has": "poisoned"})")},
          {"self_damaged", condition(R"({"self_damaged": true})")},
          {"self_has_tool", condition(R"({"self_has_tool": true})")},
          {"bench_damaged", condition(R"({"bench_damaged": true})")},
          {"extra_energy_at_least", condition(R"({"extra_energy_at_least": 2})")},
          {"hand_besides_at_most", condition(R"({"hand_besides_at_most": 0})")},
          {"opponent_discard_has", condition(R"({"opponent_discard_has": {"name_prefix": "Colress"}})")},
          {"opponent_hand_exactly", condition(R"({"opponent_hand_exactly": 4})")},
          {"opponent_hand_at_most", condition(R"({"opponent_hand_at_most": 3})")},
          {"hands_equal", condition(R"({"hands_equal": true})")},
          {"self_affected", condition(R"({"self_affected": true})")},
          {"supporter_played", condition(R"({"supporter_played": {"name": "Emma"}})")},
          {"opponent_retreat_at_least", condition(R"({"opponent_retreat_at_least": 2})")},
          {"opponent_retreat_at_most", condition(R"({"opponent_retreat_at_most": 0})")},
          {"opponent_in_play_has", condition(R"({"opponent_in_play_has": {"rule_box": true}})")},
          {"self_no_energy", condition(R"({"self_no_energy": true})")},
          {"self_hp_at_most", condition(R"({"self_hp_at_most": 30})")},
          {"self_evolved_from", condition(R"({"self_evolved_from": "Wattrel"})")},
          {"count_at_least", condition(R"({"count_at_least": {"of": "energy_in_play", "filter": {"type": "fire"}, "at_least": 4}})")},
          {"energy_vs_opponent_active", condition(R"({"energy_vs_opponent_active": "same"})")},
          {"opponent_active_affected", condition(R"({"opponent_active_affected": true})")},
          {"self_healed", condition(R"({"self_healed": true})")},
          {"self_used_last_turn", condition(R"({"self_used_last_turn": "Form Ranks"})")},
          {"other_used_last_turn", condition(R"({"other_used_last_turn": {"ancient": true}})")},
          {"count_in", condition(R"({"count_in": {"of": "hand", "at_least": 7, "at_most": 7}})")},
          {"self_affected_by", condition(R"({"self_affected_by": ["burned", "poisoned"]})")},
          {"own_stadium_in_play", condition(R"({"own_stadium_in_play": true})")},
          {"all_benched", condition(R"({"all_benched": {"damaged": true}})")},
          {"promoted_this_turn", condition(R"({"promoted_this_turn": true})")},
          {"not_used_last_turn", condition(R"({"not_used_last_turn": "Angelite"})")},
          {"second_players_first_turn", condition(R"({"second_players_first_turn": true})")},
          {"all_in_play", condition(R"({"all_in_play": {"name_prefix": "Team Rocket's"}})")},
          {"not_first_turn", condition(R"({"not_first_turn": true})")},
          {"opponent_active_knocked_out", condition(R"({"opponent_active_knocked_out": true})")},
          {"that_is", condition(R"({"that_is": {"type": "darkness"}})")},
          {"that_is_self", condition(R"({"that_is_self": true})")},
          {"that_active", condition(R"({"that_active": true})")},
          {"active_affected_by", condition(R"({"active_affected_by": ["poisoned"]})")},
          {"opponent_stadium_in_play", condition(R"({"opponent_stadium_in_play": true})")},
          {"weak_to_opponent_active", condition(R"({"weak_to_opponent_active": true})")},
          {"damage_taken_at_least", condition(R"({"damage_taken_at_least": 240})")},
          {"self_active", condition(R"({"self_active": true})")},
          {"self_retreat_exactly", condition(R"({"self_retreat_exactly": 4})")},
          {"your_first_turn", condition(R"({"your_first_turn": true})")},
          {"healed_any", condition(R"({"healed_any": true})")},
          {"opponent_prizes_exactly", condition(R"({"opponent_prizes_exactly": 2})")}}},
        {"count",
         {{"heads", count(R"({"of": "heads"})")},
          {"moved", count(R"({"of": "moved"})")},
          {"hand", count(R"({"of": "hand", "player": "opponent"})")},
          {"discard", count(R"({"of": "discard", "filter": {"kind": "pokemon"}})")},
          {"benched", count(R"({"of": "benched", "player": "each"})")},
          {"prizes_taken", count(R"({"of": "prizes_taken"})")},
          {"active_energy", count(R"({"of": "active_energy", "player": "opponent"})")},
          {"damage_counters", count(R"({"of": "damage_counters"})")},
          {"target_damage_counters", attack(R"([{"op": "damage_to", "per": 10, "for_each": {"of": "target_damage_counters"}}])")},
          {"active_damage_counters", count(R"({"of": "active_damage_counters", "player": "opponent"})")},
          {"in_play", count(R"({"of": "in_play"})")},
          {"tools_in_play", count(R"({"of": "tools_in_play"})")},
          {"energy_in_play", count(R"({"of": "energy_in_play", "player": "opponent"})")},
          {"self_energy", count(R"({"of": "self_energy", "filter": {"type": "fire"}})")},
          {"retreat_cost", count(R"({"of": "retreat_cost", "player": "opponent"})")},
          {"deck", count(R"({"of": "deck"})")},
          {"prizes_left", count(R"({"of": "prizes_left", "player": "opponent"})")},
          {"special_conditions", count(R"({"of": "special_conditions", "player": "opponent"})")},
          {"damage_counters_in_play", count(R"({"of": "damage_counters_in_play", "player": "opponent"})")},
          {"discarded", count(R"({"of": "discarded", "filter": {"kind": "energy"}})")},
          {"energy_types", count(R"({"of": "energy_types", "filter": {"basic": true}})")},
          {"prizes_taken_last_turn", count(R"({"of": "prizes_taken_last_turn", "player": "opponent"})")},
          {"damage_taken_last_turn", count(R"({"of": "damage_taken_last_turn"})")},
          {"hand_above", count(R"({"of": "hand_above", "player": "opponent", "size": 5})")},
          {"tails", count(R"({"of": "tails"})")},
          {"found", count(R"({"of": "found"})")},
          {"benched_damage_counters", count(R"({"of": "benched_damage_counters", "filter": {"type": "fighting"}})")}}},
        {"filter",
         {{"kind", found(R"({"kind": "trainer"})")},
          {"trainer", found(R"({"trainer": "supporter"})")},
          {"type", found(R"({"kind": "pokemon", "type": "water"})")},
          {"stage", found(R"({"kind": "pokemon", "stage": "stage2"})")},
          {"basic", found(R"({"kind": "energy", "basic": true})")},
          {"rule_box", found(R"({"kind": "pokemon", "rule_box": false})")},
          {"max_hp", found(R"({"kind": "pokemon", "max_hp": 70})")},
          {"name", found(R"({"name": "Lunatone"})")},
          {"name_prefix", found(R"({"kind": "pokemon", "name_prefix": "N's"})")},
          {"name_has", found(R"({"kind": "pokemon", "name_has": "Rotom"})")},
          {"ancient", found(R"({"kind": "pokemon", "ancient": true})")},
          {"future", found(R"({"kind": "pokemon", "future": true})")},
          {"hp_left_at_most", found(R"({"kind": "pokemon", "hp_left_at_most": 30})")},
          {"damage_counters", found(R"({"kind": "pokemon", "damage_counters": 6})")},
          {"damaged", attack(R"([{"op": "damage"}, {"op": "damage_to", "amount": 60, "on": "bench", "target": {"damaged": true}}])")},
          {"has_special_energy", condition(R"({"opponent_active_is": {"has_special_energy": true}})")},
          {"burned", lasting(R"({"effect": "prevent_damage", "from": {"burned": true}, "until": "opponents_next_turn"})")},
          {"not_name", found(R"({"kind": "pokemon", "not_name": "Pecharunt ex"})")},
          {"not_type", found(R"({"kind": "pokemon", "not_type": "darkness"})")},
          {"tera", found(R"({"kind": "pokemon", "tera": true})")},
          {"special", found(R"({"kind": "energy", "special": true})")},
          {"has_attack", found(R"({"kind": "pokemon", "has_attack": "Round"})")},
          {"mega", found(R"({"kind": "pokemon", "mega": true})")},
          {"has_ability", found(R"({"kind": "pokemon", "has_ability": "Teal Dance"})")},
          {"has_any_ability", found(R"({"kind": "pokemon", "has_any_ability": true})")},
          {"has_tool", lasting(R"({"effect": "prevent_damage", "from": {"has_tool": true}, "until": "opponents_next_turn"})")},
          {"tool_name", attack(R"([{"op": "attach_to", "from": "deck", "each": true, "target": {"tool_name": "Test Cap"}, "filter": {"kind": "energy", "basic": true}}])")},
          {"has_energy", lasting(R"({"effect": "prevent_damage", "from": {"has_energy": {"type": "fire"}}, "until": "opponents_next_turn"})")},
          {"energy_at_least", lasting(R"({"effect": "prevent_damage", "from": {"energy_at_least": 3}, "until": "opponents_next_turn"})")},
          {"energy_at_most", lasting(R"({"effect": "prevent_damage", "from": {"energy_at_most": 2}, "until": "opponents_next_turn"})")},
          {"resistance", found(R"({"kind": "pokemon", "resistance": "fighting"})")},
          {"any_of", found(R"({"any_of": [{"kind": "pokemon"}, {"kind": "energy", "basic": true}]})")},
          {"poisoned", lasting(R"({"effect": "prevent_damage", "from": {"poisoned": true}, "until": "opponents_next_turn"})")},
          {"not_name_prefix", found(R"({"kind": "pokemon", "not_name_prefix": "Team Rocket's"})")},
          {"evolves_from", found(R"({"kind": "pokemon", "evolves_from": "Eevee"})")}}},
        {"lasting",
         {{"cant_attack", lasting(R"({"effect": "cant_attack", "until": "your_next_turn"})")},
          {"cant_use_attack", lasting(R"({"effect": "cant_use_attack", "until": "your_next_turn"})")},
          {"cant_retreat", lasting(R"({"effect": "cant_retreat", "on": "defending", "until": "opponents_next_turn"})")},
          {"no_items", lasting(R"({"effect": "no_items", "on": "player", "player": "opponent", "until": "opponents_next_turn"})")},
          {"damage_bonus", lasting(R"({"effect": "damage_bonus", "on": "player", "amount": 30, "until": "this_turn"})")},
          {"takes_less", lasting(R"({"effect": "takes_less", "amount": 30, "until": "opponents_next_turn"})")},
          {"prevent_damage", lasting(R"({"effect": "prevent_damage", "until": "opponents_next_turn"})")},
          {"deals_less", lasting(R"({"effect": "deals_less", "on": "defending", "amount": 30, "until": "opponents_next_turn"})")},
          {"takes_more", lasting(R"({"effect": "takes_more", "on": "defending", "amount": 30, "until": "your_next_turn"})")},
          {"attack_flip", lasting(R"({"effect": "attack_flip", "on": "defending", "until": "opponents_next_turn"})")},
          {"retaliate", lasting(R"({"effect": "retaliate", "amount": 60, "until": "opponents_next_turn"})")},
          {"weakness", lasting(R"({"effect": "weakness", "on": "defending", "type": "fire", "until": "end_of_your_next_turn"})")},
          {"extra_prizes", lasting(R"({"effect": "extra_prizes", "on": "defending", "amount": 2, "until": "your_next_turn"})")},
          {"no_weakness", lasting(R"({"effect": "no_weakness", "until": "opponents_next_turn"})")},
          {"no_evolving", lasting(R"({"effect": "no_evolving", "on": "player", "player": "opponent", "until": "opponents_next_turn"})")},
          {"no_energy_from_hand", lasting(R"({"effect": "no_energy_from_hand", "on": "defending", "until": "opponents_next_turn"})")},
          {"end_of_turn_counters", lasting(R"({"effect": "end_of_turn_counters", "on": "defending", "amount": 90, "until": "opponents_next_turn"})")},
          {"end_of_turn_knock_out", lasting(R"({"effect": "end_of_turn_knock_out", "on": "defending", "until": "opponents_next_turn"})")},
          {"end_of_turn_discard", lasting(R"({"effect": "end_of_turn_discard", "on": "defending", "until": "opponents_next_turn"})")},
          {"attach_counters", lasting(R"({"effect": "attach_counters", "on": "defending", "until": "opponents_next_turn", "amount": 8})")},
          {"attach_ends_turn", lasting(R"({"effect": "attach_ends_turn", "on": "defending", "until": "opponents_next_turn"})")},
          {"no_supporters", lasting(R"({"effect": "no_supporters", "on": "player", "player": "opponent", "until": "opponents_next_turn"})")},
          {"attack_cost_more", lasting(R"({"effect": "attack_cost_more", "on": "defending", "amount": 1, "until": "opponents_next_turn"})")},
          {"retreat_cost_more", lasting(R"({"effect": "retreat_cost_more", "on": "defending", "amount": 1, "until": "opponents_next_turn"})")},
          {"base_damage", lasting(R"({"effect": "base_damage", "amount": 240, "attack": "Hyper Fang", "until": "your_next_turn"})")},
          {"end_of_turn_discard_hand",
           item(R"([{"op": "draw", "count": 4}, {"op": "lasting", "effect": "end_of_turn_discard_hand", "on": "player", "amount": 5, "until": "this_turn"}])")},
          {"no_stadiums", lasting(R"({"effect": "no_stadiums", "on": "player", "player": "opponent", "until": "opponents_next_turn"})")},
          {"trainer_flip", lasting(R"({"effect": "trainer_flip", "on": "player", "player": "opponent", "until": "opponents_next_turn"})")}}},
        {"modify",
         {{"max_hp", tool(R"([{"modify": "max_hp", "add": 50}])")},
          {"retreat_cost", tool(R"([{"modify": "retreat_cost", "set": 0}])")},
          {"weakness_type", stadium(R"({"passive": [{"modify": "weakness_type", "type": "psychic", "applies_to": "opponents", "filter": {"type": "dragon"}}]})")},
          {"damage_dealt", tool(R"([{"modify": "damage_dealt", "add": 30, "only_vs_ex": true}])")},
          {"bench_size", stadium(R"({"passive": [{"modify": "bench_size", "set": 8, "applies_to": "all", "if_tera_in_play": true}]})")},
          {"damage_taken", powered(R"({"passive": [{"modify": "damage_taken", "add": -30}]})")},
          {"prevent_damage", powered(R"({"passive": [{"modify": "prevent_damage", "from": {"rule_box": true}}]})")},
          {"prevent_effects", powered(R"({"passive": [{"modify": "prevent_effects"}]})")},
          {"prevent_bench_counters", stadium(R"({"passive": [{"modify": "prevent_bench_counters", "applies_to": "all", "target_benched": true}]})")},
          {"no_abilities", stadium(R"({"passive": [{"modify": "no_abilities", "applies_to": "all", "filter": {"stage": "evolution"}}]})")},
          {"no_ace_spec", powered(R"({"passive": [{"modify": "no_ace_spec", "applies_to": "opponents"}]})")},
          {"prizes_given", tool(R"([{"modify": "prizes_given", "add": -1}])")},
          {"attacks_per_turn", powered(R"({"passive": [{"modify": "attacks_per_turn", "set": 2}]})")},
          {"special_condition_immune", stadium(R"({"passive": [{"modify": "special_condition_immune", "applies_to": "all", "if_energy_attached": true}]})")},
          {"evolve_same_turn",
           stadium(R"({"passive": [{"modify": "evolve_same_turn", "applies_to": "all", "filter": {"type": "grass"}, "evolution": {"type": "grass"}}]})")},
          {"energy_provides",
           powered(R"({"passive": [{"modify": "energy_provides", "set": 2, "type": "grass", "applies_to": "yours", "energy": {"kind": "energy", "basic": true, "type": "grass"}}]})")},
          {"attack_cost", tool(R"([{"modify": "attack_cost", "add": -1}])")},
          {"evolve_early", powered(R"({"passive": [{"modify": "evolve_early", "if_active": true}]})")},
          {"no_play", powered(R"({"passive": [{"modify": "no_play", "if_active": true, "cards": {"kind": "trainer", "trainer": "item"}}]})")},
          {"cant_attack", powered(R"({"passive": [{"modify": "cant_attack", "if": [{"count_in": {"of": "hand", "at_most": 9}}]}]})")},
          {"survive_knock_out", tool(R"([{"modify": "survive_knock_out", "if_full_hp": true}])")},
          {"poison_counters", powered(R"({"passive": [{"modify": "poison_counters", "add": 5, "applies_to": "opponents", "if_active": true}]})")},
          {"burn_counters", powered(R"({"passive": [{"modify": "burn_counters", "add": 3, "applies_to": "opponents"}]})")},
          {"no_heal", powered(R"({"passive": [{"modify": "no_heal", "applies_to": "opponents", "target_active": true}]})")},
          {"weakness_times", powered(R"({"passive": [{"modify": "weakness_times", "set": 3, "applies_to": "all"}]})")},
          {"ignore_defender_effects", powered(R"({"passive": [{"modify": "ignore_defender_effects"}]})")},
          {"attack_first_turn", powered(R"({"passive": [{"modify": "attack_first_turn"}]})")},
          {"no_tools", stadium(R"({"passive": [{"modify": "no_tools", "applies_to": "all"}]})")},
          {"keep_confusion", stadium(R"({"passive": [{"modify": "keep_confusion", "applies_to": "all"}]})")},
          {"no_counter_moves", powered(R"({"passive": [{"modify": "no_counter_moves", "applies_to": "all"}]})")},
          {"evolve_any", powered(R"({"passive": [{"modify": "evolve_any", "evolution": {"rule_box": true, "evolves_from": "Eevee"}}]})")},
          {"extra_type", powered(R"({"passive": [{"modify": "extra_type", "types": ["fighting", "psychic"]}]})")},
          {"knock_out_flip_prize", powered(R"({"passive": [{"modify": "knock_out_flip_prize", "no_stack": true}]})")},
          {"to_hand_on_knock_out", powered(R"({"passive": [{"modify": "to_hand_on_knock_out"}]})")},
          {"retreat_flip", powered(R"({"passive": [{"modify": "retreat_flip", "applies_to": "opponents", "no_stack": true}]})")},
          {"no_return_to_hand", powered(R"({"passive": [{"modify": "no_return_to_hand", "applies_to": "opponents"}]})")},
          {"bench_attacks", powered(R"({"passive": [{"modify": "bench_attacks"}]})")},
          {"earlier_attacks", powered(R"({"passive": [{"modify": "earlier_attacks", "applies_to": "yours"}]})")},
          {"no_knock_out_abilities", powered(R"({"passive": [{"modify": "no_knock_out_abilities", "applies_to": "all"}]})")},
          {"extra_tool", powered(R"({"passive": [{"modify": "extra_tool", "applies_to": "yours", "filter": {"name_has": "Rotom"}}]})")},
          {"heal_double", stadium(R"({"passive": [{"modify": "heal_double", "applies_to": "all"}]})")}}},
        {"trigger",
         {{"played_to_bench", powered(R"({"trigger": "played_to_bench", "effects": [{"op": "may", "effects": [{"op": "draw", "count": 2}]}]})")},
          {"put_on_bench",
           stadium(R"({"trigger": "put_on_bench", "effects": [{"op": "if", "condition": {"self_is": {"kind": "pokemon", "stage": "basic"}}, "then": [{"op": "counters_on_self", "count": 2}]}]})")},
          {"evolved", powered(R"({"trigger": "evolved", "effects": [{"op": "may", "effects": [{"op": "search_deck", "count": 1, "filter": {"kind": "pokemon"}}]}]})")},
          {"damaged_by_attack", powered(R"({"trigger": "damaged_by_attack", "once_per_turn": false, "effects": [{"op": "special_condition", "condition": "poisoned"}]})")},
          {"attached_from_hand", special_energy(json::parse(R"({"trigger": "attached_from_hand", "effects": [{"op": "draw", "count": 4}]})"))},
          {"knocked_out_by_attack", powered(R"({"trigger": "knocked_out_by_attack", "once_per_turn": false, "effects": [{"op": "counters_to", "count": 6, "on": "active"}]})")},
          {"checkup",
           powered(R"({"trigger": "checkup", "once_per_turn": false, "active_only": true, "effects": [{"op": "counters_to", "each": true, "count": 2, "target": {"stage": "basic"}}]})")},
          {"promoted",
           powered(
               R"({"trigger": "promoted", "effects": [{"op": "may", "effects": [{"op": "search_deck", "count": 3, "filter": {"kind": "energy", "basic": true, "type": "grass"}, "to": "self"}]}]})")},
          {"other_promoted", powered(R"({"trigger": "other_promoted", "effects": [{"op": "may", "effects": [{"op": "draw", "count": 1}]}]})")},
          {"to_bench",
           powered(
               R"({"trigger": "to_bench", "effects": [{"op": "may", "effects": [{"op": "attach_from_hand", "count": 2, "up_to": true, "filter": {"kind": "energy", "basic": true, "type": "water"}}]}]})")},
          {"opponent_to_bench", powered(R"({"trigger": "opponent_to_bench", "once_per_turn": false, "effects": [{"op": "counters_to", "on": "that", "count": 2}]})")},
          {"attached", powered(R"({"trigger": "attached", "once_per_turn": false, "active_only": true, "effects": [{"op": "heal_to", "on": "that", "amount": 90}]})")},
          {"opponent_attached", powered(R"({"trigger": "opponent_attached", "once_per_turn": false, "effects": [{"op": "counters_to", "on": "that", "count": 2}]})")},
          {"opponent_evolved",
           powered(R"({"trigger": "opponent_evolved", "once_per_turn": false, "no_stack": true, "effects": [{"op": "counters_to", "on": "that", "count": 4}]})")},
          {"any_damaged_by_attack",
           powered(R"({"trigger": "any_damaged_by_attack", "once_per_turn": false, "requires": [{"that_is_self": true}], "effects": [{"op": "counters_to", "on": "active", "count": 2}]})")},
          {"any_knocked_out_by_attack",
           powered(R"({"trigger": "any_knocked_out_by_attack", "once_per_turn": false, "requires": [{"that_is": {"type": "water"}}], "effects": [{"op": "may", "effects": [{"op": "move_attached_energy", "from": "your_pokemon", "source": "that", "all": true, "to": "hand", "filter": {"kind": "energy", "basic": true, "type": "water"}}]}]})")},
          {"discarded_from_deck", powered(R"({"trigger": "discarded_from_deck", "effects": [{"op": "discard_deck_top", "player": "opponent", "count": 8}]})")},
          {"end_of_turn",
           with(trainer("tool", json::parse(R"([{"op": "may", "effects": [{"op": "from_discard", "filter": {"kind": "energy", "basic": true}, "to": "self"}]}])"), json::parse(R"([{"self_active": true}])")),
                json{{"trigger", "end_of_turn"}})}}},
        {"custom",
         {{"rare_candy", item(R"([{"op": "custom", "name": "rare_candy"}])", R"([{"custom": "rare_candy"}])")},
          {"transformation_tome",
           item(R"([{"op": "custom", "name": "transformation_tome"}])", R"([{"hand_has": {"name": "Transformation Tome"}}, {"custom": "transformation_tome"}])")},
          {"tyme", with(trainer("supporter", json::parse(R"([{"op": "custom", "name": "tyme"}])"), json::parse(R"([{"custom": "tyme"}])")), json::object())}}},
    };

    std::set<std::pair<std::string, std::string>> covered;
    for (const auto& [list, items] : examples) {
        for (const auto& [name, card] : items) {
            INFO(list << " " << name);
            covered.insert({list, name});
            CardDef def;
            REQUIRE_NOTHROW(def = compiled(card));
            const auto parts = pokebot::write_card_text(def);
            CHECK_FALSE(parts.empty());
            for (const auto& part : parts) {
                INFO(part.text);
                CHECK(pokebot::fully_written(part.text));
            }
        }
    }
    for (const auto& [list, names] : pokebot::language_names()) {
        for (const std::string& name : names) {
            INFO(list << " " << name);
            CHECK(covered.contains({list, name}));
        }
    }
}

TEST_CASE("the facts check compares numbers, sides and places, and the wording ignores case, punctuation and accents", "[card_text]") {
    using pokebot::import::fact_differences;
    using pokebot::import::same_wording;
    CHECK(same_wording("Search your deck for a Pokémon, reveal it, and put it into your hand.", "search your deck for a Pokemon reveal it and put it into your hand"));
    CHECK(same_wording("Your opponent\u2019s Active Pokémon is now Asleep.", "Your opponent's Active Pokémon is now Asleep."));
    CHECK_FALSE(same_wording("Draw 3 cards.", "Draw 3 cards. Then, shuffle your deck."));

    CHECK(fact_differences("Draw 3 cards.", "Draw 3 cards.").empty());
    CHECK(fact_differences("Draw 3 cards.", "Draw 2 cards.") ==
          std::vector<std::string>{"the real text has the number 3, the written one doesn't", "the written text has the number 2, the real one doesn't"});
    CHECK(fact_differences("Discard an Energy from your opponent's Active Pokémon.", "Discard an Energy from your Active Pokémon.") ==
          std::vector<std::string>{"sentence 1: the real text has the side your opponent's, the written one doesn't",
                                   "sentence 1: the written text has the side yours, the real one doesn't"});
    CHECK(fact_differences("Draw a card. Put it into your hand.", "Draw a card. Put it on top of your deck.") ==
          std::vector<std::string>{"sentence 2: the real text has the place hand, the written one doesn't",
                                   "sentence 2: the written text has the place deck, the real one doesn't"});
    CHECK(fact_differences("Heal 30 damage from this Pokémon. (Each damage counter is 10 damage.)", "Heal 30 damage from this Pokémon.").empty());
    CHECK(fact_differences("Switch your Active Pokémon with 1 of your Benched Pokémon. Draw a card.", "Draw a card from your deck.") ==
          std::vector<std::string>{"the real text has the number 1, the written one doesn't", "the real text has the place Active, the written one doesn't",
                                   "the real text has the place Bench, the written one doesn't", "the written text has the place deck, the real one doesn't"});
}

TEST_CASE("the rule box is written from the card's rules", "[card_text]") {
    json mega = pokemon(json::array());
    mega["rules"] = {"ex", "mega"};
    CHECK(pokebot::write_rule_box(compiled(mega)) == "Mega Evolution Pokémon ex: when it's Knocked Out, your opponent takes 3 Prize cards.");
    json tera = pokemon(json::array());
    tera["rules"] = {"ex", "tera"};
    CHECK(pokebot::write_rule_box(compiled(tera)) ==
          "Pokémon ex: when it's Knocked Out, your opponent takes 2 Prize cards. Tera: as long as this Pokémon is on the Bench, attacks do no damage to it.");
    CHECK(pokebot::write_rule_box(compiled(pokemon(json::array()))).empty());
}

TEST_CASE("every committed translation reads back the same", "[card_text]") {
    const std::filesystem::path root = POKEBOT_SOURCE_DIR;
    if (!std::filesystem::exists(root / "data/cards/generated")) {
        SKIP("no generated card data; run pokebot-import first");
    }
    const CardDB db = CardDB::load(root / "data/cards/generated", root / "data/cards/effects");
    std::string failures;
    int checked = 0;
    for (const auto& file : std::filesystem::directory_iterator(root / "data/cards/effects")) {
        std::ifstream in(file.path(), std::ios::binary);
        if (json::parse(in).value("source", "") != "translator") {
            continue;
        }
        const CardDef* card = db.find(file.path().stem().string());
        if (card == nullptr) {
            continue;
        }
        for (const TextCheck& check : check_card_text(*card)) {
            if (check.result == "not written") {
                continue;
            }
            ++checked;
            if (check.result != "same") {
                failures += "\n  " + check.label + ": " + check.result + " " + check.why + "\n    real:    " + check.real + "\n    written: " + check.written;
            }
        }
    }
    INFO("failures:" << failures);
    CHECK(failures.empty());
    CHECK(checked > 0);
}
