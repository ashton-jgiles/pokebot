import { useEffect, useRef, useState } from "react";
import { Board } from "../../board/Board";
import { CardPanel } from "../../cards/CardPanel";
import type { AgentName, Deck, Engine, Player, Review, Viewer } from "../../protocol/protocol";
import { ReviewPanel } from "../../review/ReviewPanel";
import { kIdle, type WatchState, Watcher } from "./watcher";

const kAgents: AgentName[] = ["random", "biased", "greedy", "planner", "ismcts"];

const kPaces: { label: string; ms: number }[] = [
    { label: "Slow", ms: 1200 },
    { label: "Normal", ms: 400 },
    { label: "Fast", ms: 100 },
    { label: "No wait", ms: 0 },
];

interface Seat {
    deck: string;
    agent: AgentName;
    seconds: string;
}

function deckKey(deck: Deck): string {
    return `${deck.source}/${deck.name}`;
}

function playerOf(seat: Seat): Player {
    if (seat.agent === "ismcts") {
        const seconds = Number(seat.seconds);
        return { kind: "agent", agent: "ismcts", seconds: seconds > 0 ? seconds : 1 };
    }
    return { kind: "agent", agent: seat.agent };
}

function SeatForm({ label, seat, decks, change }: { label: string; seat: Seat; decks: Deck[]; change: (seat: Seat) => void }) {
    return (
        <fieldset className="grid gap-1 text-sm">
            <legend className="mb-1 font-semibold">{label}</legend>
            <select className="rounded border border-slate-300 bg-white px-2 py-1" value={seat.deck} onChange={(event) => change({ ...seat, deck: event.target.value })}>
                {decks.map((deck) => (
                    <option key={deckKey(deck)} value={deckKey(deck)}>
                        {deck.name} ({deck.source})
                    </option>
                ))}
            </select>
            <select
                className="rounded border border-slate-300 bg-white px-2 py-1"
                value={seat.agent}
                onChange={(event) => change({ ...seat, agent: event.target.value as AgentName })}
            >
                {kAgents.map((agent) => (
                    <option key={agent} value={agent}>
                        {agent}
                    </option>
                ))}
            </select>
            {seat.agent === "ismcts" && (
                <label className="flex items-center gap-2">
                    Seconds a decision
                    <input
                        className="w-20 rounded border border-slate-300 px-2 py-1"
                        type="number"
                        min="0.1"
                        step="0.1"
                        value={seat.seconds}
                        onChange={(event) => change({ ...seat, seconds: event.target.value })}
                    />
                </label>
            )}
        </fieldset>
    );
}

