import { useEffect, useState } from "react";
import { Board } from "./Board";
import { CardPanel } from "./CardPanel";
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
import type { AgentName, Deck, Engine, GameState } from "./protocol";

function describeError(reason: unknown): string {
    return reason instanceof Error ? reason.message : String(reason);
}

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
    const [game, setGame] = useState<(GameState & { seed: number }) | null>(null);
    const [seat, setSeat] = useState<0 | 1>(0);
    const [busy, setBusy] = useState(false);
    const [error, setError] = useState<string | null>(null);
    const [card, setCard] = useState<string | null>(null);

    useEffect(() => {
        if (decks.length > 0) {
            setChoices((current) => (current.mine === "" ? { ...current, mine: firstPlayable(decks, "user") || firstPlayable(decks) } : current));
        }
    }, [decks]);

    const change = (patch: Partial<PlayChoices>) => setChoices((current) => ({ ...current, ...patch }));
    const { agent } = agentOf(choices.level, choices.custom);

    const start = async () => {
        const setup = playSetup(choices, decks);
        if (typeof setup === "string") {
            setError(setup);
            return;
        }
        setBusy(true);
        setError(null);
        setGame(null);
        try {
            const { seat: chosen, ...request } = setup;
            const reply = await engine.send({ type: "new_game", ...request });
            setSeat(chosen);
            setGame(reply);
        } catch (reason) {
            setError(describeError(reason));
        } finally {
            setBusy(false);
        }
    };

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
                <button type="button" className={button} disabled={busy || decks.length === 0} onClick={() => void start()}>
                    Start the game
                </button>
                {error !== null && <p className="text-red-700">{error}</p>}
            </section>

            <section className="grid content-start gap-3">
                {busy && <p className="text-slate-500">Starting, and the agent is playing...</p>}
                {game !== null && (
                    <>
                        <p className="text-sm text-slate-500">
                            You are player {seat}, seed {game.seed}.
                        </p>
                        <Board view={game.view} pick={setCard} />
                    </>
                )}
                {game === null && !busy && <p className="text-slate-500">Choose your deck, its deck and how strong it is, then start.</p>}
            </section>

            <section className="grid content-start gap-3">{card !== null && <CardPanel engine={engine} id={card} close={() => setCard(null)} />}</section>
        </div>
    );
}
