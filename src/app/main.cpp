#include <exception>
#include <filesystem>
#include <format>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "agents/flat_mc/deck_model.hpp"
#include "app/bridge.hpp"
#include "cards/db/card_db.hpp"
#include "core/paths.hpp"
#include "protocol/session.hpp"
#include "protocol/views.hpp"
#include "webview/webview.h"

#ifdef _WIN32
#include <stdlib.h>
#include <windows.h>
#endif

namespace {

    using pokebot::protocol::Json;

    const std::string kDevUrl = "http://localhost:5173";
    const std::string kBuiltUrl = "https://pokebot.example/index.html";

    struct Options {
        bool dev = false;
    };

    Options parse(const std::vector<std::string>& args) {
        Options options;
        for (const std::string& arg : args) {
            if (arg == "--dev") {
                options.dev = true;
            } else {
                throw std::runtime_error("unknown option '" + arg + "'; pokebot-app takes only --dev");
            }
        }
        return options;
    }

#ifdef _WIN32
    void check(HRESULT result, const std::string& what) {
        if (FAILED(result)) {
            throw std::runtime_error(std::format("couldn't {} (error {:#010x})", what, static_cast<unsigned long>(result)));
        }
    }

    void serve_folder(webview::webview& window, const std::filesystem::path& folder) {
        auto controller = window.browser_controller();
        controller.ensure_ok();
        auto* native = static_cast<ICoreWebView2Controller*>(controller.value());
        ICoreWebView2* core = nullptr;
        check(native->get_CoreWebView2(&core), "reach WebView2");
        ICoreWebView2_3* mapping = nullptr;
        const HRESULT found = core->QueryInterface(IID_ICoreWebView2_3, reinterpret_cast<void**>(&mapping));
        core->Release();
        check(found, "serve a folder: this WebView2 is too old");
        const HRESULT mapped =
            mapping->SetVirtualHostNameToFolderMapping(L"pokebot.example", folder.wstring().c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
        mapping->Release();
        check(mapped, "serve " + folder.string());
    }
#else
    void serve_folder(webview::webview&, const std::filesystem::path&) {
        throw std::runtime_error("the built UI is only served on Windows; run the dev server and use --dev");
    }
#endif

    void deliver(webview::webview& window, const Json& message) {
        const std::string script = "window.pokebot?.receive?.(" + pokebot::app::json_text(message) + ")";
        window.dispatch([&window, script] { window.eval(script); });
    }

    int run_app(const std::vector<std::string>& args) {
        const Options options = parse(args);
        const std::filesystem::path ui = options.dev ? std::filesystem::path() : std::filesystem::absolute(pokebot::ui_dir());
        const std::filesystem::path data = pokebot::data_dir();
        const pokebot::CardDB db = pokebot::CardDB::load(data / "cards" / "generated", data / "cards" / "effects");
        const pokebot::ArchetypeLibrary library = pokebot::ArchetypeLibrary::load(data / "archetypes", db);
        const pokebot::DeckModel model(library);
        const pokebot::protocol::ImportedText text;

        webview::webview window(options.dev, nullptr);
        window.set_title("pokebot").ensure_ok();
        window.set_size(1280, 800, WEBVIEW_HINT_NONE).ensure_ok();

        const std::filesystem::path user = pokebot::user_dir();
        const auto send = [&window](const Json& message) {
            deliver(window, message);
        };
        pokebot::protocol::Session session(db, model, {{"user", user / "decks"}, {"data", data / "decks"}}, text, send, user / "replays");
        pokebot::app::Bridge bridge(session, [&window](const std::string& call, int status, const std::string& result) {
            window.resolve(call, status, result);
        });
        window
            .bind(
                "pokebot", [&bridge](const std::string& call, const std::string& arguments, void*) { bridge.request(call, arguments); },
                nullptr)
            .ensure_ok();

        if (options.dev) {
            window.navigate(kDevUrl).ensure_ok();
        } else {
            serve_folder(window, ui);
            window.navigate(kBuiltUrl).ensure_ok();
        }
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
    const std::vector<std::string> args(__argv + 1, __argv + __argc);
#else
int main(int argc, char** argv) {
    const std::vector<std::string> args(argv + 1, argv + argc);
#endif
    try {
        return run_app(args);
    } catch (const std::exception& error) {
        show_error(std::string("pokebot-app: ") + error.what());
        return 1;
    }
}
