#include "engine/rules/rules.hpp"

#include <algorithm>

#include "engine/internal.hpp"

namespace pokebot::rules {

    namespace {

        EnergyList to_list(const std::vector<EnergyType>& energy) {
            EnergyList list;
            for (const EnergyType type : energy) {
                list.push_back(type);
            }
            return list;
        }

        bool attacker_has_type(const GameState& game, const PokemonInPlay& attacker, EnergyType type) {
            return types(game, attacker).contains(type);
        }

        // A lasting effect of this kind on this player (and this Pokemon, unless it's player-wide) this turn.
        bool lasting_matches(const GameState& game, const LastingEffect& effect, const PokemonInPlay& pokemon);

        bool lasting_applies(const GameState& game, LastingKind kind, int player, CardIndex pokemon) {
            for (const LastingEffect& effect : game.lasting) {
                if (effect.kind == kind && effect.turn == game.turn && effect.player == player &&
                    (effect.pokemon == kNoCard || effect.pokemon == pokemon)) {
                    if (effect.filtered && pokemon != kNoCard) {
                        const PokemonInPlay* in_play = detail::find_pokemon(game, pokemon);
                        if (in_play == nullptr || !lasting_matches(game, effect, *in_play)) {
                            continue;
                        }
                    }
                    return true;
                }
            }
            return false;
        }

        int lasting_amount(const GameState& game, LastingKind kind, const PokemonInPlay& pokemon) {
            int total = 0;
            for (const LastingEffect& effect : game.lasting) {
                if (effect.kind == kind && effect.turn == game.turn && effect.pokemon == pokemon.id()) {
                    total += effect.amount;
                }
            }
            return total;
        }

        bool abilities_locked(const GameState& game, const PokemonInPlay& pokemon);

        struct Locks {
            FixedVector<Passive, 32> found;
            bool overflow = false;
        };

        bool locked_by(const GameState& game, const Locks& locks, const PokemonInPlay& pokemon);

        // Calls visit(modifier, owner, holder) for every passive modifier in play: the Stadium's, each Tool's and each
        // Ability's. holder is the Pokemon a Tool is attached to or the Pokemon with the Ability, or nullptr for a Stadium.
        template <class Visit>
        void visit_modifiers(const GameState& game, Visit visit, const Locks* locks) {
            const CardIndex stadium = stadium_in_play(game);
            if (stadium != kNoCard) {
                for (const Modifier& m : game.def(stadium).modifiers) {
                    visit(m, owner_of(stadium), nullptr);
                }
            }
            const bool energy = game.cards->has_energy_modifiers();
            for (int p = 0; p < kPlayers; ++p) {
                const PlayerState& player = game.player(p);
                const auto each_pokemon = [&](const PokemonInPlay& pokemon) {
                    if (pokemon.tool != kNoCard && tools_work(game)) {
                        for (const Modifier& m : game.def(pokemon.tool).modifiers) {
                            visit(m, p, &pokemon);
                        }
                    }
                    if (pokemon.tool2 != kNoCard && tools_work(game)) {
                        for (const Modifier& m : game.def(pokemon.tool2).modifiers) {
                            visit(m, p, &pokemon);
                        }
                    }
                    if (energy) {
                        for (const CardIndex card : pokemon.energy) {
                            for (const Modifier& m : game.def(card).modifiers) {
                                visit(m, p, &pokemon);
                            }
                        }
                    }
                    if (locks != nullptr && locked_by(game, *locks, pokemon)) {
                        return;
                    }
                    for (const Ability& ability : game.def(pokemon.top()).abilities) {
                        for (const Modifier& m : ability.modifiers) {
                            visit(m, p, &pokemon);
                        }
                    }
                };
                if (player.active) {
                    each_pokemon(*player.active);
                }
                for (const PokemonInPlay& pokemon : player.bench) {
                    each_pokemon(pokemon);
                }
            }
        }

        Locks locks_in_play(const GameState& game) {
            Locks locks;
            visit_modifiers(
                game,
                [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                    if (m.what != Modifies::NoAbilities) {
                        return;
                    }
                    if (locks.found.full()) {
                        locks.overflow = true;
                        return;
                    }
                    locks.found.push_back(Passive{&m, owner, holder});
                },
                nullptr);
            return locks;
        }

        template <class Visit>
        void each_modifier(const GameState& game, Visit visit) {
            if (!game.cards->has_modifier(Modifies::NoAbilities)) {
                visit_modifiers(game, visit, nullptr);
                return;
            }
            const Locks locks = locks_in_play(game);
            visit_modifiers(game, visit, locks.found.empty() && !locks.overflow ? nullptr : &locks);
        }

        struct InPlay {
            const GameState& game;

            template <class Visit>
            void operator()(Visit visit) const {
                each_modifier(game, visit);
            }
        };

        struct Listed {
            const GameState& game;
            const Passives& passives;

            template <class Visit>
            void operator()(Visit visit) const {
                if (!passives.complete) {
                    each_modifier(game, visit);
                    return;
                }
                for (const Passive& passive : passives.found) {
                    visit(*passive.modifier, passive.owner, passive.holder);
                }
            }
        };

