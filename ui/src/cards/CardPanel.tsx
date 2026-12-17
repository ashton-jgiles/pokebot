import { useEffect, useState } from "react";
import { MarkBadges } from "./MarkBadges";
import { cardMarks } from "./marks";
import type { CardView, Engine } from "../protocol/protocol";

export function CardPanel({ engine, id, close }: { engine: Engine; id: string; close: () => void }) {
    const [card, setCard] = useState<CardView | null>(null);
    const [error, setError] = useState<string | null>(null);

    useEffect(() => {
        let live = true;
        setCard(null);
        setError(null);
        engine.send({ type: "card", card: id }).then(
            (reply) => {
                if (live) {
                    setCard(reply.card);
                }
            },
            (reason: unknown) => {
                if (live) {
                    setError(reason instanceof Error ? reason.message : String(reason));
                }
            },
        );
        return () => {
            live = false;
        };
    }, [engine, id]);

    return (
        <aside className="rounded border border-slate-200 bg-white p-3 text-sm">
            <div className="mb-2 flex justify-between gap-2">
                <h3 className="font-semibold">{card?.name ?? id}</h3>
                <button type="button" className="text-slate-500 hover:text-slate-900" onClick={close}>
                    Close
                </button>
            </div>
            {error !== null && <p className="text-red-700">{error}</p>}
            {card !== null && (
                <div className="grid gap-1">
                    <MarkBadges labels={cardMarks(card)} />
                    <p className="text-slate-500">
                        {[card.stage, card.trainer_kind, card.energy_kind, card.kind].filter(Boolean).join(" ")}
                        {card.hp !== undefined && `, ${card.hp} HP`}
                        {card.types !== undefined && card.types.length > 0 && `, ${card.types.join("/")}`}
                    </p>
                    {card.evolves_from && <p>Evolves from {card.evolves_from}</p>}
                    {card.abilities?.map((ability) => (
                        <p key={ability.name}>
                            <span className="font-medium">Ability: {ability.name}.</span> {ability.text}
                        </p>
                    ))}
                    {card.attacks?.map((attack) => (
                        <p key={attack.name}>
                            <span className="font-medium">
                                {attack.name} [{attack.cost.join(" ")}]{attack.damage > 0 && ` ${attack.damage}`}.
                            </span>{" "}
                            {attack.text}
                        </p>
                    ))}
                    {card.weakness && (
                        <p>
                            Weakness: {card.weakness.type} ×{card.weakness.multiplier}
                        </p>
                    )}
                    {card.resistance && (
                        <p>
                            Resistance: {card.resistance.type} −{card.resistance.amount}
                        </p>
                    )}
                    {card.retreat !== undefined && <p>Retreat: {card.retreat}</p>}
                    {card.text !== "" && <p className="whitespace-pre-line">{card.text}</p>}
                    <p className="text-xs text-slate-400">Text: {card.text_source}</p>
                </div>
            )}
        </aside>
    );
}
