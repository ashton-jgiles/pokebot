import { describe, expect, it } from "vitest";
import { cardMarks, markLabels } from "./marks";
import type { CardView } from "../protocol/protocol";

function card(tera: boolean, tags: string[]): CardView {
    return {
        id: "TST-1",
        name: "Testmon ex",
        kind: "pokemon",
        rules: { ex: true, mega: false, tera, ace_spec: false },
        tags,
        text: "",
        text_source: "imported",
    };
}

describe("markLabels", () => {
    it("labels Tera, Ancient and Future in that order", () => {
        expect(markLabels(["future", "tera"])).toEqual(["Tera", "Future"]);
        expect(markLabels(["ancient"])).toEqual(["Ancient"]);
    });

    it("ignores marks it doesn't know and gives nothing for none", () => {
        expect(markLabels(["shiny"])).toEqual([]);
        expect(markLabels([])).toEqual([]);
    });
});

describe("cardMarks", () => {
    it("takes Tera from the rules and Ancient or Future from the tags", () => {
        expect(cardMarks(card(true, []))).toEqual(["Tera"]);
        expect(cardMarks(card(false, ["future"]))).toEqual(["Future"]);
        expect(cardMarks(card(false, []))).toEqual([]);
    });
});
