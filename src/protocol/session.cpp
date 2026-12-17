#include "protocol/session.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <random>
#include <string_view>
#include <system_error>
#include <utility>

#include "agents/evaluation/evaluation.hpp"
#include "agents/greedy/greedy_agent.hpp"
#include "agents/is_mcts/is_mcts.hpp"
#include "agents/is_mcts/is_mcts_agent.hpp"
#include "agents/planner/planner_agent.hpp"
#include "agents/random/random_agent.hpp"
#include "cards/validator/deck_validator.hpp"
#include "core/decklist.hpp"
#include "engine/engine.hpp"
#include "engine/observation/observation.hpp"
#include "harness/match.hpp"
#include "harness/replay/replay.hpp"

namespace pokebot::protocol {

    namespace {

        const long long kMaxActions = MatchOptions{}.max_actions;
        const long long kMaxIterations = 100000;
        const int kTimedIterations = 1000000;
        const double kMaxSeconds = 60.0;
        const double kDefaultSeconds = 0.5;
        constexpr int kBoth = -1;

        const Json& field(const Json& request, const char* name) {
            if (!request.contains(name)) {
                throw ProtocolError(std::string("missing '") + name + "'");
            }
            return request.at(name);
        }

        bool flag(const Json& request, const char* name) {
            const Json& value = field(request, name);
            if (!value.is_boolean()) {
                throw ProtocolError(std::string("'") + name + "' must be true or false");
            }
            return value.get<bool>();
        }

        std::string text(const Json& request, const char* name) {
            const Json& value = field(request, name);
            if (!value.is_string()) {
                throw ProtocolError(std::string("'") + name + "' must be a string");
            }
            return value.get<std::string>();
        }

        long long integer(const Json& request, const char* name) {
            const Json& value = field(request, name);
            if (!value.is_number_integer()) {
                throw ProtocolError(std::string("'") + name + "' must be a whole number");
            }
            return value.get<long long>();
        }

        int iterations(const Json& request) {
            const long long count = integer(request, "iterations");
            if (count < 1 || count > kMaxIterations) {
                throw ProtocolError("'iterations' must be from 1 to " + std::to_string(kMaxIterations));
            }
            return static_cast<int>(count);
        }

        void use_budget(const Json& request, IsMctsOptions& options) {
            if (request.contains("seconds")) {
                const Json& value = request.at("seconds");
                if (!value.is_number() || !(value.get<double>() > 0.0) || value.get<double>() > kMaxSeconds) {
                    throw ProtocolError("'seconds' must be more than 0 and at most " + std::to_string(static_cast<int>(kMaxSeconds)));
                }
                options.seconds = value.get<double>();
                options.iterations = kTimedIterations;
            }
            if (request.contains("iterations")) {
                options.iterations = iterations(request);
            }
            if (!request.contains("seconds") && !request.contains("iterations")) {
                options.seconds = kDefaultSeconds;
                options.iterations = kTimedIterations;
            }
        }

        std::uint64_t seed_of(const Json& request) {
            if (!request.contains("seed")) {
                std::random_device device;
                const std::uint64_t seed = (static_cast<std::uint64_t>(device()) << 32) ^ device();
                return seed & ((std::uint64_t{1} << 53) - 1);
            }
            const Json& seed = request.at("seed");
            if (seed.is_number_unsigned()) {
                return seed.get<std::uint64_t>();
            }
            if (!seed.is_number_integer() || seed.get<long long>() < 0) {
                throw ProtocolError("'seed' must be a whole number from 0 up");
            }
            return static_cast<std::uint64_t>(seed.get<long long>());
        }

        std::string utf8(const std::filesystem::path& path) {
            const std::u8string name = path.u8string();
            return std::string(name.begin(), name.end());
        }

        std::filesystem::path from_utf8(const std::string& name) {
            return std::filesystem::path(std::u8string(name.begin(), name.end()));
        }

        std::string_view end_name(GameEnd end) {
            switch (end) {
                case GameEnd::PrizeCards:
                    return "prize_cards";
                case GameEnd::NoPokemon:
                    return "no_pokemon";
                case GameEnd::DeckOut:
                    return "deck_out";
                case GameEnd::Draw:
                    return "draw";
                case GameEnd::ActionLimit:
                    return "action_limit";
            }
            return "unknown";
        }

