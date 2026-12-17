import type { AgentName, Deck, Player } from "../../protocol/protocol";

export type LevelId = "beginner" | "casual" | "strong" | "custom";

export interface Level {
    id: LevelId;
    label: string;
    agent: AgentName | null;
    seconds: number | null;
    elo: number | null;
}

export const kLevels: Level[] = [
    { id: "beginner", label: "Beginner", agent: "greedy", seconds: null, elo: -490 },
    { id: "casual", label: "Casual", agent: "planner", seconds: null, elo: -273 },
    { id: "strong", label: "Strong", agent: "ismcts", seconds: 0.5, elo: 72 },
    { id: "custom", label: "Custom", agent: null, seconds: null, elo: null },
];

export const kEloNote = "Elo from B4's ladder: agents against each other on the eight decks, IS-MCTS at 42 iterations at 0. A guide, not a measure against people.";

export const kCustomAgents: AgentName[] = ["random", "biased", "greedy", "planner", "ismcts"];

export const kMinSeconds = 0.1;
export const kMaxSeconds = 10;

export interface Custom {
    agent: AgentName;
    seconds: number;
}

export function level(id: LevelId): Level {
    const found = kLevels.find((item) => item.id === id);
    if (found === undefined) {
        throw new Error(`no level '${id}'`);
    }
    return found;
}

export function clampSeconds(seconds: number): number {
    if (!Number.isFinite(seconds)) {
        return kLevels[2].seconds ?? kMinSeconds;
    }
    return Math.min(kMaxSeconds, Math.max(kMinSeconds, seconds));
}

export function agentOf(id: LevelId, custom: Custom): { agent: AgentName; seconds: number | null } {
    const chosen = level(id);
    if (chosen.agent === null) {
        return { agent: custom.agent, seconds: custom.agent === "ismcts" ? clampSeconds(custom.seconds) : null };
    }
    return { agent: chosen.agent, seconds: chosen.seconds };
}

export function canPrepare(agent: AgentName): boolean {
    return agent === "ismcts";
}

export function opponentPlayer(id: LevelId, custom: Custom, prepared: boolean): Player {
    const { agent, seconds } = agentOf(id, custom);
    const player: Extract<Player, { kind: "agent" }> = { kind: "agent", agent };
    if (seconds !== null) {
        player.seconds = seconds;
    }
    if (prepared && canPrepare(agent)) {
        player.prepared = true;
    }
    return player;
}

export function whatItKnows(id: LevelId, custom: Custom, prepared: boolean): string {
    const { agent } = agentOf(id, custom);
    if (!canPrepare(agent)) {
        return "It doesn't guess your hidden cards: it plays from what it sees.";
    }
    return prepared
        ? "It knows your list, like an opponent who has studied it."
        : "It guesses your list from the archetype library, which misleads it about a list of your own.";
}

export function unplayable(deck: Deck): string | null {
    const check = deck.check;
    if (check === undefined) {
        return null;
    }
    if ("error" in check) {
        return check.error;
    }
    if (!check.legal) {
        return "not legal";
    }
    if (check.to_import > 0) {
        return `${check.to_import} to import`;
    }
    if (check.ready < check.cards) {
        return `${check.cards - check.ready} cards not ready`;
    }
    return null;
}

export function deckKey(deck: Deck): string {
    return `${deck.source}/${deck.name}`;
}

export const kRandomData = "random-data";

export type SeatChoice = "random" | 0 | 1;

export interface PlayChoices {
    mine: string;
    theirs: string;
    seat: SeatChoice;
    level: LevelId;
    custom: Custom;
    prepared: boolean;
    seed: string;
}

export interface PlaySetup {
    decks: [Deck, Deck];
    players: [Player, Player];
    seat: 0 | 1;
    seed?: number;
}

export function playSetup(choices: PlayChoices, decks: Deck[], random: () => number = Math.random): PlaySetup | string {
    const mine = decks.find((deck) => deckKey(deck) === choices.mine);
    if (mine === undefined) {
        return "Choose your deck.";
    }
    const problem = unplayable(mine);
    if (problem !== null) {
        return `Your deck can't be played: ${problem}.`;
    }
    let theirs: Deck | undefined;
    if (choices.theirs === kRandomData) {
        const pool = decks.filter((deck) => deck.source === "data" && unplayable(deck) === null);
        if (pool.length === 0) {
            return "No data deck can be played.";
        }
        theirs = pool[Math.min(pool.length - 1, Math.floor(random() * pool.length))];
    } else {
        theirs = decks.find((deck) => deckKey(deck) === choices.theirs);
        if (theirs === undefined) {
            return "Choose its deck.";
        }
        const theirProblem = unplayable(theirs);
        if (theirProblem !== null) {
            return `Its deck can't be played: ${theirProblem}.`;
        }
    }
    const seed = choices.seed.trim();
    if (seed !== "" && !(Number.isSafeInteger(Number(seed)) && Number(seed) >= 0)) {
        return "A seed is a whole number from 0.";
    }
    const seat: 0 | 1 = choices.seat === "random" ? (random() < 0.5 ? 0 : 1) : choices.seat;
    const person: Player = { kind: "person" };
    const opponent = opponentPlayer(choices.level, choices.custom, choices.prepared);
    const setup: PlaySetup = {
        decks: seat === 0 ? [mine, theirs] : [theirs, mine],
        players: seat === 0 ? [person, opponent] : [opponent, person],
        seat,
    };
    if (seed !== "") {
        setup.seed = Number(seed);
    }
    return setup;
}
