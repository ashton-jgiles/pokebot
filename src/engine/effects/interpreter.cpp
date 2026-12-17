#include <algorithm>
#include <limits>
#include <stdexcept>
#include <vector>

#include "engine/engine.hpp"
#include "engine/internal.hpp"

namespace pokebot {

    namespace detail {

        namespace {

            using CardZone = FixedVector<CardIndex, kDeckSize>;

            const Program& program_of(const GameState& game, const ProgramRef& ref) {
                const CardDef& def = game.def(ref.card);
                switch (ref.kind) {
                    case ProgramKind::Attack:
                        return def.attacks[ref.index].program;
                    case ProgramKind::Trainer:
                        return def.program;
                    case ProgramKind::Ability:
                        return def.abilities[ref.index].program;
                }
                throw std::logic_error("program_of: unknown program kind");
            }

            const Step& current_step(const GameState& game) {
                const EffectRun& run = game.effects.back();
                return program_of(game, run.program)[run.pc];
            }

            int player_on(Side side, int you) {
                return side == Side::Opponent ? opponent_of(you) : you;
            }

            FixedVector<int, kPlayers> players_on(Side side, int you) {
                FixedVector<int, kPlayers> players;
                if (side != Side::Opponent) {
                    players.push_back(you);
                }
                if (side != Side::You) {
                    players.push_back(opponent_of(you));
                }
                return players;
            }

            const CardZone* zone_of(const GameState& game, const EffectRun& run, Zone zone) {
                const PlayerState& p = game.player(run.who.player);
                switch (zone) {
                    case Zone::Deck:
                        return &p.deck;
                    case Zone::Hand:
                        return &p.hand;
                    case Zone::Discard:
                        return &p.discard;
                    case Zone::AttachedEnergy: {
                        const PokemonInPlay* self = find_pokemon(game, run.who.self);
                        return self != nullptr ? &self->energy : nullptr;
                    }
                    case Zone::Bench:
                        return nullptr;
                    case Zone::DeckTop:
                        return &p.deck;
                    case Zone::YourAttachedEnergy:
                        return nullptr; // spread over several Pokemon; see choosable and take_card
                    case Zone::InPlay:
                        return nullptr;
                    case Zone::TargetEnergy: {
                        const PokemonInPlay* target = run.target_index < run.targets.size() ? find_pokemon(game, run.targets[run.target_index]) : nullptr;
                        return target != nullptr ? &target->energy : nullptr;
                    }
                    case Zone::ChosenEnergy: {
                        const PokemonInPlay* chosen = run.chosen_pokemon == kNoCard ? nullptr : find_pokemon(game, run.chosen_pokemon);
                        return chosen != nullptr ? &chosen->energy : nullptr;
                    }
                    case Zone::OpponentHand:
                        return &game.player(opponent_of(run.who.player)).hand;
                    case Zone::OpponentDiscard:
                        return &game.player(opponent_of(run.who.player)).discard;
                    case Zone::DiscardTop:
                    case Zone::Active:
                    case Zone::Self:
                    case Zone::TargetEvolution:
                    case Zone::DeckBottom:
                    case Zone::Subject:
                    case Zone::ToolsInPlay:
                    case Zone::TargetAttached:
                    case Zone::LeastHpInPlay:
                        return nullptr;
                }
                return nullptr;
            }

            CardZone* zone_of(GameState& game, const EffectRun& run, Zone zone) {
                return const_cast<CardZone*>(zone_of(static_cast<const GameState&>(game), run, zone));
            }

            bool fits(const Step& step, const CardDef& def) {
                if (step.to == Zone::Bench && (!def.plays_as_pokemon() || (def.stage != Stage::Basic && !step.any_stage) || !def.only_swapped_in.empty())) {
                    return false;
                }
                return matches(step.filter, def);
            }

            // A card with only_swapped_in comes into play only through that one Ability's swap_in.
            bool swap_allowed(const GameState& game, const EffectRun& run, CardIndex card) {
                const std::string& only = game.def(card).only_swapped_in;
                if (only.empty()) {
                    return true;
                }
                if (run.program.kind != ProgramKind::Ability) {
                    return false;
                }
                const CardDef& owner = game.def(run.program.card);
                return owner.name + "'s " + owner.abilities[run.program.index].name == only;
            }

            bool named_like_opponents(const GameState& game, const EffectRun& run, const CardDef& def) {
                const PlayerState& opponent = game.player(opponent_of(run.who.player));
                for (const Slot slot : in_play_slots(opponent)) {
                    if (game.def(pokemon_at(opponent, slot).top()).name == def.name) {
                        return true;
                    }
                }
                return false;
            }

            bool shares_self_energy_type(const GameState& game, const EffectRun& run, const CardDef& def) {
                const PokemonInPlay* self = find_pokemon(game, run.who.self);
                if (self == nullptr || def.kind != CardKind::Pokemon) {
                    return false;
                }
                for (const CardIndex card : self->energy) {
                    const CardDef& energy = game.def(card);
                    if (energy.energy_kind != EnergyKind::Basic) {
                        continue;
                    }
                    for (const EnergyType type : energy.provides) {
                        if (std::find(def.types.begin(), def.types.end(), type) != def.types.end()) {
                            return true;
                        }
                    }
                }
                return false;
            }

            bool holds_energy(const EffectRun& run, const Step& step, const PokemonInPlay& pokemon, Slot slot) {
                switch (step.holder) {
                    case Zone::Bench:
                        return slot != kActiveSlot;
                    case Zone::Self:
                        return pokemon.id() == run.who.self;
                    case Zone::Subject:
                        return pokemon.id() == run.subject;
                    default:
                        return !(step.exclude_self && pokemon.id() == run.who.self);
                }
            }

            bool evolves_now(const GameState& game, const PokemonInPlay& pokemon, CardIndex card, bool early) {
                return early ? rules::evolves_into(game, pokemon, card) && !pokemon.stack.full() : rules::can_evolve_into(game, pokemon, card);
            }

            bool same_type(const CardDef& a, const CardDef& b) {
                return !a.provides.empty() && !b.provides.empty() && a.provides.front() == b.provides.front();
            }

            std::vector<CardIndex> choosable_any_type(const GameState& game, const EffectRun& run, const Step& step);

            std::vector<CardIndex> choosable(const GameState& game, const EffectRun& run, const Step& step) {
                std::vector<CardIndex> cards = choosable_any_type(game, run, step);
                if (step.different_types || step.per_type > 0) {
                    const long most = step.different_types ? 1 : step.per_type;
                    std::erase_if(cards, [&](CardIndex card) {
                        return std::count_if(run.chosen.begin(), run.chosen.end(), [&](CardIndex taken) { return same_type(game.def(taken), game.def(card)); }) >= most;
                    });
                }
                if (step.other_types) {
                    std::erase_if(cards, [&](CardIndex card) {
                        const CardDef& def = game.def(card);
                        return run.moved_types == 0 || def.provides.empty() || (run.moved_types & (1U << static_cast<unsigned>(def.provides.front()))) != 0;
                    });
                }
                if (step.different_kinds) {
                    std::erase_if(cards, [&](CardIndex card) {
                        return std::any_of(run.chosen.begin(), run.chosen.end(), [&](CardIndex taken) { return game.def(taken).kind == game.def(card).kind; });
                    });
                }
                if (step.opponent_names || step.self_energy_types) {
                    std::erase_if(cards, [&](CardIndex card) {
                        return (step.opponent_names && !named_like_opponents(game, run, game.def(card))) ||
                               (step.self_energy_types && !shares_self_energy_type(game, run, game.def(card)));
                    });
                }
                return cards;
            }

            std::vector<CardIndex> choosable_any_type(const GameState& game, const EffectRun& run, const Step& step) {
                std::vector<CardIndex> cards;
                if (step.from == Zone::DeckTop) {
                    const auto& deck = game.player(player_on(step.side, run.who.player)).deck;
                    const std::size_t look = std::min<std::size_t>(static_cast<std::size_t>(step.amount), deck.size());
                    const std::size_t first = step.from_bottom ? 0 : deck.size() - look;
                    for (std::size_t i = first; i < first + look; ++i) {
                        if (!run.chosen.contains(deck[i]) && fits(step, game.def(deck[i]))) {
                            cards.push_back(deck[i]);
                        }
                    }
                    return cards;
                }
                if (step.from == Zone::TargetAttached) {
                    const PokemonInPlay* target = run.target_index < run.targets.size() ? find_pokemon(game, run.targets[run.target_index]) : nullptr;
                    if (target == nullptr) {
                        return cards;
                    }
                    for (const CardIndex tool : {target->tool, target->tool2}) {
                        if (tool != kNoCard && !run.chosen.contains(tool) && fits(step, game.def(tool))) {
                            cards.push_back(tool);
                        }
                    }
                    for (const CardIndex card : target->energy) {
                        if (!run.chosen.contains(card) && fits(step, game.def(card))) {
                            cards.push_back(card);
                        }
                    }
                    return cards;
                }
                if (step.from == Zone::LeastHpInPlay) {
                    const rules::Passives passives = rules::passives_in_play(game);
                    int least = 0;
                    std::vector<CardIndex> found;
                    for (int player = 0; player < kPlayers; ++player) {
                        const PlayerState& p = game.player(player);
                        for (const Slot slot : in_play_slots(p)) {
                            const PokemonInPlay& pokemon = pokemon_at(p, slot);
                            if (step.exclude_self && pokemon.id() == run.who.self) {
                                continue;
                            }
                            const int left = rules::remaining_hp(game, passives, pokemon);
                            if (found.empty() || left < least) {
                                found.clear();
                                least = left;
                            }
                            if (left == least) {
                                found.push_back(pokemon.id());
                            }
                        }
                    }
                    for (const CardIndex id : found) {
                        if (!run.chosen.contains(id)) {
                            cards.push_back(id);
                        }
                    }
                    return cards;
                }
                if (step.from == Zone::ToolsInPlay) {
                    for (int player : {static_cast<int>(run.who.player), opponent_of(run.who.player)}) {
                        const PlayerState& p = game.player(player);
                        for (const Slot slot : in_play_slots(p)) {
                            for (const CardIndex tool : {pokemon_at(p, slot).tool, pokemon_at(p, slot).tool2}) {
                                if (tool != kNoCard && !run.chosen.contains(tool) && fits(step, game.def(tool))) {
                                    cards.push_back(tool);
                                }
                            }
                        }
                    }
                    return cards;
                }
                if (step.from == Zone::YourAttachedEnergy) {
                    const PlayerState& p = game.player(run.who.player);
                    for (const Slot slot : in_play_slots(p)) {
                        if (!holds_energy(run, step, pokemon_at(p, slot), slot)) {
                            continue;
                        }
                        for (const CardIndex card : pokemon_at(p, slot).energy) {
                            if (!run.chosen.contains(card) && fits(step, game.def(card))) {
                                cards.push_back(card);
                            }
                        }
                    }
                    return cards;
                }
                const CardZone* zone = zone_of(game, run, step.from);
                if (zone == nullptr) {
                    return cards;
                }
                const PokemonInPlay* evolving = nullptr;
                if (step.to == Zone::TargetEvolution) {
                    evolving = run.target_index < run.targets.size() ? find_pokemon(game, run.targets[run.target_index]) : nullptr;
                    if (evolving == nullptr) {
                        return cards;
                    }
                }
                const Program& program = program_of(game, run.program);
                const bool swapping = run.pc + 1U < program.size() && program[run.pc + 1U].op == Op::SwapIn;
                const PokemonInPlay* self = find_pokemon(game, run.who.self);
                const bool tool_taken = step.to == Zone::AttachedEnergy && (self == nullptr || !rules::can_attach_tool(game, *self));
                const bool leaves_discard = step.from == Zone::Discard &&
                                            (step.to == Zone::Hand || step.to == Zone::Deck || step.to == Zone::DeckTop || step.to == Zone::DeckBottom);
                for (const CardIndex card : *zone) {
                    if (!run.chosen.contains(card) && fits(step, game.def(card)) && (evolving == nullptr || evolves_now(game, *evolving, card, step.early)) &&
                        !(leaves_discard && game.def(card).stays_in_discard) && !(tool_taken && game.def(card).trainer_kind == TrainerKind::Tool) &&
                        (!swapping || swap_allowed(game, run, card))) {
                        cards.push_back(card);
                    }
                }
                return cards;
            }

            // How many cards this step may choose: no more than match, and no more than fit on the Bench.
            std::size_t choice_limit(const GameState& game, const EffectRun& run, const Step& step) {
                std::size_t limit = std::min<std::size_t>(step.max, choosable(game, run, step).size());
                if (step.to == Zone::TargetEnergy && zone_of(game, run, Zone::TargetEnergy) == nullptr) {
                    return 0;
                }
                if (step.to == Zone::Bench) {
                    const int player = step.from == Zone::OpponentHand ? opponent_of(run.who.player) : player_on(step.side, run.who.player);
                    const std::size_t bench = game.player(player).bench.size();
                    const std::size_t size = rules::bench_size(game, player);
                    limit = std::min(limit, size > bench ? size - bench : 0);
                }
                return limit;
            }

            void ask(GameState& game, const EffectRun& run, DecisionKind kind, std::size_t max, std::size_t min) {
                game.pending.push_back(Decision{kind, run.who.player, static_cast<std::uint8_t>(max), static_cast<std::uint8_t>(min)});
            }

