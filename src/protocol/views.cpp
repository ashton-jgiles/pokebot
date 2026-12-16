#include "protocol/views.hpp"

#include <array>
#include <optional>

#include "engine/describe/describe.hpp"
#include "engine/observation/observation.hpp"
#include "harness/fitness/calibration.hpp"

namespace pokebot::protocol {

    namespace {

        template <class E, std::size_t N>
        std::string_view name_of(const std::array<std::string_view, N>& names, E value) {
            const auto index = static_cast<std::size_t>(value);
            return index < N ? names[index] : std::string_view("unknown");
        }

        constexpr std::array<std::string_view, 25> kActionKinds{
            "choose_turn_order", "setup_place_active", "setup_place_bench", "setup_done", "draw_mulligan_cards", "play_basic",
            "evolve", "attach_energy", "retreat", "play_trainer", "attach_tool", "use_ability",
            "use_stadium", "attack", "end_turn", "discard_energy", "promote", "choose_card",
            "choose_done", "choose_pokemon", "answer_yes", "answer_no", "choose_attack", "discard_benched", "discard_from_play"};

        constexpr std::array<std::string_view, 14> kDecisionKinds{
            "choose_turn_order", "setup_active", "setup_bench", "mulligan_draws", "main_phase", "retreat_discard", "promote_active",
            "extra_attack", "choose_cards", "choose_pokemon", "choose_yes_no", "choose_attack", "custom_choice", "discard_benched"};

        constexpr std::array<std::string_view, 5> kPhases{"setup", "main", "after_main", "checkup", "end_of_turn"};
        constexpr std::array<std::string_view, 4> kResults{"ongoing", "player0_wins", "player1_wins", "draw"};

        Json card_ref(const Observation& observation, CardIndex card) {
            const CardDef* def = observation.def(card);
            if (def == nullptr) {
                return nullptr;
            }
            return Json{{"id", def->id}, {"name", def->name}};
        }

        template <class Zone>
        Json cards(const Observation& observation, const Zone& zone) {
            Json list = Json::array();
            for (const CardIndex card : zone) {
                list.push_back(card_ref(observation, card));
            }
            return list;
        }

        Json types(const std::vector<EnergyType>& energy) {
            Json list = Json::array();
            for (const EnergyType type : energy) {
                list.push_back(to_string(type));
            }
            return list;
        }

        Json conditions(const SpecialConditions& special) {
            Json list = Json::array();
            if (special.asleep) {
                list.push_back("asleep");
            }
            if (special.burned) {
                list.push_back("burned");
            }
            if (special.confused) {
                list.push_back("confused");
            }
            if (special.paralyzed) {
                list.push_back("paralyzed");
            }
            if (special.poison > 0) {
                list.push_back("poisoned");
            }
            return list;
        }

        Json tags(const CardDef& def) {
            Json list = Json::array();
            if (def.ancient) {
                list.push_back("ancient");
            }
            if (def.future) {
                list.push_back("future");
            }
            return list;
        }

        Json marks(const CardDef* def) {
            Json list = Json::array();
            if (def == nullptr) {
                return list;
            }
            if (def->rules.tera) {
                list.push_back("tera");
            }
            for (const Json& tag : tags(*def)) {
                list.push_back(tag);
            }
            return list;
        }

        Json pokemon_view(const Observation& observation, const PokemonView& view) {
            const PokemonInPlay& pokemon = view.pokemon;
            return Json{{"card", card_ref(observation, pokemon.top())},
                        {"stack", cards(observation, pokemon.stack)},
                        {"hp", view.remaining_hp()},
                        {"max_hp", view.max_hp},
                        {"damage_counters", pokemon.damage_counters},
                        {"energy", cards(observation, pokemon.energy)},
                        {"tool", pokemon.tool == kNoCard ? Json(nullptr) : card_ref(observation, pokemon.tool)},
                        {"tool2", pokemon.tool2 == kNoCard ? Json(nullptr) : card_ref(observation, pokemon.tool2)},
                        {"conditions", conditions(pokemon.special)},
                        {"marks", marks(observation.def(pokemon.top()))}};
        }

        Json player_view(const Observation& observation, int player) {
            const PlayerView& view = observation.player(player);
            Json bench = Json::array();
            for (const PokemonView& pokemon : view.bench) {
                bench.push_back(pokemon_view(observation, pokemon));
            }
            Json known_prizes = Json::array();
            for (const DeckCard& prize : view.prizes) {
                known_prizes.push_back(Json{{"slot", prize.from_top}, {"card", card_ref(observation, prize.card)}, {"face_up", view.face_up_prizes.contains(prize.card)}});
            }
            return Json{{"prizes", view.prize_count},
                        {"known_prizes", known_prizes},
                        {"deck", view.deck_size},
                        {"hand_size", view.hand_size},
                        {"hand", cards(observation, view.hand)},
                        {"discard", cards(observation, view.discard)},
                        {"lost_zone", cards(observation, view.lost_zone)},
                        {"resolving", cards(observation, view.resolving)},
                        {"active", view.active ? pokemon_view(observation, *view.active) : Json(nullptr)},
                        {"bench", bench},
                        {"stadium", view.stadium == kNoCard ? Json(nullptr) : card_ref(observation, view.stadium)},
                        {"stadium_half", view.stadium_half == kNoCard ? Json(nullptr) : card_ref(observation, view.stadium_half)},
                        {"mulligans", view.mulligans}};
        }

    } // namespace

