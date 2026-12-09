import { describe, expect, it, vi } from "vitest";
import { type Bound, connect, Engine, EngineError, type Host, type Message } from "./protocol";

function bound(answer: (request: Record<string, unknown>) => unknown): Bound {
    return vi.fn(async (request: unknown) => answer(request as Record<string, unknown>));
}

const action: Message = {
    type: "action",
    player: 1,
    kind: "pass",
    text: "The opponent ended their turn.",
    decision: 7,
    view: {} as never,
};

describe("Engine.send", () => {
    it("numbers its requests and resolves with each reply", async () => {
        const call = bound((request) => ({ id: request.id, ok: true, version: 1, engine: "pokebot", text_source: "imported" }));
        const engine = new Engine(call);
        const first = await engine.send({ type: "hello" });
        const second = await engine.send({ type: "hello" });
        expect(first.version).toBe(1);
        expect(second.engine).toBe("pokebot");
        expect(call).toHaveBeenNthCalledWith(1, { type: "hello", id: 1 });
        expect(call).toHaveBeenNthCalledWith(2, { type: "hello", id: 2 });
    });

    it("rejects with the engine's error when the reply isn't ok", async () => {
        const engine = new Engine(bound((request) => ({ id: request.id, ok: false, error: "there's no game; start one with new_game" })));
        const failed = engine.send({ type: "view" });
        await expect(failed).rejects.toBeInstanceOf(EngineError);
        await expect(failed).rejects.toThrow("there's no game; start one with new_game");
    });

    it("rejects a reply for another request, or one that isn't an object", async () => {
        const wrong = new Engine(bound((request) => ({ id: Number(request.id) + 1, ok: true })));
        await expect(wrong.send({ type: "hello" })).rejects.toThrow("the reply to request 1 came with id 2");
        const odd = new Engine(bound(() => "hello"));
        await expect(odd.send({ type: "hello" })).rejects.toThrow("the engine's reply isn't an object");
    });

    it("passes on a call the bridge refused", async () => {
        const engine = new Engine(vi.fn(async () => Promise.reject("pokebot takes one request, a JSON object")));
        await expect(engine.send({ type: "hello" })).rejects.toBe("pokebot takes one request, a JSON object");
    });
});

describe("messages", () => {
    it("reach every listener until it stops listening, and anything without a type is dropped", () => {
        const host: Host = { pokebot: bound(() => null) };
        const engine = connect(host);
        const first: Message[] = [];
        const second: Message[] = [];
        const stopFirst = engine.listen((message) => first.push(message));
        engine.listen((message) => second.push(message));

        host.pokebot?.receive?.(action);
        stopFirst();
        host.pokebot?.receive?.(action);
        host.pokebot?.receive?.({ decision: 8 });
        host.pokebot?.receive?.("action");

        expect(first).toEqual([action]);
        expect(second).toEqual([action, action]);
    });
});

describe("connect", () => {
    it("needs the engine bound to the page", () => {
        expect(() => connect({})).toThrow("open this page in pokebot-app");
    });

    it("sends raw requests as they are", async () => {
        const call = bound((request) => ({ ...request, ok: true }));
        const engine = connect({ pokebot: call });
        await expect(engine.raw({ type: "hello" })).resolves.toEqual({ type: "hello", ok: true });
        expect(call).toHaveBeenCalledWith({ type: "hello" });
    });
});
