#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "agents/random/random_agent.hpp"
#include "harness/arena.hpp"
#include "harness/replay/store.hpp"
#include "support/real_decks.hpp"

using pokebot::ArenaDeck;
using pokebot::Decklist;
using pokebot::GameResult;
using pokebot::Replay;
using pokebot::RunAgent;
using pokebot::RunRecord;
using pokebot::StoreError;

namespace {

    struct TempDir {
        std::filesystem::path path;

        TempDir() {
            std::random_device rd;
            path = std::filesystem::temp_directory_path() / ("pokebot-test-store-" + std::to_string(rd()));
            std::filesystem::create_directories(path);
        }
        ~TempDir() {
            std::error_code ignored;
            std::filesystem::remove_all(path, ignored);
        }
    };

    void write(const std::filesystem::path& path, const std::string& text) {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << text;
    }

    Decklist deck_of(const std::string& name) {
        Decklist deck;
        deck.entries.push_back(pokebot::DeckEntry{56, name, "SVI", 1});
        deck.entries.push_back(pokebot::DeckEntry{4, "Fire Energy", "SVE", 2});
        return deck;
    }

    struct Made {
        RunRecord run;
        std::vector<Replay> games;
    };

    Made made_run(std::uint64_t seed, int games, const std::string& time, const std::string& data = "d1") {
        Made made;
        made.run.agents = {RunAgent{"greedy-A", "greedy", "greedy", "0.1.0"}, RunAgent{"random-B", "random", "random", "0.1.0"}};
        made.run.decks = {ArenaDeck{"one.txt", deck_of("Pikachu")}, ArenaDeck{"two.txt", deck_of("Eevee")}};
        made.run.seed = seed;
        made.run.games = games;
        made.run.threads = 2;
        made.run.program = "0.1.0";
        made.run.data = data;
        made.run.time = time;
        made.run.seconds = 1.5;
        const std::size_t n = made.run.decks.size();
        for (std::size_t pairing = 0; pairing < n * n; ++pairing) {
            for (int g = 0; g < games; ++g) {
                const int a_seat = g % 2;
                Replay replay;
                replay.seed = seed + static_cast<std::uint64_t>(g / 2);
                const pokebot::ReplayPlayer a{made.run.decks[pairing / n].name, "greedy-A", made.run.decks[pairing / n].list};
                const pokebot::ReplayPlayer b{made.run.decks[pairing % n].name, "random-B", made.run.decks[pairing % n].list};
                replay.players[0] = a_seat == 0 ? a : b;
                replay.players[1] = a_seat == 0 ? b : a;
                replay.result = (replay.seed + pairing) % 3 == 0 ? GameResult::Player1Wins : GameResult::Player0Wins;
                made.games.push_back(replay);
            }
        }
        made.run.totals = pokebot::quick_totals(made.run, made.games);
        return made;
    }

} // namespace

TEST_CASE("the data fingerprint follows the files' contents, not their line endings, and covers cards and archetypes", "[store]") {
    const TempDir dir;
    write(dir.path / "cards/a.json", "{\n\"x\": 1\n}\n");
    write(dir.path / "cards/sub/b.json", "{}\n");
    const std::vector<std::filesystem::path> dirs{dir.path / "cards"};
    const std::string first = pokebot::data_fingerprint(dirs);
    CHECK(first.size() == 16);

    write(dir.path / "cards/a.json", "{\r\n\"x\": 1\r\n}\r\n");
    CHECK(pokebot::data_fingerprint(dirs) == first);

    write(dir.path / "cards/a.json", "{\n\"x\": 2\n}\n");
    CHECK(pokebot::data_fingerprint(dirs) != first);

    write(dir.path / "cards/a.json", "{\n\"x\": 1\n}\n");
    write(dir.path / "cards/c.json", "{}\n");
    CHECK(pokebot::data_fingerprint(dirs) != first);

    std::filesystem::remove(dir.path / "cards/c.json");
    CHECK(pokebot::data_fingerprint(dirs) == first);
    CHECK(pokebot::data_fingerprint({dir.path / "cards", dir.path / "none"}) != first);

    write(dir.path / "data/cards/generated/a.json", "{}\n");
    write(dir.path / "data/cards/effects/a.json", "{}\n");
    write(dir.path / "data/archetypes/x.json", "{}\n");
    const std::filesystem::path data = dir.path / "data";
    CHECK(pokebot::data_dir_fingerprint(data) == pokebot::data_fingerprint({data / "cards/generated", data / "cards/effects", data / "archetypes"}));
}

TEST_CASE("a run is stored whole and read back as it was", "[store]") {
    const TempDir dir;
    const Made made = made_run(5, 4, "2026-12-07T15:30:12Z");
    const std::string id = pokebot::store_run(dir.path, made.run, made.games);
    CHECK(id.starts_with("20261207-153012-greedy-vs-random-"));
    CHECK(std::filesystem::exists(dir.path / "runs" / id / "run.json"));
    CHECK(std::filesystem::exists(dir.path / "runs" / id / "games.jsonl"));

    std::filesystem::create_directories(dir.path / "runs" / ".left-over.partial");
    const std::vector<RunRecord> runs = pokebot::stored_runs(dir.path);
    REQUIRE(runs.size() == 1);
    const RunRecord& run = runs.front();
    CHECK(run.id == id);
    CHECK(run.agents == made.run.agents);
    REQUIRE(run.decks.size() == 2);
    CHECK(run.decks[1].name == "two.txt");
    CHECK(run.decks[1].list == made.run.decks[1].list);
    CHECK(run.seed == 5);
    CHECK(run.games == 4);
    CHECK(run.threads == 2);
    CHECK(run.program == "0.1.0");
    CHECK(run.data == "d1");
    CHECK(run.time == "2026-12-07T15:30:12Z");
    CHECK(run.seconds == 1.5);
    CHECK(run.totals == made.run.totals);
    CHECK(run.totals.games == 16);
    CHECK(pokebot::run_games(dir.path, run) == made.games);
}

