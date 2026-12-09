#include <cstddef>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "agents/flat_mc/deck_model.hpp"
#include "protocol/serve.hpp"
#include "protocol/session.hpp"
#include "support/real_decks.hpp"

using pokebot::ArchetypeLibrary;
using pokebot::DeckModel;
using pokebot::protocol::ImportedText;
using pokebot::protocol::Json;
using pokebot::protocol::Session;

TEST_CASE("serve answers each line with one line, after the messages the session sends on its own", "[protocol]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    const std::filesystem::path root = POKEBOT_SOURCE_DIR;
    const ArchetypeLibrary library = ArchetypeLibrary::load(root / "data/archetypes", real->db);
    const DeckModel model(library);
    const ImportedText text;
    std::ostringstream out;
    Session session(real->db, model, {{"data", root / "data/decks"}}, text, pokebot::protocol::line_writer(out));

    std::istringstream in(
        "{\"id\": 1, \"type\": \"hello\"}\r\n"
        "\n"
        "   \r\n"
        "not json\n"
        "{\"id\": 2, \"type\": \"new_game\", \"decks\": [\"dragapult\", \"basic-box\"], \"seed\": 3, "
        "\"players\": [{\"kind\": \"agent\", \"agent\": \"biased\"}, {\"kind\": \"agent\", \"agent\": \"biased\"}]}\n"
        "{\"id\": 3, \"type\": \"advance\", \"actions\": 20000}\n"
        "{\"id\": 4, \"type\": \"close\"}");
    pokebot::protocol::serve(in, out, session);

    std::vector<Json> lines;
    std::istringstream written(out.str());
    std::string next;
    while (std::getline(written, next)) {
        lines.push_back(Json::parse(next));
    }
    REQUIRE(lines.size() > 5);
    CHECK(lines[0]["id"] == 1);
    CHECK(lines[0]["version"] == pokebot::protocol::kVersion);
    CHECK(lines[1]["id"].is_null());
    CHECK(lines[1]["ok"] == false);
    CHECK(lines[2]["id"] == 2);
    CHECK(lines[2]["ok"] == true);
    CHECK(lines[2]["decision"] == 0);
    const Json& game = lines[lines.size() - 2];
    CHECK(game["id"] == 3);
    CHECK(game["ok"] == true);
    CHECK(game["ended_by"].is_string());
    REQUIRE(game["decision"] == lines.size() - 5);
    for (std::size_t i = 3; i + 2 < lines.size(); ++i) {
        CHECK(!lines[i].contains("id"));
        CHECK(lines[i]["type"] == "action");
        CHECK(lines[i]["decision"] == i - 2);
    }
    CHECK(lines.back()["id"] == 4);
    CHECK(lines.back()["ok"] == true);
}

TEST_CASE("a line is one message, with card names in UTF-8", "[protocol]") {
    const Json message{{"text", "play Pok\xC3\xA9 Pad\nnext"}, {"bad", "\xFF"}};
    const std::string written = pokebot::protocol::line(message);
    CHECK(written.find('\n') == std::string::npos);
    CHECK(written.find("Pok\xC3\xA9 Pad") != std::string::npos);
    CHECK(Json::parse(written)["text"] == "play Pok\xC3\xA9 Pad\nnext");
}
