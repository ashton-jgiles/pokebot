# `src/harness/ratings` — ratings from the results store

**Files:** [`src/harness/ratings.hpp`](../../../src/harness/ratings.hpp), [`src/harness/ratings.cpp`](../../../src/harness/ratings.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot`

B4 (see the [roadmap](../../roadmap.md#b-the-engine-as-a-service)): one rating for each agent of the games kept in the
[results store](store.md), so agents measured in different runs can be compared.

```cpp
struct AgentRating {
    RunAgent agent;
    long long games = 0;   // against other agents
    double points = 0.0;   // a win 1, a draw a half
    bool rated = false;
    bool anchor = false;   // the agent at 0
    double elo = 0.0;
    double error = 0.0;    // half the 95% interval
    std::string why;       // why an agent isn't rated
};

RatingTable rate_agents(const std::vector<StoredGame>& games, const std::string& anchor_settings);
```

## The model

Bradley–Terry: agent i beats agent j with chance `σ(rᵢ − rⱼ)`, a draw counting a half each way. Agents are told apart
by kind, settings and label (`agent_identity`); a game between two copies of one agent says nothing and is left out.
The ratings are fitted by maximum likelihood with Newton's method (each step halved until the likelihood doesn't fall),
and shown on the Elo scale, `400 · r / ln 10`: 100 points apart is a 64% score, 200 points 76%.

The agent at 0 is the most-played one whose settings are `anchor_settings` (the sim passes the reference IS-MCTS's), or
else the most-played agent. The 95% interval is `1.96 · sqrt` of the diagonal of the inverse curvature, with the agent at
0 held fixed: it says how sure each rating is against that agent's.

## Who is rated

A rating is finite only if an agent has both taken points from and given points to the rest. So the rated agents are
those the agent at 0 reaches, and that reach it, through "took at least half a point from" between pairs. The others are
listed with their score and why: they played none of the rated agents, won every game against them, lost every game
against them, or are tied to them only through agents that aren't rated.

The table lists the rated agents from highest to lowest, then the others by games played.

The sim's `--ratings DIR` rates the games of a store on the data now ([sim](../../tools/sim/main.md)).

## Tests

[`tests/test_ratings.cpp`](../../../tests/test_ratings.cpp), tag `[ratings]`: two agents' ratings differ by the Elo of
their score, with its interval; ratings from consistent results are the ones that made them, with draws a half; agents
that only lost, only won or never met the rated ones aren't rated, with their reasons, and self-play games are left out;
and without the reference agent the most-played one is at 0, labels tell two versions apart, and no games rate no one.
