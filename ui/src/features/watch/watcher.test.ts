import { describe, expect, it, vi } from "vitest";
import { connect, type GameView, type Host } from "../../protocol/protocol";
import { type GameSetup, Watcher } from "./watcher";

const kSetup: GameSetup = {
    decks: ["dragapult", "basic-box"],
    players: [
        { kind: "agent", agent: "greedy" },
        { kind: "agent", agent: "biased" },
    ],
    viewer: "both",
};

function viewAt(decision: number): GameView {
    return { turn: Math.floor(decision / 3) } as unknown as GameView;
}

function fakeEngine(length: number, failing: string[] = []) {
    let decision = 0;
    const requests: Record<string, unknown>[] = [];
    const host: Host = {};
    const state = () => ({ decision, view: viewAt(decision), actions: [], ended_by: decision >= length ? "prize_cards" : null });
    host.pokebot = vi.fn(async (raw: unknown) => {
        const request = raw as Record<string, unknown>;
        requests.push(request);
        if (failing.includes(String(request.type))) {
            return { id: request.id, ok: false, error: `no ${String(request.type)} today` };
        }
        if (request.type === "new_game") {
            decision = 0;
            return { id: request.id, ok: true, seed: 7, viewer: "both", ...state() };
        }
        if (request.type === "advance") {
            const count = request.turn === true ? 3 : 1;
            for (let i = 0; i < count && decision < length; ++i) {
                decision += 1;
                host.pokebot?.receive?.({ type: "action", player: decision % 2, kind: "pass", text: `action ${decision}`, decision, view: viewAt(decision) });
            }
            return { id: request.id, ok: true, ...state() };
        }
        return { id: request.id, ok: true };
    });
    return { engine: connect(host), requests };
}

function advances(requests: Record<string, unknown>[]): Record<string, unknown>[] {
    return requests.filter((request) => request.type === "advance");
}

describe("Watcher", () => {
    it("starts a game, and logs each action as it comes", async () => {
        const { engine, requests } = fakeEngine(5);
        const seen: number[] = [];
        const watcher = new Watcher(engine, (state) => seen.push(state.log.length));
        await watcher.start(kSetup);
        expect(requests[0]).toMatchObject({ type: "new_game", viewer: "both" });
        expect(watcher.current.seed).toBe(7);
        expect(watcher.current.game?.decision).toBe(0);

        await watcher.step();
        expect(advances(requests)).toEqual([{ type: "advance", id: 2 }]);
        expect(watcher.current.log.map((action) => action.text)).toEqual(["action 1"]);
        expect(watcher.current.game?.decision).toBe(1);
        expect(watcher.current.busy).toBe(false);
        expect(seen).toContain(1);
    });

    it("asks for the rest of the turn", async () => {
        const { engine, requests } = fakeEngine(10);
        const watcher = new Watcher(engine, () => undefined);
        await watcher.start(kSetup);
        await watcher.toTurnEnd();
        expect(advances(requests)).toEqual([{ type: "advance", turn: true, id: 2 }]);
        expect(watcher.current.log).toHaveLength(3);
    });

    it("plays to the end, waiting the pace between actions", async () => {
        const { engine, requests } = fakeEngine(5);
        const sleep = vi.fn(async () => undefined);
        const watcher = new Watcher(engine, () => undefined, sleep);
        watcher.setPace(250);
        await watcher.start(kSetup);
        await watcher.play();
        expect(watcher.ended).toBe(true);
        expect(watcher.current.playing).toBe(false);
        expect(watcher.current.log).toHaveLength(5);
        expect(advances(requests)).toHaveLength(5);
        expect(sleep).toHaveBeenCalledTimes(4);
        expect(sleep).toHaveBeenCalledWith(250);

        await watcher.step();
        await watcher.play();
        expect(advances(requests)).toHaveLength(5);
    });

    it("pauses after the action under way", async () => {
        const { engine } = fakeEngine(20);
        let watcher: Watcher | null = null;
        let sleeps = 0;
        watcher = new Watcher(
            engine,
            () => undefined,
            async () => {
                sleeps += 1;
                if (sleeps === 2) {
                    watcher?.pause();
                }
            },
        );
        await watcher.start(kSetup);
        await watcher.play();
        expect(watcher.current.log).toHaveLength(2);
        expect(watcher.current.playing).toBe(false);
        expect(watcher.ended).toBe(false);
    });

    it("stops by pausing and asking the engine to stop", async () => {
        const { engine, requests } = fakeEngine(20);
        const watcher = new Watcher(engine, () => undefined);
        await watcher.start(kSetup);
        watcher.stop();
        expect(watcher.current.playing).toBe(false);
        expect(requests.at(-1)).toMatchObject({ type: "stop" });
    });

    it("shows the engine's error and stops playing", async () => {
        const { engine } = fakeEngine(20, ["advance"]);
        const watcher = new Watcher(engine, () => undefined, async () => undefined);
        await watcher.start(kSetup);
        await watcher.play();
        expect(watcher.current.error).toBe("no advance today");
        expect(watcher.current.playing).toBe(false);
        expect(watcher.current.busy).toBe(false);

        await watcher.start(kSetup);
        expect(watcher.current.error).toBeNull();
    });
});
