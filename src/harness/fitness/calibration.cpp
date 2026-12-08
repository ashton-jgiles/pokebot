#include "harness/fitness/calibration.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <future>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>

#include "agents/evaluation/evaluation.hpp"
#include "engine/observation/observation.hpp"
#include "harness/labs/self_play.hpp"

namespace pokebot {

    namespace {

        double logistic(double t) {
            if (t >= 0.0) {
                return 1.0 / (1.0 + std::exp(-t));
            }
            const double e = std::exp(t);
            return e / (1.0 + e);
        }

        template <class Work>
        void in_parallel(std::size_t jobs, int threads, const Work& work) {
            std::atomic<std::size_t> next{0};
            const auto take = [&] {
                for (std::size_t job = next++; job < jobs; job = next++) {
                    work(job);
                }
            };
            std::vector<std::future<void>> workers;
            for (int t = 0; t < std::max(threads, 1); ++t) {
                workers.push_back(std::async(std::launch::async, take));
            }
            for (std::future<void>& worker : workers) {
                worker.get();
            }
        }

        std::vector<CalibrationPoint> game_points(const CardDB& db, const DeckModel& model, const Replay& replay, std::size_t game, const IsMctsOptions& options) {
            std::map<std::size_t, Position> wanted;
            for (const Position& position : positions(db, replay, game)) {
                wanted.emplace(position.action, position);
            }
            std::vector<CalibrationPoint> out;
            if (wanted.empty()) {
                return out;
            }
            std::size_t next_action = 0;
            const CardTable table = replay_table(db, replay);
            play_back(table, replay, [&](const GameState& before, const Action&, const GameState&) {
                const std::size_t action = next_action++;
                const auto found = wanted.find(action);
                if (found == wanted.end()) {
                    return;
                }
                const Position& position = found->second;
                IsMcts search(model, replay.seed * 0x9E3779B97F4A7C15ULL + action, options);
                const std::vector<RootChoice> choices = search.search(observe(before, position.player));
                if (choices.empty() || choices.front().visits == 0) {
                    return;
                }
                CalibrationPoint point;
                point.seed = replay.seed;
                point.game = game;
                point.action = action;
                point.turn = position.turn;
                point.player = position.player;
                point.prizes = position.prizes;
                point.opponent_prizes = position.opponent_prizes;
                point.mean = choices.front().mean;
                point.visits = choices.front().visits;
                point.evaluation = evaluate(before, position.player, options.playout.weights);
                point.result = position.result;
                out.push_back(point);
            });
            return out;
        }

        double raw_chance(const CalibrationPoint& point) {
            return CalibrationMap{}.chance(point.mean);
        }

        double evaluation_chance(const CalibrationPoint& point) {
            return std::clamp((1.0 + point.evaluation) / 2.0, 0.0, 1.0);
        }

    } // namespace

    double calibration_input(double mean) {
        return std::atanh(std::clamp(mean, -0.999, 0.999));
    }

    double CalibrationMap::chance(double mean) const {
        return logistic(2.0 * (slope * calibration_input(mean) + offset));
    }

    double position_loss(double chance, double result) {
        const double c = std::clamp(chance, 1e-9, 1.0 - 1e-9);
        return -(result * std::log(c) + (1.0 - result) * std::log(1.0 - c));
    }

    std::vector<CalibrationPoint> calibration_points(const CardDB& db, const DeckModel& model, const std::vector<Replay>& games, const IsMctsOptions& options,
                                                     int threads) {
        std::vector<std::vector<CalibrationPoint>> found(games.size());
        in_parallel(games.size(), threads, [&](std::size_t g) { found[g] = game_points(db, model, games[g], g, options); });
        std::vector<CalibrationPoint> points;
        for (const std::vector<CalibrationPoint>& game : found) {
            points.insert(points.end(), game.begin(), game.end());
        }
        return points;
    }

    CalibrationMap fit_calibration(const CalibrationRefs& points) {
        CalibrationMap map;
        for (int step = 0; step < 100; ++step) {
            double ga = 0.0;
            double gb = 0.0;
            double haa = 0.0;
            double hab = 0.0;
            double hbb = 0.0;
            for (const CalibrationPoint* point : points) {
                const double x = calibration_input(point->mean);
                const double q = logistic(2.0 * (map.slope * x + map.offset));
                const double d = 2.0 * (q - point->result);
                const double w = 4.0 * q * (1.0 - q);
                ga += d * x;
                gb += d;
                haa += w * x * x;
                hab += w * x;
                hbb += w;
            }
            const double det = haa * hbb - hab * hab;
            if (!(det > 1e-12)) {
                break;
            }
            const double da = (hbb * ga - hab * gb) / det;
            const double db = (haa * gb - hab * ga) / det;
            map.slope -= da;
            map.offset -= db;
            if (!std::isfinite(map.slope) || !std::isfinite(map.offset)) {
                return CalibrationMap{};
            }
            if (std::abs(da) + std::abs(db) < 1e-12) {
                break;
            }
        }
        return map;
    }

