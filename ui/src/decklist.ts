export interface CardLine {
    line: number;
    count: number;
    name: string;
    set: string;
    number: number;
}

const kSetCode = /^[A-Z0-9]{1,6}$/;
const kWhole = /^\d+$/;

function lines(text: string): string[] {
    return text.split("\n").map((line) => line.replace(/\r$/, ""));
}

function joined(parts: string[], text: string): string {
    return parts.join(text.includes("\r\n") ? "\r\n" : "\n");
}

export function cardId(card: { set: string; number: number }): string {
    return `${card.set}-${card.number}`;
}

export function readLine(text: string, line: number): CardLine | null {
    const trimmed = text.trim();
    if (!/^\d/.test(trimmed)) {
        return null;
    }
    const tokens = trimmed.split(/\s+/);
    if (tokens.length < 4) {
        return null;
    }
    const first = tokens[0];
    const last = tokens[tokens.length - 1];
    const set = tokens[tokens.length - 2];
    if (!kWhole.test(first) || !kWhole.test(last) || !kSetCode.test(set)) {
        return null;
    }
    const count = Number(first);
    const number = Number(last);
    if (count <= 0 || number <= 0) {
        return null;
    }
    return { line, count, name: tokens.slice(1, -2).join(" "), set, number };
}

export function cardLines(text: string): CardLine[] {
    const found: CardLine[] = [];
    lines(text).forEach((line, index) => {
        const card = readLine(line, index + 1);
        if (card !== null) {
            found.push(card);
        }
    });
    return found;
}

export function totalCards(text: string): number {
    return cardLines(text).reduce((sum, card) => sum + card.count, 0);
}

function withTotal(parts: string[]): string[] {
    const total = parts.reduce((sum, part, index) => sum + (readLine(part, index + 1)?.count ?? 0), 0);
    return parts.map((part) => (part.trim().startsWith("Total Cards:") ? `Total Cards: ${total}` : part));
}

export function setCount(text: string, line: number, count: number): string {
    const parts = lines(text);
    const card = parts[line - 1] === undefined ? null : readLine(parts[line - 1], line);
    if (card === null) {
        return text;
    }
    if (count <= 0) {
        parts.splice(line - 1, 1);
    } else {
        parts[line - 1] = `${count} ${card.name} ${card.set} ${card.number}`;
    }
    return joined(withTotal(parts), text);
}

export function addCard(text: string, card: { name: string; id: string }): string {
    const dash = card.id.lastIndexOf("-");
    const set = card.id.slice(0, dash);
    const number = Number(card.id.slice(dash + 1));
    if (dash <= 0 || !kSetCode.test(set) || !Number.isInteger(number) || number <= 0) {
        return text;
    }
    const existing = cardLines(text).find((line) => line.set === set && line.number === number);
    if (existing !== undefined) {
        return setCount(text, existing.line, existing.count + 1);
    }
    const parts = text === "" ? [] : lines(text);
    while (parts.length > 0 && parts[parts.length - 1].trim() === "") {
        parts.pop();
    }
    const total = parts.findIndex((part) => part.trim().startsWith("Total Cards:"));
    const added = `1 ${card.name} ${set} ${number}`;
    if (total >= 0) {
        let at = total;
        while (at > 0 && parts[at - 1].trim() === "") {
            at -= 1;
        }
        parts.splice(at, 0, added);
    } else {
        parts.push(added);
    }
    return joined(withTotal(parts), text);
}

export function deckNameProblem(name: string): string | null {
    if (name.trim() === "") {
        return "a deck needs a name";
    }
    if (/[/\\:]/.test(name) || name.includes("..")) {
        return "a deck's name can't have /, \\, : or ..";
    }
    return null;
}