TEST_CASE("the store refuses a repeated run, totals that don't match and agents with one name", "[store]") {
    const TempDir dir;
    const Made made = made_run(5, 4, "2026-12-07T15:30:12Z");
    pokebot::store_run(dir.path, made.run, made.games);
    const Made again = made_run(5, 4, "2026-12-08T09:00:00Z");
    CHECK_THROWS_AS(pokebot::store_run(dir.path, again.run, again.games), StoreError);
    const Made new_data = made_run(5, 4, "2026-12-08T09:00:00Z", "d2");
    CHECK_NOTHROW(pokebot::store_run(dir.path, new_data.run, new_data.games));

    Made wrong = made_run(7, 4, "2026-12-07T16:00:00Z");
    ++wrong.run.totals.overall.wins;
    CHECK_THROWS_AS(pokebot::store_run(dir.path, wrong.run, wrong.games), StoreError);
    wrong = made_run(7, 4, "2026-12-07T16:00:00Z");
    wrong.games.pop_back();
    CHECK_THROWS_AS(pokebot::store_run(dir.path, wrong.run, wrong.games), StoreError);

    Made named = made_run(9, 2, "2026-12-07T17:00:00Z");
    named.run.agents[1].name = named.run.agents[0].name;
    CHECK_THROWS_AS(pokebot::store_run(dir.path, named.run, named.games), StoreError);
    CHECK(pokebot::stored_runs(dir.path).size() == 2);

    const RunRecord stored = pokebot::stored_runs(dir.path).front();
    std::ofstream(dir.path / "runs" / stored.id / "games.jsonl", std::ios::app) << pokebot::to_json(made.games.front()).dump() << '\n';
    CHECK_THROWS_AS(pokebot::run_games(dir.path, stored), StoreError);
}

TEST_CASE("a game in two runs is counted once, and runs on other data are left out", "[store]") {
    const TempDir dir;
    const Made first = made_run(1, 2, "2026-12-07T10:00:00Z");
    const Made second = made_run(1, 4, "2026-12-07T11:00:00Z");
    const Made other = made_run(20, 2, "2026-12-07T12:00:00Z", "d2");
    pokebot::store_run(dir.path, first.run, first.games);
    pokebot::store_run(dir.path, second.run, second.games);
    pokebot::store_run(dir.path, other.run, other.games);

    CHECK(pokebot::stored_games(dir.path, "d1").size() == 16);
    CHECK(pokebot::stored_games(dir.path, "d2").size() == 8);
    CHECK(pokebot::stored_games(dir.path).size() == 24);
    CHECK(pokebot::stored_games(dir.path, "d3").empty());

    for (const pokebot::StoredGame& game : pokebot::stored_games(dir.path, "d1")) {
        for (std::size_t seat = 0; seat < 2; ++seat) {
            CHECK(game.agents[seat].name == game.replay.players[seat].agent);
        }
    }
}

TEST_CASE("on the real decks, a stored arena run plays back to its totals", "[store]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    const std::vector<ArenaDeck> decks{ArenaDeck{"dragapult.txt", real->deck("dragapult")}, ArenaDeck{"basic-box.txt", real->deck("basic-box")}};
    const pokebot::Contestant a{"random-A", [](std::uint64_t seed) { return std::make_unique<pokebot::RandomAgent>(seed); }};
    const pokebot::Contestant b{"random-B", [](std::uint64_t seed) { return std::make_unique<pokebot::RandomAgent>(seed); }};
    pokebot::ArenaOptions options;
    options.games = 2;
    options.seed = 31;
    options.threads = 2;
    options.replay_every = 1;
    const pokebot::ArenaResult result = pokebot::run_arena(real->db, decks, a, b, options);

    RunRecord run;
    run.agents = {RunAgent{"random-A", "random", "random", "test"}, RunAgent{"random-B", "random", "random", "test"}};
    run.decks = decks;
    run.seed = options.seed;
    run.games = options.games;
    run.threads = result.threads;
    run.program = "0.1.0";
    run.data = "d1";
    run.time = "2026-12-07T15:30:12Z";
    run.seconds = result.seconds;
    run.totals = pokebot::run_totals(result);
    CHECK(pokebot::played_totals(real->db, run, result.replays) == run.totals);

    const TempDir dir;
    pokebot::store_run(dir.path, run, result.replays);
    const RunRecord stored = pokebot::stored_runs(dir.path).front();
    CHECK_NOTHROW(pokebot::check_run(real->db, dir.path, stored));

    RunRecord changed = stored;
    changed.totals.turns += 1;
    CHECK_THROWS_AS(pokebot::check_run(real->db, dir.path, changed), StoreError);
}
