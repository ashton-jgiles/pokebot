#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "agents/flat_mc/deck_model.hpp"
#include "agents/random/random_agent.hpp"
#include "engine/describe/describe.hpp"
#include "harness/match.hpp"
#include "protocol/session.hpp"
#include "protocol/views.hpp"
#include "support/real_decks.hpp"

using pokebot::ArchetypeLibrary;
using pokebot::CardDef;
using pokebot::CardTable;
using pokebot::DeckModel;
using pokebot::protocol::DeckFolder;
using pokebot::protocol::ImportedText;
using pokebot::protocol::Json;
using pokebot::protocol::Session;

namespace {

    const std::filesystem::path kRoot = POKEBOT_SOURCE_DIR;

    struct TempDir {
        std::filesystem::path path;

        TempDir() {
            std::random_device rd;
            path = std::filesystem::temp_directory_path() / ("pokebot-test-session-" + std::to_string(rd()));
            std::filesystem::create_directories(path);
        }

        ~TempDir() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }
    };

    struct Lab {
        std::unique_ptr<test::RealDecks> real;
        std::unique_ptr<ArchetypeLibrary> library;
        std::unique_ptr<DeckModel> model;
        ImportedText text;
        std::vector<Json> sent;
        std::function<void(const Json&)> on_sent;
        std::unique_ptr<Session> session;

        Json send(const Json& request) { return session->handle(request); }
    };

    std::unique_ptr<Lab> lab(std::vector<DeckFolder> folders = {{"data", kRoot / "data/decks"}}) {
        auto real = test::load_real_decks();
        if (!real) {
            return nullptr;
        }
        auto made = std::make_unique<Lab>();
        made->real = std::move(real);
        made->library = std::make_unique<ArchetypeLibrary>(ArchetypeLibrary::load(kRoot / "data/archetypes", made->real->db));
        made->model = std::make_unique<DeckModel>(*made->library);
        Lab* self = made.get();
        made->session = std::make_unique<Session>(made->real->db, *made->model, std::move(folders), made->text,
                                                  [self](const Json& message) {
                                                      self->sent.push_back(message);
                                                      if (self->on_sent) {
                                                          self->on_sent(message);
                                                      }
                                                  });
        return made;
    }

    Json agent(const std::string& name) {
        return Json{{"kind", "agent"}, {"agent", name}};
    }

    Json person() {
        return Json{{"kind", "person"}};
    }

    std::string error_of(const Json& reply) {
        return reply.value("ok", true) ? std::string() : reply["error"].get<std::string>();
    }

    bool mentions(const std::string& error, const std::string& part) {
        return error.find(part) != std::string::npos;
    }

    void card_names(const Json& message, std::set<std::string>& names) {
        if (message.is_object()) {
            if (message.size() == 2 && message.contains("id") && message.contains("name")) {
                names.insert(message["name"].get<std::string>());
                return;
            }
            for (const auto& item : message.items()) {
                card_names(item.value(), names);
            }
        } else if (message.is_array()) {
            for (const Json& item : message) {
                card_names(item, names);
            }
        }
    }

    void strings(const Json& message, std::vector<std::string>& found) {
        if (message.is_string()) {
            found.push_back(message.get<std::string>());
        } else if (message.is_object()) {
            for (const auto& item : message.items()) {
                strings(item.value(), found);
            }
        } else if (message.is_array()) {
            for (const Json& item : message) {
                strings(item, found);
            }
        }
    }

    long long end_turn_choice(const Json& actions) {
        for (std::size_t i = 0; i < actions.size(); ++i) {
            if (actions[i]["kind"] == "end_turn") {
                return static_cast<long long>(i);
            }
        }
        return 0;
    }

    Json to_main_phase(Lab& made, Json reply, std::mt19937& rng) {
        while (reply["ended_by"].is_null() && !(reply["view"]["turn"] >= 2 && reply["view"]["decision"]["kind"] == "main_phase")) {
            const auto choice = static_cast<long long>(rng() % reply["actions"].size());
            reply = made.send(Json{{"type", "act"}, {"decision", reply["decision"]}, {"choice", choice}});
        }
        return reply;
    }

    std::set<std::string> deck_names(const CardTable& table, int player, bool with_moves) {
        std::set<std::string> names;
        for (std::size_t i = 0; i < pokebot::kDeckSize; ++i) {
            const CardDef& def = table.def(static_cast<pokebot::CardIndex>(static_cast<std::size_t>(player) * pokebot::kDeckSize + i));
            names.insert(def.name);
            if (!with_moves) {
                continue;
            }
            for (const auto& attack : def.attacks) {
                names.insert(attack.name);
            }
            for (const auto& ability : def.abilities) {
                names.insert(ability.name);
            }
        }
        return names;
    }

} // namespace

