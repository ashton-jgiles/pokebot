# The review and Replays screens

`ui/src/review/ReviewPanel.tsx`, `ui/src/review/Chart.tsx`, `ui/src/review/falls.ts` and `ui/src/features/replays/Replays.tsx`: looking back over a
game, from the session's [`review`](../src/protocol/session.md#review-and-replays).

## Where it shows

When a watched game ends, the [Watch screen](watch.md) asks for its review and shows it in place of the
board. The Replays screen lists the saved games, asked for again each time the screen is shown, and opening one
(viewed from both players) shows its review. Opening a replay makes it the session's game, so a game being
watched can't be played on afterwards: Watch shows the engine's refusal, and a new game starts afresh.

## The review

- **The chart** draws e, from player 0's side, from the start to the last action, with a line at the start of
  each turn and at the action being shown. It's drawn with Observable Plot.
- **The slider**, with **Back** and **Next**, moves through every action, from the start (before any) to the
  last; the board shows the view after that action, and the line under the slider its turn, player, text and e.
- **The biggest falls**: for each player, the three turns where e fell most for them, from the start of a turn
  to the start of the next (or to the last action, for a turn still under way). Any turn counts, the player's
  own or the opponent's. Each shows e before and after and the actions taken in it, and clicking it moves the
  slider to the start of that turn.
- **Save replay** saves the game under the name given; a name already saved, or one that isn't a plain name, is
  refused with the engine's error.

e isn't a win chance (see [the session](../src/protocol/session.md#review-and-replays)), so a fall is a turn
that went badly by the agents' own measure, a place to look, not a verdict.

## `falls.ts`

`turnSpans(review)` groups the actions by the turn they were taken in, each span the positions from before its
first action to after its last (position 0 is the start, position n is after action n). `eAt(review, position)`
is e at a position. `falls(review, count = 3)` gives each player's falls: the spans where e moved against that
player (down for player 0, up for player 1), biggest first, the earlier turn first on a tie, at most `count`.

## Tests

`ui/src/review/falls.test.ts`, run with `npm test` in `ui/`: actions grouped into turns and e read at positions; a
game with no actions having no turns or falls; each player's biggest falls found in order with their actions;
only falls kept, at most as many as asked, the earlier turn first on a tie; and a turn still under way counted
to its last action.