        bool prepared_of(const Json& player) {
            if (!player.is_object() || !player.contains("prepared")) {
                return false;
            }
            const bool prepared = flag(player, "prepared");
            if (prepared && (!player.contains("agent") || player.at("agent") != "ismcts")) {
                throw ProtocolError("only an ismcts agent can be prepared: only it deals the opponent's unseen cards");
            }
            return prepared;
        }

        std::unique_ptr<Agent> make_agent(const Json& player, std::uint64_t seed, const DeckModel& model) {
            if (!player.is_object()) {
                throw ProtocolError("a player is an object with a 'kind'");
            }
            const std::string kind = text(player, "kind");
            if (kind == "person") {
                return nullptr;
            }
            if (kind != "agent") {
                throw ProtocolError("a player's kind is person or agent, not '" + kind + "'");
            }
            const std::string name = text(player, "agent");
            if (name == "random") {
                return std::make_unique<RandomAgent>(seed);
            }
            if (name == "biased") {
                return std::make_unique<BiasedRandomAgent>(seed);
            }
            if (name == "greedy") {
                return std::make_unique<GreedyAgent>(seed);
            }
            if (name == "planner") {
                return std::make_unique<PlannerAgent>(seed);
            }
            if (name == "ismcts") {
                IsMctsAgentOptions options;
                use_budget(player, options.search);
                return std::make_unique<IsMctsAgent>(seed, model, options);
            }
            throw ProtocolError("unknown agent '" + name + "' (try random, biased, greedy, planner or ismcts)");
        }

        int viewer_from(const Json& viewer, int person) {
            if (viewer == "both") {
                if (person >= 0) {
                    throw ProtocolError("the viewer can be \"both\" only when no person plays");
                }
                return kBoth;
            }
            if (!viewer.is_number_integer() || (viewer.get<long long>() != 0 && viewer.get<long long>() != 1)) {
                throw ProtocolError("'viewer' must be 0, 1 or \"both\"");
            }
            if (person >= 0 && viewer.get<long long>() != person) {
                throw ProtocolError("the viewer is the person playing, player " + std::to_string(person));
            }
            return static_cast<int>(viewer.get<long long>());
        }

        std::string agent_name(const Json& player) {
            return text(player, "kind") == "person" ? std::string("person") : text(player, "agent");
        }

        Json viewer_json(int viewer) {
            return viewer == kBoth ? Json("both") : Json(viewer);
        }

        Json both_view(const GameState& state) {
            const int decider = state.is_over() ? 0 : state.decision().player;
            const int other = 1 - decider;
            Json view = observation_view(observe(state, decider));
            view["players"][static_cast<std::size_t>(other)] = observation_view(observe(state, other))["players"][static_cast<std::size_t>(other)];
            view["viewer"] = "both";
            return view;
        }

        Json view_of(const GameState& state, int viewer) {
            return viewer == kBoth ? both_view(state) : observation_view(observe(state, viewer));
        }

        bool plain_name(const std::string& name) {
            return !name.empty() && name.find_first_of("/\\:") == std::string::npos && name.find("..") == std::string::npos;
        }

        std::string read_text(const std::filesystem::path& path) {
            std::ifstream in(path, std::ios::binary);
            if (!in) {
                throw ProtocolError("couldn't read " + utf8(path));
            }
            return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }

        void check_playable(const Decklist& list, const std::string& name, const CardDB& db) {
            std::vector<std::string> problems = validate_deck(list, db, ": it isn't imported").problems;
            if (problems.empty()) {
                for (const DeckEntry& entry : list.entries) {
                    if (const CardDef* card = db.find(card_id(entry))) {
                        for (const std::string& item : readiness_gaps(*card)) {
                            problems.push_back("needs effects: " + item);
                        }
                    }
                }
            }
            if (problems.empty()) {
                return;
            }
            std::string message = "deck '" + name + "' can't be played: ";
            for (std::size_t i = 0; i < problems.size(); ++i) {
                message += (i == 0 ? "" : "; ") + problems[i];
            }
            throw ProtocolError(message);
        }

    } // namespace

