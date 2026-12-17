# The Play screen — your deck against an agent

**Files:** [`ui/src/PlayScreen.tsx`](../../ui/src/PlayScreen.tsx), [`ui/src/play.ts`](../../ui/src/play.ts),
[`ui/src/play.test.ts`](../../ui/src/play.test.ts)

D4 (see the [roadmap](../roadmap.md), D4's rules). You play one of your decks against an agent: you choose your deck,
its deck, how strong it is and whether it knows your list. The app opens on it. D4.2 is the setup: it starts the game
and shows the board from your side; playing it (your actions, the agent's turn shown at a pace) is D4.3, and the end
(the review, saving, play again) D4.4.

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

## Tests

[`ui/src/play.test.ts`](../../ui/src/play.test.ts), 8 tests: the levels and their Elo; the agent each level gives,
with seconds only for IS-MCTS and prepared only where it can be; custom time kept from 0.1 to 10 s; what the agent
knows; why a deck can't be played; the person seated where chosen; a random seat and a random playable data deck; and
a deck that can't be played, a missing one and a bad seed refused.
