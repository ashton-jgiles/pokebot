#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "agents/is_mcts/is_mcts.hpp"
#include "cards/card/card.hpp"
#include "engine/actions/action.hpp"
#include "engine/game/game_state.hpp"
#include "engine/observation/observation.hpp"

namespace pokebot::protocol {

    using Json = nlohmann::ordered_json;

    inline constexpr int kVersion = 1;

    class CardTextSource {
    public:
        virtual ~CardTextSource() = default;

        virtual std::string_view name() const = 0;
        virtual std::string card(const CardDef& def) const = 0;
        virtual std::string attack(const CardDef& def, std::size_t attack) const = 0;
        virtual std::string ability(const CardDef& def, std::size_t ability) const = 0;
    };

    class ImportedText final : public CardTextSource {
    public:
        std::string_view name() const override { return "imported"; }
        std::string card(const CardDef& def) const override;
        std::string attack(const CardDef& def, std::size_t attack) const override;
        std::string ability(const CardDef& def, std::size_t ability) const override;
    };

    std::string_view to_string(ActionKind kind);
    std::string_view to_string(DecisionKind kind);
    std::string_view to_string(TurnPhase phase);
    std::string_view to_string(GameResult result);

    Json card_view(const CardDef& def, const CardTextSource& text);
    Json observation_view(const Observation& observation);
    Json actions_view(const Observation& observation, const std::vector<Action>& actions);
    Json event_view(const GameState& before, const Action& action, const GameState& after, int viewer);
    Json analysis_view(const Observation& observation, const std::vector<RootChoice>& choices);

} // namespace pokebot::protocol
