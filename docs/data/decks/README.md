# `data/decks/` — decklists

Decklists in the Pokémon TCG Live text export format, one file per deck. The format is described
in [the decklist parser docs](../../src/core/decklist.md#input-format).

| File | Deck | Distinct cards |
|---|---|---|
| [`alakazam.txt`](../../../data/decks/alakazam.txt) | Alakazam (single-Prize) | 24 |
| [`basic-box.txt`](../../../data/decks/basic-box.txt) | Basic Box (Mega Kangaskhan ex, Ogerpon ex, Raging Bolt ex …) | 29 |
| [`beedrill.txt`](../../../data/decks/beedrill.txt) | Beedrill ex, Dudunsparce | 22 |
| [`crustle.txt`](../../../data/decks/crustle.txt) | Crustle, Mega Kangaskhan ex | 24 |
| [`cynthias-garchomp.txt`](../../../data/decks/cynthias-garchomp.txt) | Cynthia's Garchomp ex, Cynthia's Roserade | 25 |
| [`dragapult.txt`](../../../data/decks/dragapult.txt) | Dragapult ex | 24 |
| [`festival-lead.txt`](../../../data/decks/festival-lead.txt) | Festival Lead: Thwackey, Dipplin (single-Prize) | 27 |
| [`hide-n-sneak.txt`](../../../data/decks/hide-n-sneak.txt) | Hide 'n Sneak: Banette, Dhelmise, Sinistcha | 22 |
| [`hops-trevenant.txt`](../../../data/decks/hops-trevenant.txt) | Hop's Trevenant, Hop's Snorlax | 27 |
| [`hydrapple.txt`](../../../data/decks/hydrapple.txt) | Hydrapple ex, Teal Mask Ogerpon ex, Meganium | 21 |
| [`marnies-grimsnarl.txt`](../../../data/decks/marnies-grimsnarl.txt) | Marnie's Grimmsnarl ex, Froslass, Munkidori | 23 |
| [`mega-absol.txt`](../../../data/decks/mega-absol.txt) | Mega Absol ex, Mega Audino ex, Munkidori | 26 |
| [`mega-excadrill.txt`](../../../data/decks/mega-excadrill.txt) | Mega Excadrill ex, Metagross | 21 |
| [`mega-greninja.txt`](../../../data/decks/mega-greninja.txt) | Mega Greninja ex | 30 |
| [`mega-lopunny.txt`](../../../data/decks/mega-lopunny.txt) | Mega Lopunny ex, Mew ex, Dudunsparce | 26 |
| [`mega-lucario.txt`](../../../data/decks/mega-lucario.txt) | Mega Lucario ex | 27 |
| [`mega-rayquaza.txt`](../../../data/decks/mega-rayquaza.txt) | Mega Rayquaza ex, Ethan's Ho-Oh ex, Talonflame ex | 23 |
| [`mega-starmie.txt`](../../../data/decks/mega-starmie.txt) | Mega Starmie ex, Mega Froslass ex | 26 |
| [`mega-venusaur.txt`](../../../data/decks/mega-venusaur.txt) | Mega Venusaur ex, Mega Meganium ex | 25 |
| [`mew-box.txt`](../../../data/decks/mew-box.txt) | Mew Box (Mew ex, Mega Kangaskhan ex, Meowth ex …) | 27 |
| [`ns-zoroark.txt`](../../../data/decks/ns-zoroark.txt) | N's Zoroark ex | 29 |
| [`rockets-honchcrow.txt`](../../../data/decks/rockets-honchcrow.txt) | Team Rocket's Honchkrow, Team Rocket's Porygon2 | 20 |
| [`rockets-mewtwo.txt`](../../../data/decks/rockets-mewtwo.txt) | Team Rocket's Mewtwo ex, Team Rocket's Spidops | 26 |
| [`slowking.txt`](../../../data/decks/slowking.txt) | Slowking, Mega Kangaskhan ex, Kyurem | 28 |
| [`stevens-metagross.txt`](../../../data/decks/stevens-metagross.txt) | Steven's Metagross ex, Empoleon ex | 26 |
| [`talonflame-dusknoir.txt`](../../../data/decks/talonflame-dusknoir.txt) | Talonflame ex, Dusknoir, Mega Kangaskhan ex | 25 |

All 26 decks together use **325 distinct printings**. The first eight were written for M2 and M3b; the other
eighteen are real lists added once every Standard card was playable (2026-12-16), when the first eight's archetype variants
were also replaced by real lists. Two printings outside the pool were swapped for a Standard reprint of the same card: Pokégear 3.0 BLK 84 in
`hops-trevenant`, and Energy Retrieval WHT 82 in the `mega-greninja-zoroark` variant.

**The decks directly in `data/decks/` are the ones that play.** `pokebot-sim --agents` plays every pairing of
them, and tests play random games with them, check each has an archetype folder, and check every card has its
effects. `pokebot-sim --decks` plays only the decks it names (see [the sim](../../tools/sim/main.md)). Decks that aren't
playable yet wait in `data/decks/incoming/`, which neither reads. None are waiting now.

## Adding a deck

1. Export the deck from TCG Live (or type it in the same format) and save it as `data/decks/incoming/<name>.txt`.
2. Run `pokebot-import data/decks/incoming/<name>.txt`. Set codes not in
   [`sets.json`](../cards/README.md#setsjson) are found through TCGdex, and older printings use the effects of their
   reprints. The report under **Decks** says how many of its cards are ready and what each other card needs.
3. Check the **Needs review** notes and add effects files where needed, until every card is ready.
4. Move it to `data/decks/<name>.txt` and copy it to `data/archetypes/<name>/main.txt`, with at least two more
   lists in that folder, so agents know the deck (see [archetypes](../archetypes/README.md)). Changing a deck means
   changing that copy too: a test checks they're equal. Adding a playable deck changes what the sim plays, so
   earlier runs no longer repeat.