        bool applies(const GameState& game, const Modifier& m, int owner, const PokemonInPlay* holder, const PokemonInPlay& target) {
            bool in_reach = false;
            switch (m.to) {
                case AppliesTo::Holder:
                    in_reach = holder != nullptr && holder->id() == target.id();
                    break;
                case AppliesTo::Yours:
                    in_reach = owner_of(target.id()) == owner;
                    break;
                case AppliesTo::Opponents:
                    in_reach = owner_of(target.id()) != owner;
                    break;
                case AppliesTo::All:
                    in_reach = true;
                    break;
            }
            if ((m.only_if_active || m.only_if_benched) && (holder == nullptr || is_active(game, *holder) != m.only_if_active)) {
                return false;
            }
            if ((m.only_target_active || m.only_target_benched) && is_active(game, target) != m.only_target_active) {
                return false;
            }
            if ((m.only_if_target_energy && target.energy.empty()) || (m.only_if_holder_tool && (holder == nullptr || holder->tool == kNoCard))) {
                return false;
            }
            if (!m.only_with_stadium.empty()) {
                const CardIndex stadium = stadium_in_play(game);
                if (stadium == kNoCard || game.def(stadium).name != m.only_with_stadium) {
                    return false;
                }
            }
            if (!m.except_ability.empty()) {
                const auto& abilities = game.def(target.top()).abilities;
                if (std::any_of(abilities.begin(), abilities.end(), [&](const Ability& ability) { return ability.name == m.except_ability; })) {
                    return false;
                }
            }
            return in_reach && matches(m.filter, game.def(target.top())) && (!m.only_if_poisoned || target.special.poison > 0) &&
                   (m.conditions.empty() || detail::holds_for(game, owner, target.id(), m.conditions));
        }

        bool abilities_locked(const GameState& game, const PokemonInPlay& pokemon) {
            bool locked = false;
            visit_modifiers(
                game,
                [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                    locked = locked || (m.what == Modifies::NoAbilities && applies(game, m, owner, holder, pokemon));
                },
                nullptr);
            return locked;
        }

        bool locked_by(const GameState& game, const Locks& locks, const PokemonInPlay& pokemon) {
            if (locks.overflow) {
                return abilities_locked(game, pokemon);
            }
            return std::any_of(locks.found.begin(), locks.found.end(),
                               [&](const Passive& lock) { return applies(game, *lock.modifier, lock.owner, lock.holder, pokemon); });
        }

        template <class Test>
        bool any_modifier(const GameState& game, Modifies what, Test test) {
            if (!game.cards->has_modifier(what)) {
                return false;
            }
            bool found = false;
            each_modifier(game, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                found = found || (m.what == what && test(m, owner, holder));
            });
            return found;
        }

        struct Stacks {
            std::vector<const Modifier*> seen;

            bool counts(const Modifier& m) {
                if (!m.no_stack) {
                    return true;
                }
                if (std::any_of(seen.begin(), seen.end(), [&](const Modifier* other) { return *other == m; })) {
                    return false;
                }
                seen.push_back(&m);
                return true;
            }
        };

        int modifier_amount(const GameState& game, const Modifier& m, int owner, CardIndex self) {
            return m.add + (m.per != 0 ? m.per * std::max(detail::count_for(game, owner, self, m.count), 0) : 0);
        }

