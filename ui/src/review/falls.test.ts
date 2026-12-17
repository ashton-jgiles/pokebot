import { describe, expect, it } from "vitest";
import { eAt, falls, turnSpans } from "./falls";
import type { GameView, Review } from "../protocol/protocol";

const kView = {} as GameView;

function review(start: number, steps: [number, number][]): Review {
    return {
        seed: 1,
        viewer: "both",
        players: [
            { deck: "a.txt", agent: "greedy" },
            { deck: "b.txt", agent: "biased" },
        ],
        start: { e: start, view: kView },
        actions: steps.map(([turn, e], index) => ({ player: turn % 2, kind: "pass", text: `action ${index + 1}`, decision: index + 1, turn, e, view: kView })),
        ended_by: null,
    };
}

describe("turnSpans", () => {
    it("groups the actions by the turn they were taken in", () => {
        const game = review(0, [
            [1, 0.1],
            [1, 0.2],
            [2, 0.0],
            [3, -0.1],
            [3, 0.3],
            [3, 0.4],
        ]);
        expect(turnSpans(game)).toEqual([
            { turn: 1, start: 0, end: 2 },
            { turn: 2, start: 2, end: 3 },
            { turn: 3, start: 3, end: 6 },
        ]);
        expect(eAt(game, 0)).toBe(0);
        expect(eAt(game, 2)).toBe(0.2);
        expect(eAt(game, 6)).toBe(0.4);
    });

    it("has nothing for a game with no actions", () => {
        expect(turnSpans(review(0.5, []))).toEqual([]);
        expect(falls(review(0.5, []))).toEqual([[], []]);
    });
});

describe("falls", () => {
    it("finds each player's biggest falls from the start of a turn to the next", () => {
        const game = review(0, [
            [1, 0.5],
            [1, 0.3],
            [2, -0.2],
            [3, 0.0],
            [4, 0.6],
            [5, 0.2],
            [6, -0.3],
            [6, -0.4],
        ]);
        const [first, second] = falls(game);
        expect(first.map((fall) => fall.turn)).toEqual([6, 2, 5]);
        expect(first[0]).toMatchObject({ player: 0, start: 6, end: 8, from: 0.2, to: -0.4 });
        expect(first[0].drop).toBeCloseTo(0.6);
        expect(first[0].actions).toEqual([
            { player: 0, text: "action 7" },
            { player: 0, text: "action 8" },
        ]);
        expect(second.map((fall) => fall.turn)).toEqual([4, 1, 3]);
        expect(second[1].drop).toBeCloseTo(0.3);
        expect(second[1].actions.map((action) => action.text)).toEqual(["action 1", "action 2"]);
    });

    it("keeps only falls, as many as asked, the earlier turn first on a tie", () => {
        const game = review(0, [
            [1, -0.25],
            [2, -0.5],
            [3, -0.75],
            [4, -0.5],
        ]);
        const [first, second] = falls(game, 2);
        expect(first.map((fall) => fall.turn)).toEqual([1, 2]);
        expect(second.map((fall) => fall.turn)).toEqual([4]);
        expect(falls(game, 5)[0].map((fall) => fall.turn)).toEqual([1, 2, 3]);
    });

    it("counts a turn still under way to its last action", () => {
        const game = review(0.2, [
            [1, 0.2],
            [2, 0.4],
            [2, -0.6],
        ]);
        expect(falls(game)[0]).toEqual([expect.objectContaining({ turn: 2, start: 1, end: 3, from: 0.2, to: -0.6 })]);
    });
});
