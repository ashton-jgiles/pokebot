import { useCallback, useEffect, useState } from "react";
import { Decks } from "../features/decks/Decks";
import { DevPanel } from "../features/dev/DevPanel";
import { PlayScreen } from "../features/play/PlayScreen";
import type { Deck, Engine } from "../protocol/protocol";
import { Replays } from "../features/replays/Replays";
import { Watch } from "../features/watch/Watch";

type Screen = "play" | "decks" | "watch" | "replays" | "dev";

const kScreens: { screen: Screen; label: string }[] = [
    { screen: "play", label: "Play" },
    { screen: "decks", label: "Decks" },
    { screen: "watch", label: "Watch" },
    { screen: "replays", label: "Replays" },
    { screen: "dev", label: "Developer" },
];

function describeError(reason: unknown): string {
    return reason instanceof Error ? reason.message : String(reason);
}

export function App({ engine }: { engine: Engine }) {
    const [about, setAbout] = useState("Asking the engine...");
    const [decks, setDecks] = useState<Deck[]>([]);
    const [error, setError] = useState<string | null>(null);
    const [screen, setScreen] = useState<Screen>("play");

    const refresh = useCallback(async () => {
        const list = await engine.send({ type: "decks" });
        setDecks(list.decks);
    }, [engine]);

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
            <header className="flex flex-wrap items-end gap-8 border-b border-slate-200 bg-white px-8 pt-4">
                <div className="pb-3">
                    <h1 className="text-xl font-semibold">pokebot</h1>
                    <p className="text-sm text-slate-500">{about}</p>
                </div>
                <nav className="flex gap-1">
                    {kScreens.map((item) => (
                        <button
                            key={item.screen}
                            type="button"
                            className={`border-b-2 px-3 pb-3 text-sm ${item.screen === screen ? "border-slate-900 font-semibold" : "border-transparent text-slate-500 hover:text-slate-900"}`}
                            onClick={() => setScreen(item.screen)}
                        >
                            {item.label}
                        </button>
                    ))}
                </nav>
            </header>
            {error !== null && <p className="px-8 pt-4 text-red-700">{error}</p>}
            <main className="p-8">
                <section hidden={screen !== "play"}>
                    <PlayScreen engine={engine} decks={decks} />
                </section>
                <section hidden={screen !== "decks"}>
                    <Decks engine={engine} decks={decks} refresh={refresh} shown={screen === "decks"} />
                </section>
                <section hidden={screen !== "watch"}>
                    <Watch engine={engine} decks={decks} />
                </section>
                <section hidden={screen !== "replays"}>
                    <Replays engine={engine} shown={screen === "replays"} />
                </section>
                <section hidden={screen !== "dev"}>
                    <DevPanel engine={engine} />
                </section>
            </main>
        </div>
    );
}
