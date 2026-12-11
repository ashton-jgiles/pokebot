#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "agents/flat_mc/deck_model.hpp"
#include "app/bridge.hpp"
#include "protocol/session.hpp"
#include "protocol/views.hpp"
#include "support/real_decks.hpp"

using pokebot::ArchetypeLibrary;
using pokebot::DeckModel;
using pokebot::app::Bridge;
using pokebot::protocol::ImportedText;
using pokebot::protocol::Json;
using pokebot::protocol::Session;

namespace {

    const std::filesystem::path kRoot = POKEBOT_SOURCE_DIR;
    constexpr auto kWait = std::chrono::seconds(30);

    struct Answer {
        std::string call;
        int status = 0;
        Json result;
    };

    struct Window {
        std::mutex mutex;
        std::condition_variable changed;
        std::vector<Answer> answers;
        std::vector<Json> messages;
        std::vector<std::string> order;

        void answer(const std::string& call, int status, const std::string& result) {
            {
                const std::lock_guard lock(mutex);
                answers.push_back(Answer{call, status, Json::parse(result)});
                order.push_back("answer " + call);
            }
            changed.notify_all();
        }

        void message(const Json& sent) {
            {
                const std::lock_guard lock(mutex);
                messages.push_back(sent);
                order.push_back("message");
            }
            changed.notify_all();
        }

        bool answered(const std::string& call) const {
            return std::any_of(answers.begin(), answers.end(), [&](const Answer& found) { return found.call == call; });
        }

        Answer wait_for(const std::string& call) {
            std::unique_lock lock(mutex);
            REQUIRE(changed.wait_for(lock, kWait, [&] { return answered(call); }));
            return *std::find_if(answers.begin(), answers.end(), [&](const Answer& found) { return found.call == call; });
        }

        bool wait_for_message(const std::string& type) {
            std::unique_lock lock(mutex);
            return changed.wait_for(lock, kWait, [&] {
                return std::any_of(messages.begin(), messages.end(),
                                   [&](const Json& sent) { return sent.contains("type") && sent.at("type") == type; });
            });
        }
    };

    struct Lab {
        std::unique_ptr<test::RealDecks> real;
        std::unique_ptr<ArchetypeLibrary> library;
        std::unique_ptr<DeckModel> model;
        ImportedText text;
        Window window;
        std::unique_ptr<Session> session;
        std::unique_ptr<Bridge> bridge;
        int calls = 0;

        std::string send(const Json& request) {
            const std::string call = "call " + std::to_string(++calls);
            bridge->request(call, Json::array({request}).dump());
            return call;
        }

        Json ask(const Json& request) { return window.wait_for(send(request)).result; }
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
        made->session = std::make_unique<Session>(made->real->db, *made->model, std::vector<pokebot::protocol::DeckFolder>{{"data", kRoot / "data/decks"}},
                                                  made->text, [self](const Json& message) { self->window.message(message); });
        made->bridge = std::make_unique<Bridge>(*made->session, [self](const std::string& call, int status, const std::string& result) {
            self->window.answer(call, status, result);
        });
        return made;
    }

    Json to_main_phase(Lab& made, std::uint64_t seed) {
        Json reply = made.ask(Json{{"type", "new_game"},
                                   {"decks", Json::array({"basic-box", "dragapult"})},
                                   {"players", Json::array({Json{{"kind", "person"}}, Json{{"kind", "agent"}, {"agent", "biased"}}})},
                                   {"seed", seed}});
        REQUIRE(reply["ok"] == true);
        std::mt19937 rng(static_cast<std::mt19937::result_type>(seed));
        while (reply["ended_by"].is_null() && !(reply["view"]["turn"] >= 2 && reply["view"]["decision"]["kind"] == "main_phase")) {
            const auto choice = static_cast<long long>(rng() % reply["actions"].size());
            reply = made.ask(Json{{"type", "act"}, {"decision", reply["decision"]}, {"choice", choice}});
        }
        REQUIRE(reply["ended_by"].is_null());
        return reply;
    }

    double seconds_since(std::chrono::steady_clock::time_point start) {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }

} // namespace

