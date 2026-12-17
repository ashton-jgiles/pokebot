import { useCallback, useEffect, useRef, useState } from "react";
import type { Engine } from "../../protocol/protocol";

interface Entry {
    key: number;
    label: string;
    body: string;
}

const kKept = 200;

function show(value: unknown): string {
    if (value instanceof Error) {
        return value.message;
    }
    return JSON.stringify(value, null, 2) ?? String(value);
}

export function DevPanel({ engine }: { engine: Engine }) {
    const [text, setText] = useState('{"id": 1, "type": "hello"}');
    const [log, setLog] = useState<Entry[]>([]);
    const nextKey = useRef(0);

    const add = useCallback((label: string, value: unknown) => {
        const key = nextKey.current++;
        setLog((entries) => [{ key, label, body: show(value) }, ...entries].slice(0, kKept));
    }, []);

    useEffect(() => engine.listen((message) => add(`message: ${message.type}`, message)), [engine, add]);

    const send = () => {
        let request: unknown;
        try {
            request = JSON.parse(text);
        } catch (reason) {
            add("not JSON", reason);
            return;
        }
        add("request", request);
        engine.raw(request).then(
            (reply) => add("reply", reply),
            (reason: unknown) => add("refused", reason),
        );
    };

    return (
        <section className="flex min-w-0 flex-col gap-3">
            <h2 className="text-sm font-semibold tracking-wide text-slate-500 uppercase">Developer panel</h2>
            <textarea
                className="h-32 rounded border border-slate-300 bg-white p-2 font-mono text-sm"
                value={text}
                spellCheck={false}
                onChange={(event) => setText(event.target.value)}
                onKeyDown={(event) => {
                    if (event.key === "Enter" && event.ctrlKey) {
                        event.preventDefault();
                        send();
                    }
                }}
            />
            <div className="flex gap-2">
                <button className="rounded bg-slate-900 px-4 py-1.5 text-white hover:bg-slate-700" onClick={send}>
                    Send (Ctrl+Enter)
                </button>
                <button className="rounded border border-slate-300 px-4 py-1.5 hover:bg-slate-100" onClick={() => setLog([])}>
                    Clear
                </button>
            </div>
            <ol className="flex flex-col gap-2">
                {log.map((entry) => (
                    <li key={entry.key} className="rounded border border-slate-200 bg-white">
                        <div className="border-b border-slate-200 px-3 py-1 text-xs font-semibold text-slate-500">{entry.label}</div>
                        <pre className="overflow-x-auto p-3 text-xs">{entry.body}</pre>
                    </li>
                ))}
            </ol>
        </section>
    );
}