            int count_value(const GameState& game, const EffectRun& run, const Count& count, const PokemonInPlay* target = nullptr);

            bool remove_from_play(GameState& game, CardIndex id, PokemonInPlay& out) {
                PlayerState& p = game.player(owner_of(id));
                if (p.active && p.active->id() == id) {
                    out = *p.active;
                    p.active.reset();
                    end_effects_on(game, out.id());
                    return true;
                }
                for (std::size_t i = 0; i < p.bench.size(); ++i) {
                    if (p.bench[i].id() == id) {
                        out = p.bench[i];
                        p.bench.erase_at(i);
                        end_effects_on(game, out.id());
                        return true;
                    }
                }
                return false;
            }

            void remove_to_deck(GameState& game, CardIndex id) {
                PokemonInPlay pokemon;
                if (!remove_from_play(game, id, pokemon)) {
                    return;
                }
                PlayerState& p = game.player(owner_of(id));
                for (const CardIndex card : pokemon.stack) {
                    p.deck.push_back(card);
                }
                for (const CardIndex card : pokemon.energy) {
                    p.deck.push_back(card);
                }
                if (pokemon.tool != kNoCard) {
                    p.deck.push_back(pokemon.tool);
                }
                if (pokemon.tool2 != kNoCard) {
                    p.deck.push_back(pokemon.tool2);
                }
                shuffle_deck(game, owner_of(id));
            }

            // The top `look` cards that weren't taken go to the bottom of the deck, in the same order.
            void rest_to_bottom(GameState& game, const EffectRun& run, const Step& step) {
                auto& deck = game.player(run.who.player).deck;
                const int left = step.max > 0 ? step.max : std::max(0, step.amount - run.value);
                const std::size_t rest = std::min<std::size_t>(static_cast<std::size_t>(left), deck.size());
                CardZone reordered;
                for (std::size_t i = deck.size() - rest; i < deck.size(); ++i) {
                    reordered.push_back(deck[i]);
                }
                for (std::size_t i = rest; i > 1 && step.each; --i) {
                    std::swap(reordered[i - 1], reordered[game.rng.below(static_cast<std::uint32_t>(i))]);
                }
                for (std::size_t i = 0; i < rest && step.each; ++i) {
                    for (CardSet& located : game.knowledge.located) {
                        located.erase(reordered[i]);
                    }
                }
                for (std::size_t i = 0; i + rest < deck.size(); ++i) {
                    reordered.push_back(deck[i]);
                }
                deck = reordered;
            }

            FixedVector<Slot, kMaxBenchSize + 1> counter_sources(const GameState& game, const EffectRun& run, const Step& step) {
                FixedVector<Slot, kMaxBenchSize + 1> slots;
                if (rules::counter_moves_blocked(game)) {
                    return slots;
                }
                const PlayerState& p = game.player(player_on(step.side, run.who.player));
                for (const Slot slot : in_play_slots(p)) {
                    const PokemonInPlay& pokemon = pokemon_at(p, slot);
                    if (pokemon.damage_counters > 0 && !(step.from == Zone::Bench && slot == kActiveSlot) && matches_pokemon(game, step.filter, pokemon)) {
                        slots.push_back(slot);
                    }
                }
                return slots;
            }

            FixedVector<Slot, kMaxBenchSize + 1> damaged_slots(const GameState& game, int player) {
                FixedVector<Slot, kMaxBenchSize + 1> slots;
                const PlayerState& p = game.player(player);
                for (const Slot slot : in_play_slots(p)) {
                    if (pokemon_at(p, slot).damage_counters > 0) {
                        slots.push_back(slot);
                    }
                }
                return slots;
            }

            void move_counters(GameState& game, const EffectRun& run, const Step& step) {
                PokemonInPlay* from = run.chosen_pokemon == kNoCard ? nullptr : find_pokemon(game, run.chosen_pokemon);
                PokemonInPlay* to = run.targets.empty() ? nullptr : find_pokemon(game, run.targets[0]);
                if (from == nullptr || to == nullptr) {
                    return;
                }
                const int moved = std::min<int>(step.max, from->damage_counters);
                from->damage_counters = static_cast<std::uint16_t>(from->damage_counters - moved);
                to->damage_counters = static_cast<std::uint16_t>(to->damage_counters + moved);
            }

            // "This Pokemon" moves from the Bench into the Active Spot; the old Active goes to the Bench.
            void switch_to_active(GameState& game, const EffectRun& run) {
                PlayerState& p = game.player(run.who.player);
                if (!p.active || p.active->id() == run.who.self) {
                    return;
                }
                for (PokemonInPlay& benched : p.bench) {
                    if (benched.id() == run.who.self) {
                        const CardIndex leaving = p.active->id();
                        std::swap(*p.active, benched);
                        p.active->promoted_turn = game.turn;
                        clear_special_conditions(benched);
                        end_effects_on(game, benched.id());
                        raise(game, Event{EventKind::MovedToBench, run.who.player, leaving, kNoCard});
                        raise(game, Event{EventKind::Promoted, run.who.player, run.who.self, kNoCard});
                        return;
                    }
                }
            }

            // Your other Pokemon: anywhere in play except the targets (where something is being moved from).
            FixedVector<Slot, kMaxBenchSize + 1> destinations(const GameState& game, const EffectRun& run, const Step& step) {
                FixedVector<Slot, kMaxBenchSize + 1> slots;
                const PlayerState& p = game.player(player_on(step.side, run.who.player));
                for (const Slot slot : in_play_slots(p)) {
                    if (step.from == Zone::Subject && pokemon_at(p, slot).id() != run.subject) {
                        continue;
                    }
                    if (step.from == Zone::Bench && (slot == kActiveSlot || pokemon_at(p, slot).id() == run.who.self)) {
                        continue;
                    }
                    if ((step.from == Zone::Active && slot != kActiveSlot) || (step.from == Zone::Self && pokemon_at(p, slot).id() != run.who.self)) {
                        continue;
                    }
                    if (step.keep_targets || !run.targets.contains(pokemon_at(p, slot).id())) {
                        slots.push_back(slot);
                    }
                }
                return slots;
            }

            // Cards always go to their owner's hand, deck or discard pile, even when the effect is the opponent's.
            CardZone* owner_zone(GameState& game, const EffectRun& run, Zone zone, CardIndex card) {
                PlayerState& owner = game.player(owner_of(card));
                switch (zone) {
                    case Zone::Hand:
                        return &owner.hand;
                    case Zone::Discard:
                        return &owner.discard;
                    case Zone::Deck:
                    case Zone::DeckTop:
                    case Zone::DeckBottom:
                        return &owner.deck;
                    default:
                        return zone_of(game, run, zone);
                }
            }

            // The slots of that side's Pokemon this step may choose: on the Bench, or anywhere in play.
            rules::EffectSource source_of(const GameState& game, const EffectRun& run) {
                if (run.as_attack) {
                    return rules::EffectSource::Attack;
                }
                switch (run.program.kind) {
                    case ProgramKind::Attack:
                        return rules::EffectSource::Attack;
                    case ProgramKind::Ability:
                        return rules::EffectSource::Ability;
                    case ProgramKind::Trainer:
                        break;
                }
                const CardDef& def = game.def(run.who.source);
                if (def.kind == CardKind::Trainer && def.trainer_kind == TrainerKind::Supporter) {
                    return rules::EffectSource::Supporter;
                }
                if (def.kind == CardKind::Trainer && def.trainer_kind == TrainerKind::Item) {
                    return rules::EffectSource::Item;
                }
                return rules::EffectSource::Other;
            }

            // Ferrothorn: a card the opponent's effect discarded from its owner's deck.
            void deck_discarded(GameState& game, const EffectRun& run, CardIndex card) {
                if (source_of(game, run) != rules::EffectSource::Other) {
                    discarded_from_deck(game, run.who.player, card);
                }
            }

            bool shielded(const GameState& game, const EffectRun& run, const PokemonInPlay& pokemon) {
                const rules::EffectSource source = source_of(game, run);
                return source != rules::EffectSource::Other && owner_of(pokemon.id()) != run.who.player &&
                       rules::effects_prevented(game, pokemon, source, find_pokemon(game, run.who.self));
            }

            FixedVector<Slot, kMaxBenchSize + 1> targetable(const GameState& game, const EffectRun& run, const Step& step) {
                FixedVector<Slot, kMaxBenchSize + 1> slots;
                const PlayerState& p = game.player(player_on(step.side, run.who.player));
                const Program& program = program_of(game, run.program);
                const bool damage_next = step.op == Op::ChooseTargets && run.pc + 1U < program.size() && program[run.pc + 1U].op == Op::DamageTargets;
                const bool may_shield = !damage_next && source_of(game, run) != rules::EffectSource::Other && player_on(step.side, run.who.player) != run.who.player &&
                                        rules::effects_prevention_in_play(game);
                const Op next = run.pc + 1U < program.size() ? program[run.pc + 1U].op : Op::Custom;
                const bool counters = step.op == Op::PlaceCounters || (step.op == Op::ChooseTargets && (next == Op::CountersOnTargets || next == Op::MoveCounters));
                const bool bench_shield = counters && run.program.kind != ProgramKind::Trainer && player_on(step.side, run.who.player) != run.who.player &&
                                          rules::bench_counters_prevented(game);
                for (const Slot slot : in_play_slots(p)) {
                    const PokemonInPlay& pokemon = pokemon_at(p, slot);
                    if ((slot == kActiveSlot && step.from == Zone::Bench) || (slot != kActiveSlot && step.from == Zone::Active) || (bench_shield && slot != kActiveSlot) ||
                        (step.from == Zone::Self && pokemon.id() != run.who.self)) {
                        continue;
                    }
                    if ((!step.keep_targets && run.targets.contains(pokemon.id())) || (step.exclude_self && pokemon.id() == run.who.self) || (step.needs_energy && pokemon.energy.empty()) ||
                        (step.needs_damage && pokemon.damage_counters == 0) ||
                        !matches_pokemon(game, step.filter, pokemon) || (may_shield && shielded(game, run, pokemon)) ||
                        (next == Op::MoveCounters && pokemon.id() == run.chosen_pokemon) ||
                        (step.op == Op::SpreadChosen && step.to == Zone::YourAttachedEnergy && !run.chosen.empty() && pokemon.energy.contains(run.chosen.back()))) {
                        continue;
                    }
                    slots.push_back(slot);
                }
                return slots;
            }

            bool has_copy(const Program& program) {
                return std::any_of(program.begin(), program.end(), [](const Step& step) {
                    return step.op == Op::UseChosenAttack;
                });
            }

            // The attacks a copy attack may use: each attack of each matching Benched Pokemon, except other copy attacks.
            // The cards a use_attack step looks among when it isn't using Pokemon in play.
            std::vector<CardIndex> attack_cards(const GameState& game, const EffectRun& run, const Step& step) {
                std::vector<CardIndex> cards;
                if (step.from == Zone::DiscardTop) {
                    const auto& discard = game.player(run.who.player).discard;
                    if (!discard.empty()) {
                        cards.push_back(discard.back());
                    }
                } else if (step.from == Zone::DeckTop) {
                    const auto& deck = game.player(player_on(step.side, run.who.player)).deck;
                    const std::size_t look = std::min<std::size_t>(static_cast<std::size_t>(step.amount), deck.size());
                    for (std::size_t i = deck.size() - look; i < deck.size(); ++i) {
                        cards.push_back(deck[i]);
                    }
                }
                return cards;
            }

            std::vector<Action> copy_options(const GameState& game, const EffectRun& run, const Step& step) {
                std::vector<Action> options;
                if (step.from == Zone::DiscardTop || step.from == Zone::DeckTop) {
                    std::vector<std::pair<const CardDef*, std::uint8_t>> listed;
                    for (const CardIndex card : attack_cards(game, run, step)) {
                        const CardDef& def = game.def(card);
                        if (def.kind != CardKind::Pokemon || !matches(step.filter, def)) {
                            continue;
                        }
                        for (std::size_t a = 0; a < def.attacks.size(); ++a) {
                            const auto key = std::make_pair(&def, static_cast<std::uint8_t>(a));
                            if (has_copy(def.attacks[a].program) || std::find(listed.begin(), listed.end(), key) != listed.end()) {
                                continue;
                            }
                            listed.push_back(key);
                            options.push_back(Action{ActionKind::ChooseAttack, card, kActiveSlot, static_cast<std::uint8_t>(a)});
                        }
                    }
                    return options;
                }
                if (step.from == Zone::Active || step.from == Zone::InPlay) {
                    const PlayerState& opponent = game.player(opponent_of(run.who.player));
                    std::vector<std::pair<const CardDef*, std::uint8_t>> listed;
                    for (const Slot slot : in_play_slots(opponent)) {
                        if (step.from == Zone::Active && slot != kActiveSlot) {
                            continue;
                        }
                        const PokemonInPlay& pokemon = pokemon_at(opponent, slot);
                        const CardIndex top = pokemon.top();
                        const CardDef& def = game.def(top);
                        if (!matches_pokemon(game, step.filter, pokemon)) {
                            continue;
                        }
                        for (std::size_t a = 0; a < def.attacks.size(); ++a) {
                            const auto key = std::make_pair(&def, static_cast<std::uint8_t>(a));
                            if ((!step.include_copies && has_copy(def.attacks[a].program)) || std::find(listed.begin(), listed.end(), key) != listed.end()) {
                                continue;
                            }
                            listed.push_back(key);
                            options.push_back(Action{ActionKind::ChooseAttack, top, slot, static_cast<std::uint8_t>(a)});
                        }
                    }
                    return options;
                }
                std::vector<std::pair<const CardDef*, std::uint8_t>> seen;
                const PlayerState& p = game.player(run.who.player);
                for (std::size_t i = 0; i < p.bench.size(); ++i) {
                    const CardIndex top = p.bench[i].top();
                    const CardDef& def = game.def(top);
                    if (!matches(step.filter, def)) {
                        continue;
                    }
                    for (std::size_t a = 0; a < def.attacks.size(); ++a) {
                        const auto key = std::make_pair(&def, static_cast<std::uint8_t>(a));
                        if (has_copy(def.attacks[a].program) || std::find(seen.begin(), seen.end(), key) != seen.end()) {
                            continue;
                        }
                        seen.push_back(key);
                        options.push_back(Action{ActionKind::ChooseAttack, top, bench_slot(i), static_cast<std::uint8_t>(a)});
                    }
                }
                return options;
            }

