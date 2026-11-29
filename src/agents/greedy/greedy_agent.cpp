#include "agents/greedy/greedy_agent.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <memory>

#include "agents/planner/plan.hpp"
#include "agents/world.hpp"
#include "engine/engine.hpp"

namespace pokebot {

    namespace {

        constexpr double kTie = 1e-9;

        int setup_preferences(const Observation& observation, const Action& action) {
            switch (action.kind) {
                case ActionKind::ChooseTurnOrder:
                    return action.amount == 0 ? 1 : 0;
                case ActionKind::SetupPlaceActive:
                case ActionKind::SetupPlaceBench:
                    return observation.def(action.card)->hp;
                case ActionKind::DrawMulliganCards:
                    return action.amount;
                default:
                    return -1;
            }
        }

        bool repeatable_ability(const Observation& observation, const Action& action) {
            if (action.kind != ActionKind::UseAbility) {
                return false;
            }
            const Ability& ability = observation.def(action.card)->abilities[action.amount];
            return !ability.once_per_turn && !ability.one_per_name;
        }

    } // namespace

    GreedyAgent::GreedyAgent(std::uint64_t seed, int worlds, const Weights& weights) : rng_(seed), worlds_(std::max(worlds, 1)), weights_(weights) {}

    std::vector<double> GreedyAgent::scores(const Observation& observation, const std::vector<Action>& actions) {
        std::vector<std::unique_ptr<World>> worlds;
        for (int i = 0; i < worlds_; ++i) {
            worlds.push_back(std::make_unique<World>(observation, rng_));
        }
        const int me = observation.decision.player;
        std::vector<double> total(actions.size(), 0.0);
        for (const auto& world : worlds) {
            for (std::size_t i = 0; i < actions.size(); ++i) {
                GameState next = world->game();
                apply_legal(next, actions[i]);
                finish_choices(next, me, weights_);
                total[i] += evaluate(next, me, weights_);
            }
        }
        for (double& score : total) {
            score /= static_cast<double>(worlds_);
        }
        return total;
    }

    double GreedyAgent::current_score(const Observation& observation) {
        const int me = observation.decision.player;
        double total = 0.0;
        for (int i = 0; i < worlds_; ++i) {
            const World world(observation, rng_);
            total += evaluate(world.game(), me, weights_);
        }
        return total / static_cast<double>(worlds_);
    }

    Action GreedyAgent::choose(const Observation& observation, const std::vector<Action>& actions) {
        if (actions.size() == 1) {
            return actions.front();
        }
        if (observation.turn == 0) {
            const auto better = [&](const Action& a, const Action& b) {
                return setup_preferences(observation, a) < setup_preferences(observation, b);
            };
            return *std::max_element(actions.begin(), actions.end(), better);
        }
        std::vector<double> score = scores(observation, actions);
        if (std::any_of(actions.begin(), actions.end(), [&](const Action& action) { return repeatable_ability(observation, action); })) {
            const double now = current_score(observation);
            for (std::size_t i = 0; i < actions.size(); ++i) {
                if (repeatable_ability(observation, actions[i]) && score[i] <= now + kTie) {
                    score[i] = -std::numeric_limits<double>::infinity();
                }
            }
        }
        const double best = *std::max_element(score.begin(), score.end());
        std::vector<std::size_t> tied;
        for (std::size_t i = 0; i < actions.size(); ++i) {
            if (score[i] >= best - kTie) {
                tied.push_back(i);
            }
        }
        return actions[tied[rng_.below(static_cast<std::uint32_t>(tied.size()))]];
    }

} // namespace pokebot