TEST_CASE("the bridge answers requests in order, each under its call and with its request's id", "[app]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    made->bridge->request("a", R"([{"id": 1, "type": "hello"}])");
    made->bridge->request("b", R"([{"id": 2, "type": "decks"}])");
    made->bridge->request("c", R"([{"id": 3, "type": "view"}])");
    made->window.wait_for("c");

    const std::lock_guard lock(made->window.mutex);
    REQUIRE(made->window.answers.size() == 3);
    const std::vector<std::string> calls{"a", "b", "c"};
    for (std::size_t i = 0; i < calls.size(); ++i) {
        const Answer& answer = made->window.answers[i];
        CHECK(answer.call == calls[i]);
        CHECK(answer.status == 0);
        CHECK(answer.result["id"] == static_cast<int>(i) + 1);
    }
    CHECK(made->window.answers[0].result["ok"] == true);
    CHECK(made->window.answers[0].result["version"] == pokebot::protocol::kVersion);
    CHECK(made->window.answers[1].result["ok"] == true);
    CHECK(made->window.answers[2].result["ok"] == false);
}

TEST_CASE("a call that isn't one request is refused by the bridge, and anything else is the session's to answer", "[app]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    made->bridge->request("a", "not json");
    made->bridge->request("b", "[]");
    made->bridge->request("c", R"([{"type": "hello"}, {"type": "hello"}])");
    for (const char* call : {"a", "b", "c"}) {
        const Answer answer = made->window.wait_for(call);
        CHECK(answer.status == 1);
        CHECK(answer.result.is_string());
    }
    made->bridge->request("d", R"(["hello"])");
    const Answer word = made->window.wait_for("d");
    CHECK(word.status == 0);
    CHECK(word.result["ok"] == false);
    CHECK(word.result["id"].is_null());
}

TEST_CASE("the game's messages reach the window before the answer to the request that caused them", "[app]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    REQUIRE(made->ask(Json{{"type", "new_game"},
                           {"decks", Json::array({"dragapult", "basic-box"})},
                           {"players", Json::array({Json{{"kind", "agent"}, {"agent", "biased"}}, Json{{"kind", "agent"}, {"agent", "biased"}}})},
                           {"seed", 11}})["ok"] == true);
    const Json reply = made->ask(Json{{"type", "advance"}, {"actions", 20000}});
    REQUIRE(reply["ok"] == true);
    CHECK(!reply["ended_by"].is_null());

    const std::lock_guard lock(made->window.mutex);
    CHECK(!made->window.messages.empty());
    REQUIRE(!made->window.order.empty());
    CHECK(made->window.order.back() == "answer call 2");
    CHECK(std::count(made->window.order.begin(), made->window.order.end(), "message") ==
          static_cast<std::ptrdiff_t>(made->window.messages.size()));
}

TEST_CASE("stop skips the queue and ends a running analysis, and the queue goes on after it", "[app]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    const Json reply = to_main_phase(*made, 43);

    const auto start = std::chrono::steady_clock::now();
    const std::string analysis = made->send(Json{{"type", "analyze"}, {"seconds", 30}});
    const std::string hello = made->send(Json{{"type", "hello"}});
    REQUIRE(made->window.wait_for_message("analysis"));
    made->bridge->request("stop", R"([{"id": 9, "type": "stop"}])");
    const Answer stopped = made->window.wait_for("stop");
    CHECK(stopped.status == 0);
    CHECK(stopped.result["id"] == 9);
    CHECK(stopped.result["ok"] == true);

    const Answer analyzed = made->window.wait_for(analysis);
    CHECK(seconds_since(start) < 10.0);
    CHECK(analyzed.result["ok"] == true);
    CHECK(analyzed.result["decision"] == reply["decision"]);
    CHECK(made->window.wait_for(hello).result["ok"] == true);

    const std::lock_guard lock(made->window.mutex);
    REQUIRE(made->window.answers.size() >= 3);
    const std::size_t last = made->window.answers.size();
    CHECK(made->window.answers[last - 3].call == "stop");
    CHECK(made->window.answers[last - 2].call == analysis);
    CHECK(made->window.answers[last - 1].call == hello);
}

TEST_CASE("closing stops a running analysis, drops the requests still queued, and takes no more", "[app]") {
    const auto made = lab();
    if (!made) {
        SKIP("no card data");
    }
    to_main_phase(*made, 43);

    const std::string analysis = made->send(Json{{"type", "analyze"}, {"seconds", 30}});
    const std::string hello = made->send(Json{{"type", "hello"}});
    REQUIRE(made->window.wait_for_message("analysis"));
    const auto start = std::chrono::steady_clock::now();
    made->bridge->close();
    CHECK(seconds_since(start) < 10.0);
    const std::string late = made->send(Json{{"type", "hello"}});
    made->bridge->close();

    const std::lock_guard lock(made->window.mutex);
    CHECK(made->window.answered(analysis));
    CHECK(!made->window.answered(hello));
    CHECK(!made->window.answered(late));
}
