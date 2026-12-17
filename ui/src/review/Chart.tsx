import * as Plot from "@observablehq/plot";
import { useEffect, useRef } from "react";
import { turnSpans } from "./falls";
import type { Review } from "../protocol/protocol";

export function Chart({ review, position }: { review: Review; position: number }) {
    const box = useRef<HTMLDivElement>(null);

    useEffect(() => {
        const node = box.current;
        if (node === null) {
            return;
        }
        const points = [{ position: 0, e: review.start.e }, ...review.actions.map((step, index) => ({ position: index + 1, e: step.e }))];
        const starts = turnSpans(review).map((span) => span.start);
        const chart = Plot.plot({
            width: node.clientWidth > 0 ? node.clientWidth : 640,
            height: 220,
            x: { label: "action", domain: [0, Math.max(points.length - 1, 1)] },
            y: { label: "e, player 0's side", domain: [-1, 1], grid: true },
            marks: [
                Plot.ruleX(starts, { stroke: "#e2e8f0" }),
                Plot.ruleY([0], { stroke: "#94a3b8" }),
                Plot.line(points, { x: "position", y: "e", stroke: "#0f172a" }),
                Plot.ruleX([position], { stroke: "#dc2626" }),
            ],
        });
        node.replaceChildren(chart);
        return () => {
            chart.remove();
        };
    }, [review, position]);

    return <div ref={box} className="rounded border border-slate-200 bg-white p-2" />;
}