TEST_CASE("hello gives the protocol's version, and a bad request is answered with an error and its id", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    const Json hello = made->send(Json{{"id", 1}, {"type", "hello"}});
    CHECK(hello["id"] == 1);
    CHECK(hello["ok"] == true);
    CHECK(hello["version"] == pokebot::protocol::kVersion);
    CHECK(hello["text_source"] == "imported");

    CHECK(mentions(error_of(made->send(Json{{"id", 2}, {"type", "nope"}})), "unknown type"));
    const Json untyped = made->send(Json{{"id", "x"}});
    CHECK(untyped["id"] == "x");
    CHECK(mentions(error_of(untyped), "missing 'type'"));
    const Json list = made->send(Json::array());
    CHECK(list["id"].is_null());
    CHECK(list["ok"] == false);
    CHECK(mentions(error_of(made->send(Json{{"id", 3}, {"type", "view"}})), "no game"));
    CHECK(made->send(Json{{"id", 4}, {"type", "close"}})["ok"] == true);

    const CardTable table(made->real->db, made->real->deck("dragapult"), made->real->deck("basic-box"));
    const CardDef& first = table.def(0);
    const Json found = made->send(Json{{"id", 5}, {"type", "card"}, {"card", first.id}});
    CHECK(found["id"] == 5);
    CHECK(found["ok"] == true);
    CHECK(found["card"]["id"] == first.id);
    CHECK(found["card"]["name"] == first.name);
    CHECK(mentions(error_of(made->send(Json{{"type", "card"}})), "missing 'card'"));
    CHECK(mentions(error_of(made->send(Json{{"type", "card"}, {"card", "NOPE-0"}})), "no card 'NOPE-0'"));
    CHECK(made->sent.empty());
}

TEST_CASE("decks lists the player's decks and data's, and a name in both needs its source", "[protocol]") {
    const TempDir user;
    std::filesystem::copy_file(kRoot / "data/decks/dragapult.txt", user.path / "dragapult.txt");
    std::filesystem::copy_file(kRoot / "data/decks/dragapult.txt", user.path / "mine.txt");
    const auto made = lab({{"user", user.path}, {"data", kRoot / "data/decks"}});
    if (!made) {
        SKIP("no card data");
    }
    const Json decks = made->send(Json{{"type", "decks"}})["decks"];
    REQUIRE(decks.size() == made->real->names.size() + 2);
    CHECK(decks[0] == Json{{"name", "dragapult"}, {"source", "user"}});
    CHECK(decks[1] == Json{{"name", "mine"}, {"source", "user"}});
    CHECK(decks[2]["source"] == "data");

    const Json players = Json::array({agent("biased"), agent("biased")});
    const auto start = [&](const Json& first) {
        return made->send(Json{{"type", "new_game"}, {"decks", Json::array({first, "basic-box"})}, {"players", players}, {"seed", 5}});
    };
    CHECK(mentions(error_of(start("dragapult")), "in both user and data"));
    CHECK(start(Json{{"name", "dragapult"}, {"source", "user"}})["ok"] == true);
    CHECK(start("mine")["ok"] == true);
    CHECK(mentions(error_of(start("../decks/dragapult")), "isn't a deck name"));
    CHECK(mentions(error_of(start("nothing")), "no deck 'nothing'"));
    CHECK(mentions(error_of(start(Json{{"name", "mine"}, {"source", "data"}})), "no deck 'mine' in data"));
}

