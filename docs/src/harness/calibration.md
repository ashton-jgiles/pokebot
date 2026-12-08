# `src/harness/calibration` — how honest the search's mean is

**Files:** [`src/harness/calibration.hpp`](../../../src/harness/calibration.hpp), [`src/harness/calibration.cpp`](../../../src/harness/calibration.cpp)
**Library:** `pokebot_lib` · **Namespace:** `pokebot`

B3 (see the [roadmap](../../roadmap.md#b-the-engine-as-a-service)): analysis shows each plan's IS-MCTS mean, an
average of the [evaluation](../agents/evaluation/evaluation.md) e at its playouts' ends and ±1 at games' ends. This
lab measures how well that mean predicts the result, and fits a map from it to a win chance.

```cpp
std::vector<CalibrationPoint> calibration_points(const CardDB& db, const DeckModel& model, const std::vector<Replay>& games,
                                                 const IsMctsOptions& options, int threads = 1);
CalibrationMap fit_calibration(const CalibrationRefs& points);
CalibrationScore score_calibration(const CalibrationRefs& points, const ShownChance& chance);
CalibrationReport calibrate(const std::vector<CalibrationPoint>& points);
CalibrationMap chosen_calibration();
CalibrationMap load_calibration(const std::filesystem::path& path);
```

## The points

For each [saved game](self_play.md), the positions are self-play's: each turn's first main phase and one later. Each is
searched afresh with [IS-MCTS](../agents/is_mcts/is_mcts.md) from that player's observation, seeded by the game's seed
and the action, so a run repeats on any number of threads. A point keeps the first plan's mean and visits, e at the
position (with the search's playout weights), the turn, the Prize cards left and the result for that player (a draw is a
half). A search with one plan and no visits has no mean, so its position is left out.

## The map

```cpp
struct CalibrationMap {
    double slope = 1.0;
    double offset = 0.0;
    double chance(double mean) const;   // σ(2 (slope · atanh(mean) + offset))
};
```

The mean is clamped to ±0.999 first. The default map is the raw one, `(1 + mean) / 2`, since `σ(2 atanh(m)) = (1 + m) / 2`;
a slope below 1 makes it less sure, an offset moves it. `fit_calibration` fits both by log loss with Newton's method from
the raw map, and returns the raw map if there's nothing to fit.

## Scores

`score_calibration` gives, for any way of showing a chance: the log loss, the Brier score, and ten bins of the shown
chance, each with its positions, its average shown and its share won; the calibration error is the gap between shown
and won, weighted by the positions in each bin.

`calibrate` fits on nine folds of seeds and predicts the tenth, as the [evaluation lab](evaluation_lab.md) does, and
scores three ways of showing a chance: the raw map, the fitted one (held out), and `(1 + e) / 2`, A2's chance for the
position as it stands. It gives the fitted map's change in log loss against the raw one, with its error clustered by
game seed, and the map fitted on every position.

The sim's `--calibrate FILE,...` runs it, with `--mcts-iterations` as the budget and `--calibration A,B` to score a given
map ([sim](../../tools/sim/main.md)).

## The chosen map

`chosen_calibration()` is the map B3.2 kept: the raw one, slope 1 and offset 0, since at 42 and 344 iterations a fitted
map was no better than raw within its error, and on the held-out part it was 1.0% from honest. The
[protocol's analysis](../protocol/views.md) shows it as each plan's `win_chance`. The same numbers are in
`data/calibration/b3/map.txt`, which `load_calibration` reads: one `slope` and one `offset` line, each a name and one
number, in any order, with blank lines and Windows line endings allowed.

## Tests

[`tests/test_calibration.cpp`](../../../tests/test_calibration.cpp), tag `[calibration]`: the raw map is
`(1 + mean) / 2`, and a fitted map rises with the mean; a fit recovers the map that made the results; a hand-made set's
log loss, Brier score and calibration error; held-out seeds find the raw map too sure when the results come from a less
sure one; on the real decks, the same points on one thread and two, in range; the chosen map is the raw one and
the file's; and a map file with a value missing, given twice, unknown, not a number or with more than one, or no file,
is rejected.
