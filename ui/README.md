# `ui/` — the app's web UI

The deck lab's UI, shown in [`pokebot-app`](../docs/src/app/main.md)'s window: React, TypeScript, Vite and
Tailwind. It needs Node 20.19 or later (or 22.12 or later). Everything here is built with npm, never by
CMake, so a C++ build doesn't need Node.

```bash
cd ui
npm install      # once, and after package.json changes
npm test         # the UI's tests, with Vitest
npm run build    # type-check with tsc, then build into ui/dist
npm run dev      # Vite's dev server on http://localhost:5173
```

The page talks to the engine through `window.pokebot`, which only `pokebot-app` provides; opened in a
browser, it says so and stops. In the app:

```bash
npm --prefix ui run dev                  # in one terminal, and leave it running
./build/release/src/pokebot-app --dev    # a UI change shows at once

npm --prefix ui run build
./build/release/src/pokebot-app          # the built UI, from ui/dist
```

See [the app](../docs/src/app/main.md#loading-the-ui) for how each is loaded.

The source is in folders by unit: `app/` (the entry and the shell), `protocol/`, `styles/`, `lib/` (small helpers),
`cards/` (drawing a card and its marks), `board/` (a game's two sides), `review/` (a game's review, shared by three
screens), and `features/` with a folder for each screen. Tests sit beside what they test. A screen's folder doesn't
import another screen's; what two screens share goes in a shared folder.

| File | What it is |
|---|---|
| `index.html` | The page; it loads `src/app/main.tsx` |
| `src/app/main.tsx` | Connects to the engine and shows `App`, or why it can't |
| `src/protocol/protocol.ts` | The protocol's types and the `Engine` every screen talks through ([docs](../docs/ui/protocol.md)) |
| `src/protocol/protocol.test.ts` | Its tests |
| `src/app/App.tsx` | The engine's version and the screens bar: Play (the first), Decks, Watch, Replays and Developer; it lists the decks again after a save or an import |
| `src/features/decks/Decks.tsx` | The Deck screen: the decks, the list's text and cards, the check, search, importing and saving ([docs](../docs/ui/decks.md)) |
| `src/features/decks/decklist.ts` | The Deck screen's editing: reading a list's cards, changing counts and adding cards in its text |
| `src/features/decks/decklist.test.ts` | Its tests |
| `src/features/play/PlayScreen.tsx` | Playing your deck against an agent ([docs](../docs/ui/play.md)) |
| `src/features/play/play.ts` | The Play screen's logic: the strength levels, what the agent knows, and the game's setup |
| `src/features/play/play.test.ts` | Its tests |
| `src/features/play/playing.ts` | Playing a game: your choices, the agent's actions shown at a pace, stopping and carrying on |
| `src/features/play/playing.test.ts` | Its tests |
| `src/features/watch/Watch.tsx` | Watching two agents play ([docs](../docs/ui/watch.md)) |
| `src/features/watch/watcher.ts` | The Watch screen's logic: starting, stepping, playing, pausing and stopping |
| `src/features/watch/watcher.test.ts` | Its tests |
| `src/board/Board.tsx` | Both sides of a game, from a view |
| `src/cards/CardPanel.tsx` | A card's view, for a card clicked on the board |
| `src/cards/marks.ts` | Badge labels for Tera, Ancient and Future ([docs](../docs/ui/watch.md#marks)) |
| `src/cards/marks.test.ts` | Its tests |
| `src/cards/MarkBadges.tsx` | Draws those badges, on the board and in the card panel |
| `src/review/ReviewPanel.tsx` | A game's review: the chart, a slider through every action, the biggest falls and saving ([docs](../docs/ui/review.md)) |
| `src/review/Chart.tsx` | e across the game, drawn with Observable Plot |
| `src/review/falls.ts` | Each player's biggest falls in e, turn by turn |
| `src/review/falls.test.ts` | Its tests |
| `src/features/replays/Replays.tsx` | The saved games, opened into a review |
| `src/features/dev/DevPanel.tsx` | Sends any request as JSON and shows every reply and message |
| `src/styles/index.css` | Tailwind |
| `src/lib/wait.ts` | `wait`, a promise that resolves after a time, used by the Watch and Play screens |
| `vite.config.ts` | Vite, its React and Tailwind plugins, the dev server's port, and Vitest |

`package.json` pins every package's version, and `package-lock.json` (written by `npm install`) pins what
they depend on; both are committed. `node_modules/` and `dist/` aren't.
