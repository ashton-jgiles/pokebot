#include "harness/replay/store.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <thread>
#include <utility>

#include "harness/match.hpp"
#include "harness/labs/self_play.hpp"

namespace pokebot {

    namespace {

        using Json = nlohmann::ordered_json;

        constexpr std::size_t kEnds = 5;

        std::filesystem::path runs_dir(const std::filesystem::path& store) {
            return store / "runs";
        }

        std::string deck_text(const Decklist& deck) {
            std::string text;
            for (const DeckEntry& entry : deck.entries) {
                text += to_line(entry);
                text += '\n';
            }
            return text;
        }

        int a_seat(const RunRecord& run, const Replay& game) {
            for (int seat = 0; seat < kPlayers; ++seat) {
                if (game.players[static_cast<std::size_t>(seat)].agent == run.agents[0].name &&
                    game.players[static_cast<std::size_t>(opponent_of(seat))].agent == run.agents[1].name) {
                    return seat;
                }
            }
            throw StoreError("a game of run " + run.id + " isn't between its agents");
        }

        std::size_t deck_index(const RunRecord& run, const ReplayPlayer& player) {
            for (std::size_t i = 0; i < run.decks.size(); ++i) {
                if (run.decks[i].name == player.deck_name && run.decks[i].list == player.deck) {
                    return i;
                }
            }
            throw StoreError("a game of run " + run.id + " has a deck the run doesn't, " + player.deck_name);
        }

        RunTotals empty_totals(const RunRecord& run) {
            RunTotals totals;
            const std::size_t n = run.decks.size();
            for (std::size_t pairing = 0; pairing < n * n; ++pairing) {
                totals.pairings.push_back(PairingResult{pairing / n, pairing % n, Tally{}});
            }
            return totals;
        }

        std::size_t pairing_of(const RunRecord& run, const Replay& game, int seat) {
            const std::size_t a = deck_index(run, game.players[static_cast<std::size_t>(seat)]);
            const std::size_t b = deck_index(run, game.players[static_cast<std::size_t>(opponent_of(seat))]);
            return a * run.decks.size() + b;
        }

        bool same_quick(const RunTotals& quick, const RunTotals& stored) {
            return quick.overall == stored.overall && quick.pairings == stored.pairings && quick.games == stored.games && quick.actions == stored.actions;
        }

        Json tally_json(const Tally& tally) {
            return Json{{"wins", tally.wins}, {"losses", tally.losses}, {"draws", tally.draws}};
        }

        Tally tally_from(const Json& json) {
            return Tally{json.at("wins").get<long long>(), json.at("losses").get<long long>(), json.at("draws").get<long long>()};
        }

        Json ends_json(const std::array<long long, kEnds>& ends) {
            Json json = Json::object();
            for (std::size_t end = 0; end < kEnds; ++end) {
                json[to_string(static_cast<GameEnd>(end))] = ends[end];
            }
            return json;
        }

        std::array<long long, kEnds> ends_from(const Json& json) {
            std::array<long long, kEnds> ends{};
            for (std::size_t end = 0; end < kEnds; ++end) {
                ends[end] = json.at(to_string(static_cast<GameEnd>(end))).get<long long>();
            }
            return ends;
        }

        Json agent_json(const RunAgent& agent) {
            return Json{{"name", agent.name}, {"kind", agent.kind}, {"settings", agent.settings}, {"label", agent.label}};
        }

        RunAgent agent_from(const Json& json) {
            return RunAgent{json.at("name").get<std::string>(), json.at("kind").get<std::string>(), json.at("settings").get<std::string>(),
                            json.at("label").get<std::string>()};
        }

        Json deck_json(const ArenaDeck& deck) {
            Json lines = Json::array();
            for (const DeckEntry& entry : deck.list.entries) {
                lines.push_back(to_line(entry));
            }
            return Json{{"name", deck.name}, {"deck", lines}};
        }

        ArenaDeck deck_from(const Json& json) {
            std::string text;
            for (const Json& line : json.at("deck")) {
                text += line.get<std::string>();
                text += '\n';
            }
            std::istringstream in(text);
            return ArenaDeck{json.at("name").get<std::string>(), parse_decklist(in)};
        }