    struct Session::Game {
        Game(std::shared_ptr<const CardDB> card_db, std::shared_ptr<const DeckModel> deck_model, const Decklist& first, const Decklist& second,
             std::uint64_t game_seed)
            : db(std::move(card_db)), model(std::move(deck_model)), table(CardTable(*db, first, second).shuffled(~game_seed)), state(pokebot::new_game(table, game_seed)), start(state), seed(game_seed) {}

        std::shared_ptr<const CardDB> db;
        std::shared_ptr<const DeckModel> model;
        CardTable table;
        GameState state;
        GameState start;
        std::uint64_t seed = 0;
        std::array<std::unique_ptr<ArchetypeLibrary>, kPlayers> prepared_libraries;
        std::array<std::unique_ptr<DeckModel>, kPlayers> prepared_models;
        std::array<std::unique_ptr<Agent>, kPlayers> agents;
        std::array<ReplayPlayer, kPlayers> players;
        std::vector<Action> actions;
        bool opened = false;
        int viewer = 0;
        long long decision = 0;

        bool finished() const { return state.is_over() || decision >= kMaxActions; }
        bool persons_turn() const { return !opened && !finished() && agents[state.decision().player] == nullptr; }
        bool has_person() const { return agents[0] == nullptr || agents[1] == nullptr; }
    };

    ArchetypeLibrary prepared_library(const Decklist& opponent, const std::string& name, const CardDB& db) {
        ArchetypeLibrary library;
        library.add("prepared", name, opponent, db);
        return library;
    }

    Session::Session(const CardDB& db, const DeckModel& model, std::vector<DeckFolder> decks, const CardTextSource& text, Send send,
                     std::filesystem::path replays)
        : db_(std::shared_ptr<const CardDB>(), &db), model_(std::shared_ptr<const DeckModel>(), &model), decks_(std::move(decks)), replays_(std::move(replays)), text_(text), send_(std::move(send)) {}

    Session::Session(std::shared_ptr<const Cards> cards, std::vector<DeckFolder> decks, const CardTextSource& text, Send send,
                     std::filesystem::path replays, Lab* lab)
        : db_(cards, &cards->db), model_(cards, &cards->model), decks_(std::move(decks)), replays_(std::move(replays)), text_(text), send_(std::move(send)), lab_(lab) {}

    Session::~Session() = default;

    Json Session::handle(const Json& request) {
        Json reply{{"id", request.is_object() && request.contains("id") ? request.at("id") : Json(nullptr)}};
        try {
            if (!request.is_object()) {
                throw ProtocolError("a request is a JSON object");
            }
            const Json fields = answer(text(request, "type"), request);
            reply["ok"] = true;
            for (const auto& item : fields.items()) {
                reply[item.key()] = item.value();
            }
        } catch (const std::exception& error) {
            reply["ok"] = false;
            reply["error"] = error.what();
        }
        return reply;
    }

    Json Session::answer(const std::string& type, const Json& request) {
        if (type == "hello") {
            return hello();
        }
        if (type == "decks") {
            return decks();
        }
        if (type == "card") {
            return card(request);
        }
        if (type == "new_game") {
            return new_game(request);
        }
        if (type == "view") {
            return view();
        }
        if (type == "act") {
            return act(request);
        }
        if (type == "advance") {
            return advance(request);
        }
        if (type == "analyze") {
            return analyze(request);
        }
        if (type == "close") {
            return close();
        }
        if (type == "review") {
            return review();
        }
        if (type == "save_replay") {
            return store_replay(request);
        }
        if (type == "replays") {
            return list_replays();
        }
        if (type == "open_replay") {
            return open_replay(request);
        }
        if (type == "deck") {
            return deck_text(request);
        }
        if (type == "check_deck") {
            return check_deck(request);
        }
        if (type == "search") {
            return search_cards(request);
        }
        if (type == "catalog") {
            return catalog_state(request);
        }
        if (type == "import_cards") {
            return import_cards(request);
        }
        if (type == "save_deck") {
            return save_deck(request);
        }
        throw ProtocolError("unknown type '" + type + "'");
    }

    Json Session::hello() const {
        return Json{{"version", kVersion}, {"engine", "pokebot"}, {"text_source", text_.name()}};
    }

