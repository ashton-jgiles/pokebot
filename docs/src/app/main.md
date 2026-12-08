# `src/app/main.cpp` — the `pokebot-app` window

**File:** [`src/app/main.cpp`](../../../src/app/main.cpp) · **Executable:** `pokebot-app`

The deck lab's app: a window that shows the web UI and, from D1.2 on, answers it through the
protocol's [session](../protocol/session.md). For now (D1.1) it opens on a placeholder page with the
program's version, to show that the window and its build work.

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

If the window can't open (no WebView2 runtime, for example), the app shows the error in a message box
and exits with 1.
