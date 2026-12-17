import { describe, expect, it, vi } from "vitest";
import type { PlaySetup } from "./play";
import { groupActions, over, PlayController, stalled, yourTurn } from "./playing";
import { connect, type GameView, type Host } from "../../protocol/protocol";

const kSetup: PlaySetup = {
    decks: [
        { name: "dragapult", source: "data" },
        { name: "mine", source: "user" },
    ],
    players: [{ kind: "agent", agent: "greedy" }, { kind: "person" }],
    seat: 1,
};

function viewAt(decision: number): GameView {
    return { turn: decision } as unknown as GameView;
}

const kChoices = [
    { kind: "end_turn", text: "End your turn" },
    { kind: "attack", text: "Attack with Hit" },
];

function fakeEngine(options: { stallAfterAct?: boolean; endAfterAct?: boolean } = {}) {
    let decision = 0;
    const requests: Record<string, unknown>[] = [];
    const host: Host = {};
    const emit = (player: number) => {
        decision += 1;
        host.pokebot?.receive?.({ type: "action", player, kind: "pass", text: `action ${decision}`, decision, view: viewAt(decision) });
    };
    host.pokebot = vi.fn(async (raw: unknown) => {
        const request = raw as Record<string, unknown>;
        requests.push(request);
        if (request.type === "new_game") {
            decision = 0;
            emit(0);
            emit(0);
            const seed = typeof request.seed === "number" ? request.seed : 8 + requests.filter((item) => item.type === "new_game").length;
            return { id: request.id, ok: true, seed, viewer: 1, decision, view: viewAt(decision), actions: kChoices, ended_by: null };
        }
        if (request.type === "act") {
            emit(1);
            emit(0);
            emit(0);
            if (options.endAfterAct === true) {
                return { id: request.id, ok: true, decision, view: viewAt(decision), actions: [], ended_by: "prize_cards" };
            }
            const actions = options.stallAfterAct === true ? [] : kChoices;
            return { id: request.id, ok: true, decision, view: viewAt(decision), actions, ended_by: null };
        }
        if (request.type === "advance") {
            emit(0);
            return { id: request.id, ok: true, decision, view: viewAt(decision), actions: kChoices, ended_by: null };
        }
        return { id: request.id, ok: true };
    });
    return { engine: connect(host), requests };
}

async function flush(): Promise<void> {
    for (let i = 0; i < 20; ++i) {
        await Promise.resolve();
    }
}

function gatedSleep() {
    const waiting: (() => void)[] = [];
    const sleep = vi.fn((_ms: number) => new Promise<void>((resolve) => waiting.push(resolve)));
    const release = async () => {
        while (waiting.length > 0) {
            waiting.shift()?.();
            await flush();
        }
    };
    return { sleep, waiting, release };
}

