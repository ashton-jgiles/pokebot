# `src/protocol/session` — the requests a client sends, and what it gets back

**Files:** [`src/protocol/session.hpp`](../../../src/protocol/session.hpp), [`src/protocol/session.cpp`](../../../src/protocol/session.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot::protocol`

The second part of B1 (see the [roadmap](../../roadmap.md#b-the-engine-as-a-service)). A `Session` answers
one request at a time, and knows nothing of how messages travel: the client's bridge, a pipe or a test all
hand it a JSON object and get one back. What it sends on its own (each action of the game) goes through a
callback. Everything it shows of a game is one of the [views](views.md), so it names only what the viewer
can see.

```cpp
struct DeckFolder {
    std::string source;          // such as "user" or "data"
    std::filesystem::path path;
};

Session(const CardDB& db, const DeckModel& model, std::vector<DeckFolder> decks, const CardTextSource& text, Send send);
Json handle(const Json& request);
void stop();
```

The card data, the [deck model](../agents/flat_mc/deck_model.md) and the text source belong to the caller,
and must outlive the session. Deck folders are searched in the order given.

## The envelope

A request is `{"id": ..., "type": "...", ...}`. Its reply has the same `id` (`null` if it had none) and
`"ok": true` with the answer's fields beside it, or `"ok": false` with an `error`. A message the session
sends on its own has no `id`.

## The commands

| `type` | Takes | Answers |
|---|---|---|
| `hello` | | `version` (`kVersion`), `engine`, `text_source` |
| `decks` | | `decks`: `[{"name", "source"}]`, folder by folder, by name |
| `card` | `card`: a card id | `card`: its [card view](views.md#the-views) |
| `new_game` | `decks`, `players`, and `seed` and `viewer` if wanted | `seed`, `viewer`, then the game's state |
| `view` | | the game's state |
| `act` | `decision`, `choice` | the game's state, after the agents have played |
| `advance` | `actions` (1 unless given) or `"turn": true` | the game's state, after that many agent actions or to the end of the turn |
| `analyze` | `seconds` or `iterations` if wanted | `decision`, `iterations`, `seconds`, `analysis`: the [analysis view](views.md#the-views) |
| `close` | | nothing; the game is gone |

**The game's state** is `decision` (how many actions have been taken), `view` (the
[observation view](views.md#the-views)), `actions` (the person's choices, or `[]` when it isn't their
decision) and `ended_by` (`prize_cards`, `no_pokemon`, `deck_out`, `draw` or `action_limit`, or `null`
while the game goes on).

**A deck** is a name from `decks`, or `{"name", "source"}` when the same name is in two folders. A name
with `/`, `\`, `:` or `..` is refused, so a client can't reach files elsewhere.

**A player** is `{"kind": "person"}` or `{"kind": "agent", "agent": a}`, with `a` one of `random`,
`biased`, `greedy`, `planner` or `ismcts`; `ismcts` can take `seconds` and `iterations`, as `analyze` does, and
searches 0.5 s a decision without them. Player p's agent gets the seed
`seed * 2 + p`, and the table is shuffled as [`play_game`](../harness/match.md) shuffles it, so a seed
plays the same game here as in the sim and the client. Without a `seed`, one is picked below 2^53, so a
JavaScript client reads it exactly.

**At most one person plays**, and the viewer is that person: two would each see the other's hand. With no
person, the viewer is `viewer`: 0 unless given, 1, or `"both"`, and the agents play only when asked, through
`advance`.

**The viewer `"both"`** shows each side as its own player sees it: the view is the deciding player's, with
the other side replaced by that side's own (so each hand is shown in full, by its owner), and each action
is described as the player who took it saw it. Deck order and face-down Prize cards stay hidden, since
neither player can see them. `"viewer"` in a view is then `"both"`, and `analyze` isn't offered.

**Playing:** with a person, after `new_game` and after each `act`, agents play until the person must decide
or the game ends. With no person, `advance` plays the next agent action, or `actions` of them (at most
20,000), or up to the end of the turn with `"turn": true`, and stops early if the game ends; it can't be
asked for on the person's own decision. Each action, the person's included, is sent before the reply as
`{"type": "action", "player", "kind", "text", "decision", "view"}`: the [event view](views.md#the-views)
with the decision count after it and the new view. `act` answers with a place in the latest `actions`, for
the latest `decision`; an answer to an older decision is an error. A game stops at 20,000 actions, as in
`play_game`.

**Analysis** is IS-MCTS's ranked plans for the viewer's own decision, from their observation, with the
agent's tuned settings. It isn't offered during setup, where no world can be dealt.

**Its budget:** 0.5 s by default, since B2.4 measured that 0.5 s a search wins 67% against the arena's
42 iterations, and no 0.5 s search took over 1 s. `seconds` (more than 0, at most 60) sets another time,
with the iterations capped at 1,000,000 unless `iterations` is also given. `iterations` alone (1 to
100,000) searches that many with no time limit, so the same game and decision search the same. While it runs, at most every 0.25 s, the session sends
`{"type": "analysis", "decision", "iterations", "seconds", "analysis"}` with the plans ranked so far;
the reply then has the final ranking, with the iterations and seconds it took. A timed analysis depends
on the machine, so it doesn't repeat.

**Stopping:** `stop()` may be called from another thread, such as the app's bridge (D1) while a request
runs. It ends the analysis under way, which answers with what it has, and an `advance`, after the action
being played; each `analyze` and `advance` clears it when it starts, so a stop sent before has no effect.
Agents playing in `new_game` or `act`, against a person, aren't stopped. Over standard input and output,
one request at a time, nothing can arrive mid-search.

**Version 2** (D2.1): a `new_game` with no person no longer plays the game itself; `advance` does. Version 1
played the whole game inside `new_game`.

## Over standard input and output

[`src/protocol/serve.hpp`](../../../src/protocol/serve.hpp) runs a session over two streams, which is what
[`pokebot serve`](../client/main.md#serve) does with standard input and output:

```cpp
std::string line(const Json& message);
Session::Send line_writer(std::ostream& out);
void serve(std::istream& in, std::ostream& out, Session& session);
```

Each request is one line of JSON, and each message out is one line, flushed at once: the events of a
request come before its reply. Blank lines and a Windows `` are skipped, and a line that isn't JSON is
answered with an error whose `id` is `null`. Output is UTF-8, with any invalid bytes replaced rather than
stopping the session. `serve` returns when the input ends.

## Tests

[`tests/test_protocol_session.cpp`](../../../tests/test_protocol_session.cpp), tag `[protocol]`:
`hello` gives the version, and a bad request is answered with an error and its id; `decks` lists the
player's decks and data's, and a name in both needs its source; two agents through `new_game` and
`advance` play exactly the game `play_game` plays, each action sent as an event with the same text; a person plays a whole game
through `act`, and past decisions, choices out of range and acting after the end are refused; and in four
games against greedy, with an analysis in each, no message to the person names a card of the opponent's
they haven't yet seen in a view; a timed analysis sending its plans as it goes, the 0.5 s default, and agents
taking `seconds`; `stop()` from another thread ending a 30 s analysis within moments; `advance` playing one
action, a number of them and a turn at a time, with wrong requests refused; the viewer `"both"` showing each
side exactly as that player's own view does and each action as its player saw it; and `stop()` ending an
`advance` between two IS-MCTS agents.

[`tests/test_protocol_serve.cpp`](../../../tests/test_protocol_serve.cpp), tag `[protocol]`: a scripted
input gets one line for each answer, a game's events before its reply; and a message stays on one line in
UTF-8.