    Json Session::decks() const {
        Json list = Json::array();
        for (const DeckFolder& folder : decks_) {
            std::error_code error;
            if (!std::filesystem::is_directory(folder.path, error)) {
                continue;
            }
            std::vector<std::string> names;
            for (const auto& file : std::filesystem::directory_iterator(folder.path)) {
                if (file.path().extension() == ".txt") {
                    names.push_back(utf8(file.path().stem()));
                }
            }
            std::sort(names.begin(), names.end());
            for (const std::string& name : names) {
                Json entry{{"name", name}, {"source", folder.source}};
                if (lab_ != nullptr) {
                    try {
                        const Json check = lab_->check(read_text(folder.path / from_utf8(name + ".txt")), *db_);
                        entry["check"] = Json{{"legal", check.at("legal")},
                                              {"cards", check.at("cards")},
                                              {"ready", check.at("ready")},
                                              {"to_import", check.at("to_import").size()}};
                    } catch (const std::exception& failure) {
                        entry["check"] = Json{{"error", failure.what()}};
                    }
                }
                list.push_back(entry);
            }
        }
        return Json{{"decks", list}};
    }

    Json Session::card(const Json& request) const {
        const std::string id = text(request, "card");
        const CardDef* def = db_->find(id);
        if (def == nullptr) {
            throw ProtocolError("no card '" + id + "'");
        }
        return Json{{"card", card_view(*def, text_)}};
    }

    DeckFolder Session::find_deck(const Json& deck) const {
        const bool named = deck.is_string();
        if (!named && !deck.is_object()) {
            throw ProtocolError("a deck is a name, or an object with a 'name' and a 'source'");
        }
        const std::string name = named ? deck.get<std::string>() : text(deck, "name");
        const std::string source = named ? std::string() : text(deck, "source");
        if (!plain_name(name)) {
            throw ProtocolError("'" + name + "' isn't a deck name");
        }
        std::vector<const DeckFolder*> found;
        DeckFolder deck_file;
        for (const DeckFolder& folder : decks_) {
            if (!source.empty() && folder.source != source) {
                continue;
            }
            const std::filesystem::path file = folder.path / from_utf8(name + ".txt");
            std::error_code error;
            if (std::filesystem::is_regular_file(file, error)) {
                found.push_back(&folder);
                deck_file = DeckFolder{folder.source, file};
            }
        }
        if (found.size() > 1) {
            throw ProtocolError("deck '" + name + "' is in both " + found[0]->source + " and " + found[1]->source + "; give its source");
        }
        if (found.empty()) {
            throw ProtocolError("no deck '" + name + "'" + (source.empty() ? std::string() : " in " + source));
        }
        return deck_file;
    }

    Json Session::new_game(const Json& request) {
        const Json& decks = field(request, "decks");
        const Json& players = field(request, "players");
        if (!decks.is_array() || decks.size() != kPlayers || !players.is_array() || players.size() != kPlayers) {
            throw ProtocolError("a game needs two decks and two players");
        }
        const std::uint64_t seed = seed_of(request);
        const std::filesystem::path first_path = find_deck(decks[0]).path;
        const std::filesystem::path second_path = find_deck(decks[1]).path;
        const Decklist first = load_decklist(first_path);
        const Decklist second = load_decklist(second_path);
        check_playable(first, utf8(first_path.stem()), *db_);
        check_playable(second, utf8(second_path.stem()), *db_);
        auto game = std::make_unique<Game>(db_, model_, first, second, seed);
        game->players[0] = ReplayPlayer{utf8(first_path.filename()), {}, first};
        game->players[1] = ReplayPlayer{utf8(second_path.filename()), {}, second};
        int person = -1;
        for (std::size_t p = 0; p < game->agents.size(); ++p) {
            const DeckModel* model = game->model.get();
            if (prepared_of(players[p])) {
                const std::size_t other = 1 - p;
                game->prepared_libraries[p] = std::make_unique<ArchetypeLibrary>(prepared_library(game->players[other].deck, game->players[other].deck_name, *db_));
                game->prepared_models[p] = std::make_unique<DeckModel>(*game->prepared_libraries[p]);
                model = game->prepared_models[p].get();
            }
            game->agents[p] = make_agent(players[p], seed * 2 + p, *model);
            game->players[p].agent = agent_name(players[p]);
            if (game->agents[p] == nullptr) {
                if (person >= 0) {
                    throw ProtocolError("only one person can play: each would see the other's hand");
                }
                person = static_cast<int>(p);
            }
        }
        game->viewer = person >= 0 ? person : 0;
        if (request.contains("viewer")) {
            game->viewer = viewer_from(request.at("viewer"), person);
        }
        game_ = std::move(game);
        if (person >= 0) {
            stop_ = false;
            play_agents();
        }
        Json reply{{"seed", seed}, {"viewer", viewer_json(game_->viewer)}};
        const Json current = state();
        for (const auto& item : current.items()) {
            reply[item.key()] = item.value();
        }
        return reply;
    }

