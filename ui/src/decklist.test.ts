import { describe, expect, it } from "vitest";
import { addCard, cardId, cardLines, deckNameProblem, readLine, setCount, totalCards } from "./decklist";

const kExport = ["Pokémon: 2", "4 Dreepy TWM 128", "2 Team Rocket's Mewtwo ex DRI 81", "", "Energy: 1", "6 Basic {P} Energy MEE 5", "", "Total Cards: 12"].join("\n");

describe("reading a list", () => {
    it("reads the lines a decklist reads, with names of several words, and leaves the rest", () => {
        const cards = cardLines(kExport);
        expect(cards).toEqual([
            { line: 2, count: 4, name: "Dreepy", set: "TWM", number: 128 },
            { line: 3, count: 2, name: "Team Rocket's Mewtwo ex", set: "DRI", number: 81 },
            { line: 6, count: 6, name: "Basic {P} Energy", set: "MEE", number: 5 },
        ]);
        expect(totalCards(kExport)).toBe(12);
        expect(cardId(cards[0])).toBe("TWM-128");
    });

    it("doesn't read a line with a bad count, number or set code", () => {
        expect(readLine("0 Dreepy TWM 128", 1)).toBeNull();
        expect(readLine("4 Dreepy TWM x", 1)).toBeNull();
        expect(readLine("4 Dreepy twm 128", 1)).toBeNull();
        expect(readLine("4 TWM 128", 1)).toBeNull();
        expect(readLine("  4 Dreepy   TWM 128\r", 1)?.name).toBe("Dreepy");
    });
});

describe("editing a list", () => {
    it("changes a line's count and the total, and takes the line away at 0", () => {
        const more = setCount(kExport, 3, 3);
        expect(more.split("\n")[2]).toBe("3 Team Rocket's Mewtwo ex DRI 81");
        expect(more.split("\n")[7]).toBe("Total Cards: 13");
        const fewer = setCount(kExport, 2, 0);
        expect(cardLines(fewer).map(cardId)).toEqual(["DRI-81", "MEE-5"]);
        expect(fewer).toContain("Total Cards: 8");
        expect(setCount(kExport, 1, 4)).toBe(kExport);
    });

    it("adds a card as a new line before the total, or one more of a printing already there", () => {
        const added = addCard(kExport, { name: "Drakloak", id: "TWM-129" });
        const parts = added.split("\n");
        expect(parts[6]).toBe("1 Drakloak TWM 129");
        expect(parts[7]).toBe("");
        expect(parts[8]).toBe("Total Cards: 13");
        const again = addCard(kExport, { name: "Dreepy", id: "TWM-128" });
        expect(again.split("\n")[1]).toBe("5 Dreepy TWM 128");
        expect(addCard("", { name: "Dreepy", id: "TWM-128" })).toBe("1 Dreepy TWM 128");
        expect(addCard(kExport, { name: "Odd", id: "nonsense" })).toBe(kExport);
    });

    it("keeps Windows line endings", () => {
        const windows = "4 Dreepy TWM 128\r\nTotal Cards: 4\r\n";
        expect(setCount(windows, 1, 2)).toBe("2 Dreepy TWM 128\r\nTotal Cards: 2\r\n");
        expect(addCard(windows, { name: "Drakloak", id: "TWM-129" })).toBe("4 Dreepy TWM 128\r\n1 Drakloak TWM 129\r\nTotal Cards: 5");
    });
});

describe("deck names", () => {
    it("refuses an empty name or one with a path, as the engine does", () => {
        expect(deckNameProblem("Dragapult")).toBeNull();
        expect(deckNameProblem(" ")).toBe("a deck needs a name");
        expect(deckNameProblem("../decks")).not.toBeNull();
        expect(deckNameProblem("a/b")).not.toBeNull();
        expect(deckNameProblem("c:deck")).not.toBeNull();
    });
});