export function Watch({ engine, decks }: { engine: Engine; decks: Deck[] }) {
    const [state, setState] = useState<WatchState>(kIdle);
    const [seats, setSeats] = useState<[Seat, Seat]>([
        { deck: "", agent: "greedy", seconds: "1" },
        { deck: "", agent: "biased", seconds: "1" },
    ]);
    const [seed, setSeed] = useState("");
    const [viewer, setViewer] = useState<Viewer>("both");
    const [pace, setPace] = useState(400);
    const [card, setCard] = useState<string | null>(null);
    const [review, setReview] = useState<Review | null>(null);
    const [reviewError, setReviewError] = useState<string | null>(null);
    const watcher = useRef<Watcher | null>(null);
    const over = state.game !== null && state.game.ended_by !== null && !state.busy;

    useEffect(() => {
        const made = new Watcher(engine, setState);
        watcher.current = made;
        return () => {
            made.dispose();
            watcher.current = null;
        };
    }, [engine]);

    useEffect(() => {
        watcher.current?.setPace(pace);
    }, [pace]);

    useEffect(() => {
        if (decks.length > 0) {
            setSeats((current) => current.map((seat, index) => (seat.deck === "" ? { ...seat, deck: deckKey(decks[Math.min(index, decks.length - 1)]) } : seat)) as [Seat, Seat]);
        }
    }, [decks]);

    useEffect(() => {
        setReview(null);
        setReviewError(null);
        if (!over) {
            return;
        }
        let live = true;
        engine.send({ type: "review" }).then(
            (reply) => {
                if (live) {
                    setReview(reply);
                }
            },
            (reason: unknown) => {
                if (live) {
                    setReviewError(reason instanceof Error ? reason.message : String(reason));
                }
            },
        );
        return () => {
            live = false;
        };
    }, [engine, over]);

    const start = () => {
        const chosen = seats.map((seat) => decks.find((deck) => deckKey(deck) === seat.deck));
        if (chosen[0] === undefined || chosen[1] === undefined) {
            return;
        }
        const setup = { decks: [chosen[0], chosen[1]] as [Deck, Deck], players: [playerOf(seats[0]), playerOf(seats[1])] as [Player, Player], viewer };
        void watcher.current?.start(seed.trim() === "" ? setup : { ...setup, seed: Number(seed) });
    };

    const game = state.game;
    const endedBy = game?.ended_by ?? null;
    const ended = endedBy !== null;
    const idle = game !== null && !ended && !state.playing && !state.busy;
    const button = "rounded border border-slate-300 bg-white px-3 py-1 text-sm hover:bg-slate-100 disabled:opacity-40";

    return (
        <div className="grid gap-6 lg:grid-cols-[18rem_1fr_20rem]">
            <section className="grid content-start gap-4">
                <SeatForm label="Player 0" seat={seats[0]} decks={decks} change={(seat) => setSeats([seat, seats[1]])} />
                <SeatForm label="Player 1" seat={seats[1]} decks={decks} change={(seat) => setSeats([seats[0], seat])} />
                <label className="grid gap-1 text-sm">
                    Seed (empty for any)
                    <input className="rounded border border-slate-300 px-2 py-1" type="number" min="0" value={seed} onChange={(event) => setSeed(event.target.value)} />
                </label>
                <label className="grid gap-1 text-sm">
                    Seen from
                    <select
                        className="rounded border border-slate-300 bg-white px-2 py-1"
                        value={String(viewer)}
                        onChange={(event) => setViewer(event.target.value === "both" ? "both" : (Number(event.target.value) as 0 | 1))}
                    >
                        <option value="both">Both players</option>
                        <option value="0">Player 0</option>
                        <option value="1">Player 1</option>
                    </select>
                </label>
                <button type="button" className={button} disabled={decks.length === 0 || state.playing} onClick={start}>
                    New game
                </button>
                {state.seed !== null && <p className="text-sm text-slate-500">Seed {state.seed}</p>}
            </section>

            <section className="grid content-start gap-3">
                <div className="flex flex-wrap items-center gap-2">
                    {state.playing ? (
                        <button type="button" className={button} onClick={() => watcher.current?.pause()}>
                            Pause
                        </button>
                    ) : (
                        <button type="button" className={button} disabled={!idle} onClick={() => void watcher.current?.play()}>
                            Play
                        </button>
                    )}
                    <button type="button" className={button} disabled={!idle} onClick={() => void watcher.current?.step()}>
                        One action
                    </button>
                    <button type="button" className={button} disabled={!idle} onClick={() => void watcher.current?.toTurnEnd()}>
                        End of turn
                    </button>
                    <button type="button" className={button} disabled={!state.busy} onClick={() => watcher.current?.stop()}>
                        Stop
                    </button>
                    <select className="rounded border border-slate-300 bg-white px-2 py-1 text-sm" value={pace} onChange={(event) => setPace(Number(event.target.value))}>
                        {kPaces.map((choice) => (
                            <option key={choice.ms} value={choice.ms}>
                                {choice.label}
                            </option>
                        ))}
                    </select>
                    {state.busy && <span className="text-sm text-slate-500">Thinking...</span>}
                </div>
                {state.error !== null && <p className="text-red-700">{state.error}</p>}
                {game !== null && endedBy !== null && (
                    <p className="font-medium">
                        {game.view.result.replace("_", " ")}, by {endedBy.replace("_", " ")}
                    </p>
                )}
                {reviewError !== null && <p className="text-red-700">{reviewError}</p>}
                {review !== null && <ReviewPanel engine={engine} review={review} />}
                {review === null && game !== null && <Board view={game.view} pick={setCard} />}
                {game === null && <p className="text-slate-500">Choose two decks and two agents, then start a game.</p>}
            </section>

            <section className="grid content-start gap-3">
                {card !== null && <CardPanel engine={engine} id={card} close={() => setCard(null)} />}
                <h2 className="text-sm font-semibold tracking-wide text-slate-500 uppercase">Actions</h2>
                <ol className="max-h-[36rem] overflow-y-auto rounded border border-slate-200 bg-white text-sm">
                    {[...state.log].reverse().map((action) => (
                        <li key={action.decision} className="border-b border-slate-100 px-2 py-1">
                            <span className="text-slate-400">{action.decision}.</span> <span className="font-medium">P{action.player}</span> {action.text}
                        </li>
                    ))}
                </ol>
            </section>
        </div>
    );
}
