# `data/archetypes/` — the lists agents know about

What an agent knows about the decks it might face: one folder per archetype, one decklist per
variant, in the [decklist format](../../src/core/decklist.md#input-format). Agents never get the
opponent's real list; they guess it from these, using the cards they've seen. The library is loaded
by [`ArchetypeLibrary`](../../src/agents/flat_mc/deck_model.md).

Each archetype's `main.txt` is the deck of the same name in [`data/decks/`](../decks/README.md); a
test checks they stay equal. Every archetype has at least two other lists: real variants of the deck,
some of which play a different engine or attacker. A test checks no two lists are the same. The table
gives each variant's cards by name against `main` (Basic Energy by type, whatever the printing).

| Archetype | Variant | Changes from `main` |
|---|---|---|
| `alakazam` | `main` | — |
| | `alakazam-dedenne` | Adds 2 Enhanced Hammer, 2 Handheld Fan, Battle Cage, Dedenne, Eri, Lana's Aid, Lucky Helmet, Night Stretcher, Shaymin, Switch; drops 3 Lillie's Pearl, 3 Wondrous Patch, 2 Lillie's Clefairy ex, Flutter Mane, Hilda, Mist Energy, Special Red Card |
| | `alakazam-elgyem` | Adds 3 Nighttime Mine, 2 Counter Gain, Elgyem, Night Stretcher; drops 2 Battle Cage, 2 Lillie's Pearl, Flutter Mane, Lillie's Clefairy ex, Wondrous Patch |
| | `alakazam-dusknoir` | Adds 4 Duskull, 3 Gwynn, 3 Strange Timepiece, 2 Budew, 2 Dusclops, 2 Dusknoir, 2 Night Stretcher, 2 Rare Candy, Prime Catcher, Shaymin, Special Red Card; drops 3 Battle Cage, 3 Dunsparce, 3 Lillie's Pearl, 3 Wondrous Patch, 2 Dudunsparce, 2 Lillie's Clefairy ex, Boss's Orders, Buddy-Buddy Poffin, Enriching Energy, Flutter Mane, Genesect, Mist Energy, Psychic Energy |
| `basic-box` | `main` | — |
| | `basic-box1` | Adds Lillie's Pearl, Passimian, Talonflame ex, Unfair Stamp; drops Enamorus, Hero's Cape, Koraidon ex, Special Red Card |
| | `basic-box2` | Adds 4 Dusk Ball, 3 Prism Energy, 2 Fire Energy, 2 Wondrous Patch, AZ's Tranquility, Bloodmoon Ursaluna ex, Ciphermaniac's Codebreaking, Fezandipiti ex, Gouging Fire ex, Latias ex, Lillie's Clefairy ex, Lillie's Pearl, Moltres, Okidogi, Prime Catcher, Psychic Energy, Team Rocket's Mimikyu; drops 6 Grass Energy, 4 Energy Switch, 2 Lightning Energy, 2 Night Stretcher, 2 Teal Mask Ogerpon ex, Area Zero Underdepths, Cyrano, Enamorus, Glass Trumpet, Hero's Cape, Iron Leaves ex, Raging Bolt ex, Special Red Card |
| `beedrill` | `main` | — |
| | `beedrill-chien-pao` | Adds Chien-Pao, Dawn, Hyper Aroma, Redeemable Ticket, Special Red Card; drops Bug Catching Set, Judge, Meowth ex, Night Stretcher, Unfair Stamp |
| | `beedrill-psyduck` | Adds 2 Ciphermaniac's Codebreaking, Dedenne, Psyduck, Ruffian, Special Red Card; drops Bug Catching Set, Dawn, Judge, Lillie's Determination, Night Stretcher, Ultra Ball |
| `crustle` | `main` | — |
| | `crustle1` | Adds 2 Gravity Gemstone, Eri, Switch; drops Air Balloon, Buddy-Buddy Poffin, Hilda, Tasty Rice Ball |
| | `crustle2` | Adds 3 Crispin, Darkness Energy, Fighting Energy, Fire Energy, Grass Energy, Pokégear 3.0, Pokémon Center Lady, Psychic Energy; drops 4 Tasty Rice Ball, 2 Spiky Energy, Air Balloon, Azurill, Hilda, Lillie's Determination |
| `cynthias-garchomp` | `main` | — |
| | `garchomp1` | Adds Buddy-Buddy Poffin, Cynthia's Roselia, Cynthia's Roserade, Fighting Energy, Lillie's Determination, Poké Pad, Powerglass, Secret Box, Tatsugiri; drops Budew, Cynthia's Power Weight, Fighting Gong, Hilda, Judge, Neo Upper Energy, Premium Power Pro, Psyduck, Team Rocket's Petrel |
| | `garchomp2` | Adds 2 Cynthia's Roselia, 2 Pokégear 3.0, Boss's Orders, Buddy-Buddy Poffin, Cynthia's Power Weight, Cynthia's Roserade, Forest of Vitality, Lillie's Determination, Poké Pad, Rocky Fighting Energy, Unfair Stamp; drops 3 Judge, 2 Battle Cage, 2 Hilda, Budew, Neo Upper Energy, Night Stretcher, Premium Power Pro, Psyduck, Team Rocket's Petrel |
| `dragapult` | `main` | — |
| | `dragapult-blaziken` | Adds 2 Blaziken ex, 2 Judge, 2 Rare Candy, 2 Team Rocket's Watchtower, 2 Torchic, Chi-Yu, Combusken, Dawn, Lillie's Clefairy ex; drops 4 Crushing Hammer, 2 Risky Ruins, Budew, Darkness Energy, Dragapult ex, Dudunsparce, Dunsparce, Night Stretcher, Rosa's Encouragement, Special Red Card |
| | `dragapult-dudunsparce` | Adds Dudunsparce ex, Dunsparce, Judge, Shaymin, Ultra Ball; drops 4 Crushing Hammer, Special Red Card |
| | `dragapult-dusknoir` | Adds 2 Dusclops, 2 Duskull, Area Zero Underdepths, Dawn, Dusknoir, Fire Energy, Jamming Tower, Judge, Moltres, Patrat, Psychic Energy, Shaymin; drops 4 Crushing Hammer, 3 Darkness Energy, 2 Munkidori, 2 Risky Ruins, Dudunsparce, Dunsparce, Rosa's Encouragement |
| `festival-lead` | `main` | — |
| | `dipplin-seaking` | Adds 4 Mist Energy, 2 Goldeen, 2 Seaking, Brave Bangle, Gladion's Final Battle, Grookey, Psyduck, Tool Scrapper, Ultra Ball; drops 2 Applin, 2 Dipplin, 2 Grass Energy, Boss's Orders, Forest of Vitality, Growing Grass Energy, Kieran, Night Stretcher, Rabsca, Rellor, Switch |
| | `flead1` | Adds Growing Grass Energy, Lana's Aid, Tool Scrapper; drops Air Balloon, Grass Energy, Sacred Ash |
| | `seaking` | Adds 4 Mist Energy, 3 Seaking, 2 Gladion's Final Battle, 2 Goldeen, Brave Bangle, Grookey, Psyduck, Tool Scrapper, Ultra Ball; drops 4 Applin, 3 Dipplin, 2 Growing Grass Energy, Boss's Orders, Forest of Vitality, Grass Energy, Kieran, Rabsca, Rellor, Switch |
| `hide-n-sneak` | `main` | — |
| | `hide-n-sneak-drakloak` | Adds 2 Drakloak, 2 Dreepy, 2 Naveen, 2 Shuppet, Black Belt's Training, Fezandipiti ex, Lana's Aid, Prime Catcher, Psychic Energy, Shaymin; drops 4 Poltchageist, 2 Explorer's Guidance, 2 Night Stretcher, 2 Sinistcha, Dunsparce, Legacy Energy, Lillie's Clefairy ex, Lillie's Determination |
| | `hide-n-sneak-patrat` | Adds Dudunsparce ex, Hilda, Jamming Tower, Patrat, Psychic Energy, Shaymin, Shuppet; drops 2 Poltchageist, Black Belt's Training, Explorer's Guidance, Gwynn, Lillie's Clefairy ex, Prism Tower |
| | `hide-n-sneak-spiritomb` | Adds 3 Psychic Energy, 2 Brave Bangle, 2 Hilda, 2 Shuppet, 2 Sinistcha, 2 Spiritomb, Brilliant Blender, Buddy-Buddy Poffin, Patrat; drops 2 Explorer's Guidance, 2 Night Stretcher, 2 Telepathic Psychic Energy, Black Belt's Training, Bloodmoon Ursaluna ex, Boss's Orders, Dunsparce, Gwynn, Latias ex, Legacy Energy, Lillie's Determination, Poké Pad, Prism Tower |
| | `hide-n-sneak-yveltal` | Adds Dudunsparce ex, Explorer's Guidance, Maximum Belt, Night Stretcher, Psychic Energy, Shuppet, Yveltal; drops Banette, Black Belt's Training, Dunsparce, Gwynn, Legacy Energy, Poltchageist, Sinistcha |
| `hops-trevenant` | `main` | — |
| | `hops-trevenant-bloodmoon` | Adds Bloodmoon Ursaluna ex, Fezandipiti ex, Mist Energy, Tool Scrapper, Ultra Ball; drops 2 Team Rocket's Petrel, Air Balloon, Genesect, Poké Pad |
| | `hops-trevenant-psyduck` | Adds Colress's Tenacity, Hilda, Mist Energy, Patrat, Psyduck, Ultra Ball; drops Air Balloon, Genesect, Hop's Dubwool, Hop's Wooloo, Hop's Zacian ex, Special Red Card |
| `hydrapple` | `main` | — |
| | `hydrapple1` | Adds 2 Poké Pad, Briar, Dawn, Lana's Aid, Team Rocket's Petrel, Ultra Ball; drops 3 Grass Energy, Boss's Orders, Iris's Fighting Spirit, Night Stretcher, Tera Orb |
| | `hydrapple2` | Adds Briar, Ciphermaniac's Codebreaking, Dawn, Forest of Vitality, Lana's Aid, Meowth ex, Poké Pad; drops 3 Grass Energy, Boss's Orders, Iris's Fighting Spirit, Night Stretcher, Tera Orb |
| `marnies-grimsnarl` | `main` | — |
| | `grimsnarl1` | Adds Marnie's Impidimp, Pokégear 3.0, Spikemuth Gym; drops Energy Switch, Shaymin, Team Rocket's Petrel |
| | `grimsnarl2` | Adds Buddy-Buddy Poffin, Gwynn, Night Stretcher, Rare Candy, Spikemuth Gym, Tatsugiri; drops 2 Team Rocket's Petrel, Budew, Froslass, Marnie's Morgrem, Snorunt |
| `mega-absol` | `main` | — |
| | `mega-absol1` | Adds 4 Transformation Tome, 2 Mega Kangaskhan ex, 2 Mist Energy, 2 Prism Tower, Bloodmoon Ursaluna ex, Fezandipiti ex, Fighting Energy, Ultra Ball, Yveltal; drops 2 Jumbo Ice Cream, 2 Pokégear 3.0, 2 Psychic Energy, 2 Team Rocket's Watchtower, Cyrano, Darkness Energy, Energy Switch, Lillie's Determination, Munkidori, Special Red Card, Xerosic's Machinations |
| | `mega-absol2` | Adds 4 Transformation Tome, 2 Fire Energy, 2 Mega Kangaskhan ex, 2 Prism Tower, Bloodmoon Ursaluna ex, Brock's Scouting, Fezandipiti ex, Lisia's Appeal, Moltres, Night Stretcher, Ultra Ball, Yveltal; drops 4 Pokégear 3.0, 2 Energy Switch, 2 Jumbo Ice Cream, 2 Psychic Energy, Cornerstone Mask Ogerpon ex, Cyrano, Fighting Energy, Lillie's Determination, Munkidori, Special Red Card, Team Rocket's Watchtower, Xerosic's Machinations |
| `mega-excadrill` | `main` | — |
| | `mega-excadrill-boss` | Adds 4 Judge, 3 Buddy-Buddy Poffin, 2 Pokégear 3.0, Drilbur, Jumbo Ice Cream, Kieran, Mega Skarmory ex, Switch, Team Rocket's Watchtower; drops 4 Team Rocket's Transceiver, 3 Boss's Orders, 3 Special Red Card, Fezandipiti ex, Gravity Mountain, Jamming Tower, Metagross, Shaymin |
| | `mega-excadrill-skarmory` | The same cards in other printings |
| `mega-greninja` | `main` | — |
| | `mega-greninja-kangaskan` | Adds 3 Mega Kangaskhan ex, 3 Water Energy, 2 Latias ex, 2 Talonflame ex, 2 Ultra Ball, Frogadier, Greninja ex, Lillie's Determination, Mega Greninja ex, Mega Starmie ex, Meowth ex, Rare Candy, Staryu, Surfing Beach; drops 3 Poké Pad, 2 Air Balloon, 2 Dawn, 2 Dudunsparce, 2 Dunsparce, 2 Snorunt, 2 Switch, Buddy-Buddy Poffin, Budew, Energy Retrieval, Lana's Aid, Mega Froslass ex, Psyduck |
| | `mega-greninja-zoroark` | Adds 4 N's Zoroark ex, 3 N's Zorua, 2 Ultra Ball, AZ's Tranquility, Budew, Ciphermaniac's Codebreaking, Energy Retrieval, Judge, Lillie's Determination, Mega Greninja ex, Patrat, Wally's Compassion; drops 2 Dawn, 2 Dudunsparce, 2 Dunsparce, 2 Hilda, 2 Ignition Energy, 2 Snorunt, 2 Switch, Greninja ex, Mega Froslass ex, Psyduck, Rare Candy |
| `mega-lopunny` | `main` | — |
| | `mega-lopunny-dusknoir` | Adds 4 Switch, 3 Dusknoir, 3 Duskull, 3 Rare Candy, 2 Bronzong, 2 Bronzor, 2 Dusclops, 2 Jamming Tower, 2 Latias ex, 2 Mega Kangaskhan ex, Bloodmoon Ursaluna ex, Hilda, Meowth ex, Psychic Energy, Salvatore, Telepathic Psychic Energy, Ultra Ball; drops 4 Battle Cage, 4 Buddy-Buddy Poffin, 4 Dunsparce, 4 Mist Energy, 3 Dudunsparce, 2 Air Balloon, 2 Night Stretcher, 2 Pokégear 3.0, Dudunsparce ex, Fan Rotom, Judge, Lillie's Clefairy ex, Mew ex, Shaymin, Wally's Compassion |
| | `mega-lopunny-mega-frostlass` | Adds 3 Bubbly Water Energy, 2 Mega Froslass ex, 2 Snorunt, Air Balloon, Fan Rotom, Hero's Cape, Pokégear 3.0, Psyduck, Wally's Compassion; drops 3 Telepathic Psychic Energy, 2 Mew ex, Battle Cage, Dunsparce, Enriching Energy, Judge, Lillie's Clefairy ex, Night Stretcher, Shaymin, Special Red Card |
| `mega-lucario` | `main` | — |
| | `mega-lucario-dudunsparce` | Adds 4 Buddy-Buddy Poffin, Boss's Orders, Dudunsparce, Dudunsparce ex, Dunsparce, Hero's Cape, Wally's Compassion; drops Air Balloon, Ciphermaniac's Codebreaking, Cornerstone Mask Ogerpon ex, Fighting Energy, Hariyama, Judge, Makuhita, Poké Pad, Team Rocket's Watchtower, Unfair Stamp |
| | `mega-lucario-gennesect` | Adds 2 Fighting Energy, Air Balloon, Genesect, Hariyama, Makuhita, Secret Box, Shaymin, Ultra Ball; drops 2 Rocky Fighting Energy, Ciphermaniac's Codebreaking, Cornerstone Mask Ogerpon ex, Dudunsparce, Dunsparce, Night Stretcher, Team Rocket's Watchtower, Unfair Stamp |
| `mega-rayquaza` | `main` | — |
| | `mega-rayquaza-jolteon` | Adds 3 Area Zero Underdepths, 3 Glass Trumpet, 2 Eevee ex, Ciphermaniac's Codebreaking, Jolteon ex, Lightning Energy, Mega Rayquaza ex, Meowth ex, Night Stretcher, Special Red Card, Unfair Stamp; drops 4 Energy Switch, 3 Fire Energy, 2 Judge, 2 Lillie's Determination, Ethan's Ho-Oh ex, Hero's Cape, Iron Thorns ex, Reshiram ex, Switch |
| | `mega-rayquaza-pure` | Adds Blowtorch, Boss's Orders, Meowth ex, Special Red Card; drops Judge, Lillie's Determination, Reshiram ex, Switch |
| `mega-starmie` | `main` | — |
| | `mega-starmie-dusknoir` | Adds 3 Duskull, 3 Pokégear 3.0, 2 Dusclops, Dusknoir, Fezandipiti ex, Ignition Energy, Judge, Mew ex, Night Stretcher, Patrat, Special Red Card, Staryu, Switch; drops 3 Darkness Energy, 3 Munkidori, 2 Crispin, 2 Froslass, 2 Lucian, Poké Pad, Risky Ruins, Salvatore, Snorunt, Ultra Ball, Yveltal |
| | `mega-starmie-mew` | Adds 4 Pokégear 3.0, 3 Mew ex, 3 Salvatore, 3 Wally's Compassion, 2 Bubbly Water Energy, 2 Staryu, 2 Surfing Beach, 2 Water Energy, Ignition Energy, Meowth ex, Snorunt, Zinnia's Trust; drops 4 Poké Pad, 3 Darkness Energy, 3 Munkidori, 3 Risky Ruins, 2 Crispin, 2 Froslass, 2 Lillie's Determination, 2 Night Stretcher, Budew, Hilda, Lucian, Yveltal |
| `mega-venusaur` | `main` | — |
| | `mega-venusaur-baby-teal-mask` | The same cards in other printings |
| | `mega-venusaur-tapu-bulu` | Adds 6 Grass Energy, 3 Tera Orb, Air Balloon, Celebi, Night Stretcher, Regigigas, Scoop Up Cyclone, Tapu Bulu; drops 2 Bayleef, 2 Chikorita, 2 Meganium, 2 Poké Pad, Dawn, Forest of Vitality, Genesect, Max Rod, Mega Meganium ex, Special Red Card, Teal Mask Ogerpon |
| `mew-box` | `main` | — |
| | `mew-box-chi-yu` | Adds Lillie's Determination, Night Stretcher, Poké Ball, Wellspring Mask Ogerpon ex; drops 2 Dusk Ball, Fighting Energy, Koraidon ex |
| | `mew-box-iron-crown` | Adds Chien-Pao; drops Chi-Yu |
| `ns-zoroark` | `main` | — |
| | `zoroark-anti-pult` | Adds 2 Judge, 2 Team Rocket's Watchtower, 2 Ultra Ball, Darkness Energy, Gravity Mountain, Munkidori, N's PP Up, Pecharunt ex, Poké Pad; drops 4 Transformation Tome, Cyrano, Janine's Secret Art, N's Castle, N's Darmanitan, N's Darumaka, N's Reshiram, Purrloin, Yveltal |
| | `zoroark-kangaskan` | Adds 3 Mega Kangaskhan ex, Cyrano, Darkness Energy, Pecharunt ex; drops Budew, Janine's Secret Art, Meowth ex, N's Reshiram, Night Stretcher, Purrloin |
| | `zoroark-pure` | Adds 2 Team Rocket's Watchtower, 2 Ultra Ball, Darkness Energy, Gravity Mountain, Judge, Munkidori, N's PP Up, Pecharunt ex, Poké Pad; drops 4 Transformation Tome, Cyrano, N's Castle, N's Darmanitan, N's Darumaka, N's Reshiram, Purrloin, Yveltal |
| | `zoroark-reshiram` | Adds 2 Team Rocket's Watchtower, 2 Ultra Ball, Darkness Energy, Gravity Mountain, Judge, Munkidori, Poké Pad; drops 4 Transformation Tome, N's Castle, N's Darmanitan, N's Darumaka, Purrloin, Yveltal |
| `rockets-honchcrow` | `main` | — |
| | `honchcrow1` | Adds Brave Bangle; drops Ultra Ball |
| | `honchcrow2` | Adds Aarune, Lucky Helmet, Poké Pad; drops Brave Bangle, Night Stretcher, Ultra Ball |
| `rockets-mewtwo` | `main` | — |
| | `rockets-mewtwo-zapdos` | Adds Lightning Energy, Maximum Belt, Psychic Energy, Shaymin, Team Rocket's Archer, Team Rocket's Factory, Team Rocket's Proton, Team Rocket's Sneasel, Team Rocket's Watchtower, Team Rocket's Wobbuffet, Team Rocket's Zapdos; drops 2 Lillie's Determination, 2 Lucky Helmet, 2 Poké Pad, Buddy-Buddy Poffin, Energy Search, Secret Box, Team Rocket's Ariana, Team Rocket's Mimikyu |
| | `rockets-mewtwo1` | Adds Bug Catching Set, Grass Energy, Hero's Cape, Lillie's Determination, Prism Tower, Team Rocket's Sneasel, Team Rocket's Wobbuffet; drops 2 Poké Pad, Buddy-Buddy Poffin, Energy Search, Lucky Helmet, Secret Box, Team Rocket's Factory |
| `slowking` | `main` | — |
| | `slowking-mew` | Adds 2 Darkness Energy, 2 Night Stretcher, Crispin, Drapion, Mew ex, Munkidori; drops Boomerang Energy, Ciphermaniac's Codebreaking, Poké Pad, Psychic Energy, Sacred Ash, Slowpoke, Surfer, Wondrous Patch |
| | `slowking-tech` | The same cards in other printings |
| `stevens-metagross` | `main` | — |
| | `stevens-metagross-mew` | Adds 4 Team Rocket's Transceiver, 2 Mew ex, 2 Ultra Ball, Fezandipiti ex, Frillish, Precious Trolley, Regigigas, Special Red Card, Team Rocket's Factory, Team Rocket's Mewtwo ex, Team Rocket's Petrel, Unown; drops 3 Buddy-Buddy Poffin, 2 Brock's Scouting, Battle Cage, Boss's Orders, Dialga, Empoleon ex, Full Metal Lab, Hero's Cape, Lillie's Determination, Mega Mawile ex, Metal Energy, Night Stretcher, Piplup, Rare Candy |
| | `stevens-metagross-slop` | Adds 4 Judge, 4 Team Rocket's Transceiver, Budew, Deoxys, Drilbur, Jirachi ex, Mega Excadrill ex, Precious Trolley, Team Rocket's Petrel, Ultra Ball; drops 2 Brock's Scouting, 2 Buddy-Buddy Poffin, 2 Metal Energy, Battle Cage, Boss's Orders, Dialga, Empoleon ex, Full Metal Lab, Genesect ex, Hero's Cape, Mega Mawile ex, Piplup, Rare Candy |
| `talonflame-dusknoir` | `main` | — |
| | `talonflame-dusknoir-heavy` | Adds 2 Dawn, Buddy-Buddy Poffin, Cyrano, Dusknoir, Gravity Mountain, Hilda, Latias ex; drops 2 Lillie's Determination, Black Belt's Training, Boss's Orders, Fezandipiti ex, Jamming Tower, Night Stretcher, Special Red Card |
| | `talonflame-dusknoir-prime-catcher` | Adds Ciphermaniac's Codebreaking, Cyrano, Jumbo Ice Cream, Latias ex, Nighttime Mine, Prime Catcher, Rare Candy; drops 2 Lillie's Determination, Black Belt's Training, Boss's Orders, Jamming Tower, Neo Upper Energy, Night Stretcher |

## Adding a list

1. Save it as `data/archetypes/<archetype>/<variant>.txt`. A new archetype is a new folder.
2. Run `pokebot-import data/decks data/archetypes`. Each list must be legal, and every card in it
   must have its effects written: `ArchetypeLibrary::load` rejects the library otherwise.
3. Add a row to the table above.
