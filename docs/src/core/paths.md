# `src/core/paths` — where data and user files are

**Files:** [`src/core/paths.hpp`](../../../src/core/paths.hpp), [`src/core/paths.cpp`](../../../src/core/paths.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot`

The programs read cards, decks and archetypes from a data folder, and keep the player's own files in a
user folder. These functions find both, so a program works the same run from the repository, from a
build folder, or installed (A4 in the [roadmap](../../roadmap.md)).

```cpp
std::filesystem::path data_dir();     // cards/, decks/, archetypes/
std::filesystem::path user_dir();     // the player's own files; not made until something is written
std::filesystem::path program_dir();  // the folder the running program is in
```

## The data folder

`data_dir()` takes the first of:

1. `POKEBOT_DATA`, if set. It must hold `cards/effects`, or it's an error.
2. `data` in the working folder, returned as the relative path `data`.
3. `data` next to the program, then in each folder above it.

A folder counts only if it has `cards/effects`. Finding none is an error that names every place
looked.

The working folder comes first so that every command run from the repository reads exactly what it
read before A4, with the same deck paths, and so that `.vscode/speed_compare.ps1` keeps every build it
compares on one folder's data. Next to the program is where an installed copy keeps its data, and the
folders above it are how a build (such as `build/release/tools/sim/pokebot-sim.exe`) finds the
repository's from anywhere.

## The user folder

`user_dir()` is `POKEBOT_USER_DIR` if set; on Windows `%LOCALAPPDATA%\pokebot`; elsewhere
`$XDG_DATA_HOME/pokebot` or `~/.local/share/pokebot`. With none of those it's an error. On Windows the
variables are read as wide strings, so a folder with non-ASCII characters works.

What goes there so far: the player's own decks, in `decks/`, which the [client](../client/main.md)
finds by name. The [sim](../../tools/sim/main.md) uses data's decks only, so no run depends on a user's
files.

## The built UI

`ui_dir()` is the first `ui/dist` holding an `index.html`, looked for as the data folder is: in the working
folder, then next to the program and in each folder above it. So `pokebot-app` run from the repository, or
from its build folder, finds the UI built there with `npm --prefix ui run build`. Finding none is an error
that names every place looked and says how to build it. The [app](../app/main.md) serves it from there.

## Testing

`find_data_dir(DataPlaces)`, `find_user_dir(UserPlaces)` and `find_ui_dir(UiPlaces)` do the searching
from what they're given, and `data_dir()`, `user_dir()` and `ui_dir()` call them with the environment, the
working folder and `program_dir()`. So the tests can use made-up folders.

[`tests/test_paths.cpp`](../../../tests/test_paths.cpp), tag `[paths]`: `POKEBOT_DATA` wins and must
hold card effects; the working folder before the program's; next to the program, then above it (laid
out like a build); a folder without card effects doesn't count, and none is an error; a test build finds
the repository's data from its own folder; the user folder's order; and the built UI, which needs an
`index.html`, in the working folder before the program's, then above the program (laid out like a build).

## Linking

MinGW builds link with `-static`, so the programs need no MinGW DLLs: they import only `KERNEL32.dll`
and the Universal C Runtime, which every Windows 10 and later has. MSVC builds use the static runtime
too (`CMAKE_MSVC_RUNTIME_LIBRARY`).
