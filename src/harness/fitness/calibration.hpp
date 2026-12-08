#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <vector>

#include "agents/flat_mc/deck_model.hpp"
#include "agents/is_mcts/is_mcts.hpp"
#include "cards/db/card_db.hpp"
#include "harness/replay/replay.hpp"

namespace pokebot {

    struct CalibrationPoint {
        std::uint64_t seed = 0;
        std::size_t game = 0;
        std::size_t action = 0;
        std::uint16_t turn = 0;
        int player = 0;
        int prizes = 0;
        int opponent_prizes = 0;
        double mean = 0.0;
        long long visits = 0;
        double evaluation = 0.0;
        double result = 0.5;
    };

    using CalibrationRefs = std::vector<const CalibrationPoint*>;

    struct CalibrationMap {
        double slope = 1.0;
        double offset = 0.0;

        double chance(double mean) const;
        bool operator==(const CalibrationMap&) const = default;
    };

    struct CalibrationBin {
        long long positions = 0;
        double shown = 0.0;
        double won = 0.0;
    };

    struct CalibrationScore {
        long long positions = 0;
        double log_loss = 0.0;
        double brier = 0.0;
        double error = 0.0;
        std::array<CalibrationBin, 10> bins{};
    };

    struct CalibrationReport {
        long long positions = 0;
        CalibrationMap map;
        CalibrationScore raw;
        CalibrationScore fitted;
        CalibrationScore evaluation;
        double loss_change = 0.0;
        double loss_change_error = 0.0;
    };

    using ShownChance = std::function<double(const CalibrationPoint& point)>;

    inline constexpr std::uint64_t kCalibrationFolds = 10;

    double calibration_input(double mean);
    double position_loss(double chance, double result);

    std::vector<CalibrationPoint> calibration_points(const CardDB& db, const DeckModel& model, const std::vector<Replay>& games, const IsMctsOptions& options,
                                                     int threads = 1);
    CalibrationMap fit_calibration(const CalibrationRefs& points);
    CalibrationScore score_calibration(const CalibrationRefs& points, const ShownChance& chance);
    CalibrationReport calibrate(const std::vector<CalibrationPoint>& points);

    CalibrationMap chosen_calibration();
    CalibrationMap load_calibration(const std::filesystem::path& path);

} // namespace pokebot