TEST_CASE("two agents through new_game and advance play the same game as play_game, and each action is sent as an event", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    const CardTable table(made->real->db, made->real->deck("dragapult"), made->real->deck("basic-box"));
    for (std::uint64_t seed = 11; seed < 13; ++seed) {
        INFO("seed " << seed);
        made->sent.clear();
        const Json started = made->send(Json{{"id", 1},
                                             {"type", "new_game"},
                                             {"decks", Json::array({"dragapult", "basic-box"})},
                                             {"players", Json::array({agent("biased"), agent("biased")})},
                                             {"seed", seed},
                                             {"viewer", 1}});
        REQUIRE(started["ok"] == true);
        CHECK(started["decision"] == 0);
        CHECK(made->sent.empty());
        const Json reply = made->send(Json{{"type", "advance"}, {"actions", 20000}});
        REQUIRE(reply["ok"] == true);

        pokebot::BiasedRandomAgent first(seed * 2);
        pokebot::BiasedRandomAgent second(seed * 2 + 1);
        std::vector<std::string> texts;
        pokebot::MatchOptions options;
        options.on_action = [&](const pokebot::GameState& before, const pokebot::Action& action, const pokebot::GameState& after) {
            texts.push_back(pokebot::describe(before, action, after, 1));
        };
        const pokebot::GameRecord record = pokebot::play_game(table, seed, first, second, options);

        CHECK(started["seed"] == seed);
        CHECK(started["viewer"] == 1);
        CHECK(reply["decision"] == record.actions);
        CHECK(reply["actions"].empty());
        CHECK(reply["view"]["result"] == pokebot::protocol::to_string(record.result));
        CHECK(reply["ended_by"].is_string());
        REQUIRE(made->sent.size() == texts.size());
        for (std::size_t i = 0; i < texts.size(); ++i) {
            CHECK(made->sent[i]["type"] == "action");
            CHECK(made->sent[i]["decision"] == i + 1);
            CHECK(made->sent[i]["text"] == texts[i]);
            CHECK(made->sent[i]["view"]["viewer"] == 1);
        }
        CHECK(made->send(Json{{"type", "view"}})["decision"] == record.actions);
    }
}

TEST_CASE("a person plays a whole game through act, and only a live decision of theirs is taken", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    const Json decks = Json::array({"basic-box", "dragapult"});
    const auto start = [&](const Json& players, const Json& extra) {
        Json request{{"type", "new_game"}, {"decks", decks}, {"players", players}, {"seed", 21}};
        for (const auto& item : extra.items()) {
            request[item.key()] = item.value();
        }
        return made->send(request);
    };
    CHECK(mentions(error_of(start(Json::array({person(), person()}), Json::object())), "only one person"));
    CHECK(mentions(error_of(start(Json::array({agent("biased"), person()}), Json{{"viewer", 0}})), "the viewer is the person playing"));
    CHECK(mentions(error_of(start(Json::array({agent("nobody"), person()}), Json::object())), "unknown agent"));
    Json slow = agent("ismcts");
    slow["iterations"] = 0;
    CHECK(mentions(error_of(start(Json::array({slow, person()}), Json::object())), "'iterations' must be from 1"));
    CHECK(mentions(error_of(start(Json::array({agent("biased")}), Json::object())), "two decks and two players"));

    Json reply = start(Json::array({agent("biased"), person()}), Json::object());
    REQUIRE(reply["ok"] == true);
    CHECK(reply["viewer"] == 1);
    std::mt19937 rng(21);
    int steps = 0;
    bool tried_mistakes = false;
    while (reply["ended_by"].is_null()) {
        REQUIRE(++steps < 5000);
        const Json& actions = reply["actions"];
        REQUIRE(!actions.empty());
        CHECK(reply["view"]["decision"]["player"] == 1);
        const long long decision = reply["decision"].get<long long>();
        if (!tried_mistakes && decision > 0) {
            tried_mistakes = true;
            const auto size = static_cast<long long>(actions.size());
            CHECK(mentions(error_of(made->send(Json{{"type", "act"}, {"decision", decision - 1}, {"choice", 0}})), "is past"));
            CHECK(mentions(error_of(made->send(Json{{"type", "act"}, {"decision", decision}, {"choice", size}})), "'choice' must be from 0"));
            CHECK(mentions(error_of(made->send(Json{{"type", "act"}, {"decision", decision}, {"choice", -1}})), "'choice' must be from 0"));
            CHECK(mentions(error_of(made->send(Json{{"type", "act"}, {"choice", 0}})), "missing 'decision'"));
            CHECK(made->send(Json{{"type", "view"}})["decision"] == decision);
        }
        if (reply["view"]["turn"] == 0) {
            CHECK(mentions(error_of(made->send(Json{{"type", "analyze"}})), "during setup"));
        }
        const auto choice = static_cast<long long>(rng() % actions.size());
        const std::size_t before = made->sent.size();
        reply = made->send(Json{{"type", "act"}, {"decision", decision}, {"choice", choice}});
        REQUIRE(reply["ok"] == true);
        REQUIRE(made->sent.size() > before);
        CHECK(made->sent[before]["player"] == 1);
        CHECK(made->sent.back()["decision"] == reply["decision"]);
    }
    CHECK(tried_mistakes);
    CHECK(reply["actions"].empty());
    const long long last = reply["decision"].get<long long>();
    CHECK(mentions(error_of(made->send(Json{{"type", "act"}, {"decision", last}, {"choice", 0}})), "the game is over"));
    CHECK(mentions(error_of(made->send(Json{{"type", "analyze"}})), "the game is over"));
    CHECK(made->send(Json{{"type", "close"}})["ok"] == true);
    CHECK(mentions(error_of(made->send(Json{{"type", "view"}})), "no game"));
}

