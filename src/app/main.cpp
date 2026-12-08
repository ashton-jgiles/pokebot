#include <exception>
#include <filesystem>
#include <iostream>
#include <string>

#include "agents/flat_mc/deck_model.hpp"
#include "app/bridge.hpp"
#include "cards/db/card_db.hpp"
#include "core/paths.hpp"
#include "protocol/session.hpp"
#include "protocol/views.hpp"
#include "webview/webview.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

    using pokebot::protocol::Json;

    const std::string kPlaceholder = R"(<!doctype html>
<html>
<head>
<meta charset="utf-8">
<title>pokebot</title>
</head>
<body style="font-family: system-ui, sans-serif; margin: 3rem">
<h1>pokebot )" POKEBOT_VERSION R"(</h1>
<p id="hello">Asking the engine...</p>
<pre id="decks"></pre>
<script>
const show = (id, text) => { document.getElementById(id).textContent = text; };
pokebot({id: 1, type: "hello"})
  .then(reply => show("hello", "The engine answers: " + JSON.stringify(reply)))
  .catch(error => show("hello", "The engine refused: " + JSON.stringify(error)));
pokebot({id: 2, type: "decks"})
  .then(reply => show("decks", JSON.stringify(reply, null, 2)))
  .catch(error => show("decks", "The engine refused: " + JSON.stringify(error)));
</script>
</body>
</html>)";

    void deliver(webview::webview& window, const Json& message) {
        const std::string script = "window.pokebot?.receive?.(" + pokebot::app::json_text(message) + ")";
        window.dispatch([&window, script] { window.eval(script); });
    }

    int run_app() {
        const std::filesystem::path data = pokebot::data_dir();
        const pokebot::CardDB db = pokebot::CardDB::load(data / "cards" / "generated", data / "cards" / "effects");
        const pokebot::ArchetypeLibrary library = pokebot::ArchetypeLibrary::load(data / "archetypes", db);
        const pokebot::DeckModel model(library);
        const pokebot::protocol::ImportedText text;

        webview::webview window(false, nullptr);
        window.set_title("pokebot").ensure_ok();
        window.set_size(1280, 800, WEBVIEW_HINT_NONE).ensure_ok();

        pokebot::protocol::Session session(db, model, {{"user", pokebot::user_dir() / "decks"}, {"data", data / "decks"}}, text,
                                           [&window](const Json& message) { deliver(window, message); });
        pokebot::app::Bridge bridge(session, [&window](const std::string& call, int status, const std::string& result) {
            window.resolve(call, status, result);
        });
        window
            .bind(
                "pokebot", [&bridge](const std::string& call, const std::string& arguments, void*) { bridge.request(call, arguments); },
                nullptr)
            .ensure_ok();

        window.set_html(kPlaceholder).ensure_ok();
        window.run().ensure_ok();
        bridge.close();
        return 0;
    }

    void show_error(const std::string& message) {
#ifdef _WIN32
        MessageBoxA(nullptr, message.c_str(), "pokebot", MB_OK | MB_ICONERROR);
#else
        std::cerr << message << '\n';
#endif
    }

} // namespace

#ifdef _WIN32
int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
#else
int main() {
#endif
    try {
        return run_app();
    } catch (const std::exception& error) {
        show_error(std::string("pokebot-app: ") + error.what());
        return 1;
    }
}
