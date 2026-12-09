import type { ActionMessage, Engine, GameState, Request } from "./protocol";

export type GameSetup = Omit<Extract<Request, { type: "new_game" }>, "type">;

export interface WatchState {
    game: GameState | null;
    seed: number | null;
    log: ActionMessage[];
    playing: boolean;
    busy: boolean;
    error: string | null;
}

export const kIdle: WatchState = { game: null, seed: null, log: [], playing: false, busy: false, error: null };

export function wait(ms: number): Promise<void> {
    return new Promise((resolve) => setTimeout(resolve, ms));
}

function describeError(reason: unknown): string {
    return reason instanceof Error ? reason.message : String(reason);
}

export class Watcher {
    private state: WatchState = kIdle;
    private readonly engine: Engine;
    private readonly onChange: (state: WatchState) => void;
    private readonly sleep: (ms: number) => Promise<void>;
    private readonly stopListening: () => void;
    private generation = 0;
    private inFlight = 0;
    private pace = 400;

    constructor(engine: Engine, onChange: (state: WatchState) => void, sleep: (ms: number) => Promise<void> = wait) {
        this.engine = engine;
        this.onChange = onChange;
        this.sleep = sleep;
        this.stopListening = engine.listen((message) => {
            const game = this.state.game;
            if (message.type === "action" && game !== null) {
                this.update({ log: [...this.state.log, message], game: { ...game, decision: message.decision, view: message.view } });
            }
        });
    }

    get current(): WatchState {
        return this.state;
    }

    get ended(): boolean {
        return this.state.game !== null && this.state.game.ended_by !== null;
    }

    setPace(ms: number): void {
        this.pace = ms;
    }

    async start(setup: GameSetup): Promise<void> {
        const generation = ++this.generation;
        this.update({ ...kIdle });
        await this.run(async () => {
            const reply = await this.engine.send({ type: "new_game", ...setup });
            if (generation === this.generation) {
                this.update({ game: reply, seed: reply.seed, log: [] });
            }
        });
    }

    async step(): Promise<void> {
        if (this.canAdvance()) {
            await this.run(() => this.advance({}));
        }
    }

    async toTurnEnd(): Promise<void> {
        if (this.canAdvance()) {
            await this.run(() => this.advance({ turn: true }));
        }
    }

    async play(): Promise<void> {
        if (!this.canAdvance()) {
            return;
        }
        const generation = this.generation;
        this.update({ playing: true });
        await this.run(async () => {
            while (this.playing(generation)) {
                await this.advance({});
                if (!this.playing(generation)) {
                    break;
                }
                await this.sleep(this.pace);
            }
        });
        if (generation === this.generation) {
            this.update({ playing: false });
        }
    }

    pause(): void {
        this.update({ playing: false });
    }

    stop(): void {
        this.update({ playing: false });
        this.engine.send({ type: "stop" }).catch(() => undefined);
    }

    dispose(): void {
        ++this.generation;
        this.stopListening();
    }

    private playing(generation: number): boolean {
        return this.state.playing && generation === this.generation && !this.ended;
    }

    private canAdvance(): boolean {
        return this.state.game !== null && !this.ended && !this.state.playing && this.inFlight === 0;
    }

    private async advance(request: { actions?: number; turn?: boolean }): Promise<void> {
        const generation = this.generation;
        const reply = await this.engine.send({ type: "advance", ...request });
        if (generation === this.generation) {
            this.update({ game: reply });
        }
    }

    private async run(task: () => Promise<void>): Promise<void> {
        ++this.inFlight;
        this.update({ busy: true, error: null });
        try {
            await task();
        } catch (reason) {
            this.update({ error: describeError(reason), playing: false });
        } finally {
            --this.inFlight;
            this.update({ busy: this.inFlight > 0 });
        }
    }

    private update(patch: Partial<WatchState>): void {
        this.state = { ...this.state, ...patch };
        this.onChange(this.state);
    }
}