TEST_CASE("on the real decks, no message to the person names a card of the opponent's they haven't seen", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    for (std::uint64_t seed = 31; seed < 35; ++seed) {
        INFO("seed " << seed);
        const int seat = static_cast<int>(seed % 2);
        const std::string mine = seed < 33 ? "dragapult" : "basic-box";
        const std::string theirs = seed < 33 ? "basic-box" : "dragapult";
        Json decks = Json::array({theirs, theirs});
        decks[static_cast<std::size_t>(seat)] = mine;
        Json players = Json::array({agent("greedy"), agent("greedy")});
        players[static_cast<std::size_t>(seat)] = person();

        const CardTable table(made->real->db, made->real->deck(seat == 0 ? mine : theirs), made->real->deck(seat == 0 ? theirs : mine));
        const std::set<std::string> own = deck_names(table, seat, true);
        std::set<std::string> foreign;
        for (const std::string& name : deck_names(table, 1 - seat, false)) {
            bool inside_own = false;
            for (const std::string& known : own) {
                inside_own = inside_own || known.find(name) != std::string::npos;
            }
            if (!inside_own) {
                foreign.insert(name);
            }
        }
        REQUIRE(!foreign.empty());

        std::set<std::string> seen;
        int checked = 0;
        const auto check = [&](const Json& message) {
            card_names(message, seen);
            std::vector<std::string> found;
            strings(message, found);
            for (const std::string& name : foreign) {
                bool hidden = true;
                for (const std::string& known : seen) {
                    hidden = hidden && known.find(name) == std::string::npos;
                }
                if (!hidden) {
                    continue;
                }
                for (const std::string& text : found) {
                    INFO(text);
                    CHECK(text.find(name) == std::string::npos);
                }
            }
            ++checked;
        };

        made->sent.clear();
        Json reply = made->send(Json{{"type", "new_game"}, {"decks", decks}, {"players", players}, {"seed", seed}});
        REQUIRE(reply["ok"] == true);
        std::mt19937 rng(static_cast<std::uint32_t>(seed));
        bool analyzed = false;
        int steps = 0;
        while (true) {
            for (const Json& message : made->sent) {
                check(message);
            }
            made->sent.clear();
            check(reply);
            if (!reply["ended_by"].is_null()) {
                break;
            }
            REQUIRE(++steps < 5000);
            if (!analyzed && reply["view"]["turn"] >= 3 && reply["view"]["decision"]["kind"] == "main_phase") {
                analyzed = true;
                const Json analysis = made->send(Json{{"type", "analyze"}, {"iterations", 8}});
                REQUIRE(analysis["ok"] == true);
                CHECK(analysis["decision"] == reply["decision"]);
                CHECK(!analysis["analysis"]["plans"].empty());
                check(analysis);
            }
            const auto choice = static_cast<long long>(rng() % reply["actions"].size());
            reply = made->send(Json{{"type", "act"}, {"decision", reply["decision"]}, {"choice", choice}});
            REQUIRE(reply["ok"] == true);
        }
        CHECK(analyzed);
        CHECK(checked > 50);
    }
}

