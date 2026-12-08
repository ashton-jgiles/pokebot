#include "harness/fitness/ratings.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <utility>

namespace pokebot {

    namespace {

        const double kElo = 400.0 / std::log(10.0);

        struct PairTally {
            std::size_t i = 0;
            std::size_t j = 0;
            double games = 0.0;
            double points = 0.0;
        };

        using Matrix = std::vector<std::vector<double>>;

        std::vector<double> solve(Matrix a, std::vector<double> b) {
            const std::size_t n = b.size();
            for (std::size_t col = 0; col < n; ++col) {
                std::size_t pivot = col;
                for (std::size_t row = col + 1; row < n; ++row) {
                    if (std::abs(a[row][col]) > std::abs(a[pivot][col])) {
                        pivot = row;
                    }
                }
                std::swap(a[col], a[pivot]);
                std::swap(b[col], b[pivot]);
                for (std::size_t row = col + 1; row < n; ++row) {
                    const double factor = a[row][col] / a[col][col];
                    for (std::size_t k = col; k < n; ++k) {
                        a[row][k] -= factor * a[col][k];
                    }
                    b[row] -= factor * b[col];
                }
            }
            std::vector<double> x(n, 0.0);
            for (std::size_t row = n; row-- > 0;) {
                double sum = b[row];
                for (std::size_t k = row + 1; k < n; ++k) {
                    sum -= a[row][k] * x[k];
                }
                x[row] = sum / a[row][row];
            }
            return x;
        }

        double logistic(double t) {
            return 1.0 / (1.0 + std::exp(-t));
        }

        double log_likelihood(const std::vector<PairTally>& pairs, const std::vector<double>& r) {
            double sum = 0.0;
            for (const PairTally& pair : pairs) {
                const double p = std::clamp(logistic(r[pair.i] - r[pair.j]), 1e-300, 1.0 - 1e-16);
                sum += pair.points * std::log(p) + (pair.games - pair.points) * std::log(1.0 - p);
            }
            return sum;
        }

        void slopes(const std::vector<PairTally>& pairs, const std::vector<double>& r, const std::vector<std::size_t>& place, std::size_t m,
                    std::vector<double>& gradient, Matrix& curvature) {
            gradient.assign(m, 0.0);
            curvature.assign(m, std::vector<double>(m, 0.0));
            for (const PairTally& pair : pairs) {
                const double p = logistic(r[pair.i] - r[pair.j]);
                const double d = pair.points - pair.games * p;
                const double w = pair.games * p * (1.0 - p);
                const std::size_t a = place[pair.i];
                const std::size_t b = place[pair.j];
                if (a < m) {
                    gradient[a] += d;
                    curvature[a][a] += w;
                }
                if (b < m) {
                    gradient[b] -= d;
                    curvature[b][b] += w;
                }
                if (a < m && b < m) {
                    curvature[a][b] -= w;
                    curvature[b][a] -= w;
                }
            }
        }

    } // namespace