            EffectRun make_run(const GameState& game, const EffectContext& who, ProgramRef program, AfterEffect then, CardIndex subject = kNoCard) {
                EffectRun run;
                run.subject = subject;
                run.who = who;
                run.program = program;
                run.then = then;
                if (program.kind == ProgramKind::Attack) {
                    run.damage = static_cast<std::int16_t>(game.def(program.card).attacks[program.index].damage);
                    if (const PokemonInPlay* attacker = find_pokemon(game, who.self)) {
                        run.ignore_defender = rules::ignores_defender_effects(game, *attacker);
                        const std::string& name = game.def(program.card).attacks[program.index].name;
                        for (const LastingEffect& effect : game.lasting) {
                            if (effect.kind == LastingKind::BaseDamage && effect.turn == game.turn && effect.pokemon == attacker->id() && effect.attack.text_from != kNoCard &&
                                game.def(effect.attack.text_from).attacks[effect.attack.index].name == name) {
                                run.damage = effect.amount;
                            }
                        }
                    }
                }
                return run;
            }

            rules::DamageOptions damage_options(const EffectRun& run) {
                return rules::DamageOptions{run.ignore_defender, run.ignore_weakness, run.ignore_resistance, false};
            }

            constexpr int kHealAllAmount = std::numeric_limits<std::int16_t>::max();

            int heal(const GameState& game, PokemonInPlay& pokemon, int amount) {
                if (amount < kHealAllAmount && rules::has_modifier_on(game, Modifies::HealDouble, pokemon)) {
                    amount *= 2;
                }
                const int healed = rules::can_heal(game, pokemon) ? std::min<int>(amount / 10, pokemon.damage_counters) : 0;
                pokemon.damage_counters = static_cast<std::uint16_t>(pokemon.damage_counters - healed);
                if (healed > 0) {
                    pokemon.healed_turn = game.turn;
                }
                return healed;
            }

            bool has_special_condition(const SpecialConditions& special, SpecialCondition condition) {
                switch (condition) {
                    case SpecialCondition::Asleep:
                        return special.asleep;
                    case SpecialCondition::Burned:
                        return special.burned;
                    case SpecialCondition::Confused:
                        return special.confused;
                    case SpecialCondition::Paralyzed:
                        return special.paralyzed;
                    case SpecialCondition::Poisoned:
                        return special.poison > 0;
                }
                return false;
            }

            void damage_targets(GameState& game, const EffectRun& run, const Step& step) {
                const PokemonInPlay* attacker = find_pokemon(game, run.who.self);
                if (attacker == nullptr) {
                    return;
                }
                std::vector<CardIndex> seen;
                for (const CardIndex id : run.targets) {
                    if (std::find(seen.begin(), seen.end(), id) != seen.end()) {
                        continue;
                    }
                    seen.push_back(id);
                    const int times = static_cast<int>(std::count(run.targets.begin(), run.targets.end(), id));
                    PokemonInPlay* target = find_pokemon(game, id);
                    if (target == nullptr || (step.flip_each && !game.rng.coin_flip())) {
                        continue;
                    }
                    const int base = times * (step.amount + step.per * count_value(game, run, step.count, target));
                    rules::DamageOptions options = damage_options(run);
                    if (step.ignore_target_effects) {
                        options.ignore_weakness = true;
                        options.ignore_resistance = true;
                        options.ignore_defender_effects = true;
                        options.on_every_target = true;
                    }
                    const int damage = rules::attack_damage(game, *attacker, *target, base, options);
                    take_attack_damage(game, *target, run.who.self, damage, base);
                }
            }

            void note_discarded(GameState& game, const EffectRun& run, const PokemonInPlay& holder, CardIndex card) {
                const CardDef& def = game.def(card);
                if (run.program.kind == ProgramKind::Attack && holder.id() == run.who.self && def.returns_to != Zone::Discard && !game.flags.returning.full() &&
                    matches_pokemon(game, def.returns_holder, holder)) {
                    game.flags.returning.push_back(card);
                }
            }

            void discard_all_energy(GameState& game, const EffectRun& run) {
                PokemonInPlay* self = find_pokemon(game, run.who.self);
                if (self == nullptr) {
                    return;
                }
                for (const CardIndex card : self->energy) {
                    game.player(owner_of(card)).discard.push_back(card);
                    note_discarded(game, run, *self, card);
                }
                self->energy.clear();
            }

            void recover_from(PokemonInPlay& pokemon, SpecialCondition condition) {
                switch (condition) {
                    case SpecialCondition::Asleep:
                        pokemon.special.asleep = false;
                        break;
                    case SpecialCondition::Burned:
                        pokemon.special.burned = false;
                        break;
                    case SpecialCondition::Confused:
                        pokemon.special.confused = false;
                        pokemon.special.confusion = 0;
                        break;
                    case SpecialCondition::Paralyzed:
                        pokemon.special.paralyzed = false;
                        break;
                    case SpecialCondition::Poisoned:
                        pokemon.special.poison = 0;
                        break;
                }
            }

            bool kept_from_hand(const GameState& game, CardIndex id) {
                const PokemonInPlay* pokemon = find_pokemon(game, id);
                return pokemon != nullptr && game.cards->has_modifier(Modifies::NoReturnToHand) && rules::has_modifier_on(game, Modifies::NoReturnToHand, *pokemon);
            }

            CardIndex holder_of(const GameState& game, CardIndex card) {
                for (int player = 0; player < kPlayers; ++player) {
                    const PlayerState& p = game.player(player);
                    for (const Slot slot : in_play_slots(p)) {
                        const PokemonInPlay& pokemon = pokemon_at(p, slot);
                        if (pokemon.tool == card || pokemon.tool2 == card || pokemon.energy.contains(card)) {
                            return pokemon.id();
                        }
                    }
                }
                return kNoCard;
            }

            void return_to_hand_discarding(GameState& game, CardIndex id) {
                PlayerState& p = game.player(owner_of(id));
                PokemonInPlay pokemon;
                if (kept_from_hand(game, id) || !remove_from_play(game, id, pokemon)) {
                    return;
                }
                for (const CardIndex card : pokemon.stack) {
                    p.hand.push_back(card);
                }
                for (const CardIndex card : pokemon.energy) {
                    p.discard.push_back(card);
                }
                if (pokemon.tool != kNoCard) {
                    p.discard.push_back(pokemon.tool);
                }
                if (pokemon.tool2 != kNoCard) {
                    p.discard.push_back(pokemon.tool2);
                }
            }

            void return_to_hand(GameState& game, CardIndex id) {
                PlayerState& p = game.player(owner_of(id));
                PokemonInPlay pokemon;
                if (kept_from_hand(game, id) || !remove_from_play(game, id, pokemon)) {
                    return;
                }
                for (const CardIndex card : pokemon.stack) {
                    p.hand.push_back(card);
                }
                for (const CardIndex card : pokemon.energy) {
                    p.hand.push_back(card);
                }
                if (pokemon.tool != kNoCard) {
                    p.hand.push_back(pokemon.tool);
                }
                if (pokemon.tool2 != kNoCard) {
                    p.hand.push_back(pokemon.tool2);
                }
            }

            bool take_card(GameState& game, const EffectRun& run, Zone from, CardIndex card) {
                if (from == Zone::Deck || from == Zone::DeckTop) {
                    return game.player(owner_of(card)).deck.remove(card);
                }
                if (from == Zone::YourAttachedEnergy) {
                    PlayerState& p = game.player(run.who.player);
                    for (const Slot slot : in_play_slots(p)) {
                        if (pokemon_at(p, slot).energy.remove(card)) {
                            return true;
                        }
                    }
                    return false;
                }
                if (from == Zone::TargetAttached) {
                    PokemonInPlay* target = run.target_index < run.targets.size() ? find_pokemon(game, run.targets[run.target_index]) : nullptr;
                    if (target == nullptr) {
                        return false;
                    }
                    if (target->tool2 == card) {
                        target->tool2 = kNoCard;
                        return true;
                    }
                    if (target->tool == card) {
                        target->tool = target->tool2;
                        target->tool2 = kNoCard;
                        return true;
                    }
                    return target->energy.remove(card);
                }
                if (from == Zone::ToolsInPlay) {
                    for (int player = 0; player < kPlayers; ++player) {
                        PlayerState& p = game.player(player);
                        for (const Slot slot : in_play_slots(p)) {
                            PokemonInPlay& holder = pokemon_at(p, slot);
                            if (holder.tool2 == card) {
                                holder.tool2 = kNoCard;
                                return true;
                            }
                            if (holder.tool == card) {
                                holder.tool = holder.tool2;
                                holder.tool2 = kNoCard;
                                return true;
                            }
                        }
                    }
                    return false;
                }
                CardZone* zone = zone_of(game, run, from);
                return zone != nullptr && zone->remove(card);
            }

            void move_chosen(GameState& game, EffectRun& run, const Step& step) {
                int moved = 0;
                for (const CardIndex card : run.chosen) {
                    if (step.to == Zone::TargetEvolution) {
                        PokemonInPlay* evolving = run.target_index < run.targets.size() ? find_pokemon(game, run.targets[run.target_index]) : nullptr;
                        if (evolving == nullptr || !evolves_now(game, *evolving, card, step.early) || !take_card(game, run, step.from, card)) {
                            continue;
                        }
                        ++moved;
                        evolving->stack.push_back(card);
                        evolving->turn_played = game.turn;
                        clear_on_evolve(game, *evolving);
                        end_effects_on(game, evolving->id());
                        run.subject = evolving->id();
                        continue;
                    }
                    if (step.to == Zone::AttachedEnergy && game.def(card).trainer_kind == TrainerKind::Tool) {
                        PokemonInPlay* self = find_pokemon(game, run.who.self);
                        if (self == nullptr || !rules::can_attach_tool(game, *self) || !take_card(game, run, step.from, card)) {
                            continue;
                        }
                        ++moved;
                        (self->tool == kNoCard ? self->tool : self->tool2) = card;
                        continue;
                    }
                    const bool attached = step.from == Zone::AttachedEnergy || step.from == Zone::YourAttachedEnergy || step.from == Zone::TargetEnergy ||
                                          step.from == Zone::ChosenEnergy || step.from == Zone::TargetAttached || step.from == Zone::ToolsInPlay;
                    if (step.to == Zone::Hand && attached && kept_from_hand(game, holder_of(game, card))) {
                        continue;
                    }
                    const PokemonInPlay* was_on = attached && step.to == Zone::Discard ? find_pokemon(game, holder_of(game, card)) : nullptr;
                    const PokemonInPlay holder = was_on != nullptr ? *was_on : PokemonInPlay{};
                    if ((step.to != Zone::Bench && owner_zone(game, run, step.to, card) == nullptr) || !take_card(game, run, step.from, card)) {
                        continue;
                    }
                    if (was_on != nullptr) {
                        note_discarded(game, run, holder, card);
                    }
                    if ((step.from == Zone::Deck || step.from == Zone::DeckTop) && step.to == Zone::Discard) {
                        deck_discarded(game, run, card);
                    }
                    ++moved;
                    if (const CardDef& def = game.def(card); def.kind == CardKind::Energy && !def.provides.empty()) {
                        run.moved_types = static_cast<std::uint16_t>(run.moved_types | (1U << static_cast<unsigned>(def.provides.front())));
                    }
                    if (step.reveal) {
                        show(game, opponent_of(run.who.player), card);
                    }
                    if (step.to == Zone::DeckTop) {
                        show(game, run.who.player, card); // you put it there
                    }
                    if (step.swap && step.to == Zone::DeckTop) {
                        PlayerState& owner = game.player(owner_of(card));
                        if (!owner.deck.empty()) {
                            owner.hand.push_back(owner.deck.pop_back());
                        }
                    }
                    if (step.to == Zone::Bench) {
                        run.subject = card;
                        game.player(owner_of(card)).bench.push_back(new_pokemon(card, game.turn));
                        raise(game, Event{EventKind::PutOnBench, static_cast<std::uint8_t>(owner_of(card)), card, kNoCard});
                    } else if (step.to == Zone::DeckBottom) {
                        CardZone& deck = game.player(owner_of(card)).deck;
                        CardZone bottom;
                        bottom.push_back(card);
                        for (const CardIndex rest : deck) {
                            bottom.push_back(rest);
                        }
                        deck = bottom;
                    } else if (CardZone* to = owner_zone(game, run, step.to, card)) {
                        to->push_back(card);
                    }
                }
                if (step.count_types) {
                    std::vector<EnergyType> types;
                    for (const CardIndex card : run.chosen) {
                        for (const EnergyType type : game.def(card).types) {
                            if (std::find(types.begin(), types.end(), type) == types.end()) {
                                types.push_back(type);
                            }
                        }
                    }
                    moved = static_cast<int>(types.size());
                }
                run.chosen.clear();
                run.value = static_cast<std::int16_t>(moved);
                if (moved > 0 && step.to == Zone::AttachedEnergy) {
                    run.subject = run.who.self;
                }
                if (moved > 0 && step.to == Zone::TargetEnergy && run.target_index < run.targets.size()) {
                    run.subject = run.targets[run.target_index];
                    const PlayerState& p = game.player(run.who.player);
                    run.attached_to_active = run.attached_to_active || (p.active && p.active->id() == run.targets[run.target_index]);
                }
            }

