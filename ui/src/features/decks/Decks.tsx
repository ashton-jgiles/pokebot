import { useEffect, useRef, useState } from "react";
import { addCard, cardId, cardLines, deckNameProblem, setCount } from "./decklist";
import type { CardKindName, CatalogCard, CatalogState, Deck, DeckCheck, Engine } from "../../protocol/protocol";

const kKinds: { kind: CardKindName | ""; label: string }[] = [
    { kind: "", label: "Any kind" },
    { kind: "pokemon", label: "Pokémon" },
    { kind: "trainer", label: "Trainer" },
    { kind: "energy", label: "Energy" },
];

const kWait = 250;

function plural(count: number, word: string): string {
    return `${count} ${word}${count === 1 ? "" : "s"}`;
}

function describeError(reason: unknown): string {
    return reason instanceof Error ? reason.message : String(reason);
}

function DeckList({ decks, open, fresh }: { decks: Deck[]; open: (deck: Deck) => void; fresh: () => void }) {
    return (
        <section className="grid content-start gap-2">
            <button type="button" className="rounded border border-slate-300 bg-white px-3 py-1 text-sm hover:bg-slate-100" onClick={fresh}>
                New deck
            </button>
            <ul className="divide-y divide-slate-200 rounded border border-slate-200 bg-white text-sm">
                {decks.map((deck) => {
                    const check = deck.check;
                    return (
                        <li key={`${deck.source}/${deck.name}`}>
                            <button type="button" className="grid w-full gap-0.5 px-3 py-2 text-left hover:bg-slate-50" onClick={() => open(deck)}>
                                <span className="flex justify-between gap-2">
                                    <span className="font-medium">{deck.name}</span>
                                    <span className="text-slate-500">{deck.source}</span>
                                </span>
                                {check !== undefined && "error" in check && <span className="text-red-700">{check.error}</span>}
                                {check !== undefined && "legal" in check && (
                                    <span className={check.legal && check.ready === check.cards && check.to_import === 0 ? "text-emerald-700" : "text-amber-700"}>
                                        {check.legal ? "Legal" : "Not legal"}, {check.ready} of {check.cards} ready
                                        {check.to_import > 0 ? `, ${check.to_import} to import` : ""}
                                    </span>
                                )}
                            </button>
                        </li>
                    );
                })}
            </ul>
        </section>
    );
}

function CheckPanel({ check, importing, importCards }: { check: DeckCheck; importing: boolean; importCards: () => void }) {
    return (
        <div className="grid gap-2 rounded border border-slate-200 bg-white p-3 text-sm">
            <p className={check.legal ? "font-semibold text-emerald-700" : "font-semibold text-red-700"}>{check.legal ? "Legal in Standard" : "Not legal"}</p>
            {check.unreadable.length + check.problems.length > 0 && (
                <ul className="list-disc pl-5 text-red-700">
                    {[...check.unreadable, ...check.problems].map((problem) => (
                        <li key={problem}>{problem}</li>
                    ))}
                </ul>
            )}
            {!check.format_checked && <p className="text-slate-500">Some Standard sets aren't downloaded, so printings outside them weren't checked.</p>}
            <p>
                {check.ready} of {check.cards} cards ready to play{check.translated > 0 ? `, ${check.translated} of them by translation` : ""}
            </p>
            {check.needs.length > 0 && (
                <ul className="list-disc pl-5 text-amber-700">
                    {check.needs.map((need) => (
                        <li key={need}>{need}</li>
                    ))}
                </ul>
            )}
            {check.to_import.length > 0 && (
                <div className="flex flex-wrap items-center gap-2">
                    <span>Not imported yet: {check.to_import.join(", ")}</span>
                    <button
                        type="button"
                        className="rounded border border-slate-300 bg-white px-3 py-1 hover:bg-slate-100 disabled:opacity-40"
                        disabled={importing}
                        onClick={importCards}
                    >
                        {importing ? "Importing..." : "Import"}
                    </button>
                </div>
            )}
        </div>
    );
}

