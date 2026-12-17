import { useEffect, useRef, useState } from "react";
import { Board } from "../../board/Board";
import { CardPanel } from "../../cards/CardPanel";
import {
    agentOf,
    canPrepare,
    deckKey,
    kCustomAgents,
    kEloNote,
    kLevels,
    kMaxSeconds,
    kMinSeconds,
    kRandomData,
    type LevelId,
    type PlayChoices,
    playSetup,
    type SeatChoice,
    unplayable,
    whatItKnows,
} from "./play";
import { groupActions, kNotPlaying, kPlayPaces, over, PlayController, type PlayState, stalled, yourTurn } from "./playing";
import type { AgentName, Deck, Engine, Review } from "../../protocol/protocol";
import { ReviewPanel } from "../../review/ReviewPanel";

function DeckOptions({ decks }: { decks: Deck[] }) {
    return (
        <>
            {decks.map((deck) => {
                const problem = unplayable(deck);
                return (
                    <option key={deckKey(deck)} value={deckKey(deck)} disabled={problem !== null}>
                        {deck.name} ({deck.source}){problem !== null ? `: ${problem}` : ""}
                    </option>
                );
            })}
        </>
    );
}

function firstPlayable(decks: Deck[], source?: string): string {
    const found = decks.find((deck) => (source === undefined || deck.source === source) && unplayable(deck) === null);
    return found === undefined ? "" : deckKey(found);
}