            int hand_to_deck_bottom(GameState& game, int player) {
                PlayerState& p = game.player(player);
                const int moved = static_cast<int>(p.hand.size());
                game.rng.shuffle(p.hand);
                CardZone deck = p.hand; // the bottom of the deck is the front
                for (const CardIndex card : p.deck) {
                    deck.push_back(card);
                }
                p.deck = deck;
                p.hand.clear();
                return moved;
            }

            int count_value(const GameState& game, const EffectRun& run, const Count& count, const PokemonInPlay* target) {
                int total = 0;
                for (const int player : players_on(count.side, run.who.player)) {
                    const PlayerState& p = game.player(player);
                    switch (count.kind) {
                        case CountKind::None:
                            break;
                        case CountKind::Value:
                            return run.value;
                        case CountKind::Hand:
                            for (const CardIndex card : p.hand) {
                                total += matches(count.filter, game.def(card)) ? 1 : 0;
                            }
                            break;
                        case CountKind::Discard:
                            for (const CardIndex card : p.discard) {
                                total += matches(count.filter, game.def(card)) ? 1 : 0;
                            }
                            break;
                        case CountKind::Benched:
                            total += static_cast<int>(
                                std::count_if(p.bench.begin(), p.bench.end(), [&](const PokemonInPlay& pokemon) { return matches_pokemon(game, count.filter, pokemon); }));
                            break;
                        case CountKind::PrizesTaken:
                            total += static_cast<int>(kPrizeCount - p.prizes.size());
                            break;
                        case CountKind::ActiveEnergy:
                            total += p.active ? static_cast<int>(p.active->energy.size()) : 0;
                            break;
                        case CountKind::DamageCountersOnSelf: {
                            const PokemonInPlay* self = find_pokemon(game, run.who.self);
                            return self != nullptr ? self->damage_counters : 0;
                        }
                        case CountKind::TargetDamageCounters:
                            return target != nullptr ? target->damage_counters : 0;
                        case CountKind::ActiveDamageCounters:
                            total += p.active ? p.active->damage_counters : 0;
                            break;
                        case CountKind::InPlay:
                            for (const Slot slot : in_play_slots(p)) {
                                total += matches_pokemon(game, count.filter, pokemon_at(p, slot)) ? 1 : 0;
                            }
                            break;
                        case CountKind::ToolsInPlay:
                            for (const Slot slot : in_play_slots(p)) {
                                total += (pokemon_at(p, slot).tool != kNoCard ? 1 : 0) + (pokemon_at(p, slot).tool2 != kNoCard ? 1 : 0);
                            }
                            break;
                        case CountKind::EnergyInPlay:
                            for (const Slot slot : in_play_slots(p)) {
                                if (!matches_pokemon(game, count.holder, pokemon_at(p, slot))) {
                                    continue;
                                }
                                for (const CardIndex card : pokemon_at(p, slot).energy) {
                                    total += matches(count.filter, game.def(card)) ? 1 : 0;
                                }
                            }
                            break;
                        case CountKind::RetreatCost:
                            total += p.active ? rules::retreat_cost(game, *p.active) : 0;
                            break;
                        case CountKind::BenchedDamageCounters:
                            for (const PokemonInPlay& pokemon : p.bench) {
                                total += matches_pokemon(game, count.filter, pokemon) ? pokemon.damage_counters : 0;
                            }
                            break;
                        case CountKind::HandAbove:
                            total += std::max(static_cast<int>(p.hand.size()) - count.above, 0);
                            break;
                        case CountKind::Deck:
                            total += static_cast<int>(p.deck.size());
                            break;
                        case CountKind::PrizesLeft:
                            total += static_cast<int>(p.prizes.size());
                            break;
                        case CountKind::SpecialConditions:
                            if (p.active) {
                                const SpecialConditions& s = p.active->special;
                                total += (s.asleep ? 1 : 0) + (s.paralyzed ? 1 : 0) + (s.confused ? 1 : 0) + (s.burned ? 1 : 0) + (s.poison > 0 ? 1 : 0);
                            }
                            break;
                        case CountKind::DamageCountersInPlay:
                            for (const Slot slot : in_play_slots(p)) {
                                const PokemonInPlay& pokemon = pokemon_at(p, slot);
                                total += matches_pokemon(game, count.filter, pokemon) ? pokemon.damage_counters : 0;
                            }
                            break;
                        case CountKind::Discarded: {
                            const std::size_t last = std::min<std::size_t>(p.discard.size(), static_cast<std::size_t>(std::max<int>(run.value, 0)));
                            for (std::size_t i = p.discard.size() - last; i < p.discard.size(); ++i) {
                                total += matches(count.filter, game.def(p.discard[i])) ? 1 : 0;
                            }
                            break;
                        }
                        case CountKind::EnergyTypes: {
                            std::vector<EnergyType> seen;
                            for (const Slot slot : in_play_slots(p)) {
                                for (const CardIndex card : pokemon_at(p, slot).energy) {
                                    const CardDef& energy = game.def(card);
                                    if (!matches(count.filter, energy)) {
                                        continue;
                                    }
                                    for (const EnergyType type : energy.provides) {
                                        if (std::find(seen.begin(), seen.end(), type) == seen.end()) {
                                            seen.push_back(type);
                                        }
                                    }
                                }
                            }
                            total += static_cast<int>(seen.size());
                            break;
                        }
                        case CountKind::PrizesTakenLastTurn: {
                            const TurnRecord& last = player == run.who.player ? game.history.your_last_turn() : game.history.opponents_last_turn();
                            total += last.prizes_taken[static_cast<std::size_t>(player)];
                            break;
                        }
                        case CountKind::DamageTakenLastTurn: {
                            const PokemonInPlay* self = find_pokemon(game, run.who.self);
                            return self != nullptr && self->damaged_turn + 1 == game.turn ? self->damage_taken : 0;
                        }
                        case CountKind::SelfEnergy: {
                            const PokemonInPlay* self = find_pokemon(game, run.who.self);
                            if (self == nullptr) {
                                return 0;
                            }
                            return static_cast<int>(std::count_if(self->energy.begin(), self->energy.end(), [&](CardIndex card) { return matches(count.filter, game.def(card)); }));
                        }
                    }
                }
                return total;
            }

            bool shares_type(const GameState& game, int player) {
                const PlayerState& mine = game.player(player);
                const PlayerState& theirs = game.player(opponent_of(player));
                for (const Slot a : in_play_slots(mine)) {
                    const auto my_types = rules::types(game, pokemon_at(mine, a));
                    for (const Slot b : in_play_slots(theirs)) {
                        for (const EnergyType type : rules::types(game, pokemon_at(theirs, b))) {
                            if (my_types.contains(type)) {
                                return true;
                            }
                        }
                    }
                }
                return false;
            }

            void shuffle_hand_into_deck(GameState& game, int player) {
                PlayerState& p = game.player(player);
                while (!p.hand.empty()) {
                    p.deck.push_back(p.hand.pop_back());
                }
                shuffle_deck(game, player);
            }

            void switch_with_chosen(GameState& game, EffectRun& run, const Step& step) {
                const int player = player_on(step.side, run.who.player);
                PlayerState& p = game.player(player);
                if (run.chosen_pokemon == kNoCard || !p.active) {
                    return;
                }
                for (PokemonInPlay& benched : p.bench) {
                    if (benched.id() == run.chosen_pokemon) {
                        const CardIndex leaving = p.active->id();
                        std::swap(*p.active, benched);
                        p.active->promoted_turn = game.turn;
                        clear_special_conditions(benched);
                        end_effects_on(game, benched.id());
                        run.subject = leaving;
                        raise(game, Event{EventKind::MovedToBench, static_cast<std::uint8_t>(player), leaving, kNoCard});
                        raise(game, Event{EventKind::Promoted, static_cast<std::uint8_t>(player), run.chosen_pokemon, kNoCard});
                        return;
                    }
                }
            }

            // A Pokemon in play now goes by another card id: everything that names it follows.
            void rekey(GameState& game, CardIndex from, CardIndex to) {
                if (from == to) {
                    return;
                }
                const auto swap_id = [&](CardIndex& id) {
                    if (id == from) {
                        id = to;
                    }
                };
                for (LastingEffect& effect : game.lasting) {
                    swap_id(effect.pokemon);
                    swap_id(effect.holder);
                }
                for (EffectRun& other : game.effects) {
                    swap_id(other.who.self);
                    swap_id(other.chosen_pokemon);
                    swap_id(other.subject);
                    for (CardIndex& target : other.targets) {
                        swap_id(target);
                    }
                }
                for (AbilityUse& use : game.flags.abilities_used) {
                    swap_id(use.pokemon);
                }
                for (TurnRecord& record : game.history.turns) {
                    swap_id(record.attacker);
                }
            }

            // "Switch it with this Pokemon. Any attached cards, damage counters, Special Conditions, turns in play, and any other effects remain on the new Pokemon."
            void swap_in(GameState& game, EffectRun& run, const Step& step) {
                const CardIndex holder_id = step.holder == Zone::Self ? run.who.self : (run.targets.empty() ? kNoCard : run.targets[0]);
                PokemonInPlay* holder = holder_id == kNoCard ? nullptr : find_pokemon(game, holder_id);
                if (holder == nullptr || run.chosen.empty()) {
                    run.chosen.clear();
                    return;
                }
                const CardIndex incoming = run.chosen.front();
                run.chosen.clear();
                if (!take_card(game, run, step.from, incoming)) {
                    return;
                }
                const CardIndex outgoing = holder->top();
                holder->stack.back() = incoming;
                PlayerState& owner = game.player(owner_of(outgoing));
                if (step.to == Zone::Deck) {
                    owner.deck.push_back(outgoing);
                } else {
                    owner.discard.push_back(outgoing);
                }
                rekey(game, holder_id, holder->id());
                run.value = 1;
            }

            // Backtrack Badge: the attacker's Tool lets its player flip this step's coins again, once a turn.
            bool may_flip_again(const GameState& game, const EffectRun& run) {
                if (game.flags.reflip_used || (run.program.kind != ProgramKind::Attack && !run.as_attack) || game.current_player != run.who.player ||
                    !rules::tools_work(game)) {
                    return false;
                }
                const PokemonInPlay* attacker = find_pokemon(game, run.who.self);
                if (attacker == nullptr) {
                    return false;
                }
                for (const CardIndex tool : {attacker->tool, attacker->tool2}) {
                    if (tool != kNoCard && game.def(tool).reflip_holder && matches_pokemon(game, *game.def(tool).reflip_holder, *attacker)) {
                        return true;
                    }
                }
                return false;
            }

            bool ask_flip_again(GameState& game, const EffectRun& run) {
                if (!may_flip_again(game, run)) {
                    return false;
                }
                game.flags.reflip_used = true;
                ask(game, run, DecisionKind::ChooseYesNo, 0, 0);
                return true;
            }

