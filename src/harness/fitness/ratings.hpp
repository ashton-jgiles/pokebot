#pragma once

#include <string>
#include <vector>

#include "harness/replay/store.hpp"

namespace pokebot {

    struct AgentRating {
        RunAgent agent;
        long long games = 0;
        double points = 0.0;
        bool rated = false;
        bool anchor = false;
        double elo = 0.0;
        double error = 0.0;
        std::string why;
    };

    struct RatingTable {
        long long games = 0;
        std::vector<AgentRating> agents;
    };

    inline constexpr double kRatingZ = 1.96;

    RatingTable rate_agents(const std::vector<StoredGame>& games, const std::string& anchor_settings);

} // namespace pokebot