    RatingTable rate_agents(const std::vector<StoredGame>& games, const std::string& anchor_settings) {
        RatingTable table;
        std::map<std::string, std::size_t> index;
        const auto id_of = [&](const RunAgent& agent) {
            const auto [at, added] = index.emplace(agent_identity(agent), table.agents.size());
            if (added) {
                AgentRating rating;
                rating.agent = agent;
                table.agents.push_back(rating);
            }
            return at->second;
        };
        std::map<std::pair<std::size_t, std::size_t>, PairTally> by_pair;
        for (const StoredGame& game : games) {
            const std::size_t first = id_of(game.agents[0]);
            const std::size_t second = id_of(game.agents[1]);
            if (first == second) {
                continue;
            }
            const GameResult result = game.replay.result;
            double first_points = 0.5;
            if (result == GameResult::Player0Wins) {
                first_points = 1.0;
            } else if (result == GameResult::Player1Wins) {
                first_points = 0.0;
            }
            ++table.games;
            table.agents[first].games += 1;
            table.agents[first].points += first_points;
            table.agents[second].games += 1;
            table.agents[second].points += 1.0 - first_points;
            const std::size_t i = std::min(first, second);
            const std::size_t j = std::max(first, second);
            PairTally& pair = by_pair[{i, j}];
            pair.i = i;
            pair.j = j;
            pair.games += 1.0;
            pair.points += i == first ? first_points : 1.0 - first_points;
        }
        const std::size_t n = table.agents.size();
        if (n == 0) {
            return table;
        }

        std::size_t anchor = n;
        for (std::size_t k = 0; k < n; ++k) {
            if (table.agents[k].agent.settings == anchor_settings && (anchor == n || table.agents[k].games > table.agents[anchor].games)) {
                anchor = k;
            }
        }
        if (anchor == n) {
            anchor = 0;
            for (std::size_t k = 1; k < n; ++k) {
                if (table.agents[k].games > table.agents[anchor].games) {
                    anchor = k;
                }
            }
        }

        std::vector<std::vector<bool>> reach(n, std::vector<bool>(n, false));
        for (std::size_t k = 0; k < n; ++k) {
            reach[k][k] = true;
        }
        for (const auto& [key, pair] : by_pair) {
            if (pair.points > 0.0) {
                reach[pair.i][pair.j] = true;
            }
            if (pair.points < pair.games) {
                reach[pair.j][pair.i] = true;
            }
        }
        for (std::size_t via = 0; via < n; ++via) {
            for (std::size_t from = 0; from < n; ++from) {
                for (std::size_t to = 0; to < n; ++to) {
                    if (reach[from][via] && reach[via][to]) {
                        reach[from][to] = true;
                    }
                }
            }
        }
        for (std::size_t k = 0; k < n; ++k) {
            table.agents[k].rated = reach[anchor][k] && reach[k][anchor];
        }
        table.agents[anchor].anchor = true;

        std::vector<std::size_t> place(n, n);
        std::size_t m = 0;
        for (std::size_t k = 0; k < n; ++k) {
            if (table.agents[k].rated && k != anchor) {
                place[k] = m++;
            }
        }
        std::vector<PairTally> pairs;
        for (const auto& [key, pair] : by_pair) {
            if (table.agents[pair.i].rated && table.agents[pair.j].rated) {
                pairs.push_back(pair);
            }
        }

        std::vector<double> r(n, 0.0);
        std::vector<double> gradient;
        Matrix curvature;
        if (m > 0) {
            for (int step = 0; step < 200; ++step) {
                slopes(pairs, r, place, m, gradient, curvature);
                const std::vector<double> move = solve(curvature, gradient);
                const double before = log_likelihood(pairs, r);
                double scale = 1.0;
                std::vector<double> next = r;
                for (int halving = 0; halving < 40; ++halving) {
                    for (std::size_t k = 0; k < n; ++k) {
                        if (place[k] < m) {
                            next[k] = r[k] + scale * move[place[k]];
                        }
                    }
                    if (log_likelihood(pairs, next) >= before - 1e-12) {
                        break;
                    }
                    scale /= 2.0;
                }
                double largest = 0.0;
                for (std::size_t k = 0; k < n; ++k) {
                    largest = std::max(largest, std::abs(next[k] - r[k]));
                }
                r = next;
                if (largest < 1e-10) {
                    break;
                }
            }
            slopes(pairs, r, place, m, gradient, curvature);
        }

        for (std::size_t k = 0; k < n; ++k) {
            AgentRating& rating = table.agents[k];
            if (!rating.rated) {
                double against = 0.0;
                double points = 0.0;
                for (const auto& [key, pair] : by_pair) {
                    if (pair.i == k && table.agents[pair.j].rated) {
                        against += pair.games;
                        points += pair.points;
                    } else if (pair.j == k && table.agents[pair.i].rated) {
                        against += pair.games;
                        points += pair.games - pair.points;
                    }
                }
                if (against == 0.0) {
                    rating.why = "played none of the rated agents";
                } else if (points == against) {
                    rating.why = "won every game against the rated agents";
                } else if (points == 0.0) {
                    rating.why = "lost every game against the rated agents";
                } else {
                    rating.why = "tied to the rated agents only through agents that aren't rated";
                }
                continue;
            }
            rating.elo = r[k] * kElo;
            if (place[k] < m) {
                std::vector<double> unit(m, 0.0);
                unit[place[k]] = 1.0;
                const double variance = solve(curvature, unit)[place[k]];
                rating.error = kRatingZ * std::sqrt(std::max(variance, 0.0)) * kElo;
            }
        }

        std::stable_sort(table.agents.begin(), table.agents.end(), [](const AgentRating& a, const AgentRating& b) {
            if (a.rated != b.rated) {
                return a.rated;
            }
            return a.rated ? a.elo > b.elo : a.games > b.games;
        });
        return table;
    }

} // namespace pokebot
