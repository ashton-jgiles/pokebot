import type { ActionChoice, ActionMessage, Engine, GameState, GameView } from "../../protocol/protocol";
import type { PlaySetup } from "./play";
import { wait } from "../../lib/wait";

export interface PlayState {
    game: GameState | null;
    view: GameView | null;
    seed: number | null;
    seat: 0 | 1 | null;
    log: ActionMessage[];
    pending: number;
    busy: boolean;
    error: string | null;
}

export const kNotPlaying: PlayState = { game: null, view: null, seed: null, seat: null, log: [], pending: 0, busy: false, error: null };

export const kPlayPaces: { label: string; ms: number }[] = [
    { label: "At once", ms: 0 },
    { label: "0.5 s each", ms: 500 },
    { label: "1 s each", ms: 1000 },
];

function describeError(reason: unknown): string {
    return reason instanceof Error ? reason.message : String(reason);
}

export function settled(state: PlayState): boolean {
    return state.game !== null && !state.busy && state.pending === 0;
}

export function yourTurn(state: PlayState): boolean {
    return settled(state) && state.game !== null && state.game.ended_by === null && state.game.actions.length > 0;
}

export function over(state: PlayState): boolean {
    return settled(state) && state.game !== null && state.game.ended_by !== null;
}

export function stalled(state: PlayState): boolean {
    return settled(state) && state.game !== null && state.game.ended_by === null && state.game.actions.length === 0;
}

export class PlayController {
    private state: PlayState = kNotPlaying;
    private readonly engine: Engine;
    private readonly onChange: (state: PlayState) => void;
    private readonly sleep: (ms: number) => Promise<void>;
    private readonly stopListening: () => void;
    private readonly queue: ActionMessage[] = [];
    private generation = 0;
    private pumping = false;
    private skipping = false;
    private pace = 500;
    private last: PlaySetup | null = null;

    constructor(engine: Engine, onChange: (state: PlayState) => void, sleep: (ms: number) => Promise<void> = wait) {
        this.engine = engine;
        this.onChange = onChange;
        this.sleep = sleep;
        this.stopListening = engine.listen((message) => {
            if (message.type === "action" && this.state.seat !== null) {
                this.queue.push(message);
                this.update({ pending: this.queue.length });
                void this.pump(this.generation);
            }
        });
    }

    get current(): PlayState {
        return this.state;
    }

    setPace(ms: number): void {
        this.pace = ms;
    }

    async playAgain(): Promise<void> {
        if (this.last !== null && !this.state.busy) {
            const { seed: _seed, ...rest } = this.last;
            await this.start(rest);
        }
    }

    async rematch(): Promise<void> {
        if (this.last !== null && this.state.seed !== null && !this.state.busy) {
            await this.start({ ...this.last, seed: this.state.seed });
        }
    }

    async start(setup: PlaySetup): Promise<void> {
        this.last = setup;
        const generation = ++this.generation;
        this.queue.length = 0;
        this.skipping = false;
        const { seat, ...request } = setup;
        this.update({ ...kNotPlaying, seat });
        await this.request(generation, async () => {
            const reply = await this.engine.send({ type: "new_game", ...request });
            return { game: reply, seed: reply.seed };
        });
    }

    async choose(index: number): Promise<void> {
        const game = this.state.game;
        if (!yourTurn(this.state) || game === null || index < 0 || index >= game.actions.length) {
            return;
        }
        await this.request(this.generation, async () => ({ game: await this.engine.send({ type: "act", decision: game.decision, choice: index }) }));
    }

    async carryOn(): Promise<void> {
        if (stalled(this.state)) {
            await this.request(this.generation, async () => ({ game: await this.engine.send({ type: "advance" }) }));
        }
    }

    stop(): void {
        this.engine.send({ type: "stop" }).catch(() => undefined);
    }

    skip(): void {
        this.skipping = true;
    }

    dispose(): void {
        ++this.generation;
        this.queue.length = 0;
        this.stopListening();
    }

    private async request(generation: number, task: () => Promise<Partial<PlayState>>): Promise<void> {
        this.update({ busy: true, error: null });
        try {
            const patch = await task();
            if (generation === this.generation) {
                this.update({ ...patch, busy: false });
            }
        } catch (reason) {
            if (generation === this.generation) {
                this.update({ busy: false, error: describeError(reason) });
            }
        }
        this.settle();
    }

    private async pump(generation: number): Promise<void> {
        if (this.pumping) {
            return;
        }
        this.pumping = true;
        try {
            while (this.queue.length > 0 && generation === this.generation) {
                const next = this.queue[0];
                if (next.player !== this.state.seat && this.pace > 0 && !this.skipping) {
                    await this.sleep(this.pace);
                    if (generation !== this.generation) {
                        break;
                    }
                }
                this.queue.shift();
                this.update({ log: [...this.state.log, next], view: next.view, pending: this.queue.length });
            }
        } finally {
            this.pumping = false;
        }
        if (generation !== this.generation) {
            if (this.queue.length > 0) {
                void this.pump(this.generation);
            }
            return;
        }
        this.settle();
    }

    private settle(): void {
        if (this.queue.length === 0 && !this.state.busy && this.state.game !== null) {
            this.skipping = false;
            this.update({ view: this.state.game.view });
        }
    }

    private update(patch: Partial<PlayState>): void {
        this.state = { ...this.state, ...patch };
        this.onChange(this.state);
    }
}

const kKindLabels: Record<string, string> = {
    choose_turn_order: "Turn order",
    setup_place_active: "Your Active Pokémon",
    setup_place_bench: "Your Bench",
    setup_done: "Done",
    draw_mulligan_cards: "Mulligan",
    play_basic: "Play a Basic Pokémon",
    evolve: "Evolve",
    attach_energy: "Attach Energy",
    attach_tool: "Attach a Tool",
    play_trainer: "Play a Trainer",
    use_ability: "Use an Ability",
    use_stadium: "Use the Stadium",
    retreat: "Retreat",
    attack: "Attack",
    end_turn: "End your turn",
    discard_energy: "Discard Energy",
    promote: "Promote",
    choose_card: "Choose cards",
    choose_done: "Done",
    choose_pokemon: "Choose a Pokémon",
    answer_yes: "Answer",
    answer_no: "Answer",
    choose_attack: "Choose an attack",
    discard_benched: "Discard Benched Pokémon",
    discard_from_play: "Discard from play",
};

export function kindLabel(kind: string): string {
    return kKindLabels[kind] ?? kind.replaceAll("_", " ");
}

export interface ActionGroup {
    label: string;
    items: { index: number; text: string }[];
}

export function groupActions(actions: ActionChoice[]): ActionGroup[] {
    const groups: ActionGroup[] = [];
    actions.forEach((action, index) => {
        const label = kindLabel(action.kind);
        let group = groups.find((item) => item.label === label);
        if (group === undefined) {
            group = { label, items: [] };
            groups.push(group);
        }
        group.items.push({ index, text: action.text });
    });
    return groups;
}
