export const kProtocolVersion = 4;

export interface CardRef {
    id: string;
    name: string;
}

export type SeenCard = CardRef | null;

export interface PokemonView {
    card: SeenCard;
    stack: SeenCard[];
    hp: number;
    max_hp: number;
    damage_counters: number;
    energy: SeenCard[];
    tool: SeenCard;
    conditions: string[];
    marks: string[];
}

export interface PlayerView {
    prizes: number;
    deck: number;
    hand_size: number;
    hand: SeenCard[];
    discard: SeenCard[];
    lost_zone: SeenCard[];
    resolving: SeenCard[];
    active: PokemonView | null;
    bench: PokemonView[];
    stadium: SeenCard;
    stadium_half: SeenCard;
    mulligans: number;
}

export type Viewer = 0 | 1 | "both";

export interface GameView {
    viewer: Viewer;
    turn: number;
    current_player: number;
    first_player: number;
    phase: string;
    result: string;
    decision: { kind: string; player: number; text: string };
    this_turn: { energy_attached: boolean; supporter_played: boolean; stadium_played: boolean; retreated: boolean };
    players: [PlayerView, PlayerView];
}

export interface ActionChoice {
    kind: string;
    text: string;
}

export interface Plan {
    actions: string[];
    visits: number;
    mean: number;
    win_chance: number | null;
}

export interface Analysis {
    plans: Plan[];
}

export interface Attack {
    name: string;
    cost: string[];
    damage: number;
    text: string;
}

export interface CardView {
    id: string;
    name: string;
    kind: string;
    stage?: string;
    evolves_from?: string | null;
    hp?: number;
    types?: string[];
    weakness?: { type: string; multiplier: number } | null;
    resistance?: { type: string; amount: number } | null;
    retreat?: number;
    abilities?: { name: string; text: string }[];
    attacks?: Attack[];
    trainer_kind?: string;
    energy_kind?: string;
    provides?: string[];
    rules: { ex: boolean; mega: boolean; tera: boolean; ace_spec: boolean };
    tags: string[];
    text: string;
    text_source: string;
}

export interface DeckSummary {
    legal: boolean;
    cards: number;
    ready: number;
    to_import: number;
}

export interface Deck {
    name: string;
    source: string;
    check?: DeckSummary | { error: string };
}

export interface DeckLine {
    count: number;
    name: string;
    set: string;
    number: number;
}

export interface DeckCheck {
    legal: boolean;
    unreadable: string[];
    problems: string[];
    format_checked: boolean;
    cards: number;
    ready: number;
    translated: number;
    to_import: string[];
    needs: string[];
    entries: DeckLine[];
}

export type CardKindName = "pokemon" | "trainer" | "energy";

export interface CatalogCard {
    name: string;
    kind: CardKindName;
    printings: string[];
    newest: string;
    complete: boolean;
    translated: boolean;
    missing: string[];
    problems: string[];
}

export interface CatalogState {
    loaded: boolean;
    complete: boolean;
    missing_sets: string[];
    cards: number;
    network_requests?: number;
}

export interface ImportReport {
    imported: CardRef[];
    failed: { id: string; error: string }[];
    network_requests: number;
    swapped: boolean;
}

export type DeckChoice = string | Deck;

export type AgentName = "random" | "biased" | "greedy" | "planner" | "ismcts";

export interface ReviewPlayer {
    deck: string;
    agent: string;
    prepared?: boolean;
}

export type Player = { kind: "person" } | { kind: "agent"; agent: AgentName; seconds?: number; iterations?: number; prepared?: boolean };

export type EndedBy = "prize_cards" | "no_pokemon" | "deck_out" | "draw" | "action_limit";

export interface GameState {
    decision: number;
    view: GameView;
    actions: ActionChoice[];
    ended_by: EndedBy | null;
}

export interface ReviewStep {
    player: number;
    kind: string;
    text: string;
    decision: number;
    turn: number;
    e: number;
    view: GameView;
}

export interface Review {
    seed: number;
    viewer: Viewer;
    players: [ReviewPlayer, ReviewPlayer];
    start: { e: number; view: GameView };
    actions: ReviewStep[];
    ended_by: EndedBy | null;
}

