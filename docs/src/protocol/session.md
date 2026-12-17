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

Session(const CardDB& db, const DeckModel& model, std::vector<DeckFolder> decks, const CardTextSource& text, Send send,
        std::filesystem::path replays = {});
Session(std::shared_ptr<const Cards> cards, std::vector<DeckFolder> decks, const CardTextSource& text, Send send,
        std::filesystem::path replays = {}, Lab* lab = nullptr);
Json handle(const Json& request);
void stop();

ArchetypeLibrary prepared_library(const Decklist& opponent, const std::string& name, const CardDB& db);
```

With the first, the card data and the [deck model](../agents/flat_mc/deck_model.md) belong to the caller, and
must outlive the session. With the second, the session shares the [`Cards`](lab.md#cards) and can swap them for
new ones after an import; the app and `pokebot serve` use it, with a [lab](lab.md#lab) for the deck requests.
The text source and the lab belong to the caller. Deck folders are searched in the order given. `replays` is the folder where
games are saved and opened (`replays/` in the user folder, for the app and `pokebot serve`); without one,
the replay requests are refused.

## The envelope

A request is `{"id": ..., "type": "...", ...}`. Its reply has the same `id` (`null` if it had none) and
`"ok": true` with the answer's fields beside it, or `"ok": false` with an `error`. A message the session
sends on its own has no `id`.

## The commands

| `type` | Takes | Answers |
|---|---|---|
| `hello` | | `version` (`kVersion`), `engine`, `text_source` |
| `decks` | | `decks`: `[{"name", "source"}]`, folder by folder, by name, each with its `check` when there's a lab |
| `card` | `card`: a card id | `card`: its [card view](views.md#the-views) |
| `new_game` | `decks`, `players`, and `seed` and `viewer` if wanted | `seed`, `viewer`, then the game's state |
| `view` | | the game's state |
| `act` | `decision`, `choice` | the game's state, after the agents have played |
| `advance` | `actions` or `"turn": true`, if wanted | the game's state, after that many agent actions, or to the end of the turn (with no person) or to the person's decision (with one) |
| `analyze` | `seconds` or `iterations` if wanted | `decision`, `iterations`, `seconds`, `analysis`: the [analysis view](views.md#the-views) |
| `close` | | nothing; the game is gone |
| `review` | | `seed`, `viewer`, `players`, `start`, `actions`, `ended_by`: the whole game so far, below |
| `save_replay` | `name` | `name`; the game is saved as `name.json` in the replays folder |
| `replays` | | `replays`: the saved games' names, sorted |
| `open_replay` | `name`, and `viewer` if wanted | `name`, `seed`, `viewer`, then the game's state |
| `deck` | `deck` | `name`, `source`, `text`: the deck file as it is |
| `save_deck` | `name`, `text`, and `"overwrite": true` to replace | `name`, `source`; written to the player's own decks |
| `check_deck` | `text` | the [deck check](../../tools/import/deck_lab.md) of the text |
| `search` | `text`, and `kind` and `limit` if wanted | `cards`: the catalog's cards whose name has the text |
| `catalog` | `"download": true` if wanted | `loaded`, `complete`, `missing_sets`, `cards` |
| `import_cards` | `cards`: printing ids | `imported`, `failed`, `network_requests`, `swapped` |

**The game's state** is `decision` (how many actions have been taken), `view` (the
[observation view](views.md#the-views)), `actions` (the person's choices, or `[]` when it isn't their
decision) and `ended_by` (`prize_cards`, `no_pokemon`, `deck_out`, `draw` or `action_limit`, or `null`
while the game goes on).

**A deck** is a name from `decks`, or `{"name", "source"}` when the same name is in two folders. A name
with `/`, `\`, `:` or `..` is refused, so a client can't reach files elsewhere.

**A player** is `{"kind": "person"}` or `{"kind": "agent", "agent": a}`, with `a` one of `random`,
`biased`, `greedy`, `planner` or `ismcts`; `ismcts` can take `seconds` and `iterations`, as `analyze` does, and
searches 0.5 s a decision without them. An `ismcts` player can also take `"prepared": true`: it's then told its
opponent's list, so its deck model is a library of that one list, as `prepared_library` makes it (archetype
`prepared`, the variant the deck's file name), and every world it deals the opponent's unseen cards from is the real
list. Without it, it guesses the list from the archetype library, as every agent did before. `prepared` on a person
or another agent is refused, since only IS-MCTS deals worlds. Player p's agent gets the seed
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
20,000), or up to the end of the turn with `"turn": true`, and stops early if the game ends. With a person,
it's for an agents' turn that was stopped (below): with no count, or with `"turn": true`, it plays
the agents until the person decides or the game ends, and `actions` plays at most that many. It can't be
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
runs. It ends the analysis under way, which answers with what it has, and the agents playing in an `advance`, a
`new_game` or an `act`, after the action being played: the reply is then the game's state with an agent still
to decide (`actions` is `[]`), and `advance` carries on. So closing the app's window during an agent's turn
waits for one decision at most. Each `analyze`, `advance`, `act` and `new_game` clears it when it starts, so
a stop sent before has no effect. Over standard input and output,
one request at a time, nothing can arrive mid-search.

**A deck that can't be played** is refused by `new_game`, with every problem named: one that breaks
[`validate_deck`](../cards/validator/deck_validator.md)'s rules (a card not imported among them), or, if it
keeps them, one with a card the engine can't play as printed (its
[`readiness_gaps`](../cards/db/card_db.md#readiness_gapsconst-carddef)).

**Version 2** (D2.1): a `new_game` with no person no longer plays the game itself; `advance` does. Version 1
played the whole game inside `new_game`. **Version 3** (D3.3) adds the deck requests below, and `decks`' checks. **Version 4** (D4.1) adds prepared
agents, and lets `stop()` end the agents' play inside `new_game` and `act`, so `act` may answer before the
person's next decision; `advance` then carries on. `review` names a prepared player (`"prepared": true`).

## Decks

**`deck`** gives a deck's text, so the client can edit it. **`save_deck`** writes a text, as it is, to
`name.txt` in the folder whose source is `user` (`decks/` in the user folder), making the folder if need be.
A name follows the same rules as anywhere else; a deck of that name already there is replaced only with
`"overwrite": true`, so the client asks first. Data's decks are in another folder, so they're never saved over:
one is opened with `deck` and saved as the player's own. A deck can be saved illegal or not ready; `new_game`
refuses it.

The rest need a [lab](lab.md#lab), and are refused without one:
- **`check_deck`** checks a text: whether it's legal in Standard, how many of its cards are ready, and which
  still need importing. The answer is the lab's, as [`DeckLab`](../../tools/import/deck_lab.md) gives it.
- **`decks`** adds each deck's `check`: `legal`, `cards`, `ready` and `to_import` (how many printings aren't
  imported), or an `error`.
- **`search`** looks up the Standard catalog by name; `kind` keeps `pokemon`, `trainer` or `energy`, and
  `limit` (1 to 500, 50 unless given) caps the results.
- **`catalog`** says whether the catalog is loaded from the cache and which sets it lacks, and with
  `"download": true` downloads the sets it lacks first.
- **`import_cards`** imports the printings named. If it works, the session's cards are swapped for the new
  ones (`"swapped": true`): new games, `card` and checks use them. A game already open keeps the cards and
  deck model it started with until it's closed or replaced. If any card fails, nothing is swapped.

## Review and replays

**`review`** plays the game again from its start, for the current viewer, and answers with all of it:
- `players`: each player's `deck` (its file's name, such as `dragapult.txt`) and `agent` (`person`, or the
  agent's name), with `"prepared": true` for a prepared agent (a replay doesn't keep it: it records actions,
  not searches);
- `start`: the view before the first action, and its `e`;
- `actions`: every action so far, each with its `player`, `kind` and `text` as an event has them, its
  `decision` (the count after it), the `turn` it was taken in, the `view` after it and `e` after it;
- `ended_by`, as in the game's state.

`e` is the [evaluation](../agents/evaluation/evaluation.md) from player 0's side, with the learned weights
the agents use: from −1 to 1, and exactly 1, −1 or 0 once the game is over. Every feature it uses is a count
or a card in play, which both players can see, so it gives away no hidden card. It isn't a win chance: B3's
map calibrates a search's mean, not e.

**`save_replay`** writes the game as a [replay](../harness/replay.md) (its seed, both decks in full, the
agents and every action), whether or not it has ended, to `name.json`. A name follows a deck's rules, and a
name already saved is refused rather than overwritten. **`replays`** lists the saved names. **`open_replay`**
reads one back, plays it to check it, and makes it the session's game, viewed as `"both"` unless `viewer` (0,
1 or `"both"`) says otherwise. An opened game can be viewed, reviewed and saved again, but not played on:
`act` and `advance` are refused. A replay that doesn't play back (the cards or the engine changed since it
was saved) is refused with the replay's own error, and the game before it stays. Replays the sim and the
client save open the same way.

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
`advance` between two IS-MCTS agents; a prepared agent's library holding exactly its opponent's list, `prepared`
refused on a person and on greedy, and `review` naming it; and `stop()` (sent from the event callback, so it lands
after the agent's first action) ending an agent's turn inside `act`, with `advance` carrying on to exactly the
state an unstopped game reaches.

[`tests/test_protocol_replays.cpp`](../../../tests/test_protocol_replays.cpp), tag `[protocol]`: `review`
giving every action with the same view and text its event had, `e` in range and the winner's at the end, and
a game reviewed partway; a game saved, listed, opened again (as player 0 and as `"both"`) and reviewed the
same, a game saved partway opening unfinished, names already used or with a path refused, and `act` and
`advance` refused on an opened game; and a replay written by `play_game` opening with its result, one cut
short refused with the earlier game kept, and a session without a replays folder refusing the requests.

[`tests/test_protocol_lab.cpp`](../../../tests/test_protocol_lab.cpp), tag `[protocol]`, with a fake lab:
`deck` giving a deck's text, `save_deck` writing the player's own deck, refusing to replace one unless asked and
names with a path, and refused without a folder of the player's own, with `decks` giving each deck's check; the
lab's requests passed on with their fields checked, and refused without a lab; an import swapping the cards, so
`card` and `new_game` use the new ones while the open game plays on with its own, and a failed import swapping
nothing; and `new_game` refusing a deck that breaks the rules.

[`tests/test_protocol_serve.cpp`](../../../tests/test_protocol_serve.cpp), tag `[protocol]`: a scripted
input gets one line for each answer, a game's events before its reply; and a message stays on one line in
UTF-8.