TEST_CASE("analyze with seconds sends its ranked plans as it goes, then answers, and agents can take seconds", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    Json timed = agent("ismcts");
    timed["seconds"] = 0.05;
    Json reply = made->send(Json{{"type", "new_game"}, {"decks", Json::array({"dragapult", "basic-box"})}, {"players", Json::array({person(), timed})}, {"seed", 41}});
    REQUIRE(reply["ok"] == true);
    std::mt19937 rng(41);
    reply = to_main_phase(*made, reply, rng);
    REQUIRE(reply["ended_by"].is_null());

    CHECK(mentions(error_of(made->send(Json{{"type", "analyze"}, {"seconds", 0}})), "'seconds' must be more than 0"));
    CHECK(mentions(error_of(made->send(Json{{"type", "analyze"}, {"seconds", 61}})), "'seconds' must be more than 0"));
    CHECK(mentions(error_of(made->send(Json{{"type", "analyze"}, {"seconds", "1"}})), "'seconds' must be more than 0"));

    made->sent.clear();
    const Json analysis = made->send(Json{{"type", "analyze"}, {"seconds", 0.6}});
    REQUIRE(analysis["ok"] == true);
    CHECK(analysis["seconds"] >= 0.6);
    CHECK(!analysis["analysis"]["plans"].empty());
    REQUIRE(!made->sent.empty());
    long long last = 0;
    for (const Json& message : made->sent) {
        CHECK(message["type"] == "analysis");
        CHECK(message["decision"] == reply["decision"]);
        CHECK(message["iterations"] > last);
        last = message["iterations"].get<long long>();
        CHECK(!message["analysis"]["plans"].empty());
    }
    CHECK(analysis["iterations"] >= last);

    const Json plain = made->send(Json{{"type", "analyze"}});
    REQUIRE(plain["ok"] == true);
    CHECK(plain["seconds"] >= 0.5);
    CHECK(plain["iterations"] > 0);
}

TEST_CASE("stop ends an analysis running on another thread", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    Json reply = made->send(Json{{"type", "new_game"}, {"decks", Json::array({"basic-box", "dragapult"})}, {"players", Json::array({person(), agent("biased")})}, {"seed", 43}});
    REQUIRE(reply["ok"] == true);
    std::mt19937 rng(43);
    reply = to_main_phase(*made, reply, rng);
    REQUIRE(reply["ended_by"].is_null());

    Json analysis;
    const auto start = std::chrono::steady_clock::now();
    std::thread worker([&] { analysis = made->send(Json{{"type", "analyze"}, {"seconds", 30}}); });
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    made->session->stop();
    worker.join();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(seconds < 10.0);
    REQUIRE(analysis["ok"] == true);
    CHECK(analysis["seconds"] < 10.0);
    CHECK(analysis["decision"] == reply["decision"]);
}

TEST_CASE("advance plays the agents' actions one at a time, a number of them, or to the end of the turn", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    const Json started = made->send(Json{{"type", "new_game"},
                                         {"decks", Json::array({"dragapult", "basic-box"})},
                                         {"players", Json::array({agent("biased"), agent("biased")})},
                                         {"seed", 21}});
    REQUIRE(started["ok"] == true);
    CHECK(started["decision"] == 0);
    CHECK(started["ended_by"].is_null());
    CHECK(made->sent.empty());

    Json reply = made->send(Json{{"type", "advance"}});
    REQUIRE(reply["ok"] == true);
    CHECK(reply["decision"] == 1);
    CHECK(made->sent.size() == 1);
    reply = made->send(Json{{"type", "advance"}, {"actions", 5}});
    CHECK(reply["decision"] == 6);
    CHECK(made->sent.size() == 6);

    CHECK(mentions(error_of(made->send(Json{{"type", "advance"}, {"actions", 0}})), "'actions' must be from 1"));
    CHECK(mentions(error_of(made->send(Json{{"type", "advance"}, {"actions", 3}, {"turn", true}})), "not both"));
    CHECK(mentions(error_of(made->send(Json{{"type", "advance"}, {"turn", "yes"}})), "true or false"));

    for (int i = 0; i < 4 && reply["ended_by"].is_null(); ++i) {
        const int turn = reply["view"]["turn"].get<int>();
        const long long before = reply["decision"].get<long long>();
        reply = made->send(Json{{"type", "advance"}, {"turn", true}});
        REQUIRE(reply["ok"] == true);
        CHECK(reply["decision"].get<long long>() > before);
        if (reply["ended_by"].is_null()) {
            CHECK(reply["view"]["turn"] == turn + 1);
        }
    }

    reply = made->send(Json{{"type", "advance"}, {"actions", 20000}});
    REQUIRE(reply["ok"] == true);
    CHECK(!reply["ended_by"].is_null());
    CHECK(reply["decision"] == static_cast<long long>(made->sent.size()));
    CHECK(mentions(error_of(made->send(Json{{"type", "advance"}})), "the game is over"));

    const Json mine = made->send(Json{{"type", "new_game"},
                                      {"decks", Json::array({"dragapult", "basic-box"})},
                                      {"players", Json::array({person(), agent("biased")})},
                                      {"seed", 22}});
    REQUIRE(mine["ok"] == true);
    REQUIRE(!mine["actions"].empty());
    CHECK(mentions(error_of(made->send(Json{{"type", "advance"}})), "answer it with act"));
}

