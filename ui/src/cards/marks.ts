import type { CardView } from "../protocol/protocol";

const kLabels: [string, string][] = [
    ["tera", "Tera"],
    ["ancient", "Ancient"],
    ["future", "Future"],
];

export function markLabels(marks: readonly string[]): string[] {
    return kLabels.filter(([mark]) => marks.includes(mark)).map(([, label]) => label);
}

export function cardMarks(card: CardView): string[] {
    return markLabels(card.rules.tera ? ["tera", ...card.tags] : card.tags);
}
