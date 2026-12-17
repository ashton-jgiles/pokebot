import { describe, expect, it } from "vitest";
import { type Custom, kLevels, kRandomData, opponentPlayer, type PlayChoices, playSetup, unplayable, whatItKnows } from "./play";
import type { Deck } from "../../protocol/protocol";

const kCustom: Custom = { agent: "ismcts", seconds: 2 };

function deck(name: string, source: string, check?: Deck["check"]): Deck {
    return check === undefined ? { name, source } : { name, source, check };
}

const kReady = { legal: true, cards: 60, ready: 60, to_import: 0 };

const kDecks: Deck[] = [
    deck("mine", "user", kReady),
    deck("broken", "user", { legal: true, cards: 60, ready: 57, to_import: 0 }),
    deck("dragapult", "data", kReady),
    deck("illegal", "data", { legal: false, cards: 60, ready: 60, to_import: 0 }),
    deck("basic-box", "data", kReady),
];

function choices(patch: Partial<PlayChoices> = {}): PlayChoices {
    return { mine: "user/mine", theirs: "data/dragapult", seat: 0, level: "strong", custom: kCustom, prepared: true, seed: "", ...patch };
}

describe("the levels", () => {
    it("are Beginner, Casual, Strong and Custom, with B4's Elo where it was measured", () => {
        expect(kLevels.map((item) => item.label)).toEqual(["Beginner", "Casual", "Strong", "Custom"]);
        expect(kLevels.map((item) => item.elo)).toEqual([-490, -273, 72, null]);
    });

    it("give the agent for each level, with seconds only for IS-MCTS and prepared only when it can be", () => {
        expect(opponentPlayer("beginner", kCustom, true)).toEqual({ kind: "agent", agent: "greedy" });
        expect(opponentPlayer("casual", kCustom, false)).toEqual({ kind: "agent", agent: "planner" });
        expect(opponentPlayer("strong", kCustom, true)).toEqual({ kind: "agent", agent: "ismcts", seconds: 0.5, prepared: true });
        expect(opponentPlayer("strong", kCustom, false)).toEqual({ kind: "agent", agent: "ismcts", seconds: 0.5 });
        expect(opponentPlayer("custom", kCustom, true)).toEqual({ kind: "agent", agent: "ismcts", seconds: 2, prepared: true });
        expect(opponentPlayer("custom", { agent: "biased", seconds: 2 }, true)).toEqual({ kind: "agent", agent: "biased" });
    });

    it("keep a custom time from 0.1 to 10 seconds", () => {
        expect(opponentPlayer("custom", { agent: "ismcts", seconds: 0 }, false)).toEqual({ kind: "agent", agent: "ismcts", seconds: 0.1 });
        expect(opponentPlayer("custom", { agent: "ismcts", seconds: 60 }, false)).toEqual({ kind: "agent", agent: "ismcts", seconds: 10 });
        expect(opponentPlayer("custom", { agent: "ismcts", seconds: Number.NaN }, false)).toEqual({ kind: "agent", agent: "ismcts", seconds: 0.5 });
    });

    it("say what the agent knows of your list", () => {
        expect(whatItKnows("strong", kCustom, true)).toContain("knows your list");
        expect(whatItKnows("strong", kCustom, false)).toContain("archetype library");
        expect(whatItKnows("beginner", kCustom, true)).toContain("doesn't guess");
    });
});

describe("unplayable", () => {
    it("names why a deck can't be played, and nothing for a ready one or one with no check", () => {
        expect(unplayable(kDecks[0])).toBeNull();
        expect(unplayable(deck("unchecked", "user"))).toBeNull();
        expect(unplayable(kDecks[1])).toBe("3 cards not ready");
        expect(unplayable(kDecks[3])).toBe("not legal");
        expect(unplayable(deck("new", "user", { legal: true, cards: 60, ready: 50, to_import: 4 }))).toBe("4 to import");
        expect(unplayable(deck("bad", "user", { error: "line 3: no count" }))).toBe("line 3: no count");
    });
});

describe("playSetup", () => {
    it("seats the person where chosen, with the agent in the other seat", () => {
        const first = playSetup(choices({ seat: 0 }), kDecks);
        expect(first).toEqual({
            decks: [kDecks[0], kDecks[2]],
            players: [{ kind: "person" }, { kind: "agent", agent: "ismcts", seconds: 0.5, prepared: true }],
            seat: 0,
        });
        const second = playSetup(choices({ seat: 1, seed: "41" }), kDecks);
        expect(second).toEqual({
            decks: [kDecks[2], kDecks[0]],
            players: [{ kind: "agent", agent: "ismcts", seconds: 0.5, prepared: true }, { kind: "person" }],
            seat: 1,
            seed: 41,
        });
    });

    it("picks a random seat, and a random playable data deck when asked", () => {
        const low = playSetup(choices({ seat: "random", theirs: kRandomData }), kDecks, () => 0.1);
        const high = playSetup(choices({ seat: "random", theirs: kRandomData }), kDecks, () => 0.9);
        expect(typeof low === "string" ? low : [low.seat, low.decks[1].name]).toEqual([0, "dragapult"]);
        expect(typeof high === "string" ? high : [high.seat, high.decks[0].name]).toEqual([1, "basic-box"]);
    });

    it("refuses a deck that can't be played, a missing one and a seed that isn't a whole number", () => {
        expect(playSetup(choices({ mine: "user/broken" }), kDecks)).toBe("Your deck can't be played: 3 cards not ready.");
        expect(playSetup(choices({ theirs: "data/illegal" }), kDecks)).toBe("Its deck can't be played: not legal.");
        expect(playSetup(choices({ mine: "user/gone" }), kDecks)).toBe("Choose your deck.");
        expect(playSetup(choices({ theirs: "data/gone" }), kDecks)).toBe("Choose its deck.");
        expect(playSetup(choices({ seed: "1.5" }), kDecks)).toBe("A seed is a whole number from 0.");
        expect(playSetup(choices({ seed: "-2" }), kDecks)).toBe("A seed is a whole number from 0.");
        expect(playSetup(choices({ theirs: kRandomData }), [kDecks[0], kDecks[3]])).toBe("No data deck can be played.");
    });
});