TEST_CASE("the viewer both shows each side as its own player sees it, and each action as the player who took it saw it", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    const auto watch = [&](const Json& viewer) {
        made->sent.clear();
        const Json started = made->send(Json{{"type", "new_game"},
                                             {"decks", Json::array({"dragapult", "basic-box"})},
                                             {"players", Json::array({agent("greedy"), agent("biased")})},
                                             {"seed", 23},
                                             {"viewer", viewer}});
        REQUIRE(started["ok"] == true);
        CHECK(started["viewer"] == viewer);
        REQUIRE(!made->send(Json{{"type", "advance"}, {"actions", 20000}})["ended_by"].is_null());
        return made->sent;
    };
    const std::vector<Json> first = watch(0);
    const std::vector<Json> second = watch(1);
    const std::vector<Json> both = watch("both");
    REQUIRE(both.size() == first.size());
    REQUIRE(both.size() == second.size());
    for (std::size_t i = 0; i < both.size(); ++i) {
        INFO("action " << i + 1);
        const bool firsts = both[i]["player"] == 0;
        CHECK(both[i]["text"] == (firsts ? first[i] : second[i])["text"]);
        CHECK(both[i]["view"]["viewer"] == "both");
        CHECK(both[i]["view"]["players"].at(0) == first[i]["view"]["players"].at(0));
        CHECK(both[i]["view"]["players"].at(1) == second[i]["view"]["players"].at(1));
    }

    const Json decks = Json::array({"dragapult", "basic-box"});
    CHECK(mentions(error_of(made->send(Json{{"type", "new_game"}, {"decks", decks}, {"players", Json::array({person(), agent("biased")})}, {"viewer", "both"}})),
                   "only when no person plays"));
    CHECK(mentions(error_of(made->send(Json{{"type", "new_game"}, {"decks", decks}, {"players", Json::array({agent("biased"), agent("biased")})}, {"viewer", "all"}})),
                   "'viewer' must be 0, 1 or \"both\""));
}

TEST_CASE("stop ends an advance between actions", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    Json timed = agent("ismcts");
    timed["seconds"] = 0.3;
    REQUIRE(made->send(Json{{"type", "new_game"}, {"decks", Json::array({"basic-box", "dragapult"})}, {"players", Json::array({timed, timed})}, {"seed", 44}})["ok"] == true);

    Json reply;
    const auto start = std::chrono::steady_clock::now();
    std::thread worker([&] { reply = made->send(Json{{"type", "advance"}, {"actions", 20000}}); });
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    made->session->stop();
    worker.join();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    CHECK(seconds < 10.0);
    REQUIRE(reply["ok"] == true);
    CHECK(reply["ended_by"].is_null());
    CHECK(reply["decision"] > 0);
}