            // Runs one step. Returns false if the step is waiting for a player's choice.
            bool run_step(GameState& game, EffectRun& run, const Step& step) {
                PlayerState& p = game.player(run.who.player);
                switch (step.op) {
                    case Op::Damage:
                        run.dealt = static_cast<std::int16_t>(deal_attack_damage(game, run.who, run.damage, damage_options(run)));
                        break;
                    case Op::Draw: {
                        int drawn = 0;
                        const int amount = step.count.kind != CountKind::None ? std::max(count_value(game, run, step.count), 0) : step.max;
                        for (const int player : players_on(step.side, run.who.player)) {
                            if (step.from_bottom) {
                                PlayerState& drawer = game.player(player);
                                for (int i = 0; i < amount && !drawer.deck.empty(); ++i) {
                                    drawer.hand.push_back(drawer.deck[0]);
                                    drawer.deck.erase_at(0);
                                    ++drawn;
                                }
                                continue;
                            }
                            drawn += draw_cards(game, player, amount);
                        }
                        run.value = static_cast<std::int16_t>(drawn);
                        break;
                    }
                    case Op::DiscardHand:
                        run.value = static_cast<std::int16_t>(p.hand.size());
                        while (!p.hand.empty()) {
                            p.discard.push_back(p.hand.pop_back());
                        }
                        break;
                    case Op::ShuffleDeck:
                        shuffle_deck(game, player_on(step.side, run.who.player));
                        break;
                    case Op::ShuffleHandIntoDeck:
                        for (const int player : players_on(step.side, run.who.player)) {
                            shuffle_hand_into_deck(game, player);
                        }
                        break;
                    case Op::ChooseCards: {
                        if (step.from == Zone::DeckTop) { // looking at the top cards: you now know where they are
                            const auto& deck = game.player(player_on(step.side, run.who.player)).deck;
                            const std::size_t look = std::min<std::size_t>(static_cast<std::size_t>(step.amount), deck.size());
                            const std::size_t first = step.from_bottom ? 0 : deck.size() - look;
                            for (std::size_t i = first; i < first + look; ++i) {
                                show(game, run.who.player, deck[i]);
                            }
                        } else if (step.from == Zone::Deck) { // searching: you look through the whole deck
                            for (const CardIndex card : p.deck) {
                                show(game, run.who.player, card);
                            }
                        }
                        std::size_t max = choice_limit(game, run, step);
                        std::size_t min = std::min<std::size_t>(step.min, max);
                        if (step.count.kind != CountKind::None) {
                            const int counted = count_value(game, run, step.count) * (step.per > 0 ? step.per : 1);
                            max = std::min<std::size_t>(max, static_cast<std::size_t>(std::max(counted, 0)));
                            min = step.from == Zone::Deck || step.each ? 0 : max;
                        }
                        if (step.to == Zone::InPlay) {
                            run.value = 0;
                        }
                        if (max == 0) {
                            break;
                        }
                        if (step.opponent_chooses) {
                            game.pending.push_back(Decision{DecisionKind::ChooseCards, static_cast<std::uint8_t>(opponent_of(run.who.player)), static_cast<std::uint8_t>(max),
                                                            static_cast<std::uint8_t>(min)});
                            return false;
                        }
                        ask(game, run, DecisionKind::ChooseCards, max, min);
                        return false;
                    }
                    case Op::MoveChosen:
                        move_chosen(game, run, step);
                        break;
                    case Op::ChooseBenched: {
                        run.chosen_pokemon = kNoCard;
                        const PlayerState& side = game.player(player_on(step.side, run.who.player));
                        if (std::none_of(side.bench.begin(), side.bench.end(), [&](const PokemonInPlay& pokemon) {
                                return matches_pokemon(game, step.filter, pokemon) && (step.opponent_chooses || !shielded(game, run, pokemon));
                            })) {
                            break;
                        }
                        if (step.opponent_chooses) {
                            game.pending.push_back(Decision{DecisionKind::ChoosePokemon, static_cast<std::uint8_t>(opponent_of(run.who.player)), 1, 1});
                            return false;
                        }
                        ask(game, run, DecisionKind::ChoosePokemon, 1, 1);
                        return false;
                    }
                    case Op::SwitchWithChosen:
                        switch_with_chosen(game, run, step);
                        break;
                    case Op::AskYesNo:
                        if (step.opponent_chooses) {
                            game.pending.push_back(Decision{DecisionKind::ChooseYesNo, static_cast<std::uint8_t>(opponent_of(run.who.player)), 0, 0});
                            return false;
                        }
                        ask(game, run, DecisionKind::ChooseYesNo, 0, 0);
                        return false;
                    case Op::JumpUnless:
                        if (!condition_holds(game, run.who.player, step.condition, run.who.source, &run)) {
                            run.pc = step.jump;
                            return true;
                        }
                        break;
                    case Op::Jump:
                        run.pc = step.jump;
                        return true;
                    case Op::SetDamage:
                        run.damage = static_cast<std::int16_t>(step.amount + step.per * count_value(game, run, step.count));
                        break;
                    case Op::AddDamage:
                        run.damage = static_cast<std::int16_t>(run.damage + step.amount + step.per * count_value(game, run, step.count));
                        break;
                    case Op::FlipCoins: {
                        int heads = 0;
                        const int coins = step.count.kind == CountKind::None ? step.max : count_value(game, run, step.count);
                        for (int i = 0; i < coins; ++i) {
                            heads += game.rng.coin_flip() ? 1 : 0;
                        }
                        run.value = static_cast<std::int16_t>(step.each ? coins - heads : heads);
                        if (coins > 0 && ask_flip_again(game, run)) {
                            return false;
                        }
                        break;
                    }
                    case Op::FlipUntilTails: {
                        int heads = 0;
                        while (game.rng.coin_flip()) {
                            ++heads;
                        }
                        run.value = static_cast<std::int16_t>(heads);
                        if (ask_flip_again(game, run)) {
                            return false;
                        }
                        break;
                    }
                    case Op::HandToDeckBottom: {
                        int moved = 0;
                        for (const int player : players_on(step.side, run.who.player)) {
                            moved += hand_to_deck_bottom(game, player);
                        }
                        run.value = static_cast<std::int16_t>(moved);
                        break;
                    }
                    case Op::ChooseTargets: {
                        if (!step.keep_targets) {
                            run.targets.clear();
                        }
                        run.target_index = 0;
                        if (step.from == Zone::Subject) {
                            const PokemonInPlay* subject = find_pokemon(game, run.subject);
                            if (subject != nullptr && matches_pokemon(game, step.filter, *subject) && !shielded(game, run, *subject)) {
                                run.targets.push_back(run.subject);
                            }
                            break;
                        }
                        const auto slots = targetable(game, run, step);
                        if (step.each) {
                            const PlayerState& owner = game.player(player_on(step.side, run.who.player));
                            for (const Slot slot : slots) {
                                run.targets.push_back(pokemon_at(owner, slot).id());
                            }
                            break;
                        }
                        const std::size_t max = std::min<std::size_t>(step.max, slots.size());
                        if (max == 0) {
                            break;
                        }
                        ask(game, run, DecisionKind::ChoosePokemon, max, std::min<std::size_t>(step.min, max));
                        return false;
                    }
                    case Op::DamageTargets:
                        damage_targets(game, run, step);
                        break;
                    case Op::RevealHand:
                        for (const int player : players_on(step.side, run.who.player)) {
                            for (const CardIndex card : game.player(player).hand) {
                                show(game, run.who.player, card);
                            }
                        }
                        break;
                    case Op::KnockOutChosen:
                        for (const CardIndex id : run.chosen) {
                            if (PokemonInPlay* target = find_pokemon(game, id); target != nullptr && !shielded(game, run, *target)) {
                                target->knocked_out = true;
                            }
                        }
                        run.chosen.clear();
                        break;
                    case Op::ZeroValue:
                        run.value = 0;
                        break;
                    case Op::KnockOutTargets:
                        for (const CardIndex id : run.targets) {
                            if (PokemonInPlay* target = find_pokemon(game, id)) {
                                target->knocked_out = true;
                            }
                        }
                        break;
                    case Op::PlaceCounters: {
                        const int counters = step.count.kind != CountKind::None ? count_value(game, run, step.count) : step.max;
                        if (counters <= 0 || targetable(game, run, step).empty()) {
                            break;
                        }
                        run.value = 0; // the lowest slot still allowed, so each spread of counters is offered once
                        ask(game, run, DecisionKind::ChoosePokemon, static_cast<std::size_t>(counters), static_cast<std::size_t>(counters));
                        return false;
                    }
                    case Op::DiscardAllEnergy:
                        discard_all_energy(game, run);
                        break;
                    case Op::ReturnSelfToHand:
                        if (step.discard_attached) {
                            return_to_hand_discarding(game, run.who.self);
                        } else {
                            return_to_hand(game, run.who.self);
                        }
                        break;
                    case Op::ReturnTargetsToHand:
                        for (const CardIndex id : run.targets) {
                            return_to_hand(game, id);
                        }
                        break;
                    case Op::RestToDiscard: {
                        auto& deck = game.player(run.who.player).deck;
                        const int left = std::max(0, step.amount - run.value);
                        for (int i = 0; i < left && !deck.empty(); ++i) {
                            game.player(run.who.player).discard.push_back(deck.pop_back());
                            deck_discarded(game, run, game.player(run.who.player).discard.back());
                        }
                        break;
                    }
                    case Op::ChooseAttack:
                        run.chosen_attack = AttackRef{};
                        if (step.from == Zone::DeckTop) {
                            for (const CardIndex card : attack_cards(game, run, step)) {
                                show(game, run.who.player, card);
                                show(game, opponent_of(run.who.player), card);
                            }
                        }
                        if (copy_options(game, run, step).empty()) {
                            break;
                        }
                        ask(game, run, DecisionKind::ChooseAttack, 1, step.min);
                        return false;
                    case Op::UseSupporter: {
                        CardIndex card = kNoCard;
                        if (step.from == Zone::DiscardTop) {
                            card = p.discard.empty() ? kNoCard : p.discard.back();
                        } else if (!run.chosen.empty()) {
                            card = run.chosen.front();
                        }
                        run.chosen.clear();
                        if (card == kNoCard || !matches(step.filter, game.def(card)) || game.def(card).program.empty() || !requirements_met(game, run.who.player, card)) {
                            break;
                        }
                        EffectRun nested = make_run(game, EffectContext{run.who.player, run.who.self, card}, ProgramRef{card, ProgramKind::Trainer, 0}, AfterEffect::Nothing);
                        nested.as_attack = true;
                        ++run.pc;
                        game.effects.push_back(nested);
                        return true;
                    }
                    case Op::SwapIn:
                        swap_in(game, run, step);
                        break;
                    case Op::PrizeFaceUp: {
                        PlayerState& owner = game.player(player_on(step.side, run.who.player));
                        run.chosen.clear();
                        run.value = 0;
                        for (std::size_t i = owner.prizes.size(); i-- > 0;) {
                            if (!owner.face_up_prizes.contains(owner.prizes[i])) {
                                owner.face_up_prizes.push_back(owner.prizes[i]);
                                run.chosen.push_back(owner.prizes[i]);
                                run.value = 1;
                                break;
                            }
                        }
                        note_visible(game);
                        break;
                    }
                    case Op::LookAtPrize: {
                        const PlayerState& owner = game.player(opponent_of(run.who.player));
                        for (std::size_t i = owner.prizes.size(); i-- > 0;) {
                            const CardIndex prize = owner.prizes[i];
                            if (!owner.face_up_prizes.contains(prize) && !knows_where(game, run.who.player, prize)) {
                                show(game, run.who.player, prize);
                                break;
                            }
                        }
                        break;
                    }
                    case Op::RevealRandomHand: {
                        const PlayerState& owner = game.player(player_on(step.side, run.who.player));
                        if (!owner.hand.empty()) {
                            const CardIndex card = owner.hand[game.rng.below(static_cast<std::uint32_t>(owner.hand.size()))];
                            show(game, 0, card);
                            show(game, 1, card);
                            run.chosen.push_back(card);
                        }
                        break;
                    }
                    case Op::SwapPrizeHand: {
                        PlayerState& owner = game.player(player_on(step.side, run.who.player));
                        if (run.chosen.size() == 2 && owner.prizes.contains(run.chosen[0]) && owner.hand.contains(run.chosen[1])) {
                            const CardIndex prize = run.chosen[0];
                            const CardIndex card = run.chosen[1];
                            for (CardIndex& slot : owner.prizes) {
                                if (slot == prize) {
                                    slot = card;
                                }
                            }
                            for (CardIndex& up : owner.face_up_prizes) {
                                if (up == prize) {
                                    up = card;
                                }
                            }
                            owner.hand.remove(card);
                            owner.hand.push_back(prize);
                            note_visible(game);
                        }
                        run.chosen.clear();
                        break;
                    }
                    case Op::BenchSelf:
                        if (p.hand.contains(run.who.source) && p.bench.size() < rules::bench_size(game, run.who.player)) {
                            p.hand.remove(run.who.source);
                            p.bench.push_back(new_pokemon(run.who.source, game.turn));
                            raise(game, Event{EventKind::PutOnBench, run.who.player, run.who.source, kNoCard});
                        }
                        break;
                    case Op::UseChosenAttack: {
                        if (run.chosen_attack.text_from == kNoCard) {
                            break;
                        }
                        const ProgramRef copied{run.chosen_attack.text_from, ProgramKind::Attack, run.chosen_attack.index};
                        const EffectRun nested = make_run(game, run.who, copied, AfterEffect::Nothing);
                        ++run.pc;
                        game.effects.push_back(nested); // runs next; this effect carries on after it
                        return true;
                    }
                    case Op::CountersOnTargets: {
                        const int counters = step.count.kind == CountKind::None ? step.max : step.per * count_value(game, run, step.count);
                        for (const CardIndex id : run.targets) {
                            if (PokemonInPlay* target = find_pokemon(game, id)) {
                                const int put = step.amount > 0 ? (rules::remaining_hp(game, *target) - step.amount) / 10 : counters;
                                target->damage_counters = static_cast<std::uint16_t>(target->damage_counters + std::max(put, 0));
                            }
                        }
                        break;
                    }
                    case Op::ShuffleSelfIntoDeck:
                        remove_to_deck(game, run.who.self);
                        break;
                    case Op::ShuffleTargetsIntoDeck:
                        if (step.each) {
                            std::vector<CardIndex> others;
                            for (const PokemonInPlay& benched : game.player(player_on(step.side, run.who.player)).bench) {
                                if (!run.targets.contains(benched.id()) && !shielded(game, run, benched)) {
                                    others.push_back(benched.id());
                                }
                            }
                            if (run.targets.size() < 3) {
                                others.clear();
                            }
                            for (const CardIndex id : others) {
                                remove_to_deck(game, id);
                            }
                            break;
                        }
                        for (const CardIndex id : run.targets) {
                            remove_to_deck(game, id);
                        }
                        break;
                    case Op::DevolveTargets:
                        for (const CardIndex id : run.targets) {
                            PokemonInPlay* target = find_pokemon(game, id);
                            if (target == nullptr || target->stack.size() < 2 || (step.to == Zone::Hand && kept_from_hand(game, id))) {
                                continue;
                            }
                            const int owner = owner_of(id);
                            const CardIndex card = target->stack.pop_back();
                            clear_on_evolve(game, *target);
                            end_effects_on(game, id);
                            target->turn_played = game.turn;
                            if (step.to == Zone::Deck) {
                                game.player(owner).deck.push_back(card);
                                shuffle_deck(game, owner);
                            } else {
                                game.player(owner).hand.push_back(card);
                            }
                        }
                        break;
                    case Op::TakePrizes:
                        for (const int player : players_on(step.side, run.who.player)) {
                            take_prizes(game, player, step.max);
                        }
                        break;
                    case Op::RestToBottom:
                        rest_to_bottom(game, run, step);
                        break;
                    case Op::ChooseCounterSource:
                        run.chosen_pokemon = kNoCard;
                        if (counter_sources(game, run, step).empty()) {
                            break;
                        }
                        ask(game, run, DecisionKind::ChoosePokemon, 1, 1);
                        return false;
                    case Op::MoveCounters:
                        move_counters(game, run, step);
                        break;
                    case Op::CountersOnSelf:
                        if (PokemonInPlay* self = find_pokemon(game, run.who.self)) {
                            const int counters = step.count.kind != CountKind::None ? step.per * count_value(game, run, step.count) : step.max;
                            self->damage_counters = static_cast<std::uint16_t>(self->damage_counters + std::max(counters, 0));
                            if (step.each) {
                                ++run.value;
                            }
                        }
                        break;
                    case Op::Recover:
                        if (step.each) {
                            if (p.active) {
                                recover_from(*p.active, step.special);
                            }
                        } else if (step.from == Zone::Self) {
                            if (PokemonInPlay* self = find_pokemon(game, run.who.self)) {
                                clear_special_conditions(*self);
                            }
                        } else {
                            for (const CardIndex id : run.targets) {
                                if (PokemonInPlay* target = find_pokemon(game, id)) {
                                    clear_special_conditions(*target);
                                }
                            }
                        }
                        break;
                    case Op::DiscardThisCard:
                        if (PokemonInPlay* holder = find_pokemon(game, run.who.self); holder != nullptr && (holder->tool == run.who.source || holder->tool2 == run.who.source)) {
                            game.player(owner_of(run.who.source)).discard.push_back(run.who.source);
                            if (holder->tool == run.who.source) {
                                holder->tool = holder->tool2;
                            }
                            holder->tool2 = kNoCard;
                        }
                        break;
                    case Op::ExtraPrizes:
                        game.flags.extra_prizes = static_cast<std::uint8_t>(game.flags.extra_prizes + step.amount);
                        break;
                    case Op::EndTurn:
                        game.flags.turn_ends = game.current_player == run.who.player;
                        break;
                    case Op::DiscardStadium:
                        for (int player = 0; player < kPlayers; ++player) {
                            PlayerState& owner = game.player(player);
                            if (owner.stadium != kNoCard) {
                                owner.discard.push_back(owner.stadium);
                                owner.stadium = kNoCard;
                            }
                            if (owner.stadium_half != kNoCard) {
                                owner.discard.push_back(owner.stadium_half);
                                owner.stadium_half = kNoCard;
                            }
                        }
                        break;
                    case Op::SwitchToActive:
                        switch_to_active(game, run);
                        break;
                    case Op::EachTarget:
                        if (run.target_index >= run.targets.size()) {
                            run.pc = step.jump;
                            return true;
                        }
                        break;
                    case Op::NextTarget:
                        ++run.target_index;
                        run.pc = step.jump;
                        return true;
                    case Op::Custom:
                        if (!run_custom(game, run, step)) {
                            return false;
                        }
                        break;
                    case Op::ChooseDestination:
                        run.chosen_pokemon = kNoCard;
                        if (destinations(game, run, step).empty()) {
                            break;
                        }
                        if (step.from == Zone::Subject) {
                            run.chosen_pokemon = run.subject;
                            break;
                        }
                        ask(game, run, DecisionKind::ChoosePokemon, 1, 1);
                        return false;
                    case Op::IgnoreDefenderEffects:
                        run.ignore_defender = true;
                        break;
                    case Op::IgnoreWeakness:
                        run.ignore_weakness = true;
                        break;
                    case Op::DrawUntil: {
                        int drawn = 0;
                        const int until = step.count.kind != CountKind::None ? count_value(game, run, step.count) : static_cast<int>(step.max);
                        for (const int player : players_on(step.side, run.who.player)) {
                            const int missing = until - static_cast<int>(game.player(player).hand.size());
                            drawn += missing > 0 ? draw_cards(game, player, missing) : 0;
                        }
                        run.value = static_cast<std::int16_t>(drawn);
                        break;
                    }
                    case Op::DiscardTools: {
                        int discarded = 0;
                        for (const int player : players_on(step.side, run.who.player)) {
                            PlayerState& owner = game.player(player);
                            if (owner.active && owner.active->tool != kNoCard && !shielded(game, run, *owner.active)) {
                                for (CardIndex* tool : {&owner.active->tool2, &owner.active->tool}) {
                                    if (*tool != kNoCard) {
                                        owner.discard.push_back(*tool);
                                        *tool = kNoCard;
                                        ++discarded;
                                    }
                                }
                            }
                        }
                        run.value = static_cast<std::int16_t>(discarded);
                        break;
                    }
                    case Op::DiscardRandom:
                    case Op::DiscardDeckTop: {
                        const int count = step.count.kind == CountKind::None ? step.max : count_value(game, run, step.count) * (step.per > 0 ? step.per : 1);
                        int discarded = 0;
                        for (const int player : players_on(step.side, run.who.player)) {
                            PlayerState& owner = game.player(player);
                            for (int i = 0; i < count; ++i) {
                                if (step.op == Op::DiscardRandom) {
                                    if (owner.hand.empty()) {
                                        break;
                                    }
                                    const std::size_t at = game.rng.below(static_cast<std::uint32_t>(owner.hand.size()));
                                    const CardIndex card = owner.hand[at];
                                    owner.hand.erase_at(at);
                                    if (step.to == Zone::Deck) {
                                        show(game, run.who.player, card);
                                        owner.deck.push_back(card);
                                    } else {
                                        owner.discard.push_back(card);
                                    }
                                } else {
                                    if (owner.deck.empty()) {
                                        break;
                                    }
                                    if (step.from_bottom) {
                                        owner.discard.push_back(owner.deck[0]);
                                        owner.deck.erase_at(0);
                                    } else {
                                        owner.discard.push_back(owner.deck.pop_back());
                                    }
                                    deck_discarded(game, run, owner.discard.back());
                                }
                                ++discarded;
                            }
                            if (step.op == Op::DiscardRandom && step.to == Zone::Deck) {
                                shuffle_deck(game, player);
                            }
                        }
                        run.value = static_cast<std::int16_t>(discarded);
                        break;
                    }
                    case Op::IgnoreResistance:
                        run.ignore_resistance = true;
                        break;
                    case Op::HealSelf:
                        if (PokemonInPlay* self = find_pokemon(game, run.who.self)) {
                            run.value = static_cast<std::int16_t>(heal(game, *self, step.same_as_damage ? run.dealt : step.amount));
                        }
                        break;
                    case Op::HealTargets: {
                        int healed = 0;
                        for (const CardIndex id : run.targets) {
                            if (PokemonInPlay* target = find_pokemon(game, id)) {
                                const int here = heal(game, *target, step.per == 0 ? step.amount : step.amount + step.per * count_value(game, run, step.count, target));
                                healed += here;
                                if (here > 0 && step.discard_energy) {
                                    for (const CardIndex card : target->energy) {
                                        game.player(owner_of(card)).discard.push_back(card);
                                    }
                                    target->energy.clear();
                                }
                            }
                        }
                        if (run.targets.size() == 1) {
                            run.subject = run.targets[0];
                        }
                        run.value = static_cast<std::int16_t>(healed);
                        break;
                    }
                    case Op::TargetEnergyToHand:
                        if (PokemonInPlay* target = run.targets.empty() || kept_from_hand(game, run.targets[0]) ? nullptr : find_pokemon(game, run.targets[0])) {
                            PlayerState& owner = game.player(owner_of(target->id()));
                            for (const CardIndex card : target->energy) {
                                owner.hand.push_back(card);
                            }
                            target->energy.clear();
                        }
                        break;
                    case Op::AddLasting:
                        add_lasting(game, run, step);
                        break;
                    case Op::RevealDeck: {
                        CardZone& deck = p.deck;
                        const std::size_t look = std::min<std::size_t>(static_cast<std::size_t>(step.amount), deck.size());
                        const std::size_t first = step.from_bottom ? 0 : deck.size() - look;
                        std::vector<CardIndex> revealed(deck.begin() + static_cast<std::ptrdiff_t>(first), deck.begin() + static_cast<std::ptrdiff_t>(first + look));
                        int found = 0;
                        bool to_deck = false;
                        for (const CardIndex card : revealed) {
                            show(game, run.who.player, card);
                            show(game, opponent_of(run.who.player), card);
                            deck.remove(card);
                        }
                        for (const CardIndex card : revealed) {
                            const bool match = matches(step.filter, game.def(card));
                            found += match ? 1 : 0;
                            if ((match ? step.found_to : step.rest_to) == Zone::Deck) {
                                deck.push_back(card);
                                to_deck = true;
                            } else {
                                p.discard.push_back(card);
                                deck_discarded(game, run, card);
                            }
                        }
                        if (to_deck) {
                            shuffle_deck(game, run.who.player);
                        }
                        run.value = static_cast<std::int16_t>(found);
                        break;
                    }
                    case Op::DiscardFromPlay:
                        for (const CardIndex id : run.targets) {
                            discard_from_play(game, id);
                        }
                        break;
                    case Op::WinGame:
                        set_winner(game, run.who.player);
                        break;
                    case Op::SpreadChosen:
                        if (run.chosen.empty() || targetable(game, run, step).empty()) {
                            run.chosen.clear();
                            break;
                        }
                        if (step.opponent_chooses) {
                            game.pending.push_back(Decision{DecisionKind::ChoosePokemon, static_cast<std::uint8_t>(opponent_of(run.who.player)), 1, 1});
                            return false;
                        }
                        ask(game, run, DecisionKind::ChoosePokemon, 1, 1);
                        return false;
                    case Op::DiscardAttached:
                        for (const CardIndex id : run.targets) {
                            PokemonInPlay* target = find_pokemon(game, id);
                            if (target == nullptr) {
                                continue;
                            }
                            PlayerState& owner = game.player(owner_of(id));
                            if (target->tool2 != kNoCard && matches(step.filter, game.def(target->tool2))) {
                                owner.discard.push_back(target->tool2);
                                target->tool2 = kNoCard;
                            }
                            if (target->tool != kNoCard && matches(step.filter, game.def(target->tool))) {
                                owner.discard.push_back(target->tool);
                                target->tool = target->tool2;
                                target->tool2 = kNoCard;
                            }
                            for (std::size_t i = target->energy.size(); i-- > 0;) {
                                if (matches(step.filter, game.def(target->energy[i]))) {
                                    note_discarded(game, run, *target, target->energy[i]);
                                    owner.discard.push_back(target->energy[i]);
                                    target->energy.erase_at(i);
                                }
                            }
                        }
                        break;
                    case Op::MultiplyCounters:
                        if (step.each) {
                            int gathered = 0;
                            if (!rules::counter_moves_blocked(game)) {
                                PlayerState& owner = game.player(player_on(step.side, run.who.player));
                                for (const Slot slot : in_play_slots(owner)) {
                                    PokemonInPlay& pokemon = pokemon_at(owner, slot);
                                    if (!shielded(game, run, pokemon)) {
                                        gathered += pokemon.damage_counters;
                                        pokemon.damage_counters = 0;
                                    }
                                }
                            }
                            run.value = static_cast<std::int16_t>(gathered);
                            break;
                        }
                        for (const CardIndex id : run.targets) {
                            if (PokemonInPlay* target = find_pokemon(game, id)) {
                                target->damage_counters = static_cast<std::uint16_t>(target->damage_counters * step.amount);
                            }
                        }
                        break;
                    case Op::PrizesToDeck: {
                        const std::size_t count = p.prizes.size();
                        p.face_up_prizes.clear();
                        CardZone bottom;
                        while (!p.prizes.empty()) {
                            bottom.push_back(p.prizes.pop_back());
                        }
                        game.rng.shuffle(bottom);
                        for (const CardIndex card : bottom) {
                            for (CardSet& located : game.knowledge.located) {
                                located.erase(card);
                            }
                        }
                        for (const CardIndex card : p.deck) {
                            bottom.push_back(card);
                        }
                        p.deck = bottom;
                        for (std::size_t i = 0; i < count && !p.deck.empty(); ++i) {
                            const CardIndex prize = p.deck.pop_back();
                            for (CardSet& located : game.knowledge.located) {
                                located.erase(prize);
                            }
                            p.prizes.push_back(prize);
                        }
                        break;
                    }
                    case Op::ThisToHand:
                        if (p.resolving.remove(run.who.source)) {
                            p.hand.push_back(run.who.source);
                        }
                        break;
                    case Op::ShuffleThisIntoDeck:
                        if (p.resolving.remove(run.who.source)) {
                            p.deck.push_back(run.who.source);
                            shuffle_deck(game, run.who.player);
                        }
                        break;
                    case Op::SelfToDeckTop: {
                        PokemonInPlay pokemon;
                        if (!remove_from_play(game, run.who.self, pokemon)) {
                            break;
                        }
                        const CardIndex top = pokemon.top();
                        for (const CardIndex card : pokemon.stack) {
                            if (card != top) {
                                p.discard.push_back(card);
                            }
                        }
                        for (const CardIndex card : pokemon.energy) {
                            p.discard.push_back(card);
                        }
                        if (pokemon.tool != kNoCard) {
                            p.discard.push_back(pokemon.tool);
                        }
                        if (pokemon.tool2 != kNoCard) {
                            p.discard.push_back(pokemon.tool2);
                        }
                        p.deck.push_back(top);
                        show(game, run.who.player, top);
                        show(game, opponent_of(run.who.player), top);
                        break;
                    }
                    case Op::ApplySpecialCondition:
                        for (const int player : players_on(step.side, run.who.player)) {
                            PlayerState& target = game.player(player);
                            if (target.active && !shielded(game, run, *target.active) && matches_pokemon(game, step.filter, *target.active)) {
                                apply_special_condition(game, *target.active, step.special, step.max);
                            }
                        }
                        break;
                }
                ++run.pc;
                return true;
            }