    Json Session::view() const {
        return state();
    }

    Json Session::act(const Json& request) {
        Game& current = game();
        if (current.opened) {
            throw ProtocolError("this game is a replay: it can only be reviewed");
        }
        if (current.finished()) {
            throw ProtocolError("the game is over");
        }
        if (!current.persons_turn()) {
            throw ProtocolError("this decision isn't yours");
        }
        const long long decision = integer(request, "decision");
        if (decision != current.decision) {
            throw ProtocolError("decision " + std::to_string(decision) + " is past; this is decision " + std::to_string(current.decision));
        }
        const long long choice = integer(request, "choice");
        const std::vector<Action> legal = legal_actions(current.state);
        if (choice < 0 || choice >= static_cast<long long>(legal.size())) {
            throw ProtocolError("'choice' must be from 0 to " + std::to_string(legal.size() - 1));
        }
        stop_ = false;
        play(legal[static_cast<std::size_t>(choice)]);
        play_agents();
        return state();
    }

    Json Session::advance(const Json& request) {
        Game& current = game();
        if (current.opened) {
            throw ProtocolError("this game is a replay: it can only be reviewed");
        }
        if (current.finished()) {
            throw ProtocolError("the game is over");
        }
        if (current.persons_turn()) {
            throw ProtocolError("this decision is yours; answer it with act");
        }
        const bool to_turn_end = request.contains("turn") && flag(request, "turn");
        if (to_turn_end && request.contains("actions")) {
            throw ProtocolError("give 'actions' or 'turn', not both");
        }
        long long actions = current.has_person() ? kMaxActions : 1;
        if (request.contains("actions")) {
            actions = integer(request, "actions");
            if (actions < 1 || actions > kMaxActions) {
                throw ProtocolError("'actions' must be from 1 to " + std::to_string(kMaxActions));
            }
        }
        stop_ = false;
        const auto turn = current.state.turn;
        for (long long played = 0; !current.finished() && !current.persons_turn() && !stop_; ++played) {
            if ((to_turn_end && !current.has_person()) ? current.state.turn != turn : played == actions) {
                break;
            }
            play_agent();
        }
        return state();
    }

    Json Session::analyze(const Json& request) const {
        const Game& current = game();
        if (current.finished()) {
            throw ProtocolError("the game is over");
        }
        if (current.state.decision().player != current.viewer) {
            throw ProtocolError("analysis is only of the viewer's own decision");
        }
        if (current.state.turn == 0) {
            throw ProtocolError("there's no analysis during setup");
        }
        IsMctsOptions options = IsMctsAgentOptions{}.search;
        use_budget(request, options);
        const Observation observation = observe(current.state, current.viewer);
        SearchControl control;
        control.stop = &stop_;
        control.on_progress = [&](const SearchProgress& progress) {
            if (send_) {
                send_(Json{{"type", "analysis"},
                           {"decision", current.decision},
                           {"iterations", progress.iterations},
                           {"seconds", progress.seconds},
                           {"analysis", analysis_view(observation, progress.choices)}});
            }
        };
        stop_ = false;
        IsMcts search(*current.model, current.seed * 0x9E3779B97F4A7C15ULL + static_cast<std::uint64_t>(current.decision), options);
        const std::vector<RootChoice> choices = search.search(observation, control);
        return Json{{"decision", current.decision},
                    {"iterations", search.stats().iterations},
                    {"seconds", search.stats().seconds},
                    {"analysis", analysis_view(observation, choices)}};
    }

    void Session::stop() {
        stop_ = true;
    }

    Json Session::close() {
        game_.reset();
        return Json::object();
    }