export function PlayScreen({ engine, decks }: { engine: Engine; decks: Deck[] }) {
    const [choices, setChoices] = useState<PlayChoices>({
        mine: "",
        theirs: kRandomData,
        seat: "random",
        level: "strong",
        custom: { agent: "ismcts", seconds: 1 },
        prepared: true,
        seed: "",
    });
    const [state, setState] = useState<PlayState>(kNotPlaying);
    const [pace, setPace] = useState(500);
    const [error, setError] = useState<string | null>(null);
    const [card, setCard] = useState<string | null>(null);
    const controller = useRef<PlayController | null>(null);
    const [review, setReview] = useState<Review | null>(null);
    const [reviewError, setReviewError] = useState<string | null>(null);
    const ended = over(state);

    useEffect(() => {
        setReview(null);
        setReviewError(null);
        if (!ended) {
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
    }, [engine, ended]);

    useEffect(() => {
        const made = new PlayController(engine, setState);
        controller.current = made;
        return () => {
            made.dispose();
            controller.current = null;
        };
    }, [engine]);

    useEffect(() => {
        controller.current?.setPace(pace);
    }, [pace]);

    useEffect(() => {
        if (decks.length > 0) {
            setChoices((current) => (current.mine === "" ? { ...current, mine: firstPlayable(decks, "user") || firstPlayable(decks) } : current));
        }
    }, [decks]);

    const change = (patch: Partial<PlayChoices>) => setChoices((current) => ({ ...current, ...patch }));
    const { agent } = agentOf(choices.level, choices.custom);

    const start = () => {
        const setup = playSetup(choices, decks);
        if (typeof setup === "string") {
            setError(setup);
            return;
        }
        setError(null);
        setCard(null);
        void controller.current?.start(setup);
    };

    const game = state.game;
    const mine = yourTurn(state);
    const thinking = state.busy || state.pending > 0;

    const field = "rounded border border-slate-300 bg-white px-2 py-1";
    const button = "rounded border border-slate-300 bg-white px-3 py-1 text-sm hover:bg-slate-100 disabled:opacity-40";

    return (
        <div className="grid gap-6 lg:grid-cols-[20rem_1fr_20rem]">
            <section className="grid content-start gap-4 text-sm">
                <label className="grid gap-1">
                    <span className="font-semibold">Your deck</span>
                    <select className={field} value={choices.mine} onChange={(event) => change({ mine: event.target.value })}>
                        <DeckOptions decks={decks} />
                    </select>
                </label>
                <label className="grid gap-1">
                    <span className="font-semibold">Its deck</span>
                    <select className={field} value={choices.theirs} onChange={(event) => change({ theirs: event.target.value })}>
                        <option value={kRandomData}>A random data deck</option>
                        <DeckOptions decks={decks} />
                    </select>
                </label>
                <fieldset className="grid gap-1">
                    <legend className="mb-1 font-semibold">How strong</legend>
                    {kLevels.map((item) => (
                        <label key={item.id} className="flex items-center gap-2">
                            <input type="radio" name="level" checked={choices.level === item.id} onChange={() => change({ level: item.id as LevelId })} />
                            <span>{item.label}</span>
                            <span className="text-slate-500">
                                {item.agent !== null ? `${item.agent}${item.seconds !== null ? `, ${item.seconds} s a decision` : ""}` : "any agent"}
                                {item.elo !== null ? `, Elo ${item.elo > 0 ? "+" : ""}${item.elo}` : ""}
                            </span>
                        </label>
                    ))}
                    <p className="text-xs text-slate-500">{kEloNote}</p>
                </fieldset>
                {choices.level === "custom" && (
                    <div className="grid gap-1">
                        <select
                            className={field}
                            value={choices.custom.agent}
                            onChange={(event) => change({ custom: { ...choices.custom, agent: event.target.value as AgentName } })}
                        >
                            {kCustomAgents.map((name) => (
                                <option key={name} value={name}>
                                    {name}
                                </option>
                            ))}
                        </select>
                        {choices.custom.agent === "ismcts" && (
                            <label className="flex items-center gap-2">
                                Seconds a decision
                                <input
                                    className="w-20 rounded border border-slate-300 px-2 py-1"
                                    type="number"
                                    min={kMinSeconds}
                                    max={kMaxSeconds}
                                    step="0.1"
                                    value={choices.custom.seconds}
                                    onChange={(event) => change({ custom: { ...choices.custom, seconds: Number(event.target.value) } })}
                                />
                            </label>
                        )}
                    </div>
                )}
                <label className="flex items-center gap-2">
                    <input type="checkbox" checked={choices.prepared} disabled={!canPrepare(agent)} onChange={(event) => change({ prepared: event.target.checked })} />
                    It knows your list (prepared)
                </label>
                <p className="text-slate-500">{whatItKnows(choices.level, choices.custom, choices.prepared)}</p>
                <label className="grid gap-1">
                    <span className="font-semibold">Your seat</span>
                    <select
                        className={field}
                        value={String(choices.seat)}
                        onChange={(event) => change({ seat: (event.target.value === "random" ? "random" : Number(event.target.value)) as SeatChoice })}
                    >
                        <option value="random">Random</option>
                        <option value="0">Player 0</option>
                        <option value="1">Player 1</option>
                    </select>
                    <span className="text-xs text-slate-500">Who goes first is the coin flip, whichever seat.</span>
                </label>
                <label className="grid gap-1">
                    Seed (empty for any)
                    <input className={field} type="number" min="0" value={choices.seed} onChange={(event) => change({ seed: event.target.value })} />
                </label>
                <button type="button" className={button} disabled={state.busy || decks.length === 0} onClick={start}>
                    Start the game
                </button>
                {error !== null && <p className="text-red-700">{error}</p>}
            </section>

            <section className="grid content-start gap-3">
                {state.seat !== null && (
                    <div className="flex flex-wrap items-center gap-2 text-sm">
                        <span className="text-slate-500">
                            You are player {state.seat}
                            {state.seed !== null ? `, seed ${state.seed}` : ""}.
                        </span>
                        <select className={field} value={pace} onChange={(event) => setPace(Number(event.target.value))}>
                            {kPlayPaces.map((choice) => (
                                <option key={choice.ms} value={choice.ms}>
                                    Its actions: {choice.label}
                                </option>
                            ))}
                        </select>
                        <button type="button" className={button} disabled={state.pending === 0} onClick={() => controller.current?.skip()}>
                            Show the rest
                        </button>
                        <button type="button" className={button} disabled={!state.busy || game === null} onClick={() => controller.current?.stop()}>
                            Stop its turn
                        </button>
                        {stalled(state) && (
                            <button type="button" className={button} onClick={() => void controller.current?.carryOn()}>
                                Let it carry on
                            </button>
                        )}
                        {thinking && <span className="text-slate-500">{state.busy ? "It's thinking..." : "Showing its actions..."}</span>}
                    </div>
                )}
                {state.error !== null && <p className="text-red-700">{state.error}</p>}
                {ended && game !== null && (
                    <div className="flex flex-wrap items-center gap-2">
                        <p className="font-medium">
                            {game.view.result === (state.seat === 0 ? "player0_wins" : "player1_wins")
                                ? "You won"
                                : game.view.result === "draw"
                                  ? "A draw"
                                  : "It won"}
                            , by {(game.ended_by ?? "").replaceAll("_", " ")}
                        </p>
                        <button type="button" className={button} disabled={state.busy} onClick={() => void controller.current?.playAgain()}>
                            Play again
                        </button>
                        <button type="button" className={button} disabled={state.busy || state.seed === null} onClick={() => void controller.current?.rematch()}>
                            Rematch (same seed)
                        </button>
                    </div>
                )}
                {reviewError !== null && <p className="text-red-700">{reviewError}</p>}
                {mine && game !== null && (
                    <div className="grid gap-2 rounded border border-sky-300 bg-sky-50 p-3 text-sm">
                        <p className="font-semibold">{game.view.decision.text}</p>
                        {groupActions(game.actions).map((group) => (
                            <div key={group.label} className="flex flex-wrap items-center gap-2">
                                <span className="w-44 text-slate-500">{group.label}</span>
                                {group.items.map((item) => (
                                    <button key={item.index} type="button" className={button} onClick={() => void controller.current?.choose(item.index)}>
                                        {item.text}
                                    </button>
                                ))}
                            </div>
                        ))}
                    </div>
                )}
                {ended && review !== null && <ReviewPanel engine={engine} review={review} />}
                {!(ended && review !== null) && state.view !== null && <Board view={state.view} pick={setCard} />}
                {state.seat === null && <p className="text-slate-500">Choose your deck, its deck and how strong it is, then start.</p>}
                {state.seat !== null && game === null && state.busy && <p className="text-slate-500">Starting...</p>}
            </section>

            <section className="grid content-start gap-3">
                {card !== null && <CardPanel engine={engine} id={card} close={() => setCard(null)} />}
                <h2 className="text-sm font-semibold tracking-wide text-slate-500 uppercase">Actions</h2>
                <ol className="max-h-[36rem] overflow-y-auto rounded border border-slate-200 bg-white text-sm">
                    {[...state.log].reverse().map((action) => (
                        <li key={action.decision} className={`border-b border-slate-100 px-2 py-1 ${action.player === state.seat ? "" : "bg-slate-50"}`}>
                            <span className="text-slate-400">{action.decision}.</span>{" "}
                            <span className="font-medium">{action.player === state.seat ? "You" : "It"}</span> {action.text}
                        </li>
                    ))}
                </ol>
            </section>
        </div>
    );
}