            void end_turn_if_asked(GameState& game) {
                if (!game.flags.turn_ends || !game.effects.empty()) {
                    return;
                }
                game.flags.turn_ends = false;
                if (!game.pending.empty() && game.pending.back().kind == DecisionKind::MainPhase && game.pending.back().player == game.current_player) {
                    end_turn(game);
                }
            }

            void finish_run(GameState& game, const EffectRun& run) {
                switch (run.then) {
                    case AfterEffect::Nothing:
                        break;
                    case AfterEffect::FinishAttack:
                        finish_attack(game, run.who);
                        break;
                    case AfterEffect::FinishAbility:
                        handle_knockouts(game);
                        end_turn_if_asked(game);
                        if (game.phase == TurnPhase::EndOfTurn && game.effects.empty() && game.pending.empty() && !game.is_over()) {
                            continue_game(game);
                        }
                        break;
                    case AfterEffect::DiscardTrainer: {
                        PlayerState& p = game.player(run.who.player);
                        if (p.resolving.remove(run.who.source)) {
                            p.discard.push_back(run.who.source);
                        }
                        handle_knockouts(game); // Transformation Tome can swap in a Basic with less HP than its damage; also checks Bench limits
                        end_turn_if_asked(game);
                        break;
                    }
                }
            }

            void run_effects(GameState& game) {
                while (!game.effects.empty() && !game.is_over()) {
                    EffectRun& run = game.effects.back();
                    const Program& program = program_of(game, run.program);
                    if (run.pc >= program.size()) {
                        const EffectRun done = run;
                        game.effects.pop_back();
                        finish_run(game, done);
                        if (!game.pending.empty() && is_effect_decision(game.decision().kind)) {
                            return;
                        }
                        continue;
                    }
                    const bool done = run_step(game, run, program[run.pc]);
                    if (game.cards->has_attach_rules()) {
                        enforce_attach_rules(game);
                    }
                    if (!done) {
                        return;
                    }
                }
            }

