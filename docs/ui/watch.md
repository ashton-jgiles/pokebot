# The Watch screen

`ui/src/features/watch/Watch.tsx`, `ui/src/features/watch/watcher.ts`, `ui/src/board/Board.tsx`, `ui/src/cards/CardPanel.tsx`, `ui/src/cards/marks.ts` and
`ui/src/cards/MarkBadges.tsx`: watching two agents
play, one action at a time or on their own.

## Starting a game

Each player gets a deck (yours or data's) and an agent; an IS-MCTS agent also gets its seconds a decision,
1 unless given. The seed can be left empty for any, and the game is seen from both players (each side as its
own player sees it, the session's viewer `"both"`) or from one, with the other's hand face down. The seed the
engine chose is shown, so a game can be watched again.

## The controls

- **Play** asks for one action at a time, waiting the chosen pace (slow, normal, fast or no wait) between them,
  until the game ends or **Pause**. A pause takes effect after the action under way.
- **One action** and **End of turn** ask for one action, or the rest of the turn.
- **Stop** pauses and asks the engine to stop: an IS-MCTS agent mid-search plays what it has found so far.

Every action is added to the log as its event arrives, so the board moves with each one even within **End of
turn**. An error from the engine is shown and stops play. When the game ends, its [review](review.md) takes the
board's place, until a new game starts.

## The board

Each side shows its Prize cards left, deck, hand and discard sizes, its Active and Bench Pokémon (HP, Energy,
Tool, Special Conditions, and a badge after the name for each of Tera, Ancient and Future), its hand (names, or face down), and its discard; between them, the turn, the
decision being made and the Stadium. The player to move is highlighted, and the viewer's side is at the
bottom (player 0's when seen from both). Clicking any named card shows its card view beside the log, with the
same badges under its name.

## Marks

`marks.ts` turns marks into badge labels: `markLabels(marks)` labels a Pokémon in play's `marks` (Tera, Ancient,
Future, in that order, ignoring any it doesn't know), and `cardMarks(card)` does the same for a card view, with
Tera from its `rules` and Ancient or Future from its `tags`. `MarkBadges` draws the labels.

## `Watcher`

The screen's logic, kept apart from React so it can be tested: `start(setup)`, `step()`, `toTurnEnd()`,
`play()`, `pause()`, `stop()`, `setPace(ms)` and `dispose()`, with every change of its `WatchState` (the game's
state, the seed, the log, whether it's playing or waiting on the engine, and the last error) passed to the
function it was made with. Only one request is under way at a time, and a new game drops anything the last one
was still waiting for.

## Tests

`ui/src/features/watch/watcher.test.ts`, run with `npm test` in `ui/`, against a fake engine: a game started and an action
logged from its event; the rest of a turn asked for; play going to the end with the pace between actions, and
nothing asked once it's over; a pause taking effect after the action under way; stop pausing and asking the
engine to stop; and an engine error shown, play stopped, and cleared by a new game. `ui/src/cards/marks.test.ts`: the labels in order,
unknown marks ignored, and a card view's marks from its rules and tags.
