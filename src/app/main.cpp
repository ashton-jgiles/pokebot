#include <exception>
#include <iostream>
#include <string>

#include "webview/webview.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

    const std::string kPlaceholder = R"(<!doctype html>
<html>
<head>
<meta charset="utf-8">
<title>pokebot</title>
</head>
<body style="font-family: system-ui, sans-serif; margin: 3rem">
<h1>pokebot )" POKEBOT_VERSION R"(</h1>
<p>The window works. The UI comes in D1.3.</p>
</body>
</html>)";

    int run_app() {
        webview::webview window(false, nullptr);
        window.set_title("pokebot").ensure_ok();
        window.set_size(1280, 800, WEBVIEW_HINT_NONE).ensure_ok();
        window.set_html(kPlaceholder).ensure_ok();
        window.run().ensure_ok();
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
