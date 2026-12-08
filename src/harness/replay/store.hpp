#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "cards/db/card_db.hpp"
#include "core/decklist.hpp"
#include "harness/arena.hpp"
#include "harness/replay/replay.hpp"

namespace pokebot {

    struct RunAgent {
        std::string name;
        std::string kind;
        std::string settings;
        std::string label;

        bool operator==(const RunAgent&) const = default;
    };

    struct RunTotals {
        Tally overall;
        Tally a_first;
        Tally b_first;
        std::vector<PairingResult> pairings;
        std::array<long long, 5> ends{};
        std::array<long long, 5> a_wins_by{};
        std::array<long long, 5> a_losses_by{};
        long long games = 0;
        long long turns = 0;
        long long actions = 0;

        bool operator==(const RunTotals&) const = default;
    };

    struct RunRecord {
        std::string id;
        std::array<RunAgent, 2> agents;
        std::vector<ArenaDeck> decks;
        std::uint64_t seed = 1;
        int games = 0;
        int threads = 0;
        std::string program;
        std::string data;
        std::string time;
        double seconds = 0.0;
        RunTotals totals;
    };

    struct StoredGame {
        std::string data;
        std::array<RunAgent, kPlayers> agents;
        Replay replay;
    };

    class StoreError : public std::runtime_error {
    public:
        using std::runtime_error::runtime_error;
    };

    std::uint64_t fnv1a(const std::string& text, std::uint64_t hash = 0xCBF29CE484222325ULL);
    std::string hex(std::uint64_t value);
    std::string data_fingerprint(const std::vector<std::filesystem::path>& dirs);
    std::string data_dir_fingerprint(const std::filesystem::path& data);

    RunTotals run_totals(const ArenaResult& result);
    RunTotals quick_totals(const RunRecord& run, const std::vector<Replay>& games);
    RunTotals played_totals(const CardDB& db, const RunRecord& run, const std::vector<Replay>& games);

    std::string agent_identity(const RunAgent& agent);
    std::string game_key(const StoredGame& game);
    std::string run_id(const RunRecord& run);

    nlohmann::ordered_json to_json(const RunRecord& run);
    RunRecord run_from_json(const nlohmann::ordered_json& json);

    std::string store_run(const std::filesystem::path& store, RunRecord run, const std::vector<Replay>& games);
    std::vector<RunRecord> stored_runs(const std::filesystem::path& store);
    std::vector<Replay> run_games(const std::filesystem::path& store, const RunRecord& run);
    std::vector<StoredGame> stored_games(const std::filesystem::path& store, const std::string& data = "");
    void check_run(const CardDB& db, const std::filesystem::path& store, const RunRecord& run);

} // namespace pokebot
