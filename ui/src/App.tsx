import { useEffect, useState } from "react";
import { DevPanel } from "./DevPanel";
import type { Deck, Engine } from "./protocol";

function describeError(reason: unknown): string {
    return reason instanceof Error ? reason.message : String(reason);
}

export function App({ engine }: { engine: Engine }) {
    const [about, setAbout] = useState("Asking the engine...");
    const [decks, setDecks] = useState<Deck[]>([]);
    const [error, setError] = useState<string | null>(null);

    useEffect(() => {
        let live = true;
        Promise.all([engine.send({ type: "hello" }), engine.send({ type: "decks" })])
            .then(([hello, list]) => {
                if (live) {
                    setAbout(`${hello.engine}, protocol ${hello.version}, ${hello.text_source} card text`);
                    setDecks(list.decks);
                }
            })
            .catch((reason: unknown) => {
                if (live) {
                    setError(describeError(reason));
                }
            });
        return () => {
            live = false;
        };
    }, [engine]);

    return (
        <div className="min-h-screen bg-slate-50 text-slate-900">
            <header className="border-b border-slate-200 bg-white px-8 py-4">
                <h1 className="text-xl font-semibold">pokebot</h1>
                <p className="text-sm text-slate-500">{about}</p>
            </header>
            <main className="grid gap-8 p-8 lg:grid-cols-[20rem_1fr]">
                <section>
                    <h2 className="mb-3 text-sm font-semibold tracking-wide text-slate-500 uppercase">Decks</h2>
                    {error !== null && <p className="mb-3 text-red-700">{error}</p>}
                    <ul className="divide-y divide-slate-200 rounded border border-slate-200 bg-white">
                        {decks.map((deck) => (
                            <li key={`${deck.source}/${deck.name}`} className="flex justify-between px-3 py-2">
                                <span>{deck.name}</span>
                                <span className="text-sm text-slate-500">{deck.source}</span>
                            </li>
                        ))}
                    </ul>
                </section>
                <DevPanel engine={engine} />
            </main>
        </div>
    );
}
