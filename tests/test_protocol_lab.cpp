#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "cards/db/card_db.hpp"
#include "core/decklist.hpp"
#include "protocol/lab.hpp"
#include "protocol/session.hpp"
#include "protocol/views.hpp"
#include "support/real_decks.hpp"

using pokebot::CardDB;
using pokebot::CardDef;
using pokebot::DeckEntry;
using pokebot::Decklist;
using pokebot::protocol::Cards;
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
            path = std::filesystem::temp_directory_path() / ("pokebot-test-lab-" + std::to_string(rd()));
            std::filesystem::create_directories(path);
        }

        ~TempDir() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }

        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;
    };

    class FakeLab final : public pokebot::protocol::Lab {
    public:
        std::shared_ptr<const Cards> next;
        std::vector<std::string> asked;

        Json catalog(bool download) override { return Json{{"download", download}}; }

        Json search(const std::string& text, const std::string& kind, int limit) override { return Json{{"text", text}, {"kind", kind}, {"limit", limit}}; }

        Json check(const std::string& text, const CardDB&) override {
            return Json{{"legal", true}, {"cards", 60}, {"ready", 58}, {"to_import", Json::array({"TST-1"})}, {"length", text.size()}};
        }

        std::shared_ptr<const Cards> import_cards(const std::vector<std::string>& ids, Json& report) override {
            asked = ids;
            report["imported"] = ids.size();
            return next;
        }
    };

    struct Made {
        std::shared_ptr<const Cards> cards;
        TempDir user;
        FakeLab lab;
        ImportedText text;
        std::unique_ptr<Session> session;

        Json send(const Json& request) { return session->handle(request); }
    };

    std::unique_ptr<Made> made_session(bool with_lab = true) {
        if (!std::filesystem::exists(kRoot / "data/cards/generated")) {
            return nullptr;
        }
        auto made = std::make_unique<Made>();
        made->cards = pokebot::protocol::load_cards(kRoot / "data");
        made->session = std::make_unique<Session>(made->cards, std::vector<DeckFolder>{{"user", made->user.path / "decks"}, {"data", kRoot / "data/decks"}},
                                                  made->text, Session::Send(), made->user.path / "replays", with_lab ? &made->lab : nullptr);
        return made;
    }

    std::string error_of(const Json& reply) {
        return reply.value("ok", true) ? std::string() : reply["error"].get<std::string>();
    }

    bool mentions(const std::string& error, const std::string& part) {
        return error.find(part) != std::string::npos;
    }

    std::string read_file(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }

    Json agents() {
        return Json::array({Json{{"kind", "agent"}, {"agent", "random"}}, Json{{"kind", "agent"}, {"agent", "random"}}});
    }

} // namespace

TEST_CASE("deck gives a deck's text, and save_deck writes the player's own decks", "[protocol]") {
    const auto made = made_session();
    if (!made) {
        SKIP("no card data");
    }
    const Json opened = made->send(Json{{"type", "deck"}, {"deck", "dragapult"}});
    CHECK(opened["name"] == "dragapult");
    CHECK(opened["source"] == "data");
    CHECK(opened["text"] == read_file(kRoot / "data/decks/dragapult.txt"));

    const std::string list = opened["text"].get<std::string>();
    const Json saved = made->send(Json{{"type", "save_deck"}, {"name", "mine"}, {"text", list}});
    CHECK(saved["ok"] == true);
    CHECK(saved["source"] == "user");
    CHECK(read_file(made->user.path / "decks/mine.txt") == list);
    CHECK(mentions(error_of(made->send(Json{{"type", "save_deck"}, {"name", "mine"}, {"text", "1 x"}})), "already a deck 'mine'"));
    CHECK(read_file(made->user.path / "decks/mine.txt") == list);
    CHECK(made->send(Json{{"type", "save_deck"}, {"name", "mine"}, {"text", "4 Other"}, {"overwrite", true}})["ok"] == true);
    CHECK(read_file(made->user.path / "decks/mine.txt") == "4 Other");
    CHECK(mentions(error_of(made->send(Json{{"type", "save_deck"}, {"name", "../mine"}, {"text", list}})), "isn't a deck name"));
    CHECK(mentions(error_of(made->send(Json{{"type", "deck"}, {"deck", "nothing"}})), "no deck 'nothing'"));

    const Json decks = made->send(Json{{"type", "decks"}});
    REQUIRE(decks["decks"].size() >= 2);
    CHECK(decks["decks"][0]["name"] == "mine");
    CHECK(decks["decks"][0]["source"] == "user");
    CHECK(decks["decks"][0]["check"] == Json{{"legal", true}, {"cards", 60}, {"ready", 58}, {"to_import", 1}});

    Session own_less(made->cards, {{"data", kRoot / "data/decks"}}, made->text, Session::Send());
    CHECK(mentions(error_of(own_less.handle(Json{{"type", "save_deck"}, {"name", "mine"}, {"text", list}})), "no decks of its own"));
}