describe("PlayController", () => {
    it("starts a game, shows the agent's actions at the pace, and then the board where you decide", async () => {
        const { engine, requests } = fakeEngine();
        const sleep = vi.fn(async (_ms: number) => undefined);
        const play = new PlayController(engine, () => undefined, sleep);
        await play.start(kSetup);
        await flush();
        expect(requests[0]).toMatchObject({ type: "new_game", players: kSetup.players, decks: kSetup.decks });
        expect(requests[0]).not.toHaveProperty("seat");
        expect(play.current.seed).toBe(9);
        expect(play.current.seat).toBe(1);
        expect(play.current.log.map((action) => action.text)).toEqual(["action 1", "action 2"]);
        expect(sleep.mock.calls).toEqual([[500], [500]]);
        expect(play.current.view).toEqual(viewAt(2));
        expect(yourTurn(play.current)).toBe(true);
    });

    it("waits to take your choice until every action is shown", async () => {
        const { engine, requests } = fakeEngine();
        const gate = gatedSleep();
        const play = new PlayController(engine, () => undefined, gate.sleep);
        await play.start(kSetup);
        await flush();
        expect(play.current.pending).toBe(2);
        expect(yourTurn(play.current)).toBe(false);
        await play.choose(0);
        expect(requests.filter((request) => request.type === "act")).toEqual([]);

        await gate.release();
        expect(play.current.pending).toBe(0);
        expect(yourTurn(play.current)).toBe(true);
    });

    it("sends your choice for this decision, shows your own action at once and the agent's at the pace", async () => {
        const { engine, requests } = fakeEngine();
        const sleep = vi.fn(async (_ms: number) => undefined);
        const play = new PlayController(engine, () => undefined, sleep);
        play.setPace(1000);
        await play.start(kSetup);
        await flush();
        sleep.mockClear();

        await play.choose(1);
        await flush();
        expect(requests.at(-1)).toMatchObject({ type: "act", decision: 2, choice: 1 });
        expect(play.current.log.map((action) => action.player)).toEqual([0, 0, 1, 0, 0]);
        expect(sleep.mock.calls).toEqual([[1000], [1000]]);
        expect(play.current.view).toEqual(viewAt(5));
        expect(yourTurn(play.current)).toBe(true);

        await play.choose(5);
        expect(requests.filter((request) => request.type === "act")).toHaveLength(1);
    });

    it("shows everything at once with no pace, or when skipped", async () => {
        const { engine } = fakeEngine();
        const sleep = vi.fn(async (_ms: number) => undefined);
        const quick = new PlayController(engine, () => undefined, sleep);
        quick.setPace(0);
        await quick.start(kSetup);
        await flush();
        expect(sleep).not.toHaveBeenCalled();
        expect(quick.current.log).toHaveLength(2);
        quick.dispose();

        const gate = gatedSleep();
        const skipped = new PlayController(fakeEngine().engine, () => undefined, gate.sleep);
        await skipped.start(kSetup);
        await flush();
        expect(gate.waiting).toHaveLength(1);
        skipped.skip();
        await gate.release();
        expect(gate.sleep).toHaveBeenCalledTimes(1);
        expect(skipped.current.log).toHaveLength(2);
        expect(yourTurn(skipped.current)).toBe(true);
    });

    it("carries on after an agent's turn was stopped, and sends stop", async () => {
        const { engine, requests } = fakeEngine({ stallAfterAct: true });
        const play = new PlayController(engine, () => undefined, async () => undefined);
        await play.start(kSetup);
        await flush();
        await play.choose(0);
        await flush();
        expect(stalled(play.current)).toBe(true);
        expect(yourTurn(play.current)).toBe(false);

        await play.carryOn();
        await flush();
        expect(requests.at(-1)).toMatchObject({ type: "advance" });
        expect(yourTurn(play.current)).toBe(true);

        play.stop();
        expect(requests.at(-1)).toMatchObject({ type: "stop" });
    });

    it("at the end, plays again with a new seed, or a rematch with the same seed, seat and decks", async () => {
        const { engine, requests } = fakeEngine({ endAfterAct: true });
        const play = new PlayController(engine, () => undefined, async () => undefined);
        await play.start({ ...kSetup, seed: 5 });
        await flush();
        expect(play.current.seed).toBe(5);
        await play.choose(0);
        await flush();
        expect(over(play.current)).toBe(true);
        expect(yourTurn(play.current)).toBe(false);
        expect(stalled(play.current)).toBe(false);

        await play.playAgain();
        await flush();
        const again = requests.filter((request) => request.type === "new_game").at(-1);
        expect(again).toMatchObject({ decks: kSetup.decks, players: kSetup.players });
        expect(again).not.toHaveProperty("seed");
        expect(play.current.seat).toBe(1);
        expect(play.current.log.map((action) => action.text)).toEqual(["action 1", "action 2"]);
        const newSeed = play.current.seed;
        expect(newSeed).not.toBe(5);

        await play.rematch();
        await flush();
        expect(requests.filter((request) => request.type === "new_game").at(-1)).toMatchObject({ decks: kSetup.decks, players: kSetup.players, seed: newSeed });
        expect(play.current.seed).toBe(newSeed);
        expect(over(play.current)).toBe(false);
    });

    it("reports a refused request and keeps the game", async () => {
        const { engine } = fakeEngine();
        const play = new PlayController(engine, () => undefined, async () => undefined);
        await play.start(kSetup);
        await flush();
        const failing = vi.spyOn(engine, "send").mockRejectedValueOnce(new Error("decision 2 is past"));
        await play.choose(0);
        await flush();
        expect(play.current.error).toBe("decision 2 is past");
        expect(play.current.busy).toBe(false);
        expect(yourTurn(play.current)).toBe(true);
        failing.mockRestore();
    });
});

describe("groupActions", () => {
    it("groups the actions by kind in the engine's order, each keeping its place", () => {
        const groups = groupActions([
            { kind: "play_trainer", text: "Play Ultra Ball" },
            { kind: "attach_energy", text: "Attach Fire Energy to Charmander" },
            { kind: "play_trainer", text: "Play Rare Candy" },
            { kind: "answer_yes", text: "Yes" },
            { kind: "answer_no", text: "No" },
            { kind: "something_new", text: "Do it" },
        ]);
        expect(groups).toEqual([
            {
                label: "Play a Trainer",
                items: [
                    { index: 0, text: "Play Ultra Ball" },
                    { index: 2, text: "Play Rare Candy" },
                ],
            },
            { label: "Attach Energy", items: [{ index: 1, text: "Attach Fire Energy to Charmander" }] },
            {
                label: "Answer",
                items: [
                    { index: 3, text: "Yes" },
                    { index: 4, text: "No" },
                ],
            },
            { label: "something new", items: [{ index: 5, text: "Do it" }] },
        ]);
    });
});
