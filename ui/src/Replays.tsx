import { useEffect, useState } from "react";
import type { Engine, Review } from "./protocol";
import { ReviewPanel } from "./ReviewPanel";

function describeError(reason: unknown): string {
    return reason instanceof Error ? reason.message : String(reason);
}

export function Replays({ engine, shown }: { engine: Engine; shown: boolean }) {
    const [names, setNames] = useState<string[]>([]);
    const [open, setOpen] = useState<string | null>(null);
    const [review, setReview] = useState<Review | null>(null);
    const [error, setError] = useState<string | null>(null);

    useEffect(() => {
        if (!shown) {
            return;
        }
        let live = true;
        engine.send({ type: "replays" }).then(
            (reply) => {
                if (live) {
                    setNames(reply.replays);
                }
            },
            (reason: unknown) => {
                if (live) {
                    setError(describeError(reason));
                }
            },
        );
        return () => {
            live = false;
        };
    }, [engine, shown]);

    const openReplay = async (name: string) => {
        setError(null);
        try {
            await engine.send({ type: "open_replay", name });
            const reply = await engine.send({ type: "review" });
            setOpen(name);
            setReview(reply);
        } catch (reason) {
            setError(describeError(reason));
        }
    };

    return (
        <div className="grid gap-6 lg:grid-cols-[16rem_1fr]">
            <section>
                <h2 className="mb-3 text-sm font-semibold tracking-wide text-slate-500 uppercase">Saved games</h2>
                {names.length === 0 && <p className="text-sm text-slate-500">None yet: save one from a game's review.</p>}
                <ul className="divide-y divide-slate-200 rounded border border-slate-200 bg-white">
                    {names.map((name) => (
                        <li key={name}>
                            <button
                                type="button"
                                className={`w-full px-3 py-2 text-left hover:bg-slate-100 ${name === open ? "font-semibold" : ""}`}
                                onClick={() => void openReplay(name)}
                            >
                                {name}
                            </button>
                        </li>
                    ))}
                </ul>
            </section>
            <section className="grid content-start gap-3">
                {error !== null && <p className="text-red-700">{error}</p>}
                {review !== null ? <ReviewPanel engine={engine} review={review} /> : <p className="text-slate-500">Open a saved game to review it.</p>}
            </section>
        </div>
    );
}
