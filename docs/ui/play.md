# The Play screen — your deck against an agent

**Files:** [`ui/src/features/play/PlayScreen.tsx`](../../ui/src/PlayScreen.tsx), [`ui/src/features/play/play.ts`](../../ui/src/play.ts),
[`ui/src/features/play/play.test.ts`](../../ui/src/play.test.ts), [`ui/src/features/play/playing.ts`](../../ui/src/playing.ts),
[`ui/src/features/play/playing.test.ts`](../../ui/src/playing.test.ts)

D4 (see the [roadmap](../roadmap.md), D4's rules). You play one of your decks against an agent: you choose your deck,
its deck, how strong it is and whether it knows your list. The app opens on it. D4.2 is the setup, D4.3 playing the game
(your actions, the agent's turn shown at a pace), and D4.4 the end (the review, saving, play again).

## The setup

- **Your deck:** any deck `decks` lists. One that can't be played is shown greyed out with the reason
  ([`unplayable`](#playts)): its check's error, not legal, printings to import, or cards not ready. Your own decks are
  offered first.
- **Its deck:** any deck the same way, or *a random data deck*: one of `data/decks` that can be played, picked when the
  game starts.
- **How strong:** four levels, each with its Elo from B4's ladder where it was measured. The Elo was measured agent
  against agent on the eight decks, with IS-MCTS at 42 iterations at 0, so the screen says it's a guide, not a measure
  against people.

  | Level | Agent | Elo |
  |---|---|---|
  | Beginner | greedy | −490 |
  | Casual | planner | −273 |
  | Strong | IS-MCTS, 0.5 s a decision | +72 |
  | Custom | any agent; IS-MCTS with 0.1 to 10 s a decision | — |

- **It knows your list (prepared):** on by default, and only for IS-MCTS, the one agent that deals your unseen cards.
  The line under it says what the agent knows: your list; or a guess from the archetype library, which misleads it about
  a list of your own; or, for greedy, planner and the random agents, nothing to guess.
- **Your seat:** random by default, or player 0 or 1. Who goes first is the engine's coin flip either way.
- **Seed:** empty for any; a seed plays the same shuffle and coin flips again.

**Start the game** sends `new_game` with you as a person in your seat and the agent in the other. The agent's turns
before your first decision are played before the reply, so the board shows where you first decide.

## Playing

- **Your decision:** when it's yours and every action before it has been shown, the decision's text and your legal
  actions appear above the board as buttons, grouped by kind (`groupActions`) in the engine's order, each sending
  `act` with its place in the list. Yes and No are one group. There's no clicking or dragging on cards; a card on the
  board still opens its card panel. A button pressed while anything is still to be shown, or a request is out, does
  nothing.
- **Its turn:** `act` (and `new_game`) answer once the agent has played to your next decision, with each action sent as
  an event as it's played. The screen shows them one at a time in the log beside the board, *You* or *It*, and the board
  follows each one's view. The agent's actions are shown at the pace chosen (at once, 0.5 s or 1 s each, 0.5 s unless
  changed); your own is shown at once. *Show the rest* shows whatever is waiting at once. When the last is shown, the
  board is the reply's.
- **Stopping:** *Stop its turn* sends `stop` while a request is out: the agent stops after the action it's playing, and
  the reply has no actions for you. *Let it carry on* then sends `advance`, which plays it to your decision.
- **The end:** once every action is shown, the result from your side (*You won*, *It won* or *A draw*, and how), then
  D2's [review](review.md) in place of the board: e across the game, the slider through every action, the biggest
  falls and saving the game as a replay, all from your view only, since `review` is the viewer's. *Play again* starts
  the same decks, seat, agent and settings with a new seed; *Rematch (same seed)* replays the same seed, so the same
  shuffle and coin flips, to try other choices. A random data deck stays the one picked; a new pick is a new start.

## `play.ts`

| Export | What it does |
|---|---|
| `kLevels`, `level(id)` | The four levels: label, agent, seconds and Elo (null where not measured) |
| `kEloNote` | What the Elo numbers are, shown under the levels |
| `kCustomAgents`, `kMinSeconds`, `kMaxSeconds`, `clampSeconds` | Custom's agents and its time, kept from 0.1 to 10 s (0.5 s when it isn't a number) |
| `agentOf(level, custom)` | The agent and its seconds (null but for IS-MCTS) |
| `canPrepare(agent)` | Only IS-MCTS can be prepared |
| `opponentPlayer(level, custom, prepared)` | The agent's `Player`, with `seconds` and `prepared` only where they apply |
| `whatItKnows(level, custom, prepared)` | The line saying what the agent knows of your list |
| `unplayable(deck)` | Why a deck can't be played, from its check, or null (also for a deck with no check) |
| `playSetup(choices, decks, random?)` | The `new_game` decks and players, your seat and the seed, or a message saying what's wrong |

The Elo numbers are here only, so they change in one place when B4's ladder is run on the 26 decks.

## `playing.ts`

| Export | What it does |
|---|---|
| `PlayController` | One game: `start(setup)`, `choose(index)`, `carryOn()`, `stop()`, `skip()`, `setPace(ms)`, `playAgain()` (the last setup, new seed), `rematch()` (the last setup and this game's seed), `dispose()`; its `PlayState` goes to a callback on each change |
| `PlayState` | `game` (the latest reply), `view` (the one shown, following the events), `seed`, `seat`, `log` (the events shown), `pending` (still to show), `busy`, `error` |
| `yourTurn(state)`, `stalled(state)`, `over(state)` | Whether your choices can be taken; whether the agent was stopped and needs `advance`; whether the game has ended and every action is shown |
| `kPlayPaces` | At once, 0.5 s and 1 s |
| `groupActions(actions)`, `kindLabel(kind)` | The buttons' groups, by kind label, each action keeping its place |

The sleep between actions is passed in, so the tests run without waiting.

## Tests

[`ui/src/features/play/play.test.ts`](../../ui/src/play.test.ts), 8 tests: the levels and their Elo; the agent each level gives,
with seconds only for IS-MCTS and prepared only where it can be; custom time kept from 0.1 to 10 s; what the agent
knows; why a deck can't be played; the person seated where chosen; a random seat and a random playable data deck; and
a deck that can't be played, a missing one and a bad seed refused.

[`ui/src/features/play/playing.test.ts`](../../ui/src/playing.test.ts), 8 tests, with a fake engine: a game started with the agent's
actions shown at the pace and then your choices; your choice not taken until every action is shown; your choice sent
for this decision, your action shown at once and the agent's at the pace, and a choice out of range not sent; no pace
and *Show the rest*; carrying on after a stopped turn, and `stop` sent; at the end, playing again with a new seed and a rematch with the
same seed, seat and decks; a refused request reported with the game kept;
and the actions grouped by kind in the engine's order.
