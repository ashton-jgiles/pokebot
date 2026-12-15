#pragma once

#include <optional>
#include <string_view>

#include <nlohmann/json.hpp>

#include "cards/card/card_types.hpp"
#include "cards/effects/program.hpp"

namespace pokebot {

    struct Weakness {
        EnergyType type = EnergyType::Colorless;
        int multiplier = 2;
    };

    struct Resistance {
        EnergyType type = EnergyType::Colorless;
        int amount = 30;
    };

    struct Ability {
        std::string name;
        std::string text;
        nlohmann::json effects = nlohmann::json::array();
        nlohmann::json passive = nlohmann::json::array();
        std::vector<Modifier> modifiers;

        // An Ability you choose to use: its effects compile to `program`, `requires` to `conditions`.
        nlohmann::json requirements = nlohmann::json::array();
        Program program;
        std::vector<Condition> conditions;
        bool once_per_turn = true; // "Once during your turn"
        bool one_per_name = false; // "You can't use more than 1 <name> Ability each turn"
        bool active_only = false;  // "if this Pokemon is in the Active Spot"
        bool bench_only = false;   // "if this Pokemon is on your Bench"
        bool no_stack = false;     // "the effect of X doesn't stack": one copy of this triggered Ability answers each time
        Trigger trigger = Trigger::None;
        std::string no_effect;          // why this Ability needs no effects with the cards we have (Damp)
        bool from_hand = false;         // used while its card is in your hand (once a turn)
        bool setup_active = false;      // its card may be put face down as your Active Pokemon during setup
        bool also_on_knock_out = false; // it also starts when its Pokemon is Knocked Out in the Active Spot by the opponent's attack
        std::string rule;               // a rule about the card, with no effects (only_swapped_in)
    };

    struct Attack {
        std::string name;
        std::vector<EnergyType> cost;
        int damage = 0;
        DamageMod damage_mod = DamageMod::None;
        std::string text;
        nlohmann::json effects = nlohmann::json::array();
        Program program;
        bool first_turn = false;
        nlohmann::json cost_change = nlohmann::json::array();
        std::vector<Modifier> cost_changes;
        nlohmann::json requirements = nlohmann::json::array();
        std::vector<Condition> conditions;
    };

    struct CardRules {
        bool ex = false;
        bool mega = false;
        bool tera = false;
        bool ace_spec = false;
    };

    struct CardDef {
        std::string id;
        std::string tcgdex_id;
        std::string name;
        CardKind kind = CardKind::Pokemon;
        CardRules rules;
        bool ancient = false;
        bool future = false;

        // Pokemon
        Stage stage = Stage::None;
        std::string evolves_from;
        int hp = 0;
        std::vector<EnergyType> types;
        std::optional<Weakness> weakness;
        std::optional<Resistance> resistance;
        int retreat = 0;
        std::vector<Ability> abilities;
        std::vector<Attack> attacks;

        // Trainer and energy
        TrainerKind trainer_kind = TrainerKind::None;
        EnergyKind energy_kind = EnergyKind::None;
        std::vector<EnergyType> provides;
        std::string text;
        nlohmann::json effects = nlohmann::json::array();
        nlohmann::json requirements = nlohmann::json::array();
        Program program;
        std::vector<Condition> conditions;
        nlohmann::json passive = nlohmann::json::array();
        std::vector<Modifier> modifiers;
        std::uint64_t modifier_kinds = 0;
        Trigger trigger = Trigger::None; // a Stadium's effect that happens on its own
        bool first_turn = false;
        bool two_halves = false;

        // Special Energy
        nlohmann::json provides_when = nlohmann::json::array();
        std::vector<ConditionalProvides> conditional_provides;
        std::string replaces;                              // a Stadium that can be played only over this Stadium, even after another Stadium this turn
        bool prize_cut_once = false;                       // its holder Knocked Out by the opponent's attack gives 1 fewer Prize card, once a game
        nlohmann::json returns = nlohmann::json::object(); // discarded by its holder's attack: {"to": "hand" or "self", "holder": filter}
        Zone returns_to = Zone::Discard;                   // compiled from `returns`: Hand, Self, or Discard for none
        CardFilter returns_holder;
        bool stays_in_discard = false;       // "This card can't be put into your hand or deck from the discard pile"
        bool discard_at_end_of_turn = false; // "If this card is attached to 1 of your Pokemon, discard it at the end of your turn"

        nlohmann::json as_pokemon = nlohmann::json::object(); // an Item played as a Basic Pokemon (a Fossil): {"hp": 60, "type": "colorless"}
        std::string only_swapped_in;                          // it can be put into play only by this Ability's swap_in ("Palafin's Zero to Hero")
        nlohmann::json attack_holder;                         // a Tool's attacks: which Pokemon can use them (a filter)
        std::optional<CardFilter> attack_holder_filter;
        nlohmann::json reflip; // a Tool: the holder's attack coins may be flipped again (a filter)
        std::optional<CardFilter> reflip_holder;
        nlohmann::json attach_only; // a Special Energy that can be attached only to matching Pokemon
        std::optional<CardFilter> attach_filter;

        bool is_fossil() const { return kind == CardKind::Trainer && !as_pokemon.empty(); }
        bool plays_as_pokemon() const { return kind == CardKind::Pokemon || is_fossil(); }

        int prize_value() const;
    };

    std::string_view to_string(EnergyType type);
    std::string_view to_string(CardKind kind);
    std::string_view to_string(Stage stage);
    std::string_view to_string(TrainerKind kind);
    std::string_view to_string(EnergyKind kind);
    EnergyType energy_type_from_string(std::string_view name);
    CardKind card_kind_from_string(std::string_view name);

    void to_json(nlohmann::json& j, const CardDef& card);
    void from_json(const nlohmann::json& j, CardDef& card);

} // namespace pokebot