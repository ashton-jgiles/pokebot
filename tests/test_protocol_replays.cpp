#include <cstdint>
#include <filesystem>
#include <memory>
#include <random>
#include <string>
#include <system_error>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "agents/flat_mc/deck_model.hpp"
#include "agents/random/random_agent.hpp"
#include "harness/match.hpp"
#include "harness/replay/replay.hpp"
#include "protocol/session.hpp"
#include "protocol/views.hpp"
#include "support/real_decks.hpp"

using pokebot::ArchetypeLibrary;
using pokebot::CardTable;
using pokebot::DeckModel;
using pokebot::protocol::ImportedText;
using pokebot::protocol::Json;
using pokebot::protocol::Session;

namespace {

    const std::filesystem::path kRoot = POKEBOT_SOURCE_DIR;

    struct TempDir {
        std::filesystem::path path;

        TempDir() {
            std::random_device rd;
            path = std::filesystem::temp_directory_path() / ("pokebot-test-replays-" + std::to_string(rd()));
            std::filesystem::create_directories(path);
        }

        ~TempDir() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }

        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;
    };

    struct Lab {
        std::unique_ptr<test::RealDecks> real;
        std::unique_ptr<ArchetypeLibrary> library;
        std::unique_ptr<DeckModel> model;
        ImportedText text;
        TempDir user;
        std::vector<Json> sent;
        std::unique_ptr<Session> session;

        std::filesystem::path replays() const { return user.path / "replays"; }

        Json send(const Json& request) { return session->handle(request); }
    };

    std::unique_ptr<Lab> lab() {
        auto real = test::load_real_decks();
        if (!real) {
            return nullptr;
        }
        auto made = std::make_unique<Lab>();
        made->real = std::move(real);
        made->library = std::make_unique<ArchetypeLibrary>(ArchetypeLibrary::load(kRoot / "data/archetypes", made->real->db));
        made->model = std::make_unique<DeckModel>(*made->library);
        Lab* self = made.get();
        const auto keep = [self](const Json& message) {
            self->sent.push_back(message);
        };
        const std::vector<pokebot::protocol::DeckFolder> folders{{"data", kRoot / "data/decks"}};
        made->session = std::make_unique<Session>(made->real->db, *made->model, folders, made->text, keep, made->replays());
        return made;
    }

    Json agent(const std::string& name) {
        return Json{{"kind", "agent"}, {"agent", name}};
    }

    std::string error_of(const Json& reply) {
        return reply.value("ok", true) ? std::string() : reply["error"].get<std::string>();
    }

    bool mentions(const std::string& error, const std::string& part) {
        return error.find(part) != std::string::npos;
    }

    Json started(Lab& made, std::uint64_t seed, const Json& viewer) {
        made.sent.clear();
        const Json reply = made.send(Json{{"type", "new_game"},
                                          {"decks", Json::array({"dragapult", "basic-box"})},
                                          {"players", Json::array({agent("biased"), agent("biased")})},
                                          {"seed", seed},
                                          {"viewer", viewer}});
        REQUIRE(reply["ok"] == true);
        return reply;
    }

    Json advanced(Lab& made, long long actions) {
        const Json reply = made.send(Json{{"type", "advance"}, {"actions", actions}});
        REQUIRE(reply["ok"] == true);
        return reply;
    }

} // namespace

TEST_CASE("review gives every action with the view after it, and e from player 0's side", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    started(*made, 31, "both");
    const Json ended = advanced(*made, 20000);
    REQUIRE(!ended["ended_by"].is_null());

    const Json review = made->send(Json{{"type", "review"}});
    REQUIRE(review["ok"] == true);
    CHECK(review["seed"] == 31);
    CHECK(review["viewer"] == "both");
    CHECK(review["players"].at(0) == Json{{"deck", "dragapult.txt"}, {"agent", "biased"}});
    CHECK(review["players"].at(1) == Json{{"deck", "basic-box.txt"}, {"agent", "biased"}});
    CHECK(review["ended_by"] == ended["ended_by"]);
    CHECK(review["start"]["view"]["turn"] == 0);
    CHECK(review["start"]["view"]["viewer"] == "both");

    const Json& actions = review["actions"];
    REQUIRE(actions.size() == made->sent.size());
    for (std::size_t i = 0; i < actions.size(); ++i) {
        INFO("action " << i + 1);
        const Json& step = actions[i];
        const Json& event = made->sent[i];
        CHECK(step["decision"] == event["decision"]);
        CHECK(step["player"] == event["player"]);
        CHECK(step["kind"] == event["kind"]);
        CHECK(step["text"] == event["text"]);
        CHECK(step["view"] == event["view"]);
        CHECK(step["e"].get<double>() >= -1.0);
        CHECK(step["e"].get<double>() <= 1.0);
        if (i > 0) {
            CHECK(step["turn"] >= actions[i - 1]["turn"]);
        }
    }
    const std::string result = ended["view"]["result"].get<std::string>();
    double final_e = 0.0;
    if (result == "player0_wins") {
        final_e = 1.0;
    } else if (result == "player1_wins") {
        final_e = -1.0;
    }
    if (result != "ongoing") {
        CHECK(actions.back()["e"] == final_e);
    }

    started(*made, 32, 1);
    advanced(*made, 12);
    const Json partway = made->send(Json{{"type", "review"}});
    REQUIRE(partway["ok"] == true);
    CHECK(partway["ended_by"].is_null());
    REQUIRE(partway["actions"].size() == 12);
    for (std::size_t i = 0; i < 12; ++i) {
        CHECK(partway["actions"][i]["view"] == made->sent[i]["view"]);
        CHECK(partway["actions"][i]["text"] == made->sent[i]["text"]);
    }
}