TEST_CASE("search, catalog and check_deck go to the lab, and are refused without one", "[protocol]") {
    const auto made = made_session();
    if (!made) {
        SKIP("no card data");
    }
    const Json found = made->send(Json{{"type", "search"}, {"text", "ra"}, {"kind", "energy"}, {"limit", 5}});
    CHECK(found["text"] == "ra");
    CHECK(found["kind"] == "energy");
    CHECK(found["limit"] == 5);
    CHECK(made->send(Json{{"type", "search"}, {"text", "ra"}})["limit"] == 50);
    CHECK(mentions(error_of(made->send(Json{{"type", "search"}, {"text", "ra"}, {"kind", "item"}})), "'kind' must be"));
    CHECK(mentions(error_of(made->send(Json{{"type", "search"}, {"text", "ra"}, {"limit", 0}})), "'limit' must be"));
    CHECK(made->send(Json{{"type", "catalog"}})["download"] == false);
    CHECK(made->send(Json{{"type", "catalog"}, {"download", true}})["download"] == true);
    CHECK(made->send(Json{{"type", "check_deck"}, {"text", "4 Plainmon TST 1"}})["length"] == 16);
    CHECK(mentions(error_of(made->send(Json{{"type", "import_cards"}, {"cards", Json::array()}})), "list of card ids"));

    const auto plain = made_session(false);
    CHECK(mentions(error_of(plain->send(Json{{"type", "search"}, {"text", "ra"}})), "no deck lab"));
    CHECK(mentions(error_of(plain->send(Json{{"type", "import_cards"}, {"cards", Json::array({"TST-1"})}})), "no deck lab"));
    CHECK_FALSE(plain->send(Json{{"type", "decks"}})["decks"][0].contains("check"));
}

TEST_CASE("an import swaps the cards for new games, and a game already open keeps its own", "[protocol]") {
    const auto made = made_session();
    if (!made) {
        SKIP("no card data");
    }
    const Decklist dragapult = pokebot::load_decklist(kRoot / "data/decks/dragapult.txt");
    const Decklist alakazam = pokebot::load_decklist(kRoot / "data/decks/alakazam.txt");
    std::vector<CardDef> kept;
    std::set<std::string> ids;
    for (const DeckEntry& entry : dragapult.entries) {
        if (ids.insert(pokebot::card_id(entry)).second) {
            kept.push_back(made->cards->db.at(pokebot::card_id(entry)));
        }
    }
    std::string gone;
    for (const DeckEntry& entry : alakazam.entries) {
        if (!ids.contains(pokebot::card_id(entry))) {
            gone = pokebot::card_id(entry);
            break;
        }
    }
    REQUIRE_FALSE(gone.empty());
    TempDir archetypes;
    std::filesystem::create_directories(archetypes.path / "dragapult");
    std::filesystem::copy_file(kRoot / "data/decks/dragapult.txt", archetypes.path / "dragapult/main.txt");
    made->lab.next = std::make_shared<const Cards>(CardDB::from(kept), archetypes.path);

    REQUIRE(made->send(Json{{"type", "new_game"}, {"decks", Json::array({"dragapult", "alakazam"})}, {"players", agents()}, {"seed", 7}})["ok"] == true);
    const Json imported = made->send(Json{{"type", "import_cards"}, {"cards", Json::array({"TST-1", "TST-2"})}});
    CHECK(imported["swapped"] == true);
    CHECK(imported["imported"] == 2);
    CHECK(made->lab.asked == std::vector<std::string>{"TST-1", "TST-2"});

    const Json advanced = made->send(Json{{"type", "advance"}, {"actions", 5}});
    CHECK(advanced["ok"] == true);
    CHECK(advanced["decision"] == 5);
    CHECK(mentions(error_of(made->send(Json{{"type", "card"}, {"card", gone}})), "no card"));
    const std::string refused = error_of(made->send(Json{{"type", "new_game"}, {"decks", Json::array({"dragapult", "alakazam"})}, {"players", agents()}}));
    CHECK(mentions(refused, "deck 'alakazam' can't be played"));
    CHECK(mentions(refused, "it isn't imported"));
    CHECK(made->send(Json{{"type", "new_game"}, {"decks", Json::array({"dragapult", "dragapult"})}, {"players", agents()}})["ok"] == true);

    made->lab.next = nullptr;
    CHECK(made->send(Json{{"type", "import_cards"}, {"cards", Json::array({"TST-3"})}})["swapped"] == false);
    CHECK(made->send(Json{{"type", "new_game"}, {"decks", Json::array({"dragapult", "dragapult"})}, {"players", agents()}})["ok"] == true);
}

TEST_CASE("new_game refuses a deck that breaks the rules, naming the problems", "[protocol]") {
    const auto made = made_session();
    if (!made) {
        SKIP("no card data");
    }
    Decklist shorter = pokebot::load_decklist(kRoot / "data/decks/dragapult.txt");
    shorter.entries[0].count -= 1;
    std::string list;
    for (const DeckEntry& entry : shorter.entries) {
        list += pokebot::to_line(entry) + "\n";
    }
    REQUIRE(made->send(Json{{"type", "save_deck"}, {"name", "short"}, {"text", list}})["ok"] == true);
    const std::string refused = error_of(made->send(Json{{"type", "new_game"}, {"decks", Json::array({"short", "dragapult"})}, {"players", agents()}}));
    CHECK(mentions(refused, "deck 'short' can't be played"));
    CHECK(mentions(refused, "deck has 59 cards"));
    CHECK(mentions(error_of(made->send(Json{{"type", "view"}})), "no game"));
}