    Json Session::review() const {
        const Game& current = game();
        const Weights weights = learned_weights();
        Json players = Json::array();
        for (const ReplayPlayer& player : current.players) {
            players.push_back(Json{{"deck", player.deck_name}, {"agent", player.agent}});
        }
        for (std::size_t p = 0; p < current.prepared_models.size(); ++p) {
            if (current.prepared_models[p] != nullptr) {
                players[p]["prepared"] = true;
            }
        }
        Json actions = Json::array();
        GameState state = current.start;
        long long decision = 0;
        for (const Action& action : current.actions) {
            const GameState before = state;
            apply_legal(state, action);
            ++decision;
            Json step = event_view(before, action, state, current.viewer == kBoth ? before.decision().player : current.viewer);
            step.erase("type");
            step["decision"] = decision;
            step["turn"] = before.turn;
            step["e"] = evaluate(state, 0, weights);
            step["view"] = view_of(state, current.viewer);
            actions.push_back(step);
        }
        return Json{{"seed", current.seed},
                    {"viewer", viewer_json(current.viewer)},
                    {"players", players},
                    {"start", Json{{"e", evaluate(current.start, 0, weights)}, {"view", view_of(current.start, current.viewer)}}},
                    {"actions", actions},
                    {"ended_by", current.finished() ? Json(end_name(how_game_ended(current.state))) : Json(nullptr)}};
    }

    std::filesystem::path Session::replay_path(const std::string& name) const {
        if (replays_.empty()) {
            throw ProtocolError("this session keeps no replays");
        }
        if (!plain_name(name)) {
            throw ProtocolError("'" + name + "' isn't a replay name");
        }
        return replays_ / from_utf8(name + ".json");
    }

    Json Session::store_replay(const Json& request) const {
        const Game& current = game();
        const std::string name = text(request, "name");
        const std::filesystem::path path = replay_path(name);
        std::error_code error;
        if (std::filesystem::exists(path, error)) {
            throw ProtocolError("there's already a replay '" + name + "'");
        }
        Replay replay;
        replay.seed = current.seed;
        replay.players = current.players;
        replay.actions = current.actions;
        replay.result = current.state.result;
        pokebot::save_replay(replay, path);
        return Json{{"name", name}};
    }

    Json Session::list_replays() const {
        if (replays_.empty()) {
            throw ProtocolError("this session keeps no replays");
        }
        std::vector<std::string> names;
        std::error_code error;
        if (std::filesystem::is_directory(replays_, error)) {
            for (const auto& file : std::filesystem::directory_iterator(replays_)) {
                if (file.path().extension() == ".json") {
                    names.push_back(utf8(file.path().stem()));
                }
            }
        }
        std::sort(names.begin(), names.end());
        return Json{{"replays", names}};
    }