    CalibrationScore score_calibration(const CalibrationRefs& points, const ShownChance& chance) {
        CalibrationScore score;
        for (const CalibrationPoint* point : points) {
            const double shown = chance(*point);
            score.log_loss += position_loss(shown, point->result);
            score.brier += (shown - point->result) * (shown - point->result);
            CalibrationBin& bin = score.bins[std::min<std::size_t>(9, static_cast<std::size_t>(std::max(0.0, shown) * 10.0))];
            ++bin.positions;
            bin.shown += shown;
            bin.won += point->result;
            ++score.positions;
        }
        if (score.positions == 0) {
            return score;
        }
        const auto n = static_cast<double>(score.positions);
        score.log_loss /= n;
        score.brier /= n;
        for (CalibrationBin& bin : score.bins) {
            if (bin.positions > 0) {
                const auto count = static_cast<double>(bin.positions);
                bin.shown /= count;
                bin.won /= count;
                score.error += count / n * std::abs(bin.shown - bin.won);
            }
        }
        return score;
    }

    CalibrationReport calibrate(const std::vector<CalibrationPoint>& points) {
        CalibrationReport report;
        CalibrationRefs all;
        for (const CalibrationPoint& point : points) {
            all.push_back(&point);
        }
        report.positions = static_cast<long long>(all.size());
        if (all.empty()) {
            return report;
        }
        std::vector<double> held_out(points.size(), 0.5);
        for (std::uint64_t fold = 0; fold < kCalibrationFolds; ++fold) {
            CalibrationRefs train;
            for (const CalibrationPoint* point : all) {
                if (point->seed % kCalibrationFolds != fold) {
                    train.push_back(point);
                }
            }
            const CalibrationMap map = fit_calibration(train);
            for (std::size_t i = 0; i < points.size(); ++i) {
                if (points[i].seed % kCalibrationFolds == fold) {
                    held_out[i] = map.chance(points[i].mean);
                }
            }
        }
        const auto index = [&](const CalibrationPoint& point) {
            return static_cast<std::size_t>(&point - points.data());
        };
        report.map = fit_calibration(all);
        report.raw = score_calibration(all, raw_chance);
        report.fitted = score_calibration(all, [&](const CalibrationPoint& point) { return held_out[index(point)]; });
        report.evaluation = score_calibration(all, evaluation_chance);

        std::map<std::uint64_t, std::pair<double, double>> by_seed;
        for (std::size_t i = 0; i < points.size(); ++i) {
            auto& [difference, count] = by_seed[points[i].seed];
            difference += position_loss(held_out[i], points[i].result) - position_loss(raw_chance(points[i]), points[i].result);
            count += 1.0;
        }
        const auto n = static_cast<double>(points.size());
        double total = 0.0;
        for (const auto& [seed, sums] : by_seed) {
            total += sums.first;
        }
        report.loss_change = total / n;
        if (by_seed.size() > 1) {
            double spread = 0.0;
            for (const auto& [seed, sums] : by_seed) {
                const double away = sums.first - sums.second * report.loss_change;
                spread += away * away;
            }
            const auto seeds = static_cast<double>(by_seed.size());
            report.loss_change_error = std::sqrt(seeds / (seeds - 1.0) * spread) / n;
        }
        return report;
    }

    CalibrationMap chosen_calibration() {
        return CalibrationMap{.slope = 1.0, .offset = 0.0};
    }

    CalibrationMap load_calibration(const std::filesystem::path& path) {
        std::ifstream in(path);
        if (!in) {
            throw std::runtime_error("cannot open calibration " + path.string());
        }
        CalibrationMap map;
        bool slope = false;
        bool offset = false;
        std::string line;
        for (int number = 1; std::getline(in, line); ++number) {
            const auto fail = [&](const std::string& why) {
                throw std::runtime_error(path.string() + " line " + std::to_string(number) + ": " + why);
            };
            std::istringstream words(line);
            std::string name;
            if (!(words >> name)) {
                continue;
            }
            if (name != "slope" && name != "offset") {
                fail("no value is called " + name);
            }
            bool& given = name == "slope" ? slope : offset;
            double& value = name == "slope" ? map.slope : map.offset;
            if (given) {
                fail(name + " is given twice");
            }
            std::string extra;
            if (!(words >> value) || !std::isfinite(value) || (words >> extra)) {
                fail("expected a name and one number");
            }
            given = true;
        }
        if (!slope || !offset) {
            throw std::runtime_error(path.string() + ": needs a slope and an offset");
        }
        return map;
    }

} // namespace pokebot