            // The current step's choice is complete: carry on with the next step.
            void resume(GameState& game) {
                game.pending.pop_back();
                ++game.effects.back().pc;
                run_effects(game);
            }

            bool discard_has(const GameState& game, int player, const CardFilter& filter) {
                for (const CardIndex card : game.player(player).discard) {
                    if (matches(filter, game.def(card))) {
                        return true;
                    }
                }
                return false;
            }

        } // namespace

        bool is_effect_decision(DecisionKind kind) {
            return kind == DecisionKind::ChooseCards || kind == DecisionKind::ChoosePokemon || kind == DecisionKind::ChooseYesNo ||
                   kind == DecisionKind::ChooseAttack || kind == DecisionKind::CustomChoice;
        }

        bool holds_for(const GameState& game, int player, CardIndex self, const std::vector<Condition>& conditions) {
            if (conditions.empty()) {
                return true;
            }
            EffectRun run;
            run.who.player = static_cast<std::uint8_t>(player);
            run.who.self = self;
            return std::all_of(conditions.begin(), conditions.end(), [&](const Condition& condition) { return condition_holds(game, player, condition, kNoCard, &run); });
        }

        int count_for(const GameState& game, int player, CardIndex self, const Count& count) {
            EffectRun run;
            run.who.player = static_cast<std::uint8_t>(player);
            run.who.self = self;
            return count_value(game, run, count);
        }