    std::string ImportedText::card(const CardDef& def) const {
        return def.text;
    }

    std::string ImportedText::attack(const CardDef& def, std::size_t attack) const {
        return def.attacks[attack].text;
    }

    std::string ImportedText::ability(const CardDef& def, std::size_t ability) const {
        return def.abilities[ability].text;
    }

    std::string_view to_string(ActionKind kind) {
        return name_of(kActionKinds, kind);
    }

    std::string_view to_string(DecisionKind kind) {
        return name_of(kDecisionKinds, kind);
    }

    std::string_view to_string(TurnPhase phase) {
        return name_of(kPhases, phase);
    }

    std::string_view to_string(GameResult result) {
        return name_of(kResults, result);
    }

    Json card_view(const CardDef& def, const CardTextSource& text) {
        Json attacks = Json::array();
        for (std::size_t i = 0; i < def.attacks.size(); ++i) {
            const Attack& attack = def.attacks[i];
            attacks.push_back(Json{{"name", attack.name}, {"cost", types(attack.cost)}, {"damage", attack.damage}, {"text", text.attack(def, i)}});
        }
        Json abilities = Json::array();
        for (std::size_t i = 0; i < def.abilities.size(); ++i) {
            abilities.push_back(Json{{"name", def.abilities[i].name}, {"text", text.ability(def, i)}});
        }
        Json view{{"id", def.id}, {"name", def.name}, {"kind", to_string(def.kind)}};
        if (def.kind == CardKind::Pokemon) {
            view["stage"] = to_string(def.stage);
            view["evolves_from"] = def.evolves_from.empty() ? Json(nullptr) : Json(def.evolves_from);
            view["hp"] = def.hp;
            view["types"] = types(def.types);
            view["weakness"] = def.weakness ? Json{{"type", to_string(def.weakness->type)}, {"multiplier", def.weakness->multiplier}} : Json(nullptr);
            view["resistance"] = def.resistance ? Json{{"type", to_string(def.resistance->type)}, {"amount", def.resistance->amount}} : Json(nullptr);
            view["retreat"] = def.retreat;
            view["abilities"] = abilities;
            view["attacks"] = attacks;
        } else if (def.kind == CardKind::Trainer) {
            view["trainer_kind"] = to_string(def.trainer_kind);
        } else {
            view["energy_kind"] = to_string(def.energy_kind);
            view["provides"] = types(def.provides);
        }
        view["rules"] = Json{{"ex", def.rules.ex}, {"mega", def.rules.mega}, {"tera", def.rules.tera}, {"ace_spec", def.rules.ace_spec}};
        view["tags"] = tags(def);
        view["text"] = text.card(def);
        view["text_source"] = text.name();
        return view;
    }

    Json observation_view(const Observation& observation) {
        Json players = Json::array();
        for (int p = 0; p < kPlayers; ++p) {
            players.push_back(player_view(observation, p));
        }
        const TurnFlags& flags = observation.flags;
        return Json{{"viewer", observation.viewer},
                    {"turn", observation.turn},
                    {"current_player", observation.current_player},
                    {"first_player", observation.first_player},
                    {"phase", to_string(observation.phase)},
                    {"result", to_string(observation.result)},
                    {"decision",
                     Json{{"kind", to_string(observation.decision.kind)},
                          {"player", observation.decision.player},
                          {"text", describe_decision(observation)}}},
                    {"this_turn",
                     Json{{"energy_attached", flags.energy_attached},
                          {"supporter_played", flags.supporter_played},
                          {"stadium_played", flags.stadium_played},
                          {"retreated", flags.retreated}}},
                    {"players", players}};
    }

    Json actions_view(const Observation& observation, const std::vector<Action>& actions) {
        Json list = Json::array();
        for (const Action& action : actions) {
            list.push_back(Json{{"kind", to_string(action.kind)}, {"text", describe(observation, action)}});
        }
        return list;
    }

    Json event_view(const GameState& before, const Action& action, const GameState& after, int viewer) {
        return Json{{"type", "action"},
                    {"player", before.decision().player},
                    {"kind", to_string(action.kind)},
                    {"text", describe(before, action, after, viewer)}};
    }

    Json analysis_view(const Observation& observation, const std::vector<RootChoice>& choices) {
        const CalibrationMap map = chosen_calibration();
        Json plans = Json::array();
        for (const RootChoice& choice : choices) {
            Json actions = Json::array();
            for (const Action& action : choice.plan.actions) {
                actions.push_back(describe(observation, action));
            }
            const Json chance = choice.visits > 0 ? Json(map.chance(choice.mean)) : Json(nullptr);
            plans.push_back(Json{{"actions", actions}, {"visits", choice.visits}, {"mean", choice.mean}, {"win_chance", chance}});
        }
        return Json{{"plans", plans}};
    }

} // namespace pokebot::protocol
