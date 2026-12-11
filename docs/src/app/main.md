# `src/app/main.cpp` — the `pokebot-app` window

**File:** [`src/app/main.cpp`](../../../src/app/main.cpp) · **Executable:** `pokebot-app`

The deck lab's app: a window that shows the [web UI](../../../ui/README.md) and answers it through the
protocol's [session](../protocol/session.md), by way of the [bridge](bridge.md).

```
pokebot-app [--dev]
```

| Option | Meaning |
|---|---|
| `--dev` | Load the UI from Vite's dev server, `http://localhost:5173`, with the browser's developer tools on |

## Loading the UI

**Built (the default):** the app finds `ui/dist`, the output of `npm --prefix ui run build`, as the data
folder is found: in the working folder, then next to the program and in each folder above it
([paths](../core/paths.md#the-built-ui)). WebView2 serves that folder at `https://pokebot.example/`, a
made-up host (`.example` is reserved, so it can't be a real site), since the UI's modules can't load from
`file://`. A missing `ui/dist` is an error that says how to build it.

**Development (`--dev`):** start the dev server with `npm --prefix ui run dev`, then the app. A change to
the UI shows in the window at once (hot reload); a change to C++ needs a rebuild. Without the dev server
running, the window shows WebView2's own error page. Right-click, Inspect opens the developer tools.

## Starting

It loads what `pokebot serve` loads: the cards and archetypes from the [data folder](../core/paths.md), as
[`Cards`](../protocol/lab.md#cards) the session can swap after an import, the imported card text, and the decks
in the [user folder](../core/paths.md#the-user-folder) and the data folder, with games saved to and opened from
`replays/` in the user folder. The session's [deck lab](../../tools/import/deck_lab.md) works in the data folder
and reaches TCGdex through curl, only when asked.
Then it opens the window and binds `pokebot` to the bridge. What the session sends on its own is handed to the
window's thread and passed to `window.pokebot.receive(message)`, which the UI's
[protocol module](../../ui/protocol.md) sets. When the window closes, the bridge is closed before anything
else goes away.

## Building

The app is built with everything else on Windows. `POKEBOT_BUILD_APP` is on by default there and off
elsewhere, where the window library would need GTK and WebKit instead; serving `ui/dist` is Windows-only
too, so elsewhere only `--dev` would work.

On the first configure, CMake fetches [webview](https://github.com/webview/webview) 0.12.0 (MIT), and
webview fetches Microsoft's WebView2 headers from NuGet. webview is used header-only, with its own
WebView2 loader, so the program needs no `WebView2Loader.dll` beside it. With MinGW, webview's
compatibility folder supplies the `EventToken.h` header that MinGW lacks. Both are included as system
headers, so the project's warnings don't apply to them.

The WebView2 runtime comes with Windows 11; on older Windows it has to be installed. Serving a folder needs
WebView2 1.0.705 or later, which every runtime since 2021 is.

## Errors

If the app can't start (an unknown option, no data folder, no built UI, or no WebView2 runtime, for
example), it shows the error in a message box and exits with 1.