        bool condition_holds(const GameState& game, int player, const Condition& condition, CardIndex playing, const EffectRun* run) {
            const PlayerState& p = game.player(player);
            const PlayerState& opponent = game.player(opponent_of(player));
            switch (condition.kind) {
                case ConditionKind::HandBesides: {
                    const std::size_t others = p.hand.size() - (p.hand.contains(playing) ? 1 : 0);
                    return static_cast<int>(others) >= condition.value;
                }
                case ConditionKind::PrizesExactly:
                    return static_cast<int>(p.prizes.size()) == condition.value;
                case ConditionKind::KnockedOutLastTurn:
                    return game.history.opponents_last_turn().knocked_out[static_cast<std::size_t>(player)] > 0;
                case ConditionKind::KnockedOutByAttackLastTurn:
                    return game.history.opponents_last_turn().knocked_out_by_attack[static_cast<std::size_t>(player)] > 0;
                case ConditionKind::HandHas:
                    return std::any_of(p.hand.begin(), p.hand.end(), [&](CardIndex card) {
                        return card != playing && matches(condition.filter, game.def(card));
                    });
                case ConditionKind::BenchHas:
                    return std::any_of(p.bench.begin(), p.bench.end(), [&](const PokemonInPlay& pokemon) {
                        return matches_pokemon(game, condition.filter, pokemon);
                    });
                case ConditionKind::ActiveIs:
                    return p.active && matches_pokemon(game, condition.filter, *p.active);
                case ConditionKind::SelfHasEnergy: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && std::any_of(self->energy.begin(), self->energy.end(), [&](CardIndex card) {
                               return matches(condition.filter, game.def(card));
                           });
                }
                case ConditionKind::YouHaveDamaged:
                    for (const Slot slot : damaged_slots(game, player)) {
                        if (matches_pokemon(game, condition.filter, pokemon_at(p, slot))) {
                            return true;
                        }
                    }
                    return false;
                case ConditionKind::ActiveDamaged:
                    return p.active && p.active->damage_counters > 0;
                case ConditionKind::SelfIs: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && matches_pokemon(game, condition.filter, *self);
                }
                case ConditionKind::StadiumInPlay: {
                    const CardIndex stadium = rules::stadium_in_play(game);
                    return stadium != kNoCard && (condition.value == 0 || matches(condition.filter, game.def(stadium)));
                }
                case ConditionKind::CountAtLeast: {
                    EffectRun counting;
                    counting.who.player = static_cast<std::uint8_t>(player);
                    return count_value(game, run != nullptr ? *run : counting, condition.count) >= condition.value;
                }
                case ConditionKind::EnergySameAsOpponentActive:
                case ConditionKind::EnergyMoreThanOpponentActive: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    if (self == nullptr || !opponent.active) {
                        return false;
                    }
                    const std::size_t mine = self->energy.size();
                    const std::size_t theirs = opponent.active->energy.size();
                    return condition.kind == ConditionKind::EnergySameAsOpponentActive ? mine == theirs : mine > theirs;
                }
                case ConditionKind::OpponentActiveAffected:
                    return opponent.active && opponent.active->special.any();
                case ConditionKind::SelfHealed: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && self->healed_turn == game.turn;
                }
                case ConditionKind::SelfUsedLastTurn: {
                    const TurnRecord& last = game.history.your_last_turn();
                    return run != nullptr && last.player == player && last.attacker == run->who.self && last.attack.text_from != kNoCard &&
                           game.def(last.attack.text_from).attacks[last.attack.index].name == condition.filter.has_attack;
                }
                case ConditionKind::CountBetween: {
                    EffectRun counting;
                    counting.who.player = static_cast<std::uint8_t>(player);
                    const int counted = count_value(game, run != nullptr ? *run : counting, condition.count);
                    return counted >= condition.value && (condition.at_most < 0 || counted <= condition.at_most);
                }
                case ConditionKind::SelfAffectedBy: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    if (self == nullptr) {
                        return false;
                    }
                    return std::any_of(condition.affected.begin(), condition.affected.end(), [&](SpecialCondition special) {
                        switch (special) {
                            case SpecialCondition::Asleep:
                                return self->special.asleep;
                            case SpecialCondition::Paralyzed:
                                return self->special.paralyzed;
                            case SpecialCondition::Confused:
                                return self->special.confused;
                            case SpecialCondition::Burned:
                                return self->special.burned;
                            case SpecialCondition::Poisoned:
                                return self->special.poison > 0;
                        }
                        return false;
                    });
                }
                case ConditionKind::OwnStadiumInPlay:
                    return p.stadium != kNoCard;
                case ConditionKind::AllBenched:
                    return !p.bench.empty() &&
                           std::all_of(p.bench.begin(), p.bench.end(), [&](const PokemonInPlay& pokemon) { return matches_pokemon(game, condition.filter, pokemon); });
                case ConditionKind::NotFirstTurn:
                    return game.turn > 2;
                case ConditionKind::AllInPlay: {
                    const FixedVector<Slot, kMaxBenchSize + 1> slots = in_play_slots(p);
                    return std::all_of(slots.begin(), slots.end(), [&](Slot slot) { return matches_pokemon(game, condition.filter, pokemon_at(p, slot)); });
                }
                case ConditionKind::PromotedThisTurn: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && self->promoted_turn == game.turn;
                }
                case ConditionKind::KnockedOutLastTurnMatching: {
                    const TurnRecord& last = game.history.opponents_last_turn();
                    return std::any_of(last.knock_outs.begin(), last.knock_outs.end(), [&](const KnockOutRecord& out) {
                        return out.owner == player && (condition.value == 0 || out.by_attack) && matches(condition.filter, game.def(out.top));
                    });
                }
                case ConditionKind::NotUsedLastTurn: {
                    const TurnRecord& last = game.history.your_last_turn();
                    return last.player != player || last.attack.text_from == kNoCard ||
                           game.def(last.attack.text_from).attacks[last.attack.index].name != condition.filter.has_attack;
                }
                case ConditionKind::SecondPlayersFirstTurn:
                    return (game.turn == 2) != (condition.value == 1);
                case ConditionKind::SubjectIs: {
                    const PokemonInPlay* subject = run != nullptr ? find_pokemon(game, run->subject) : nullptr;
                    return subject != nullptr && matches_pokemon(game, condition.filter, *subject);
                }
                case ConditionKind::SubjectIsSelf:
                    return run != nullptr && run->subject != kNoCard && run->subject == run->who.self;
                case ConditionKind::SubjectActive: {
                    const PokemonInPlay* subject = run != nullptr ? find_pokemon(game, run->subject) : nullptr;
                    return subject != nullptr && rules::is_active(game, *subject);
                }
                case ConditionKind::ActiveAffectedBy:
                    return p.active && std::any_of(condition.affected.begin(), condition.affected.end(),
                                                   [&](SpecialCondition special) { return has_special_condition(p.active->special, special); });
                case ConditionKind::OpponentStadiumInPlay:
                    return opponent.stadium != kNoCard;
                case ConditionKind::WeakToOpponentActive: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    if (self == nullptr || !opponent.active) {
                        return false;
                    }
                    const auto weakness = rules::weakness(game, *self);
                    return weakness && rules::types(game, *opponent.active).contains(weakness->type);
                }
                case ConditionKind::DamageTakenAtLeast: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && self->damaged_turn == game.turn && self->damage_taken >= condition.value;
                }
                case ConditionKind::SelfActive: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && rules::is_active(game, *self);
                }
                case ConditionKind::SelfRetreatExactly: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && rules::retreat_cost(game, *self) == condition.value;
                }
                case ConditionKind::YourFirstTurn:
                    return game.turn <= 2;
                case ConditionKind::OpponentActiveKnockedOut:
                    return opponent.active && rules::is_knocked_out(game, *opponent.active);
                case ConditionKind::OtherUsedLastTurn: {
                    const TurnRecord& last = game.history.your_last_turn();
                    if (run == nullptr || last.player != player || last.attacker == kNoCard || last.attacker == run->who.self) {
                        return false;
                    }
                    const PokemonInPlay* other = find_pokemon(game, last.attacker);
                    return other != nullptr ? matches_pokemon(game, condition.filter, *other) : matches(condition.filter, game.def(last.attacker));
                }
                case ConditionKind::MorePrizesThanOpponent:
                    return p.prizes.size() > opponent.prizes.size();
                case ConditionKind::InPlayHas:
                    for (const Slot slot : in_play_slots(p)) {
                        if (matches_pokemon(game, condition.filter, pokemon_at(p, slot))) {
                            return true;
                        }
                    }
                    return false;
                case ConditionKind::YourEnergyHas:
                    for (const Slot slot : in_play_slots(p)) {
                        for (const CardIndex card : pokemon_at(p, slot).energy) {
                            if (matches(condition.filter, game.def(card))) {
                                return true;
                            }
                        }
                    }
                    return false;
                case ConditionKind::AttachedToActive:
                    return run != nullptr && run->attached_to_active;
                case ConditionKind::Custom:
                    return custom_condition(game, player, condition.custom);
                case ConditionKind::HasBenched:
                    return !p.bench.empty();
                case ConditionKind::OpponentHasBenched:
                    return !opponent.bench.empty();
                case ConditionKind::BenchNotFull:
                    return p.bench.size() < rules::bench_size(game, player);
                case ConditionKind::DiscardHas:
                    return discard_has(game, player, condition.filter);
                case ConditionKind::ValueAtLeast:
                    return run != nullptr && run->value >= condition.value;
                case ConditionKind::OpponentPrizesAtMost:
                    return static_cast<int>(opponent.prizes.size()) <= condition.value;
                case ConditionKind::TargetEvolved: {
                    const PokemonInPlay* target = run != nullptr && run->target_index < run->targets.size() ? find_pokemon(game, run->targets[run->target_index]) : nullptr;
                    return target != nullptr && target->stack.size() > 1;
                }
                case ConditionKind::OpponentPrizesExactly:
                    return static_cast<int>(opponent.prizes.size()) == condition.value;
                case ConditionKind::SharesType:
                    return shares_type(game, player);
                case ConditionKind::SelfEnergyAtLeast: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && static_cast<int>(self->energy.size()) >= condition.value;
                }
                case ConditionKind::OpponentActiveIs:
                    return opponent.active && matches_pokemon(game, condition.filter, *opponent.active);
                case ConditionKind::OpponentActiveDamaged:
                    return opponent.active && opponent.active->damage_counters > 0;
                case ConditionKind::OpponentActiveHas:
                    return opponent.active && (condition.value != 0 ? opponent.active->special.any() : has_special_condition(opponent.active->special, condition.special));
                case ConditionKind::OpponentDiscardHas:
                    return discard_has(game, opponent_of(player), condition.filter);
                case ConditionKind::OpponentHandAtMost:
                    return static_cast<int>(opponent.hand.size()) <= condition.value;
                case ConditionKind::OpponentHandExactly:
                    return static_cast<int>(opponent.hand.size()) == condition.value;
                case ConditionKind::HandsEqual:
                    return p.hand.size() == opponent.hand.size();
                case ConditionKind::SupporterPlayed:
                    return game.current_player == player && game.flags.supporter != kNoCard && matches(condition.filter, game.def(game.flags.supporter));
                case ConditionKind::OpponentRetreatAtLeast:
                    return opponent.active && rules::retreat_cost(game, *opponent.active) >= condition.value;
                case ConditionKind::OpponentRetreatAtMost:
                    return opponent.active && rules::retreat_cost(game, *opponent.active) <= condition.value;
                case ConditionKind::OpponentInPlayHas:
                    for (const Slot slot : in_play_slots(opponent)) {
                        if (matches_pokemon(game, condition.filter, pokemon_at(opponent, slot))) {
                            return true;
                        }
                    }
                    return false;
                case ConditionKind::SelfNoEnergy: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && self->energy.empty();
                }
                case ConditionKind::SelfHpAtMost: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && rules::remaining_hp(game, *self) <= condition.value;
                }
                case ConditionKind::SelfEvolvedFrom: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && self->turn_played == game.turn && self->stack.size() >= 2 &&
                           game.def(self->stack[self->stack.size() - 2]).name == condition.filter.name;
                }
                case ConditionKind::SelfAffected: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && self->special.any();
                }
                case ConditionKind::SelfDamaged: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && (self->damage_counters > 0) == (condition.value != 0);
                }
                case ConditionKind::ExtraEnergyAtLeast: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    if (self == nullptr || run->program.kind != ProgramKind::Attack) {
                        return false;
                    }
                    const std::size_t cost = game.def(run->program.card).attacks[run->program.index].cost.size();
                    return rules::energy_units(game, *self) >= cost + static_cast<std::size_t>(std::max(condition.value, 0));
                }
                case ConditionKind::SelfHasTool: {
                    const PokemonInPlay* self = run != nullptr ? find_pokemon(game, run->who.self) : nullptr;
                    return self != nullptr && self->tool != kNoCard && matches(condition.filter, game.def(self->tool));
                }
                case ConditionKind::HandBesidesAtMost: {
                    const std::size_t others = p.hand.size() - (p.hand.contains(playing) ? 1 : 0);
                    return static_cast<int>(others) <= condition.value;
                }
                case ConditionKind::BenchDamaged:
                    return std::any_of(p.bench.begin(), p.bench.end(), [](const PokemonInPlay& pokemon) { return pokemon.damage_counters > 0; });
            }
            return false;
        }

        bool requirements_met(const GameState& game, int player, CardIndex card) {
            for (const Condition& condition : game.def(card).conditions) {
                if (!condition_holds(game, player, condition, card)) {
                    return false;
                }
            }
            return true;
        }

        void start_effect(GameState& game, const EffectContext& who, ProgramRef program, AfterEffect then, CardIndex subject) {
            game.effects.push_back(make_run(game, who, program, then, subject));
            run_effects(game);
        }

        void queue_effect(GameState& game, const EffectContext& who, ProgramRef program, AfterEffect then, CardIndex subject) {
            if (game.is_over()) {
                return;
            }
            if (game.effects.empty()) {
                start_effect(game, who, program, then, subject);
                return;
            }
            game.effects.push_back(make_run(game, who, program, then, subject)); // the running loop picks it up next
        }

        void discard_from_play(GameState& game, CardIndex id) {
            PokemonInPlay pokemon;
            if (!remove_from_play(game, id, pokemon)) {
                return;
            }
            PlayerState& p = game.player(owner_of(id));
            for (const CardIndex card : pokemon.stack) {
                p.discard.push_back(card);
            }
            for (const CardIndex card : pokemon.energy) {
                p.discard.push_back(card);
            }
            if (pokemon.tool != kNoCard) {
                p.discard.push_back(pokemon.tool);
            }
            if (pokemon.tool2 != kNoCard) {
                p.discard.push_back(pokemon.tool2);
            }
        }

        void enforce_attach_rules(GameState& game) {
            for (int player = 0; player < kPlayers; ++player) {
                PlayerState& p = game.player(player);
                for (const Slot slot : in_play_slots(p)) {
                    PokemonInPlay& pokemon = pokemon_at(p, slot);
                    for (std::size_t i = pokemon.energy.size(); i-- > 0;) {
                        const auto& only = game.def(pokemon.energy[i]).attach_filter;
                        if (only && !matches_pokemon(game, *only, pokemon)) {
                            game.player(owner_of(pokemon.energy[i])).discard.push_back(pokemon.energy[i]);
                            pokemon.energy.erase_at(i);
                        }
                    }
                    if (pokemon.tool2 != kNoCard && !rules::can_have_second_tool(game, pokemon)) {
                        game.player(owner_of(pokemon.tool2)).discard.push_back(pokemon.tool2);
                        pokemon.tool2 = kNoCard;
                    }
                }
            }
        }

        void add_effect_choice_actions(const GameState& game, std::vector<Action>& out) {
            const Decision& decision = game.decision();
            const EffectRun& run = game.effects.back();
            switch (decision.kind) {
                case DecisionKind::ChooseCards: {
                    std::vector<const CardDef*> seen;
                    for (const CardIndex card : choosable(game, run, current_step(game))) {
                        const CardDef* def = &game.def(card);
                        if (std::find(seen.begin(), seen.end(), def) == seen.end()) {
                            seen.push_back(def);
                            out.push_back(Action{ActionKind::ChooseCard, card, kActiveSlot, 0});
                        }
                    }
                    if (run.chosen.size() >= decision.target) {
                        out.push_back(Action{ActionKind::ChooseDone, kNoCard, kActiveSlot, 0});
                    }
                    break;
                }
                case DecisionKind::ChoosePokemon: {
                    const Step& step = current_step(game);
                    if (step.op == Op::ChooseBenched) {
                        const PlayerState& p = game.player(player_on(step.side, run.who.player));
                        for (std::size_t i = 0; i < p.bench.size(); ++i) {
                            if (matches_pokemon(game, step.filter, p.bench[i]) && (step.opponent_chooses || !shielded(game, run, p.bench[i]))) {
                                out.push_back(Action{ActionKind::ChoosePokemon, kNoCard, bench_slot(i), 0});
                            }
                        }
                        break;
                    }
                    if (step.op == Op::ChooseCounterSource) {
                        for (const Slot slot : counter_sources(game, run, step)) {
                            out.push_back(Action{ActionKind::ChoosePokemon, kNoCard, slot, 0});
                        }
                        break;
                    }
                    if (step.op == Op::ChooseDestination) {
                        for (const Slot slot : destinations(game, run, step)) {
                            out.push_back(Action{ActionKind::ChoosePokemon, kNoCard, slot, 0});
                        }
                        break;
                    }
                    for (const Slot slot : targetable(game, run, step)) {
                        if (step.op != Op::PlaceCounters || slot >= run.value) {
                            out.push_back(Action{ActionKind::ChoosePokemon, kNoCard, slot, 0});
                        }
                    }
                    if (step.op == Op::ChooseTargets && run.targets.size() >= decision.target) {
                        out.push_back(Action{ActionKind::ChooseDone, kNoCard, kActiveSlot, 0});
                    }
                    break;
                }
                case DecisionKind::ChooseAttack:
                    for (const Action& option : copy_options(game, run, current_step(game))) {
                        out.push_back(option);
                    }
                    if (decision.target == 0) {
                        out.push_back(Action{ActionKind::ChooseDone, kNoCard, kActiveSlot, 0});
                    }
                    break;
                case DecisionKind::CustomChoice:
                    add_custom_actions(game, run, current_step(game), out);
                    break;
                case DecisionKind::ChooseYesNo:
                    out.push_back(Action{ActionKind::AnswerYes, kNoCard, kActiveSlot, 0});
                    out.push_back(Action{ActionKind::AnswerNo, kNoCard, kActiveSlot, 0});
                    break;
                default:
                    throw std::logic_error("add_effect_choice_actions: not an effect decision");
            }
        }

        void apply_effect_choice(GameState& game, const Action& action) {
            EffectRun& run = game.effects.back();
            switch (action.kind) {
                case ActionKind::ChooseCard:
                    if (game.decision().kind == DecisionKind::CustomChoice) {
                        apply_custom(game, run, current_step(game), action);
                        resume(game);
                        break;
                    }
                    run.chosen.push_back(action.card);
                    if (run.chosen.size() >= game.decision().amount) {
                        resume(game);
                    }
                    break;
                case ActionKind::ChooseDone:
                case ActionKind::AnswerYes:
                    if (action.kind == ActionKind::AnswerYes && (current_step(game).op == Op::FlipCoins || current_step(game).op == Op::FlipUntilTails)) {
                        game.pending.pop_back();
                        run_effects(game);
                        break;
                    }
                    resume(game);
                    break;
                case ActionKind::ChoosePokemon: {
                    const Step& step = current_step(game);
                    const int owner = player_on(step.side, run.who.player);
                    PokemonInPlay& pokemon = pokemon_at(game.player(owner), action.target);
                    if (step.op == Op::ChooseBenched || step.op == Op::ChooseCounterSource || step.op == Op::ChooseDestination) {
                        run.chosen_pokemon = pokemon.id();
                        resume(game);
                    } else if (step.op == Op::SpreadChosen) {
                        const CardIndex card = run.chosen.back();
                        run.chosen.pop_back();
                        if (take_card(game, run, step.to, card)) {
                            pokemon.energy.push_back(card);
                            run.subject = pokemon.id();
                            ++run.value;
                        }
                        game.pending.pop_back();
                        run_effects(game);
                    } else if (step.op == Op::ChooseTargets) {
                        run.targets.push_back(pokemon.id());
                        if (run.targets.size() >= game.decision().amount) {
                            resume(game);
                        }
                    } else {
                        pokemon.damage_counters = static_cast<std::uint16_t>(pokemon.damage_counters + 1);
                        run.value = static_cast<std::int16_t>(action.target);
                        if (--game.pending.back().amount == 0) {
                            resume(game);
                        }
                    }
                    break;
                }
                case ActionKind::ChooseAttack:
                    run.chosen_attack = AttackRef{action.card, action.amount};
                    resume(game);
                    break;
                case ActionKind::AnswerNo:
                    if (current_step(game).op == Op::FlipCoins || current_step(game).op == Op::FlipUntilTails) {
                        resume(game);
                        break;
                    }
                    game.pending.pop_back();
                    run.pc = current_step(game).jump;
                    run_effects(game);
                    break;
                default:
                    throw std::logic_error("apply_effect_choice: not an answer to an effect decision");
            }
        }

    } // namespace detail

    int choice_owner(const GameState& game) {
        if (game.is_over()) {
            return game.current_player;
        }
        const Decision decision = game.decision();
        if (decision.kind != DecisionKind::ChoosePokemon || game.effects.empty()) {
            return decision.player;
        }
        const EffectRun& run = game.effects.back();
        const Step& step = detail::current_step(game);
        if (step.op == Op::ChooseDestination) {
            return run.who.player;
        }
        if (step.op == Op::SpreadChosen) {
            return step.opponent_chooses ? opponent_of(run.who.player) : run.who.player;
        }
        return detail::player_on(step.side, run.who.player);
    }

} // namespace pokebot