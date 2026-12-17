export function MarkBadges({ labels }: { labels: string[] }) {
    if (labels.length === 0) {
        return null;
    }
    return (
        <span className="inline-flex gap-1">
            {labels.map((label) => (
                <span key={label} className="rounded bg-violet-100 px-1 text-xs font-normal text-violet-800">
                    {label}
                </span>
            ))}
        </span>
    );
}