        Json totals_json(const RunTotals& totals) {
            Json pairings = Json::array();
            for (const PairingResult& pairing : totals.pairings) {
                Json one{{"a", pairing.deck_a}, {"b", pairing.deck_b}};
                one.update(tally_json(pairing.tally));
                pairings.push_back(one);
            }
            return Json{{"games", totals.games},
                        {"turns", totals.turns},
                        {"actions", totals.actions},
                        {"overall", tally_json(totals.overall)},
                        {"a_first", tally_json(totals.a_first)},
                        {"b_first", tally_json(totals.b_first)},
                        {"ends", ends_json(totals.ends)},
                        {"a_wins_by", ends_json(totals.a_wins_by)},
                        {"a_losses_by", ends_json(totals.a_losses_by)},
                        {"pairings", pairings}};
        }

        RunTotals totals_from(const Json& json) {
            RunTotals totals;
            totals.games = json.at("games").get<long long>();
            totals.turns = json.at("turns").get<long long>();
            totals.actions = json.at("actions").get<long long>();
            totals.overall = tally_from(json.at("overall"));
            totals.a_first = tally_from(json.at("a_first"));
            totals.b_first = tally_from(json.at("b_first"));
            totals.ends = ends_from(json.at("ends"));
            totals.a_wins_by = ends_from(json.at("a_wins_by"));
            totals.a_losses_by = ends_from(json.at("a_losses_by"));
            for (const Json& one : json.at("pairings")) {
                totals.pairings.push_back(PairingResult{one.at("a").get<std::size_t>(), one.at("b").get<std::size_t>(), tally_from(one)});
            }
            return totals;
        }

        bool same_run(const RunRecord& a, const RunRecord& b) {
            if (a.data != b.data || a.seed != b.seed || a.games != b.games || a.decks.size() != b.decks.size()) {
                return false;
            }
            for (std::size_t i = 0; i < a.agents.size(); ++i) {
                if (agent_identity(a.agents[i]) != agent_identity(b.agents[i])) {
                    return false;
                }
            }
            for (std::size_t i = 0; i < a.decks.size(); ++i) {
                if (a.decks[i].list != b.decks[i].list) {
                    return false;
                }
            }
            return true;
        }

        std::string read_text(const std::filesystem::path& path) {
            std::ifstream in(path, std::ios::binary);
            if (!in) {
                throw StoreError("cannot open " + path.string());
            }
            return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }

        void rename_run(const std::filesystem::path& from, const std::filesystem::path& to) {
            for (int attempt = 1;; ++attempt) {
                std::error_code error;
                std::filesystem::rename(from, to, error);
                if (!error) {
                    return;
                }
                if (attempt == 10) {
                    throw StoreError("cannot rename " + from.string() + " to " + to.string() + ": " + error.message() +
                                     "; the run is kept in " + from.string());
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100 * attempt));
            }
        }

    } // namespace

    std::uint64_t fnv1a(const std::string& text, std::uint64_t hash) {
        for (const char c : text) {
            hash ^= static_cast<unsigned char>(c);
            hash *= 0x100000001B3ULL;
        }
        return hash;
    }

    std::string hex(std::uint64_t value) {
        static constexpr char kDigits[] = "0123456789abcdef";
        std::string text(16, '0');
        for (std::size_t i = 16; i-- > 0;) {
            text[i] = kDigits[value & 0xF];
            value >>= 4;
        }
        return text;
    }

    std::string data_fingerprint(const std::vector<std::filesystem::path>& dirs) {
        std::uint64_t hash = fnv1a("pokebot data");
        for (const std::filesystem::path& dir : dirs) {
            const std::string root = dir.filename().generic_string();
            if (!std::filesystem::is_directory(dir)) {
                hash = fnv1a("missing " + root + '\n', hash);
                continue;
            }
            std::vector<std::filesystem::path> files;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(dir)) {
                if (entry.is_regular_file()) {
                    files.push_back(entry.path());
                }
            }
            std::sort(files.begin(), files.end(), [&](const auto& x, const auto& y) {
                return x.lexically_relative(dir).generic_string() < y.lexically_relative(dir).generic_string();
            });
            for (const std::filesystem::path& file : files) {
                std::string text = read_text(file);
                text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
                hash = fnv1a(root + '/' + file.lexically_relative(dir).generic_string() + '\0', hash);
                hash = fnv1a(text + '\0', hash);
            }
        }
        return hex(hash);
    }

    std::string data_dir_fingerprint(const std::filesystem::path& data) {
        return data_fingerprint({data / "cards" / "generated", data / "cards" / "effects", data / "archetypes"});
    }

    RunTotals run_totals(const ArenaResult& result) {
        RunTotals totals;
        totals.overall = result.overall;
        totals.a_first = result.a_first;
        totals.b_first = result.b_first;
        totals.pairings = result.pairings;
        totals.ends = result.ends;
        totals.a_wins_by = result.a_wins_by;
        totals.a_losses_by = result.a_losses_by;
        totals.games = result.games;
        totals.turns = result.turns;
        totals.actions = result.actions;
        return totals;
    }

    RunTotals quick_totals(const RunRecord& run, const std::vector<Replay>& games) {
        RunTotals totals = empty_totals(run);
        for (const Replay& game : games) {
            const int seat = a_seat(run, game);
            totals.pairings[pairing_of(run, game, seat)].tally.add(game.result, seat);
            totals.overall.add(game.result, seat);
            ++totals.games;
            totals.actions += static_cast<long long>(game.actions.size());
        }
        return totals;
    }

    RunTotals played_totals(const CardDB& db, const RunRecord& run, const std::vector<Replay>& games) {
        RunTotals totals = empty_totals(run);
        for (const Replay& game : games) {
            const int seat = a_seat(run, game);
            const GameState end = play_back(replay_table(db, game), game);
            totals.pairings[pairing_of(run, game, seat)].tally.add(game.result, seat);
            totals.overall.add(game.result, seat);
            (end.first_player == seat ? totals.a_first : totals.b_first).add(game.result, seat);
            const auto how = static_cast<std::size_t>(how_game_ended(end));
            ++totals.ends[how];
            if (game.result == (seat == 0 ? GameResult::Player0Wins : GameResult::Player1Wins)) {
                ++totals.a_wins_by[how];
            } else if (game.result == (seat == 0 ? GameResult::Player1Wins : GameResult::Player0Wins)) {
                ++totals.a_losses_by[how];
            }
            ++totals.games;
            totals.turns += end.turn;
            totals.actions += static_cast<long long>(game.actions.size());
        }
        return totals;
    }

    std::string agent_identity(const RunAgent& agent) {
        return agent.kind + '\n' + agent.settings + '\n' + agent.label;
    }

    std::string game_key(const StoredGame& game) {
        std::string text = game.data + '\n' + std::to_string(game.replay.seed) + '\n';
        for (std::size_t seat = 0; seat < game.agents.size(); ++seat) {
            text += agent_identity(game.agents[seat]) + '\n' + deck_text(game.replay.players[seat].deck) + '\n';
        }
        return hex(fnv1a(text));
    }

    std::string run_id(const RunRecord& run) {
        std::string digits;
        for (const char c : run.time) {
            if (std::isdigit(static_cast<unsigned char>(c)) && digits.size() < 14) {
                digits += c;
            }
        }
        if (digits.size() > 8) {
            digits.insert(8, "-");
        }
        std::string text = std::to_string(run.seed) + '\n' + std::to_string(run.games) + '\n' + run.time + '\n';
        for (const RunAgent& agent : run.agents) {
            text += agent_identity(agent) + '\n';
        }
        for (const ArenaDeck& deck : run.decks) {
            text += deck_text(deck.list) + '\n';
        }
        const std::string tail = run.agents[0].kind + "-vs-" + run.agents[1].kind + "-" + hex(fnv1a(text)).substr(0, 8);
        return digits.empty() ? tail : digits + "-" + tail;
    }

    nlohmann::ordered_json to_json(const RunRecord& run) {
        Json decks = Json::array();
        for (const ArenaDeck& deck : run.decks) {
            decks.push_back(deck_json(deck));
        }
        return Json{{"format", "pokebot run"},
                    {"version", 1},
                    {"id", run.id},
                    {"time", run.time},
                    {"program", run.program},
                    {"data", run.data},
                    {"agents", Json::array({agent_json(run.agents[0]), agent_json(run.agents[1])})},
                    {"decks", decks},
                    {"seed", run.seed},
                    {"games", run.games},
                    {"threads", run.threads},
                    {"seconds", run.seconds},
                    {"totals", totals_json(run.totals)}};
    }

    RunRecord run_from_json(const nlohmann::ordered_json& json) {
        try {
            if (json.at("format") != "pokebot run" || json.at("version") != 1) {
                throw StoreError("not a pokebot run, version 1");
            }
            RunRecord run;
            run.id = json.at("id").get<std::string>();
            run.time = json.at("time").get<std::string>();
            run.program = json.at("program").get<std::string>();
            run.data = json.at("data").get<std::string>();
            const Json& agents = json.at("agents");
            if (agents.size() != 2) {
                throw StoreError("a run has two agents");
            }
            run.agents = {agent_from(agents[0]), agent_from(agents[1])};
            for (const Json& deck : json.at("decks")) {
                run.decks.push_back(deck_from(deck));
            }
            run.seed = json.at("seed").get<std::uint64_t>();
            run.games = json.at("games").get<int>();
            run.threads = json.at("threads").get<int>();
            run.seconds = json.at("seconds").get<double>();
            run.totals = totals_from(json.at("totals"));
            return run;
        } catch (const StoreError&) {
            throw;
        } catch (const std::exception& e) {
            throw StoreError(std::string("bad run: ") + e.what());
        }
    }

    std::string store_run(const std::filesystem::path& store, RunRecord run, const std::vector<Replay>& games) {
        if (run.agents[0].name.empty() || run.agents[0].name == run.agents[1].name) {
            throw StoreError("a run's two agents need different names");
        }
        if (run.decks.empty()) {
            throw StoreError("a run needs decks");
        }
        if (static_cast<long long>(games.size()) != run.totals.games || !same_quick(quick_totals(run, games), run.totals)) {
            throw StoreError("the run's totals don't match its games");
        }
        if (run.id.empty()) {
            run.id = run_id(run);
        }
        for (const RunRecord& stored : stored_runs(store)) {
            if (same_run(stored, run)) {
                throw StoreError("the store already has this run, as " + stored.id);
            }
        }
        const std::filesystem::path dir = runs_dir(store) / run.id;
        if (std::filesystem::exists(dir)) {
            throw StoreError(dir.string() + " already exists");
        }
        const std::filesystem::path partial = runs_dir(store) / ("." + run.id + ".partial");
        std::filesystem::remove_all(partial);
        std::filesystem::create_directories(partial);
        {
            std::ofstream out(partial / "run.json", std::ios::binary);
            out << to_json(run).dump(2) << '\n';
            out.flush();
            if (!out) {
                throw StoreError("cannot write " + (partial / "run.json").string());
            }
        }
        save_games(partial / "games.jsonl", games);
        rename_run(partial, dir);
        return run.id;
    }

    std::vector<RunRecord> stored_runs(const std::filesystem::path& store) {
        std::vector<RunRecord> runs;
        const std::filesystem::path dir = runs_dir(store);
        if (!std::filesystem::is_directory(dir)) {
            return runs;
        }
        for (const auto& entry : std::filesystem::directory_iterator(dir)) {
            const std::string name = entry.path().filename().string();
            if (!entry.is_directory() || name.starts_with(".")) {
                continue;
            }
            const std::filesystem::path file = entry.path() / "run.json";
            RunRecord run;
            try {
                run = run_from_json(Json::parse(read_text(file)));
            } catch (const nlohmann::json::exception& e) {
                throw StoreError(file.string() + ": " + e.what());
            } catch (const StoreError& e) {
                throw StoreError(file.string() + ": " + e.what());
            }
            if (run.id != name) {
                throw StoreError(file.string() + ": its id is " + run.id + ", not its folder's");
            }
            runs.push_back(std::move(run));
        }
        std::sort(runs.begin(), runs.end(), [](const RunRecord& a, const RunRecord& b) { return a.id < b.id; });
        return runs;
    }

    std::vector<Replay> run_games(const std::filesystem::path& store, const RunRecord& run) {
        std::vector<Replay> games = load_games(runs_dir(store) / run.id / "games.jsonl");
        if (static_cast<long long>(games.size()) != run.totals.games || !same_quick(quick_totals(run, games), run.totals)) {
            throw StoreError("run " + run.id + ": its totals don't match its games");
        }
        return games;
    }

    std::vector<StoredGame> stored_games(const std::filesystem::path& store, const std::string& data) {
        std::vector<StoredGame> found;
        std::set<std::string> seen;
        for (const RunRecord& run : stored_runs(store)) {
            if (!data.empty() && run.data != data) {
                continue;
            }
            for (Replay& game : run_games(store, run)) {
                const int seat = a_seat(run, game);
                StoredGame stored;
                stored.data = run.data;
                stored.agents[static_cast<std::size_t>(seat)] = run.agents[0];
                stored.agents[static_cast<std::size_t>(opponent_of(seat))] = run.agents[1];
                stored.replay = std::move(game);
                if (seen.insert(game_key(stored)).second) {
                    found.push_back(std::move(stored));
                }
            }
        }
        return found;
    }

    void check_run(const CardDB& db, const std::filesystem::path& store, const RunRecord& run) {
        const std::vector<Replay> games = run_games(store, run);
        if (played_totals(db, run, games) != run.totals) {
            throw StoreError("run " + run.id + ": its games play back to different totals");
        }
    }

} // namespace pokebot
