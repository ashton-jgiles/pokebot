# `src/harness/store` — the results store

**Files:** [`src/harness/store.hpp`](../../../src/harness/store.hpp), [`src/harness/store.cpp`](../../../src/harness/store.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot`

B4 (see the [roadmap](../../roadmap.md#b-the-engine-as-a-service)): a folder where [arena](arena.md) runs are kept, so a
result is measured once and then looked up. Matchup reports read their games from it, and ratings are fitted on it.

```cpp
std::string store_run(const std::filesystem::path& store, RunRecord run, const std::vector<Replay>& games);
std::vector<RunRecord> stored_runs(const std::filesystem::path& store);
std::vector<Replay> run_games(const std::filesystem::path& store, const RunRecord& run);
std::vector<StoredGame> stored_games(const std::filesystem::path& store, const std::string& data = "");
void check_run(const CardDB& db, const std::filesystem::path& store, const RunRecord& run);
```

## The folder

```
<store>/runs/<id>/run.json      what was run, and its totals
<store>/runs/<id>/games.jsonl   every game, one saved replay a line, as --save-games writes
```

`store_run` writes a run to `runs/.<id>.partial` first and renames it when both files are written, so a run is there in
full or not at all; `stored_runs` skips folders whose names start with a dot. On Windows a virus scanner or the search
indexer can hold a new file open for a moment, so the rename is tried up to 10 times, waiting 0.1 s longer each time
(about 5.5 s in all); if it still fails, the error says the run is kept in its partial folder, which can be renamed by
hand. The id is the run's time
(`20261207-153012`), its agents' kinds and 8 hex digits of what it ran: `20261207-153012-ismcts-vs-greedy-1a2b3c4d`.

## A run

```cpp
struct RunAgent {
    std::string name;     // as in the games, such as "ismcts-A"
    std::string kind;     // such as "ismcts"
    std::string settings; // as the sim prints them
    std::string label;    // tells apart an agent changed in code; the program version by default
};

struct RunRecord {
    std::string id;
    std::array<RunAgent, 2> agents; // A, then B
    std::vector<ArenaDeck> decks;
    std::uint64_t seed = 1;
    int games = 0; // a pairing
    int threads = 0;
    std::string program; // the program's version
    std::string data;    // the data's fingerprint
    std::string time;    // when it was run, such as "2026-12-07T15:30:12Z"
    double seconds = 0.0;
    RunTotals totals;    // what the arena counted: overall, by who went first, by pairing, how games ended
};
```

`run_totals` takes the totals from an `ArenaResult`. `run.json` has `"format": "pokebot run"` and `"version": 1`; decks are
kept as their list lines and how games ended by name ("Prize cards", ...). A run's two agents need different names, since
that's how a game's seats are matched to them.

## Checks

- **Reading:** `run_games` reads a run's games and recomputes what needs no play-back (overall, by pairing, the games and
  actions) with `quick_totals`; they must match `run.json`. `store_run` checks the same before writing.
- **Playing back:** `check_run` plays every game back with [`play_back`](replay.md) and recomputes all the totals with
  `played_totals`, as the arena counts them (who went first, how each game ended, the turns). A game that no longer plays
  back throws `ReplayError`; totals that differ throw `StoreError`.
- **The data:** `data_fingerprint(dirs)` hashes every file under the folders (FNV-1a, 64 bits, as 16 hex digits), in
  order of their paths, with `\r` removed, so a checkout's line endings don't matter. A run on other data is stale.

## The sim

`--store DIR` keeps an `--agents` run; `--label-a` and `--label-b` set the labels; `--runs DIR` lists the runs and
`--check-store DIR` checks them all ([sim](../../tools/sim/main.md)); `--ratings DIR` [rates](ratings.md) their agents. An agent's settings there are one line of
everything that changes its play, such as `ismcts: 42 iterations, C 0.70, depth 2, ...; weights the learned ones`. A
weights file is named by its path, so one changed in place needs a new label. `data_dir_fingerprint(data)` is the
fingerprint of `data/cards/generated`, `data/cards/effects` and `data/archetypes`.

## Counting a game once

A game is fixed by the data, its seed, and in each seat the agent (kind, settings, label) and the deck's list: that's
`game_key`. `stored_games(store, data)` gives every stored game of the runs on that data (or every run, with `""`), each
once, with its agents by seat. `store_run` refuses a run whose agents, decks, seed, games a pairing and data are all a
stored run's; runs that overlap only in part are kept, and their shared games counted once.

## Tests

[`tests/test_store.cpp`](../../../tests/test_store.cpp), tag `[store]`: the fingerprint follows files' contents and
paths, not their line endings, and the data folder's covers its cards and archetypes; a run stored and read back as it was, with a left-over partial folder ignored; a repeated
run, totals that don't match, a missing game and agents with one name refused, the same run on new data kept, and a game
added to a stored run found when it's read; a game in two runs counted once, and runs on other data left out; and on the
real decks, an arena run's totals equal to its played-back ones, checked from the store, and changed totals caught.