TEST_CASE("a game saved and opened again reviews the same, and can only be reviewed", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    CHECK(made->send(Json{{"type", "replays"}})["replays"] == Json::array());
    started(*made, 33, 0);
    advanced(*made, 20000);
    const Json watched = made->send(Json{{"type", "review"}});
    REQUIRE(watched["ok"] == true);

    CHECK(made->send(Json{{"type", "save_replay"}, {"name", "first"}})["ok"] == true);
    CHECK(std::filesystem::is_regular_file(made->replays() / "first.json"));
    CHECK(mentions(error_of(made->send(Json{{"type", "save_replay"}, {"name", "first"}})), "already a replay 'first'"));
    CHECK(mentions(error_of(made->send(Json{{"type", "save_replay"}, {"name", "../first"}})), "isn't a replay name"));

    started(*made, 34, 0);
    advanced(*made, 10);
    CHECK(made->send(Json{{"type", "save_replay"}, {"name", "partway"}})["ok"] == true);
    CHECK(made->send(Json{{"type", "replays"}})["replays"] == Json::array({"first", "partway"}));

    const Json opened = made->send(Json{{"type", "open_replay"}, {"name", "first"}, {"viewer", 0}});
    REQUIRE(opened["ok"] == true);
    CHECK(opened["name"] == "first");
    CHECK(opened["seed"] == 33);
    CHECK(opened["viewer"] == 0);
    CHECK(opened["ended_by"] == watched["ended_by"]);
    CHECK(opened["actions"].empty());
    const Json again = made->send(Json{{"type", "review"}});
    CHECK(again["players"] == watched["players"]);
    CHECK(again["start"] == watched["start"]);
    CHECK(again["actions"] == watched["actions"]);
    CHECK(mentions(error_of(made->send(Json{{"type", "advance"}})), "can only be reviewed"));
    CHECK(mentions(error_of(made->send(Json{{"type", "act"}, {"decision", 0}, {"choice", 0}})), "can only be reviewed"));

    CHECK(made->send(Json{{"type", "open_replay"}, {"name", "first"}})["viewer"] == "both");
    const Json partway = made->send(Json{{"type", "open_replay"}, {"name", "partway"}});
    REQUIRE(partway["ok"] == true);
    CHECK(partway["ended_by"].is_null());
    CHECK(partway["decision"] == 10);
    CHECK(partway["actions"].empty());
    CHECK(made->send(Json{{"type", "review"}})["actions"].size() == 10);
    CHECK(mentions(error_of(made->send(Json{{"type", "advance"}})), "can only be reviewed"));

    CHECK(mentions(error_of(made->send(Json{{"type", "open_replay"}, {"name", "nope"}})), "no replay 'nope'"));
    CHECK(mentions(error_of(made->send(Json{{"type", "open_replay"}, {"name", "first"}, {"viewer", 2}})), "'viewer' must be 0, 1 or \"both\""));
}

TEST_CASE("a replay saved by play_game opens in the session, and one that doesn't play back is refused", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    const CardTable table(made->real->db, made->real->deck("dragapult"), made->real->deck("basic-box"));
    pokebot::BiasedRandomAgent first(5);
    pokebot::BiasedRandomAgent second(6);
    const pokebot::GameRecord record = pokebot::play_game(table, 5, first, second, pokebot::MatchOptions{});
    pokebot::Replay replay;
    replay.seed = 5;
    replay.players = {pokebot::ReplayPlayer{"dragapult.txt", "biased", made->real->deck("dragapult")},
                      pokebot::ReplayPlayer{"basic-box.txt", "biased", made->real->deck("basic-box")}};
    replay.actions = record.moves;
    replay.result = record.result;
    pokebot::save_replay(replay, made->replays() / "from-sim.json");

    const Json opened = made->send(Json{{"type", "open_replay"}, {"name", "from-sim"}});
    REQUIRE(opened["ok"] == true);
    CHECK(opened["decision"] == record.actions);
    CHECK(opened["view"]["result"] == pokebot::protocol::to_string(record.result));
    CHECK(made->send(Json{{"type", "review"}})["actions"].size() == record.moves.size());

    replay.actions.pop_back();
    pokebot::save_replay(replay, made->replays() / "cut.json");
    CHECK(made->send(Json{{"type", "open_replay"}, {"name", "cut"}})["ok"] == false);
    CHECK(made->send(Json{{"type", "view"}})["decision"] == record.actions);

    Session plain(made->real->db, *made->model, {{"data", kRoot / "data/decks"}}, made->text, {});
    CHECK(mentions(error_of(plain.handle(Json{{"type", "replays"}})), "keeps no replays"));
    CHECK(mentions(error_of(plain.handle(Json{{"type", "open_replay"}, {"name", "from-sim"}})), "keeps no replays"));
}