export type Request =
    | { type: "hello" }
    | { type: "decks" }
    | { type: "card"; card: string }
    | { type: "new_game"; decks: [DeckChoice, DeckChoice]; players: [Player, Player]; seed?: number; viewer?: Viewer }
    | { type: "view" }
    | { type: "act"; decision: number; choice: number }
    | { type: "advance"; actions?: number; turn?: boolean }
    | { type: "analyze"; seconds?: number; iterations?: number }
    | { type: "close" }
    | { type: "stop" }
    | { type: "review" }
    | { type: "save_replay"; name: string }
    | { type: "replays" }
    | { type: "open_replay"; name: string; viewer?: Viewer }
    | { type: "deck"; deck: DeckChoice }
    | { type: "save_deck"; name: string; text: string; overwrite?: boolean }
    | { type: "check_deck"; text: string }
    | { type: "search"; text: string; kind?: CardKindName; limit?: number }
    | { type: "catalog"; download?: boolean }
    | { type: "import_cards"; cards: string[] };

export interface Answers {
    hello: { version: number; engine: string; text_source: string };
    decks: { decks: Deck[] };
    card: { card: CardView };
    new_game: GameState & { seed: number; viewer: Viewer };
    view: GameState;
    act: GameState;
    advance: GameState;
    analyze: { decision: number; iterations: number; seconds: number; analysis: Analysis };
    close: object;
    stop: object;
    review: Review;
    save_replay: { name: string };
    replays: { replays: string[] };
    open_replay: GameState & { name: string; seed: number; viewer: Viewer };
    deck: { name: string; source: string; text: string };
    save_deck: { name: string; source: string };
    check_deck: DeckCheck;
    search: { cards: CatalogCard[] };
    catalog: CatalogState;
    import_cards: ImportReport;
}

export type ActionMessage = { type: "action"; player: number; kind: string; text: string; decision: number; view: GameView };

export type AnalysisMessage = { type: "analysis"; decision: number; iterations: number; seconds: number; analysis: Analysis };

export type Message = ActionMessage | AnalysisMessage;

export type Bound = ((request: unknown) => Promise<unknown>) & { receive?: (message: unknown) => void };

export interface Host {
    pokebot?: Bound;
}

declare global {
    interface Window {
        pokebot?: Bound;
    }
}

export class EngineError extends Error {
    readonly reply: unknown;

    constructor(message: string, reply: unknown) {
        super(message);
        this.name = "EngineError";
        this.reply = reply;
    }
}

function isObject(value: unknown): value is Record<string, unknown> {
    return typeof value === "object" && value !== null && !Array.isArray(value);
}

export class Engine {
    private readonly call: Bound;
    private readonly listeners = new Set<(message: Message) => void>();
    private nextId = 1;

    constructor(call: Bound) {
        this.call = call;
    }

    async send<T extends Request>(request: T): Promise<Answers[T["type"]]> {
        const id = this.nextId++;
        const reply = await this.call({ ...request, id });
        if (!isObject(reply)) {
            throw new EngineError("the engine's reply isn't an object", reply);
        }
        if (reply.id !== id) {
            throw new EngineError(`the reply to request ${id} came with id ${JSON.stringify(reply.id)}`, reply);
        }
        if (reply.ok !== true) {
            throw new EngineError(typeof reply.error === "string" ? reply.error : "the engine refused the request", reply);
        }
        return reply as unknown as Answers[T["type"]];
    }

    raw(request: unknown): Promise<unknown> {
        return this.call(request);
    }

    listen(listener: (message: Message) => void): () => void {
        this.listeners.add(listener);
        return () => {
            this.listeners.delete(listener);
        };
    }

    receive(message: unknown): void {
        if (!isObject(message) || typeof message.type !== "string") {
            return;
        }
        for (const listener of [...this.listeners]) {
            listener(message as unknown as Message);
        }
    }
}

export function connect(host: Host): Engine {
    const bound = host.pokebot;
    if (bound === undefined) {
        throw new Error("the engine isn't here: open this page in pokebot-app");
    }
    const engine = new Engine(bound);
    bound.receive = (message) => engine.receive(message);
    return engine;
}
