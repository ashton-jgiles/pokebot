import { useEffect, useMemo, useState } from "react";
import { Board } from "../board/Board";
import { CardPanel } from "../cards/CardPanel";
import { Chart } from "./Chart";
import { type Fall, falls } from "./falls";
import type { Engine, Review } from "../protocol/protocol";

function describeError(reason: unknown): string {
    return reason instanceof Error ? reason.message : String(reason);
}

function shown(e: number): string {
    return e.toFixed(2);
}

function Falls({ player, list, go }: { player: number; list: Fall[]; go: (position: number) => void }) {
    return (
        <section className="text-sm">
            <h3 className="mb-1 font-semibold">Player {player}'s biggest falls</h3>
            {list.length === 0 && <p className="text-slate-500">none</p>}
            <ol className="grid gap-2">
                {list.map((fall) => (
                    <li key={fall.turn}>
                        <button type="button" className="font-medium hover:underline" onClick={() => go(fall.start)}>
                            Turn {fall.turn}: e {shown(fall.from)} to {shown(fall.to)}
                        </button>
                        <ul className="text-slate-600">
                            {fall.actions.map((action, index) => (
                                <li key={index}>
                                    P{action.player} {action.text}
                                </li>
                            ))}
                        </ul>
                    </li>
                ))}
            </ol>
        </section>
    );
}

export function ReviewPanel({ engine, review }: { engine: Engine; review: Review }) {
    const last = review.actions.length;
    const [position, setPosition] = useState(last);
    const [card, setCard] = useState<string | null>(null);
    const [name, setName] = useState("");
    const [saved, setSaved] = useState<string | null>(null);
    const [error, setError] = useState<string | null>(null);
    const lost = useMemo(() => falls(review), [review]);

    useEffect(() => {
        setPosition(review.actions.length);
        setSaved(null);
        setError(null);
    }, [review]);

    const at = Math.min(position, last);
    const step = at > 0 ? review.actions[at - 1] : null;
    const view = step !== null ? step.view : review.start.view;
    const button = "rounded border border-slate-300 bg-white px-3 py-1 text-sm hover:bg-slate-100 disabled:opacity-40";

    const save = () => {
        engine.send({ type: "save_replay", name: name.trim() }).then(
            (reply) => {
                setSaved(reply.name);
                setError(null);
            },
            (reason: unknown) => {
                setSaved(null);
                setError(describeError(reason));
            },
        );
    };

    return (
        <div className="grid gap-3">
            <p className="text-sm text-slate-600">
                {review.players[0].deck} ({review.players[0].agent}) against {review.players[1].deck} ({review.players[1].agent}), seed {review.seed}
                {review.ended_by !== null ? `, ended by ${review.ended_by.replace("_", " ")}` : ", not over"}
            </p>
            <Chart review={review} position={at} />
            <div className="flex flex-wrap items-center gap-2 text-sm">
                <button type="button" className={button} disabled={at === 0} onClick={() => setPosition(at - 1)}>
                    Back
                </button>
                <input className="w-64" type="range" min={0} max={last} value={at} onChange={(event) => setPosition(Number(event.target.value))} />
                <button type="button" className={button} disabled={at === last} onClick={() => setPosition(at + 1)}>
                    Next
                </button>
                <span>
                    {step !== null ? `Action ${at} of ${last}, turn ${step.turn}: P${step.player} ${step.text}` : `The start, before ${last} actions`}
                    {`, e ${shown(step !== null ? step.e : review.start.e)}`}
                </span>
            </div>
            <div className="grid gap-4 xl:grid-cols-[1fr_20rem]">
                <Board view={view} pick={setCard} />
                <div className="grid content-start gap-4">
                    {card !== null && <CardPanel engine={engine} id={card} close={() => setCard(null)} />}
                    <Falls player={0} list={lost[0]} go={setPosition} />
                    <Falls player={1} list={lost[1]} go={setPosition} />
                    <div className="grid gap-1 text-sm">
                        <label className="grid gap-1">
                            Save as
                            <input className="rounded border border-slate-300 px-2 py-1" value={name} onChange={(event) => setName(event.target.value)} />
                        </label>
                        <button type="button" className={button} disabled={name.trim() === ""} onClick={save}>
                            Save replay
                        </button>
                        {saved !== null && <p className="text-emerald-700">Saved as {saved}</p>}
                        {error !== null && <p className="text-red-700">{error}</p>}
                    </div>
                </div>
            </div>
        </div>
    );
}
