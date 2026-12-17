import { MarkBadges } from "../cards/MarkBadges";
import { markLabels } from "../cards/marks";
import type { GameView, PlayerView, PokemonView, SeenCard } from "../protocol/protocol";

export type Pick = (card: string) => void;

function CardName({ card, pick }: { card: SeenCard; pick: Pick }) {
    if (card === null) {
        return <span className="text-slate-400">face down</span>;
    }
    return (
        <button type="button" className="text-left hover:underline" onClick={() => pick(card.id)}>
            {card.name}
        </button>
    );
}

function Names({ cards, pick }: { cards: SeenCard[]; pick: Pick }) {
    if (cards.length === 0) {
        return <span className="text-slate-400">none</span>;
    }
    return (
        <span className="inline-flex flex-wrap gap-x-2">
            {cards.map((card, index) => (
                <CardName key={index} card={card} pick={pick} />
            ))}
        </span>
    );
}

function Pokemon({ pokemon, pick, active }: { pokemon: PokemonView; pick: Pick; active: boolean }) {
    const hurt = pokemon.damage_counters > 0;
    return (
        <div className={`rounded border bg-white p-2 text-sm ${active ? "border-slate-500" : "border-slate-200"}`}>
            <div className="flex justify-between gap-2 font-medium">
                <span className="inline-flex flex-wrap items-center gap-1">
                    <CardName card={pokemon.card} pick={pick} />
                    <MarkBadges labels={markLabels(pokemon.marks)} />
                </span>
                <span className={hurt ? "text-red-700" : "text-slate-500"}>
                    {pokemon.hp}/{pokemon.max_hp}
                </span>
            </div>
            <div className="text-slate-600">
                Energy: <Names cards={pokemon.energy} pick={pick} />
            </div>
            {pokemon.tool !== null && (
                <div className="text-slate-600">
                    Tool: <CardName card={pokemon.tool} pick={pick} />
                </div>
            )}
            {pokemon.conditions.length > 0 && <div className="text-amber-700">{pokemon.conditions.join(", ")}</div>}
        </div>
    );
}

function Side({ player, index, view, pick }: { player: PlayerView; index: number; view: GameView; pick: Pick }) {
    const moving = view.current_player === index && view.result === "ongoing";
    return (
        <section className={`rounded border p-3 ${moving ? "border-sky-400 bg-sky-50" : "border-slate-200 bg-slate-50"}`}>
            <div className="mb-2 flex flex-wrap gap-x-4 text-sm text-slate-600">
                <span className="font-semibold text-slate-900">Player {index}</span>
                <span>Prizes left: {player.prizes}</span>
                <span>Deck: {player.deck}</span>
                <span>Hand: {player.hand_size}</span>
                <span>Discard: {player.discard.length}</span>
                {player.lost_zone.length > 0 && <span>Lost Zone: {player.lost_zone.length}</span>}
            </div>
            <div className="mb-2 grid gap-2 sm:grid-cols-[14rem_1fr]">
                <div>
                    <div className="mb-1 text-xs text-slate-500 uppercase">Active</div>
                    {player.active !== null ? <Pokemon pokemon={player.active} pick={pick} active /> : <p className="text-sm text-slate-400">empty</p>}
                </div>
                <div>
                    <div className="mb-1 text-xs text-slate-500 uppercase">Bench</div>
                    <div className="grid grid-cols-2 gap-2 lg:grid-cols-3">
                        {player.bench.map((pokemon, slot) => (
                            <Pokemon key={slot} pokemon={pokemon} pick={pick} active={false} />
                        ))}
                    </div>
                </div>
            </div>
            <div className="text-sm">
                <span className="text-slate-500">Hand: </span>
                <Names cards={player.hand} pick={pick} />
            </div>
            {player.discard.length > 0 && (
                <div className="text-sm">
                    <span className="text-slate-500">Discard: </span>
                    <Names cards={player.discard} pick={pick} />
                </div>
            )}
        </section>
    );
}

export function Board({ view, pick }: { view: GameView; pick: Pick }) {
    const bottom = view.viewer === 1 ? 1 : 0;
    const top = 1 - bottom;
    const stadium = view.players[0].stadium ?? view.players[1].stadium;
    return (
        <div className="grid gap-3">
            <Side player={view.players[top]} index={top} view={view} pick={pick} />
            <div className="flex flex-wrap gap-x-4 text-sm text-slate-600">
                <span>Turn {view.turn}</span>
                <span>{view.decision.text}</span>
                {stadium !== null && (
                    <span>
                        Stadium: <CardName card={stadium} pick={pick} />
                    </span>
                )}
            </div>
            <Side player={view.players[bottom]} index={bottom} view={view} pick={pick} />
        </div>
    );
}
