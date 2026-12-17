import type { Review } from "../protocol/protocol";

export interface TurnSpan {
    turn: number;
    start: number;
    end: number;
}

export interface Fall {
    player: 0 | 1;
    turn: number;
    start: number;
    end: number;
    from: number;
    to: number;
    drop: number;
    actions: { player: number; text: string }[];
}

export function eAt(review: Review, position: number): number {
    return position === 0 ? review.start.e : review.actions[position - 1].e;
}

export function turnSpans(review: Review): TurnSpan[] {
    const spans: TurnSpan[] = [];
    review.actions.forEach((step, index) => {
        const last = spans.at(-1);
        if (last !== undefined && last.turn === step.turn) {
            last.end = index + 1;
        } else {
            spans.push({ turn: step.turn, start: index, end: index + 1 });
        }
    });
    return spans;
}

function fallsFor(review: Review, spans: TurnSpan[], player: 0 | 1, count: number): Fall[] {
    return spans
        .map((span) => {
            const from = eAt(review, span.start);
            const to = eAt(review, span.end);
            const actions = review.actions.slice(span.start, span.end).map((step) => ({ player: step.player, text: step.text }));
            return { player, turn: span.turn, start: span.start, end: span.end, from, to, drop: player === 0 ? from - to : to - from, actions };
        })
        .filter((fall) => fall.drop > 0)
        .sort((a, b) => b.drop - a.drop || a.turn - b.turn)
        .slice(0, count);
}

export function falls(review: Review, count = 3): [Fall[], Fall[]] {
    const spans = turnSpans(review);
    return [fallsFor(review, spans, 0, count), fallsFor(review, spans, 1, count)];
}