TEST_CASE("a prepared IS-MCTS agent's model is exactly its opponent's list, only IS-MCTS can be prepared, and review names it", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    const pokebot::Decklist& list = made->real->deck("dragapult");
    const ArchetypeLibrary library = pokebot::protocol::prepared_library(list, "dragapult.txt", made->real->db);
    REQUIRE(library.size() == 1);
    CHECK(library.lists()[0].archetype == "prepared");
    CHECK(library.lists()[0].variant == "dragapult.txt");
    CHECK(library.lists()[0].list == list);
    int cards = 0;
    for (const auto& card : library.lists()[0].cards) {
        cards += card.count;
    }
    CHECK(cards == 60);

    const auto start = [&](const Json& opponent) {
        return made->send(Json{{"type", "new_game"}, {"decks", Json::array({"dragapult", "basic-box"})}, {"players", Json::array({person(), opponent})}, {"seed", 52}});
    };
    Json greedy = agent("greedy");
    greedy["prepared"] = true;
    CHECK(mentions(error_of(start(greedy)), "only an ismcts agent can be prepared"));
    Json wrong = agent("ismcts");
    wrong["prepared"] = "yes";
    CHECK(mentions(error_of(start(wrong)), "true or false"));
    Json me = person();
    me["prepared"] = true;
    CHECK(mentions(error_of(made->send(Json{{"type", "new_game"}, {"decks", Json::array({"dragapult", "basic-box"})}, {"players", Json::array({me, agent("greedy")})}, {"seed", 52}})),
                   "only an ismcts agent can be prepared"));

    Json prepared = agent("ismcts");
    prepared["iterations"] = 20;
    prepared["prepared"] = true;
    Json reply = start(prepared);
    REQUIRE(reply["ok"] == true);
    std::mt19937 rng(52);
    reply = to_main_phase(*made, reply, rng);
    reply = made->send(Json{{"type", "act"}, {"decision", reply["decision"]}, {"choice", end_turn_choice(reply["actions"])}});
    REQUIRE(reply["ok"] == true);
    const Json review = made->send(Json{{"type", "review"}});
    REQUIRE(review["ok"] == true);
    CHECK(!review["players"][std::size_t{0}].contains("prepared"));
    CHECK(review["players"][std::size_t{1}]["prepared"] == true);
    CHECK(review["players"][std::size_t{1}]["agent"] == "ismcts");
}

TEST_CASE("stop ends an agent's turn inside act, and advance carries on to the person's decision with the same game", "[protocol]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    Json searching = agent("ismcts");
    searching["iterations"] = 30;
    const Json start{{"type", "new_game"}, {"decks", Json::array({"dragapult", "basic-box"})}, {"players", Json::array({person(), searching})}, {"seed", 51}};

    const auto to_end_of_turn = [&](bool stopping) {
        Json reply = made->send(start);
        REQUIRE(reply["ok"] == true);
        std::mt19937 rng(51);
        reply = to_main_phase(*made, reply, rng);
        REQUIRE(reply["ended_by"].is_null());
        const long long decision = reply["decision"].get<long long>();
        if (stopping) {
            made->on_sent = [&made](const Json& message) {
                if (message["type"] == "action" && message["player"] == 1) {
                    made->session->stop();
                }
            };
        }
        reply = made->send(Json{{"type", "act"}, {"decision", decision}, {"choice", end_turn_choice(reply["actions"])}});
        made->on_sent = nullptr;
        REQUIRE(reply["ok"] == true);
        return std::pair{decision, reply};
    };

    const auto [plain_decision, plain] = to_end_of_turn(false);
    REQUIRE(plain["ended_by"].is_null());
    REQUIRE(plain["decision"].get<long long>() > plain_decision + 2);

    const auto [stopped_decision, stopped] = to_end_of_turn(true);
    CHECK(stopped_decision == plain_decision);
    CHECK(stopped["decision"] == plain_decision + 2);
    CHECK(stopped["actions"].empty());
    CHECK(stopped["ended_by"].is_null());
    CHECK(stopped["view"]["decision"]["player"] == 1);
    CHECK(mentions(error_of(made->send(Json{{"type", "act"}, {"decision", stopped["decision"]}, {"choice", 0}})), "isn't yours"));

    const Json carried = made->send(Json{{"type", "advance"}, {"turn", true}});
    REQUIRE(carried["ok"] == true);
    CHECK(carried["decision"] == plain["decision"]);
    CHECK(carried["view"] == plain["view"]);
    CHECK(carried["actions"] == plain["actions"]);
    CHECK(made->send(Json{{"type", "advance"}})["ok"] == false);
}