        int stacked_total(const GameState& game, Modifies what, const PokemonInPlay& pokemon) {
            if (!game.cards->has_modifier(what)) {
                return 0;
            }
            int total = 0;
            Stacks stacks;
            each_modifier(game, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                if (m.what == what && applies(game, m, owner, holder, pokemon) && stacks.counts(m)) {
                    total += m.add;
                }
            });
            return total;
        }

        bool lasting_on(const GameState& game, const LastingEffect& effect, LastingKind kind, const PokemonInPlay& pokemon) {
            return effect.kind == kind && effect.turn == game.turn && effect.pokemon == pokemon.id();
        }

        bool lasting_matches(const GameState& game, const LastingEffect& effect, const PokemonInPlay& pokemon) {
            if (!effect.filtered) {
                return true;
            }
            const CardDef& def = game.def(effect.source.card);
            const Program* program = &def.program;
            if (effect.source.kind == ProgramKind::Attack) {
                program = &def.attacks[effect.source.index].program;
            } else if (effect.source.kind == ProgramKind::Ability) {
                program = &def.abilities[effect.source.index].program;
            }
            return effect.step >= program->size() || detail::matches_pokemon(game, (*program)[effect.step].filter, pokemon);
        }

        struct ModifierTotals {
            int dealt = 0;
            int taken = 0;
            bool prevented = false;
            int prevent_at_least = 0;
        };

        template <class Walk>
        ModifierTotals modifier_totals(const GameState& game, const Walk& walk, const PokemonInPlay& attacker, const PokemonInPlay& defender, bool defender_active,
                                       bool defender_effects) {
            ModifierTotals totals;
            Stacks stacks;
            const bool opponents = owner_of(attacker.id()) != owner_of(defender.id());
            walk([&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                if (m.what == Modifies::DamageDealt) {
                    if (defender_active && applies(game, m, owner, holder, attacker) && (!m.only_vs_ex || game.def(defender.top()).rules.ex) &&
                        detail::matches_pokemon(game, m.against, defender) && stacks.counts(m)) {
                        totals.dealt += modifier_amount(game, m, owner, attacker.id());
                    }
                } else if (m.what == Modifies::DamageTaken) {
                    if (defender_effects && (!m.from_opponent || opponents) && applies(game, m, owner, holder, defender) && detail::matches_pokemon(game, m.from, attacker) &&
                        stacks.counts(m)) {
                        totals.taken += m.add;
                    }
                } else if (m.what == Modifies::PreventDamage) {
                    if (!m.flip && defender_effects && opponents && applies(game, m, owner, holder, defender) && detail::matches_pokemon(game, m.from, attacker)) {
                        if (m.at_least > 0) {
                            totals.prevent_at_least = totals.prevent_at_least == 0 ? m.at_least : std::min(totals.prevent_at_least, m.at_least);
                        } else {
                            totals.prevented = true;
                        }
                    }
                }
            });
            return totals;
        }

        int attacker_side(const GameState& game, const PokemonInPlay& attacker, const PokemonInPlay& defender, int damage) {
            const int player = owner_of(attacker.id());
            const bool defender_ex = game.def(defender.top()).rules.ex;
            const CardDef& attacking = game.def(attacker.top());
            for (const LastingEffect& effect : game.lasting) {
                if (effect.kind == LastingKind::DamageBonus && effect.turn == game.turn && effect.player == player &&
                    (effect.attack.text_from == kNoCard || effect.attack == game.history.this_turn().attack) &&
                    (effect.pokemon == kNoCard || effect.pokemon == attacker.id()) && is_active(game, defender) && (!effect.only_ex || defender_ex) &&
                    (!effect.attacker_no_rule_box || !attacking.rules.ex) &&
                    (!effect.attacker_type || std::find(attacking.types.begin(), attacking.types.end(), *effect.attacker_type) != attacking.types.end())) {
                    damage += effect.amount;
                }
                if (lasting_on(game, effect, LastingKind::DealsLess, attacker)) {
                    damage -= effect.amount;
                }
            }
            return damage;
        }

        template <class Walk>
        int max_hp_from(const GameState& game, const Walk& walk, const PokemonInPlay& pokemon) {
            int hp = game.def(pokemon.top()).hp;
            if (!game.cards->has_modifier(Modifies::MaxHp)) {
                return hp;
            }
            Stacks stacks;
            walk([&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                if (m.what == Modifies::MaxHp && applies(game, m, owner, holder, pokemon) && stacks.counts(m)) {
                    hp += modifier_amount(game, m, owner, pokemon.id());
                }
            });
            return hp;
        }

        template <class Walk>
        std::optional<Weakness> weakness_from(const GameState& game, const Walk& walk, const PokemonInPlay& pokemon) {
            std::optional<Weakness> w = game.def(pokemon.top()).weakness;
            for (const LastingEffect& effect : game.lasting) {
                if (lasting_on(game, effect, LastingKind::NoWeakness, pokemon)) {
                    return std::nullopt;
                }
            }
            for (const LastingEffect& effect : game.lasting) {
                if (lasting_on(game, effect, LastingKind::Weakness, pokemon) && effect.attacker_type) {
                    return Weakness{*effect.attacker_type, w ? w->multiplier : 2};
                }
            }
            if (!game.cards->has_modifier(Modifies::WeaknessType)) {
                return w;
            }
            walk([&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                if (m.what == Modifies::WeaknessType && applies(game, m, owner, holder, pokemon)) {
                    w = Weakness{*m.type, w ? w->multiplier : 2};
                }
            });
            return w;
        }

        template <class Walk>
        int apply_weakness(const GameState& game, const Walk& walk, const PokemonInPlay& attacker, const PokemonInPlay& defender, int damage, bool printed) {
            const auto w = printed ? game.def(defender.top()).weakness : weakness_from(game, walk, defender);
            if (w && attacker_has_type(game, attacker, w->type)) {
                int multiplier = w->multiplier;
                if (game.cards->has_modifier(Modifies::WeaknessTimes)) {
                    walk([&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                        if (m.what == Modifies::WeaknessTimes && m.set && applies(game, m, owner, holder, defender)) {
                            multiplier = std::max(multiplier, *m.set);
                        }
                    });
                }
                damage *= multiplier;
            }
            return damage;
        }

        int apply_resistance(const GameState& game, const PokemonInPlay& attacker, const PokemonInPlay& defender, int damage, bool printed) {
            const auto r = printed ? game.def(defender.top()).resistance : resistance(game, defender);
            if (r && attacker_has_type(game, attacker, r->type)) {
                damage -= r->amount;
            }
            return damage;
        }

        int defender_side(const GameState& game, const PokemonInPlay& attacker, const PokemonInPlay& defender, int damage, bool prevented) {
            const bool opponents = owner_of(attacker.id()) != owner_of(defender.id());
            const CardDef& attacking = game.def(attacker.top());
            for (const LastingEffect& effect : game.lasting) {
                const bool everyone = effect.kind == LastingKind::TakesLess && effect.turn == game.turn && effect.pokemon == kNoCard &&
                                      effect.player == owner_of(defender.id()) && opponents && lasting_matches(game, effect, defender);
                if (everyone || (lasting_on(game, effect, LastingKind::TakesLess, defender) && lasting_matches(game, effect, attacker))) {
                    damage -= effect.amount;
                } else if (lasting_on(game, effect, LastingKind::TakesMore, defender)) {
                    damage += effect.amount;
                }
            }
            const PlayerState& defending = game.player(owner_of(defender.id()));
            for (const LastingEffect& effect : game.lasting) {
                if (opponents && effect.kind == LastingKind::PreventDamage && effect.turn == game.turn && effect.pokemon == kNoCard &&
                    effect.player == owner_of(defender.id()) && (!effect.only_ex || attacking.rules.ex) && lasting_matches(game, effect, defender) &&
                    (effect.holder == kNoCard || (defending.active && defending.active->id() == effect.holder))) {
                    prevented = true;
                }
                if (opponents && lasting_on(game, effect, LastingKind::PreventDamage, defender) && (!effect.from_basic || attacking.stage == Stage::Basic) &&
                    (!effect.only_ex || attacking.rules.ex) &&
                    lasting_matches(game, effect, attacker) &&
                    (effect.amount == 0 || std::max(damage, 0) <= effect.amount)) {
                    prevented = true;
                }
            }
            return prevented ? 0 : damage;
        }

    } // namespace

    int max_hp(const GameState& game, const PokemonInPlay& pokemon) {
        return max_hp_from(game, InPlay{game}, pokemon);
    }

    int max_hp(const GameState& game, const Passives& passives, const PokemonInPlay& pokemon) {
        return max_hp_from(game, Listed{game, passives}, pokemon);
    }

    int remaining_hp(const GameState& game, const PokemonInPlay& pokemon) {
        return max_hp(game, pokemon) - 10 * static_cast<int>(pokemon.damage_counters);
    }

    int remaining_hp(const GameState& game, const Passives& passives, const PokemonInPlay& pokemon) {
        return max_hp(game, passives, pokemon) - 10 * static_cast<int>(pokemon.damage_counters);
    }

    bool is_knocked_out(const GameState& game, const PokemonInPlay& pokemon) {
        return pokemon.knocked_out || remaining_hp(game, pokemon) <= 0;
    }

    EnergyList types(const GameState& game, const PokemonInPlay& pokemon) {
        EnergyList list = to_list(game.def(pokemon.top()).types);
        if (game.cards->has_modifier(Modifies::ExtraType)) {
            each_modifier(game, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                if (m.what == Modifies::ExtraType && applies(game, m, owner, holder, pokemon)) {
                    for (const EnergyType type : m.types) {
                        if (!list.contains(type) && !list.full()) {
                            list.push_back(type);
                        }
                    }
                }
            });
        }
        return list;
    }

    bool has_modifier_on(const GameState& game, Modifies what, const PokemonInPlay& pokemon) {
        return game.cards->has_modifier(what) &&
               any_modifier(game, what, [&](const Modifier& m, int owner, const PokemonInPlay* holder) { return applies(game, m, owner, holder, pokemon); });
    }

    bool flips_for_prize(const GameState& game, int player) {
        return game.cards->has_modifier(Modifies::KnockOutFlipPrize) &&
               any_modifier(game, Modifies::KnockOutFlipPrize, [&](const Modifier&, int owner, const PokemonInPlay*) { return owner == player; });
    }

    std::optional<Weakness> weakness(const GameState& game, const PokemonInPlay& pokemon) {
        return weakness_from(game, InPlay{game}, pokemon);
    }

    std::optional<Weakness> weakness(const GameState& game, const Passives& passives, const PokemonInPlay& pokemon) {
        return weakness_from(game, Listed{game, passives}, pokemon);
    }

    std::optional<Resistance> resistance(const GameState& game, const PokemonInPlay& pokemon) {
        return game.def(pokemon.top()).resistance;
    }

    int retreat_cost(const GameState& game, const PokemonInPlay& pokemon) {
        int cost = game.def(pokemon.top()).retreat + lasting_amount(game, LastingKind::RetreatCostMore, pokemon);
        if (!game.cards->has_modifier(Modifies::RetreatCost)) {
            return std::max(cost, 0);
        }
        std::optional<int> set;
        each_modifier(game, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
            if (m.what == Modifies::RetreatCost && applies(game, m, owner, holder, pokemon)) {
                cost += m.add;
                if (m.set) {
                    set = set ? std::min(*set, *m.set) : *m.set;
                }
            }
        });
        return std::max(set ? *set : cost, 0);
    }

    const Attack& attack_text(const GameState& game, AttackRef attack) {
        return game.def(attack.text_from).attacks[attack.index];
    }

    EnergyList attack_cost(const GameState& game, const PokemonInPlay& pokemon, std::size_t attack) {
        return attack_cost(game, pokemon, AttackRef{pokemon.top(), static_cast<std::uint8_t>(attack)});
    }

    FixedVector<AttackRef, 32> borrowed_attacks(const GameState& game, const PokemonInPlay& pokemon) {
        FixedVector<AttackRef, 32> found;
        FixedVector<const CardDef*, 16> sources;
        sources.push_back(&game.def(pokemon.top()));
        const auto add = [&](CardIndex card) {
            const CardDef& def = game.def(card);
            if (sources.contains(&def) || sources.full()) {
                return;
            }
            sources.push_back(&def);
            for (std::size_t i = 0; i < def.attacks.size() && !found.full(); ++i) {
                found.push_back(AttackRef{card, static_cast<std::uint8_t>(i)});
            }
        };
        if (tools_work(game)) {
            for (const CardIndex tool : {pokemon.tool, pokemon.tool2}) {
                if (tool != kNoCard && game.def(tool).attack_holder_filter && detail::matches_pokemon(game, *game.def(tool).attack_holder_filter, pokemon)) {
                    add(tool);
                }
            }
        }
        if (has_modifier_on(game, Modifies::BenchAttacks, pokemon)) {
            for (const PokemonInPlay& benched : game.player(owner_of(pokemon.id())).bench) {
                if (benched.id() != pokemon.id()) {
                    add(benched.top());
                }
            }
        }
        if (pokemon.stack.size() > 1 && has_modifier_on(game, Modifies::EarlierAttacks, pokemon)) {
            for (std::size_t i = 0; i + 1 < pokemon.stack.size(); ++i) {
                add(pokemon.stack[i]);
            }
        }
        return found;
    }

    EnergyList attack_cost(const GameState& game, const PokemonInPlay& pokemon, AttackRef attack) {
        const Attack& printed = attack_text(game, attack);
        const int more = lasting_amount(game, LastingKind::AttackCostMore, pokemon);
        if (!game.cards->has_modifier(Modifies::AttackCost) && printed.cost_changes.empty() && more == 0) {
            return to_list(printed.cost);
        }
        std::optional<std::vector<EnergyType>> instead;
        CostIgnore ignore = CostIgnore::None;
        int colorless = 0;
        int any = 0;
        const auto change = [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
            if (m.what != Modifies::AttackCost || !applies(game, m, owner, holder, pokemon) || (!m.attack.empty() && m.attack != printed.name)) {
                return;
            }
            const CardIndex self = pokemon.id();
            if (m.cost && (!instead || m.cost->size() < instead->size())) {
                instead = m.cost;
            }
            ignore = std::max(ignore, m.ignore);
            colorless += m.add + (m.per != 0 ? m.per * std::max(detail::count_for(game, owner, self, m.count), 0) : 0);
            any += m.less_any;
        };
        if (game.cards->has_modifier(Modifies::AttackCost)) {
            each_modifier(game, change);
        }
        for (const Modifier& m : printed.cost_changes) {
            change(m, owner_of(pokemon.id()), &pokemon);
        }
        colorless += more;
        std::vector<EnergyType> cost = instead ? *instead : printed.cost;
        if (ignore == CostIgnore::All) {
            cost.clear();
        } else if (ignore == CostIgnore::Colorless) {
            std::erase(cost, EnergyType::Colorless);
        }
        for (; colorless > 0; --colorless) {
            cost.push_back(EnergyType::Colorless);
        }
        for (; colorless < 0; ++colorless) {
            const auto it = std::find(cost.begin(), cost.end(), EnergyType::Colorless);
            if (it == cost.end()) {
                break;
            }
            cost.erase(it);
        }
        for (; any > 0 && !cost.empty(); --any) {
            const auto it = std::find(cost.begin(), cost.end(), EnergyType::Colorless);
            cost.erase(it != cost.end() ? it : cost.end() - 1);
        }
        return to_list(cost);
    }

    EnergyUnits energy_provided(const GameState& game, const PokemonInPlay& pokemon, CardIndex energy) {
        const CardDef& def = game.def(energy);
        EnergyUnits units;
        if (game.cards->has_modifier(Modifies::EnergyProvides)) {
            std::optional<Modifier> changed;
            each_modifier(game, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                if (!changed && m.what == Modifies::EnergyProvides && applies(game, m, owner, holder, pokemon) && matches(m.energy, def)) {
                    changed = m;
                }
            });
            if (changed) {
                for (int i = 0; i < *changed->set; ++i) {
                    units.push_back(energy_mask(*changed->type));
                }
                return units;
            }
        }
        for (const ConditionalProvides& when : def.conditional_provides) {
            if (matches(when.holder, game.def(pokemon.top()))) {
                for (const EnergyMask unit : when.provides) {
                    units.push_back(unit);
                }
                return units;
            }
        }
        for (const EnergyType type : def.provides) {
            units.push_back(energy_mask(type));
        }
        return units;
    }

    std::size_t energy_units(const GameState& game, const PokemonInPlay& pokemon) {
        std::size_t total = 0;
        for (const CardIndex card : pokemon.energy) {
            total += energy_provided(game, pokemon, card).size();
        }
        return total;
    }

    int prize_value(const GameState& game, const PokemonInPlay& pokemon, bool by_attack) {
        int prizes = game.def(pokemon.top()).prize_value();
        for (const LastingEffect& effect : game.lasting) {
            if (lasting_on(game, effect, LastingKind::ExtraPrizes, pokemon)) {
                prizes += effect.amount;
            }
        }
        if (by_attack && owner_of(pokemon.id()) != game.current_player) {
            prizes += game.flags.extra_prizes;
            const PlayerState& attacking = game.player(game.current_player);
            const PlayerState& owner = game.player(owner_of(pokemon.id()));
            const bool active = owner.active && owner.active->id() == pokemon.id();
            for (const LastingEffect& effect : game.lasting) {
                if (active && attacking.active && effect.kind == LastingKind::ExtraPrizes && effect.pokemon == kNoCard && effect.player == game.current_player &&
                    effect.turn == game.turn && lasting_matches(game, effect, *attacking.active)) {
                    prizes += effect.amount;
                }
            }
        }
        if (by_attack && game.cards->has_modifier(Modifies::PrizesGiven)) {
            const PlayerState& attacking = game.player(game.current_player);
            Stacks stacks;
            std::optional<int> fixed;
            each_modifier(game, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                if (m.what == Modifies::PrizesGiven && applies(game, m, owner, holder, pokemon) &&
                    (m.from == CardFilter{} || (attacking.active && detail::matches_pokemon(game, m.from, *attacking.active))) && stacks.counts(m)) {
                    prizes += m.add;
                    if (m.set) {
                        fixed = std::min(fixed.value_or(*m.set), *m.set);
                    }
                }
            });
            if (fixed) {
                prizes = *fixed;
            }
        }
        return std::max(prizes, 0);
    }

    bool is_active(const GameState& game, const PokemonInPlay& pokemon) {
        const PlayerState& p = game.player(owner_of(pokemon.id()));
        return p.active && p.active->id() == pokemon.id();
    }

    bool special_conditions_immune(const GameState& game, const PokemonInPlay& pokemon) {
        return game.def(pokemon.top()).is_fossil() || any_modifier(game, Modifies::SpecialConditionImmune, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                   return !m.condition && applies(game, m, owner, holder, pokemon);
               });
    }

    bool can_get_special_condition(const GameState& game, const PokemonInPlay& pokemon, SpecialCondition condition) {
        return is_active(game, pokemon) && !game.def(pokemon.top()).is_fossil() && !any_modifier(game, Modifies::SpecialConditionImmune, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                   return (!m.condition || *m.condition == condition) && applies(game, m, owner, holder, pokemon);
               });
    }

    int poison_counters(const GameState& game, const PokemonInPlay& pokemon) {
        return pokemon.special.poison + stacked_total(game, Modifies::PoisonCounters, pokemon);
    }

    int burn_counters(const GameState& game, const PokemonInPlay& pokemon) {
        return 2 + stacked_total(game, Modifies::BurnCounters, pokemon);
    }

    bool can_heal(const GameState& game, const PokemonInPlay& pokemon) {
        return !any_modifier(game, Modifies::NoHeal, [&](const Modifier& m, int owner, const PokemonInPlay* holder) { return applies(game, m, owner, holder, pokemon); });
    }

    bool is_first_turn(const GameState& game) {
        return game.turn <= 2;
    }

    std::size_t bench_size(const GameState& game, int player) {
        if (!game.cards->has_modifier(Modifies::BenchSize)) {
            return kBenchSize;
        }
        std::size_t size = kBenchSize;
        bool has_tera = false;
        const PlayerState& p = game.player(player);
        if (p.active && game.def(p.active->top()).rules.tera) {
            has_tera = true;
        }
        for (const PokemonInPlay& pokemon : p.bench) {
            has_tera = has_tera || game.def(pokemon.top()).rules.tera;
        }
        each_modifier(game, [&](const Modifier& m, int, const PokemonInPlay*) {
            if (m.what == Modifies::BenchSize && m.set && (!m.only_with_tera || has_tera)) {
                size = std::max(size, static_cast<std::size_t>(*m.set));
            }
        });
        return std::min(size, kMaxBenchSize);
    }

    bool can_attach_energy(const GameState& game, int) {
        return !game.flags.energy_attached;
    }

    bool can_retreat(const GameState& game, int player) {
        const PlayerState& p = game.player(player);
        return !game.flags.retreated && p.active && !p.bench.empty() && !p.active->special.asleep && !p.active->special.paralyzed && !game.def(p.active->top()).is_fossil() &&
               !lasting_applies(game, LastingKind::CantRetreat, player, p.active->id());
    }

    bool can_attack(const GameState& game, int player, bool first_turn_allowed) {
        const PlayerState& p = game.player(player);
        return (game.turn != 1 || first_turn_allowed) && game.player(player).active.has_value() && !p.active->special.asleep && !p.active->special.paralyzed &&
               !lasting_applies(game, LastingKind::CantAttack, player, p.active->id());
    }

    bool has_abilities(const GameState& game, const PokemonInPlay& pokemon) {
        return !game.cards->has_modifier(Modifies::NoAbilities) || !abilities_locked(game, pokemon);
    }

    bool can_use_attack(const GameState& game, const PokemonInPlay& pokemon, std::size_t attack) {
        return can_use_attack(game, pokemon, AttackRef{pokemon.top(), static_cast<std::uint8_t>(attack)});
    }

    bool knock_out_abilities_lost(const GameState& game) {
        return game.cards->has_modifier(Modifies::NoKnockOutAbilities) &&
               any_modifier(game, Modifies::NoKnockOutAbilities, [](const Modifier&, int, const PokemonInPlay*) { return true; });
    }

    bool can_have_second_tool(const GameState& game, const PokemonInPlay& pokemon) {
        return game.cards->has_modifier(Modifies::ExtraTool) && has_modifier_on(game, Modifies::ExtraTool, pokemon);
    }

    bool can_use_attack(const GameState& game, const PokemonInPlay& pokemon, AttackRef ref) {
        for (const LastingEffect& effect : game.lasting) {
            if (effect.kind == LastingKind::CantUseAttack && (effect.turn == game.turn || effect.turn == detail::kUntilLeavesActive) && effect.pokemon == pokemon.id() &&
                effect.attack == ref) {
                return false;
            }
        }
        return !any_modifier(game, Modifies::CantAttack, [&](const Modifier& m, int owner, const PokemonInPlay* holder) { return applies(game, m, owner, holder, pokemon); });
    }

    bool can_play_item(const GameState& game, int player) {
        return !lasting_applies(game, LastingKind::NoItems, player, kNoCard);
    }

    bool can_play_supporter(const GameState& game, int player, bool first_turn_allowed) {
        return !game.flags.supporter_played && (game.turn != 1 || first_turn_allowed) && !lasting_applies(game, LastingKind::NoSupporters, player, kNoCard);
    }

    bool trainer_flips(const GameState& game, int player) {
        return lasting_applies(game, LastingKind::TrainerFlip, player, kNoCard);
    }

    bool can_play_stadium(const GameState& game, int player, CardIndex stadium) {
        const CardIndex in_play = stadium_in_play(game);
        const std::string& replaces = game.def(stadium).replaces;
        if (!replaces.empty() && (in_play == kNoCard || game.def(in_play).name != replaces)) {
            return false;
        }
        if ((game.flags.stadium_played && replaces.empty()) || (in_play != kNoCard && game.def(in_play).name == game.def(stadium).name) ||
            lasting_applies(game, LastingKind::NoStadiums, player, kNoCard)) {
            return false;
        }
        return !game.def(stadium).two_halves || other_half(game, player, stadium) != kNoCard;
    }

    CardIndex other_half(const GameState& game, int player, CardIndex stadium) {
        const CardDef& def = game.def(stadium);
        for (const CardIndex card : game.player(player).hand) {
            const CardDef& other = game.def(card);
            if (card != stadium && other.name == def.name && other.id != def.id) {
                return card;
            }
        }
        return kNoCard;
    }

    bool can_attach_tool(const GameState& game, const PokemonInPlay& pokemon) {
        return pokemon.tool == kNoCard || (pokemon.tool2 == kNoCard && can_have_second_tool(game, pokemon));
    }

    CardIndex stadium_in_play(const GameState& game) {
        for (int p = 0; p < kPlayers; ++p) {
            if (game.player(p).stadium != kNoCard) {
                return game.player(p).stadium;
            }
        }
        return kNoCard;
    }

    int attacks_per_turn(const GameState& game, const PokemonInPlay& pokemon) {
        int attacks = 1;
        if (game.cards->has_modifier(Modifies::AttacksPerTurn)) {
            each_modifier(game, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                if (m.what == Modifies::AttacksPerTurn && applies(game, m, owner, holder, pokemon)) {
                    attacks = std::max(attacks, *m.set);
                }
            });
        }
        return attacks;
    }

    bool can_evolve(const GameState& game, const PokemonInPlay& pokemon) {
        return !is_first_turn(game) && pokemon.turn_played != game.turn && !pokemon.stack.full();
    }

    bool can_evolve_into(const GameState& game, const PokemonInPlay& pokemon, CardIndex evolution) {
        if (!evolves_into(game, pokemon, evolution)) {
            return false;
        }
        if (can_evolve(game, pokemon)) {
            return true;
        }
        const bool early = !pokemon.stack.full() && any_modifier(game, Modifies::EvolveEarly, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
            return holder != nullptr && holder->id() == pokemon.id() && applies(game, m, owner, holder, pokemon);
        });
        if (early) {
            return true;
        }
        if (is_first_turn(game) || pokemon.turn_played != game.turn || pokemon.stack.full()) {
            return false;
        }
        const CardDef& into = game.def(evolution);
        return any_modifier(game, Modifies::EvolveSameTurn, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
            return applies(game, m, owner, holder, pokemon) && matches(m.evolution, into);
        });
    }

    bool bench_counters_prevented(const GameState& game) {
        return any_modifier(game, Modifies::PreventBenchCounters, [](const Modifier&, int, const PokemonInPlay*) { return true; });
    }

    bool can_play_ace_spec(const GameState& game, int player) {
        return !any_modifier(game, Modifies::NoAceSpec, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
            return owner != player && (!m.only_if_holder_tool || (holder != nullptr && holder->tool != kNoCard));
        });
    }

    bool can_play_from_hand(const GameState& game, int player, CardIndex card) {
        const CardDef& def = game.def(card);
        return !any_modifier(game, Modifies::NoPlay, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
            return owner != player && (!m.only_if_active || (holder != nullptr && is_active(game, *holder))) && matches(m.cards, def);
        });
    }

    bool evolves_into(const GameState& game, const PokemonInPlay& pokemon, CardIndex evolution) {
        const CardDef& def = game.def(evolution);
        if (def.kind != CardKind::Pokemon || def.stage == Stage::Basic || def.evolves_from.empty() || !def.only_swapped_in.empty()) {
            return false;
        }
        if (def.evolves_from == game.def(pokemon.top()).name) {
            return true;
        }
        return def.stage == Stage::Stage1 && pokemon.stack.size() == 1 && game.cards->has_modifier(Modifies::EvolveAny) &&
               any_modifier(game, Modifies::EvolveAny, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
                   return holder != nullptr && holder->id() == pokemon.id() && applies(game, m, owner, holder, pokemon) && matches(m.evolution, def);
               });
    }

    bool damage_prevented(const GameState& game, const PokemonInPlay&, const PokemonInPlay& defender) {
        return game.def(defender.top()).rules.tera && !is_active(game, defender);
    }

    bool effects_prevented(const GameState& game, const PokemonInPlay& pokemon, EffectSource source, const PokemonInPlay* attacker) {
        for (const LastingEffect& effect : game.lasting) {
            if (source == EffectSource::Attack && lasting_on(game, effect, LastingKind::PreventDamage, pokemon) && effect.prevent_effects &&
                (!effect.only_ex || (attacker != nullptr && game.def(attacker->top()).rules.ex))) {
                return true;
            }
        }
        if (!game.cards->has_damage_passives()) {
            return false;
        }
        bool prevented = false;
        each_modifier(game, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
            if (m.what != Modifies::PreventEffects || !applies(game, m, owner, holder, pokemon)) {
                return;
            }
            bool covers = false;
            switch (source) {
                case EffectSource::Attack:
                    covers = !m.only_abilities && m.trainers == 0 && (m.from == CardFilter{} || (attacker != nullptr && detail::matches_pokemon(game, m.from, *attacker)));
                    break;
                case EffectSource::Ability:
                    covers = m.abilities || m.only_abilities;
                    break;
                case EffectSource::Item:
                    covers = m.trainers == 1;
                    break;
                case EffectSource::Supporter:
                    covers = m.trainers != 0;
                    break;
                case EffectSource::Other:
                    break;
            }
            prevented = prevented || covers;
        });
        return prevented;
    }

    bool counter_moves_blocked(const GameState& game) {
        return game.cards->has_modifier(Modifies::NoCounterMoves) &&
               any_modifier(game, Modifies::NoCounterMoves, [](const Modifier&, int, const PokemonInPlay*) { return true; });
    }

    bool ignores_defender_effects(const GameState& game, const PokemonInPlay& attacker) {
        return game.cards->has_modifier(Modifies::IgnoreDefenderEffects) &&
               any_modifier(game, Modifies::IgnoreDefenderEffects,
                            [&](const Modifier& m, int owner, const PokemonInPlay* holder) { return applies(game, m, owner, holder, attacker); });
    }

    bool attacks_first_turn(const GameState& game, const PokemonInPlay& pokemon) {
        return game.cards->has_modifier(Modifies::AttackFirstTurn) &&
               any_modifier(game, Modifies::AttackFirstTurn,
                            [&](const Modifier& m, int owner, const PokemonInPlay* holder) { return applies(game, m, owner, holder, pokemon); });
    }

    bool tools_work(const GameState& game) {
        const CardIndex stadium = stadium_in_play(game);
        if (stadium == kNoCard) {
            return true;
        }
        const auto& modifiers = game.def(stadium).modifiers;
        return std::none_of(modifiers.begin(), modifiers.end(), [](const Modifier& m) { return m.what == Modifies::NoTools; });
    }

    bool keeps_confusion(const GameState& game) {
        return game.cards->has_modifier(Modifies::KeepConfusion) &&
               any_modifier(game, Modifies::KeepConfusion, [](const Modifier&, int, const PokemonInPlay*) { return true; });
    }

    bool damage_prevented_on_heads(const GameState& game, const PokemonInPlay& pokemon) {
        return any_modifier(game, Modifies::PreventDamage,
                            [&](const Modifier& m, int owner, const PokemonInPlay* holder) { return m.flip && applies(game, m, owner, holder, pokemon); });
    }

    bool effects_prevention_in_play(const GameState& game) {
        for (const LastingEffect& effect : game.lasting) {
            if (effect.kind == LastingKind::PreventDamage && effect.prevent_effects && effect.turn == game.turn) {
                return true;
            }
        }
        if (!game.cards->has_damage_passives()) {
            return false;
        }
        bool any = false;
        each_modifier(game, [&](const Modifier& m, int, const PokemonInPlay*) {
            any = any || m.what == Modifies::PreventEffects;
        });
        return any;
    }

    bool attack_needs_flip(const GameState& game, const PokemonInPlay& attacker) {
        return attack_flip_coins(game, attacker) > 0;
    }

    int attack_flip_coins(const GameState& game, const PokemonInPlay& attacker) {
        int coins = 0;
        for (const LastingEffect& effect : game.lasting) {
            if (lasting_on(game, effect, LastingKind::AttackFlip, attacker)) {
                coins = std::max(coins, std::max<int>(effect.amount, 1));
            }
        }
        return coins;
    }

    bool can_attach_from_hand(const GameState& game, const PokemonInPlay& pokemon) {
        return std::none_of(game.lasting.begin(), game.lasting.end(),
                            [&](const LastingEffect& effect) { return lasting_on(game, effect, LastingKind::NoEnergyFromHand, pokemon); });
    }

    bool can_evolve_from_hand(const GameState& game, int player) {
        return !lasting_applies(game, LastingKind::NoEvolving, player, kNoCard);
    }

    namespace {

        template <class Walk>
        int damage_from(const GameState& game, const Walk& walk, const PokemonInPlay& attacker, const PokemonInPlay& defender, int base, DamageOptions options) {
            if (base <= 0 || damage_prevented(game, attacker, defender)) {
                return 0;
            }
            const bool active = is_active(game, defender);
            const bool defender_effects = !options.ignore_defender_effects || (!active && !options.on_every_target);
            const bool damage_passives = game.cards->has_damage_passives();
            const bool dealt = active && game.cards->has_modifier(Modifies::DamageDealt);
            const ModifierTotals totals =
                dealt || damage_passives ? modifier_totals(game, walk, attacker, defender, active, defender_effects && damage_passives) : ModifierTotals{};
            int damage = attacker_side(game, attacker, defender, base + totals.dealt);
            if (active) {
                if (!options.ignore_weakness) {
                    damage = apply_weakness(game, walk, attacker, defender, damage, options.ignore_defender_effects);
                }
                if (!options.ignore_resistance) {
                    damage = apply_resistance(game, attacker, defender, damage, options.ignore_defender_effects);
                }
            }
            if (defender_effects) {
                damage = defender_side(game, attacker, defender, damage + totals.taken, totals.prevented);
                if (totals.prevent_at_least > 0 && damage >= totals.prevent_at_least) {
                    damage = 0;
                }
            }
            return std::max(damage, 0);
        }

    } // namespace

    std::optional<Survival> knock_out_survival(const GameState& game, const PokemonInPlay& pokemon, bool from_opponent, bool had_full_hp) {
        if (!game.cards->has_modifier(Modifies::SurviveKnockOut)) {
            return std::nullopt;
        }
        std::optional<Survival> found;
        each_modifier(game, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
            if (found || m.what != Modifies::SurviveKnockOut || !applies(game, m, owner, holder, pokemon) || (m.from_opponent && !from_opponent) ||
                (m.if_full_hp && !had_full_hp)) {
                return;
            }
            found = Survival{m.flip, m.discard && holder != nullptr ? holder->tool : kNoCard};
        });
        return found;
    }

    int attack_damage(const GameState& game, const PokemonInPlay& attacker, const PokemonInPlay& defender, int base, DamageOptions options) {
        return damage_from(game, InPlay{game}, attacker, defender, base, options);
    }

    Passives passives_in_play(const GameState& game) {
        Passives passives;
        const CardTable& cards = *game.cards;
        if (!cards.has_modifier(Modifies::MaxHp) && !cards.has_modifier(Modifies::WeaknessType) && !cards.has_modifier(Modifies::DamageDealt) &&
            !cards.has_damage_passives()) {
            return passives;
        }
        each_modifier(game, [&](const Modifier& m, int owner, const PokemonInPlay* holder) {
            if (passives.found.full()) {
                passives.complete = false;
                return;
            }
            passives.found.push_back(Passive{&m, owner, holder});
        });
        return passives;
    }

    int attack_damage(const GameState& game, const Passives& passives, const PokemonInPlay& attacker, const PokemonInPlay& defender, int base,
                      DamageOptions options) {
        return damage_from(game, Listed{game, passives}, attacker, defender, base, options);
    }

} // namespace pokebot::rules