    Json Session::open_replay(const Json& request) {
        const std::string name = text(request, "name");
        const std::filesystem::path path = replay_path(name);
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error)) {
            throw ProtocolError("no replay '" + name + "'");
        }
        const Replay replay = load_replay(path);
        auto opened = std::make_unique<Game>(db_, model_, replay.players[0].deck, replay.players[1].deck, replay.seed);
        opened->state = play_back(opened->table, replay);
        opened->players = replay.players;
        opened->actions = replay.actions;
        opened->decision = static_cast<long long>(replay.actions.size());
        opened->opened = true;
        opened->viewer = request.contains("viewer") ? viewer_from(request.at("viewer"), -1) : kBoth;
        game_ = std::move(opened);
        Json reply{{"name", name}, {"seed", game_->seed}, {"viewer", viewer_json(game_->viewer)}};
        const Json current = state();
        for (const auto& item : current.items()) {
            reply[item.key()] = item.value();
        }
        return reply;
    }

    Lab& Session::lab() const {
        if (lab_ == nullptr) {
            throw ProtocolError("this session has no deck lab");
        }
        return *lab_;
    }

    Json Session::deck_text(const Json& request) const {
        const DeckFolder found = find_deck(field(request, "deck"));
        return Json{{"name", utf8(found.path.stem())}, {"source", found.source}, {"text", read_text(found.path)}};
    }

    Json Session::check_deck(const Json& request) {
        return lab().check(text(request, "text"), *db_);
    }

    Json Session::search_cards(const Json& request) {
        const std::string kind = request.contains("kind") ? text(request, "kind") : std::string();
        if (!kind.empty() && kind != "pokemon" && kind != "trainer" && kind != "energy") {
            throw ProtocolError("'kind' must be pokemon, trainer or energy");
        }
        const long long limit = request.contains("limit") ? integer(request, "limit") : 50;
        if (limit < 1 || limit > 500) {
            throw ProtocolError("'limit' must be from 1 to 500");
        }
        return lab().search(text(request, "text"), kind, static_cast<int>(limit));
    }

    Json Session::catalog_state(const Json& request) {
        return lab().catalog(request.contains("download") && flag(request, "download"));
    }

    Json Session::import_cards(const Json& request) {
        Lab& importer = lab();
        const Json& ids = field(request, "cards");
        if (!ids.is_array() || ids.empty()) {
            throw ProtocolError("'cards' must be a list of card ids");
        }
        std::vector<std::string> list;
        for (const Json& id : ids) {
            if (!id.is_string()) {
                throw ProtocolError("'cards' must be a list of card ids");
            }
            list.push_back(id.get<std::string>());
        }
        Json report = Json::object();
        const std::shared_ptr<const Cards> cards = importer.import_cards(list, report);
        report["swapped"] = cards != nullptr;
        if (cards != nullptr) {
            db_ = std::shared_ptr<const CardDB>(cards, &cards->db);
            model_ = std::shared_ptr<const DeckModel>(cards, &cards->model);
        }
        return report;
    }

    Json Session::save_deck(const Json& request) {
        const std::string name = text(request, "name");
        const std::string list = text(request, "text");
        const bool overwrite = request.contains("overwrite") && flag(request, "overwrite");
        if (!plain_name(name)) {
            throw ProtocolError("'" + name + "' isn't a deck name");
        }
        const auto own = std::find_if(decks_.begin(), decks_.end(), [](const DeckFolder& folder) { return folder.source == "user"; });
        if (own == decks_.end()) {
            throw ProtocolError("this session keeps no decks of its own");
        }
        const std::filesystem::path path = own->path / from_utf8(name + ".txt");
        std::error_code error;
        if (std::filesystem::exists(path, error) && !overwrite) {
            throw ProtocolError("there's already a deck '" + name + "'; save it with \"overwrite\": true to replace it");
        }
        std::filesystem::create_directories(own->path);
        std::ofstream out(path, std::ios::binary);
        out << list;
        if (!out) {
            throw ProtocolError("couldn't write " + utf8(path));
        }
        return Json{{"name", name}, {"source", own->source}};
    }

    Session::Game& Session::game() const {
        if (game_ == nullptr) {
            throw ProtocolError("there's no game; start one with new_game");
        }
        return *game_;
    }

    void Session::play_agents() {
        Game& current = game();
        while (!current.finished() && !current.persons_turn() && !stop_) {
            play_agent();
        }
    }

    void Session::play_agent() {
        Game& current = game();
        Agent& agent = *current.agents[current.state.decision().player];
        const std::vector<Action> legal = legal_actions(current.state);
        const Action action = ask(agent, current.state, legal);
        if (std::find(legal.begin(), legal.end(), action) == legal.end()) {
            throw std::logic_error("the " + agent.name() + " agent chose an action that isn't legal");
        }
        play(action);
    }

    void Session::play(const Action& action) {
        Game& current = game();
        const GameState before = current.state;
        apply_legal(current.state, action);
        current.actions.push_back(action);
        ++current.decision;
        Json event = event_view(before, action, current.state, current.viewer == kBoth ? before.decision().player : current.viewer);
        event["decision"] = current.decision;
        event["view"] = view_of(current.state, current.viewer);
        if (send_) {
            send_(event);
        }
    }

    Json Session::state() const {
        const Game& current = game();
        Json reply{{"decision", current.decision}, {"view", view_of(current.state, current.viewer)}};
        reply["actions"] = current.persons_turn() ? actions_view(observe(current.state, current.viewer), legal_actions(current.state)) : Json::array();
        reply["ended_by"] = current.finished() ? Json(end_name(how_game_ended(current.state))) : Json(nullptr);
        return reply;
    }

} // namespace pokebot::protocol
