# `src/app/main.cpp` — the `pokebot-app` window

**File:** [`src/app/main.cpp`](../../../src/app/main.cpp) · **Executable:** `pokebot-app`

The deck lab's app: a window that shows the web UI and answers it through the protocol's
[session](../protocol/session.md), by way of the [bridge](bridge.md). For now it shows a placeholder page with
the program's version, which asks the engine for `hello` and `decks` and shows the replies, to show the
round trip works. The UI itself comes in D1.3.

## Starting

It loads what `pokebot serve` loads: the cards and archetypes from the [data folder](../core/paths.md), the
imported card text, and the decks in the [user folder](../core/paths.md#the-user-folder) and the data folder.
Then it opens the window and binds `pokebot` to the bridge. What the session sends on its own is handed to the
window's thread and passed to `window.pokebot.receive(message)`, if the page has set it. When the window
closes, the bridge is closed before anything else goes away.

## Building

The app is built with everything else on Windows. `POKEBOT_BUILD_APP` is on by default there and off
elsewhere, where the window library would need GTK and WebKit instead.

On the first configure, CMake fetches [webview](https://github.com/webview/webview) 0.12.0 (MIT), and
webview fetches Microsoft's WebView2 headers from NuGet. webview is used header-only, with its own
WebView2 loader, so the program needs no `WebView2Loader.dll` beside it. With MinGW, webview's
compatibility folder supplies the `EventToken.h` header that MinGW lacks. Both are included as system
headers, so the project's warnings don't apply to them.

The WebView2 runtime comes with Windows 11; on older Windows it has to be installed.

## Errors

If the app can't start (no data folder, or no WebView2 runtime, for example), it shows the error in a
message box and exits with 1.