function SearchPanel({ engine, shown, add }: { engine: Engine; shown: boolean; add: (card: { name: string; id: string }) => void }) {
    const [catalog, setCatalog] = useState<CatalogState | null>(null);
    const [downloading, setDownloading] = useState(false);
    const [query, setQuery] = useState("");
    const [kind, setKind] = useState<CardKindName | "">("");
    const [cards, setCards] = useState<CatalogCard[]>([]);
    const [chosen, setChosen] = useState<Record<string, string>>({});
    const [error, setError] = useState<string | null>(null);

    useEffect(() => {
        if (!shown || catalog !== null) {
            return;
        }
        let live = true;
        engine.send({ type: "catalog" }).then(
            (reply) => {
                if (live) {
                    setCatalog(reply);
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
    }, [engine, shown, catalog]);

    useEffect(() => {
        if (catalog === null || !catalog.loaded) {
            return;
        }
        let live = true;
        const timer = window.setTimeout(() => {
            engine.send({ type: "search", text: query, ...(kind === "" ? {} : { kind }), limit: 50 }).then(
                (reply) => {
                    if (live) {
                        setCards(reply.cards);
                    }
                },
                (reason: unknown) => {
                    if (live) {
                        setError(describeError(reason));
                    }
                },
            );
        }, kWait);
        return () => {
            live = false;
            window.clearTimeout(timer);
        };
    }, [engine, catalog, query, kind]);

    const download = async () => {
        setDownloading(true);
        setError(null);
        try {
            setCatalog(await engine.send({ type: "catalog", download: true }));
        } catch (reason) {
            setError(describeError(reason));
        } finally {
            setDownloading(false);
        }
    };

    return (
        <section className="grid content-start gap-2 text-sm">
            <h2 className="font-semibold tracking-wide text-slate-500 uppercase">Search</h2>
            {catalog !== null && !catalog.complete && (
                <div className="grid gap-1 rounded border border-amber-200 bg-amber-50 p-2">
                    <p>
                        {catalog.loaded ? `Not downloaded yet: ${catalog.missing_sets.join(", ")}.` : "The Standard sets aren't downloaded yet."} Downloading them
                        asks TCGdex for each whole set.
                    </p>
                    <button
                        type="button"
                        className="justify-self-start rounded border border-slate-300 bg-white px-3 py-1 hover:bg-slate-100 disabled:opacity-40"
                        disabled={downloading}
                        onClick={() => void download()}
                    >
                        {downloading ? "Downloading..." : "Download the sets"}
                    </button>
                </div>
            )}
            <div className="flex gap-2">
                <input
                    className="min-w-0 flex-1 rounded border border-slate-300 px-2 py-1"
                    placeholder="Card name"
                    value={query}
                    onChange={(event) => setQuery(event.target.value)}
                />
                <select className="rounded border border-slate-300 bg-white px-2 py-1" value={kind} onChange={(event) => setKind(event.target.value as CardKindName | "")}>
                    {kKinds.map((item) => (
                        <option key={item.label} value={item.kind}>
                            {item.label}
                        </option>
                    ))}
                </select>
            </div>
            {error !== null && <p className="text-red-700">{error}</p>}
            {catalog !== null && <p className="text-slate-500">{catalog.cards} distinct cards</p>}
            <ul className="max-h-[36rem] divide-y divide-slate-100 overflow-y-auto rounded border border-slate-200 bg-white">
                {cards.map((card) => {
                    const key = `${card.name}/${card.printings[0] ?? ""}`;
                    const printing = chosen[key] ?? card.newest;
                    return (
                        <li key={key} className="grid gap-1 px-2 py-1.5">
                            <span className="flex justify-between gap-2">
                                <span className="font-medium">{card.name}</span>
                                <span className={card.complete ? "text-emerald-700" : "text-amber-700"}>
                                    {card.complete ? (card.translated ? "ready, translated" : "ready") : "needs effects"}
                                </span>
                            </span>
                            <span className="flex items-center gap-2">
                                <select
                                    className="rounded border border-slate-300 bg-white px-1 py-0.5"
                                    value={printing}
                                    onChange={(event) => setChosen({ ...chosen, [key]: event.target.value })}
                                >
                                    {card.printings.map((id) => (
                                        <option key={id} value={id}>
                                            {id}
                                        </option>
                                    ))}
                                </select>
                                <span className="text-slate-500">{card.kind}</span>
                                <button
                                    type="button"
                                    className="ml-auto rounded border border-slate-300 bg-white px-2 py-0.5 hover:bg-slate-100"
                                    onClick={() => add({ name: card.name, id: printing })}
                                >
                                    Add
                                </button>
                            </span>
                        </li>
                    );
                })}
            </ul>
        </section>
    );
}

export function Decks({ engine, decks, refresh, shown }: { engine: Engine; decks: Deck[]; refresh: () => Promise<void>; shown: boolean }) {
    const [name, setName] = useState("");
    const [text, setText] = useState("");
    const [check, setCheck] = useState<DeckCheck | null>(null);
    const [checks, setChecks] = useState(0);
    const [status, setStatus] = useState<string | null>(null);
    const [error, setError] = useState<string | null>(null);
    const [importing, setImporting] = useState(false);
    const asked = useRef(0);

    useEffect(() => {
        const ask = ++asked.current;
        const timer = window.setTimeout(() => {
            engine.send({ type: "check_deck", text }).then(
                (reply) => {
                    if (ask === asked.current) {
                        setCheck(reply);
                    }
                },
                (reason: unknown) => {
                    if (ask === asked.current) {
                        setError(describeError(reason));
                    }
                },
            );
        }, kWait);
        return () => window.clearTimeout(timer);
    }, [engine, text, checks]);

    const open = async (deck: Deck) => {
        setError(null);
        setStatus(null);
        try {
            const reply = await engine.send({ type: "deck", deck: { name: deck.name, source: deck.source } });
            setName(reply.name);
            setText(reply.text);
            setStatus(reply.source === "user" ? null : `Opened from ${reply.source}: saving makes it a deck of your own.`);
        } catch (reason) {
            setError(describeError(reason));
        }
    };

    const fresh = () => {
        setName("");
        setText("");
        setStatus(null);
        setError(null);
    };

    const save = async () => {
        const problem = deckNameProblem(name);
        if (problem !== null) {
            setError(problem);
            return;
        }
        const wanted = name.trim();
        const exists = decks.some((deck) => deck.source === "user" && deck.name === wanted);
        if (exists && !window.confirm(`Replace your deck "${wanted}"?`)) {
            return;
        }
        setError(null);
        try {
            await engine.send({ type: "save_deck", name: wanted, text, ...(exists ? { overwrite: true } : {}) });
            setName(wanted);
            setStatus(`Saved as ${wanted}.`);
            await refresh();
        } catch (reason) {
            setError(describeError(reason));
        }
    };

    const importCards = async () => {
        if (check === null) {
            return;
        }
        setImporting(true);
        setError(null);
        try {
            const report = await engine.send({ type: "import_cards", cards: check.to_import });
            const failed = report.failed.map((card) => `${card.id}: ${card.error}`);
            setStatus(
                report.swapped
                    ? `Imported ${plural(report.imported.length, "card")} (${plural(report.network_requests, "request")} to TCGdex).`
                    : `The import failed, so no cards changed. ${failed.join("; ")}`,
            );
            setChecks((count) => count + 1);
            await refresh();
        } catch (reason) {
            setError(describeError(reason));
        } finally {
            setImporting(false);
        }
    };

    const notImported = new Set(check?.to_import ?? []);
    const button = "rounded border border-slate-300 bg-white px-3 py-1 text-sm hover:bg-slate-100 disabled:opacity-40";

    return (
        <div className="grid gap-6 lg:grid-cols-[16rem_1fr_22rem]">
            <DeckList decks={decks} open={(deck) => void open(deck)} fresh={fresh} />

            <section className="grid content-start gap-3">
                <div className="flex flex-wrap items-center gap-2">
                    <input
                        className="min-w-0 flex-1 rounded border border-slate-300 px-2 py-1"
                        placeholder="Deck name"
                        value={name}
                        onChange={(event) => setName(event.target.value)}
                    />
                    <button type="button" className={button} onClick={() => void save()}>
                        Save
                    </button>
                </div>
                {status !== null && <p className="text-sm text-slate-600">{status}</p>}
                {error !== null && <p className="text-sm text-red-700">{error}</p>}
                {check !== null && text.trim() !== "" && <CheckPanel check={check} importing={importing} importCards={() => void importCards()} />}
                <div className="grid gap-3 xl:grid-cols-2">
                    <textarea
                        className="min-h-[32rem] rounded border border-slate-300 p-2 font-mono text-sm"
                        placeholder="Paste a list exported from TCG Live, or add cards from the search"
                        spellCheck={false}
                        value={text}
                        onChange={(event) => setText(event.target.value)}
                    />
                    <table className="self-start rounded border border-slate-200 bg-white text-sm">
                        <tbody>
                            {cardLines(text).map((card) => (
                                <tr key={card.line} className="border-b border-slate-100">
                                    <td className="px-1 py-1 whitespace-nowrap">
                                        <button type="button" className="px-1.5 hover:bg-slate-100" onClick={() => setText(setCount(text, card.line, card.count - 1))}>
                                            −
                                        </button>
                                        <span className="inline-block w-6 text-center">{card.count}</span>
                                        <button type="button" className="px-1.5 hover:bg-slate-100" onClick={() => setText(setCount(text, card.line, card.count + 1))}>
                                            +
                                        </button>
                                    </td>
                                    <td className="px-2 py-1">{card.name}</td>
                                    <td className="px-2 py-1 text-slate-500">{cardId(card)}</td>
                                    <td className="px-2 py-1 text-amber-700">{notImported.has(cardId(card)) ? "not imported" : ""}</td>
                                </tr>
                            ))}
                        </tbody>
                    </table>
                </div>
            </section>

            <SearchPanel engine={engine} shown={shown} add={(card) => setText((current) => addCard(current, card))} />
        </div>
    );
}
