#include "harness/random_deck.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>

#include "cards/validator/deck_validator.hpp"

namespace pokebot {

    namespace {

        constexpr int kDeckCards = 60;
        constexpr int kMaxCopies = 4;
        constexpr int kMinPokemon = 12;
        constexpr int kMaxPokemon = 20;
        constexpr int kMinTrainers = 25;
        constexpr int kMaxTrainers = 35;
        constexpr int kMinBasicEnergy = 8;
        constexpr int kAttempts = 100;

        std::string signature(const CardDef& card) {
            std::string out = card.name + '|' + std::to_string(static_cast<int>(card.kind)) + '|' + std::to_string(static_cast<int>(card.stage)) + '|' +
                              std::to_string(card.hp) + '|' + card.text;
            for (const Ability& ability : card.abilities) {
                out += "|A:" + ability.name + ':' + ability.text;
            }
            for (const Attack& attack : card.attacks) {
                out += "|T:" + attack.name + ':' + std::to_string(attack.damage) + ':' + attack.text;
            }
            for (const EnergyType type : card.provides) {
                out += "|P:" + std::string(to_string(type));
            }
            return out;
        }

        int pick(Rng& rng, int low, int high) {
            return low + static_cast<int>(rng.below(static_cast<std::uint32_t>(high - low + 1)));
        }

        template <class T>
        const T& pick_from(Rng& rng, const std::vector<T>& items) {
            return items[rng.below(static_cast<std::uint32_t>(items.size()))];
        }

        class DeckBuilder {
        public:
            explicit DeckBuilder(const CardDB& db) : db_(db) {}

            int room(const CardDef& card) const {
                if (card.kind == CardKind::Energy && card.energy_kind == EnergyKind::Basic) {
                    return kDeckCards;
                }
                const auto found = names_.find(card.name);
                return kMaxCopies - (found == names_.end() ? 0 : found->second);
            }

            void add(const std::string& id, int count) {
                const CardDef& card = db_.at(id);
                if (const auto found = std::find_if(entries_.begin(), entries_.end(), [&](const auto& entry) { return entry.first == id; });
                    found != entries_.end()) {
                    found->second += count;
                } else {
                    entries_.emplace_back(id, count);
                }
                names_[card.name] += count;
            }

            Decklist decklist() const {
                Decklist out;
                for (const auto& [id, count] : entries_) {
                    const auto dash = id.rfind('-');
                    out.entries.push_back(DeckEntry{count, db_.at(id).name, id.substr(0, dash), std::stoi(id.substr(dash + 1))});
                }
                return out;
            }

            const std::vector<std::pair<std::string, int>>& entries() const { return entries_; }

        private:
            const CardDB& db_;
            std::vector<std::pair<std::string, int>> entries_;
            std::map<std::string, int> names_;
        };

        bool fits(const CardDef& card, const std::vector<EnergyType>& types) {
            return !card.types.empty() &&
                   std::all_of(card.types.begin(), card.types.end(), [&](EnergyType type) { return std::find(types.begin(), types.end(), type) != types.end(); });
        }

        std::vector<std::string> evolution_line(const std::string& top, const std::vector<std::string>& candidates, const CardDB& db, Rng& rng) {
            std::vector<std::string> line = {top};
            while (db.at(line.back()).stage != Stage::Basic) {
                const CardDef& upper = db.at(line.back());
                const Stage below = upper.stage == Stage::Stage2 ? Stage::Stage1 : Stage::Basic;
                std::vector<std::string> matches;
                for (const std::string& id : candidates) {
                    const CardDef& card = db.at(id);
                    if (card.name == upper.evolves_from && card.stage == below) {
                        matches.push_back(id);
                    }
                }
                if (matches.empty()) {
                    return {};
                }
                line.push_back(pick_from(rng, matches));
            }
            return line;
        }

        std::optional<Decklist> try_deck(const RandomDeckPool& pool, const CardDB& db, Rng& rng) {
            std::vector<EnergyType> basic_types;
            for (const std::string& id : pool.pokemon) {
                const CardDef& card = db.at(id);
                if (card.stage == Stage::Basic && !card.types.empty() && std::find(basic_types.begin(), basic_types.end(), card.types.front()) == basic_types.end()) {
                    basic_types.push_back(card.types.front());
                }
            }
            if (basic_types.empty()) {
                return std::nullopt;
            }
            std::sort(basic_types.begin(), basic_types.end());
            std::vector<EnergyType> types = {pick_from(rng, basic_types)};
            if (basic_types.size() > 1 && rng.below(2) == 1) {
                std::vector<EnergyType> others;
                std::copy_if(basic_types.begin(), basic_types.end(), std::back_inserter(others), [&](EnergyType type) { return type != types.front(); });
                types.push_back(pick_from(rng, others));
            }
            std::vector<std::string> candidates;
            std::copy_if(pool.pokemon.begin(), pool.pokemon.end(), std::back_inserter(candidates), [&](const std::string& id) { return fits(db.at(id), types); });

            DeckBuilder deck(db);
            const int pokemon_wanted = pick(rng, kMinPokemon, kMaxPokemon);
            int pokemon = 0;
            bool stage2 = false;
            for (int tries = 0; tries < 400 && pokemon < pokemon_wanted && !candidates.empty(); ++tries) {
                const std::vector<std::string> line = evolution_line(pick_from(rng, candidates), candidates, db, rng);
                if (line.empty()) {
                    continue;
                }
                std::vector<int> counts(line.size());
                counts[0] = pick(rng, 1, kMaxCopies);
                for (std::size_t i = 1; i < line.size(); ++i) {
                    counts[i] = pick(rng, counts[i - 1], kMaxCopies);
                }
                int total = 0;
                for (std::size_t i = 0; i < line.size(); ++i) {
                    counts[i] = std::min(counts[i], deck.room(db.at(line[i])));
                    total += counts[i];
                }
                if (pokemon + total > kMaxPokemon) {
                    std::fill(counts.begin(), counts.end(), 1);
                    total = static_cast<int>(line.size());
                }
                if (pokemon + total > kMaxPokemon || std::any_of(counts.begin(), counts.end(), [](int count) { return count < 1; })) {
                    continue;
                }
                for (std::size_t i = 0; i < line.size(); ++i) {
                    deck.add(line[i], counts[i]);
                }
                pokemon += total;
                stage2 = stage2 || db.at(line.front()).stage == Stage::Stage2;
            }
            if (pokemon < kMinPokemon) {
                return std::nullopt;
            }

            const int trainers_wanted = pick(rng, kMinTrainers, std::min(kMaxTrainers, kDeckCards - kMinBasicEnergy - pokemon));
            int trainers = 0;
            if (stage2) {
                const auto candy = std::find_if(pool.trainers.begin(), pool.trainers.end(), [&](const std::string& id) { return db.at(id).name == "Rare Candy"; });
                if (candy != pool.trainers.end()) {
                    const int count = std::min(pick(rng, 1, kMaxCopies), deck.room(db.at(*candy)));
                    deck.add(*candy, count);
                    trainers += count;
                }
            }
            bool ace_spec = false;
            for (int tries = 0; tries < 2000 && trainers < trainers_wanted && !pool.trainers.empty(); ++tries) {
                const std::string& id = pick_from(rng, pool.trainers);
                const CardDef& card = db.at(id);
                if (card.rules.ace_spec && ace_spec) {
                    continue;
                }
                const int count = std::min({card.rules.ace_spec ? 1 : pick(rng, 1, kMaxCopies), deck.room(card), trainers_wanted - trainers});
                if (count < 1) {
                    continue;
                }
                deck.add(id, count);
                trainers += count;
                ace_spec = ace_spec || card.rules.ace_spec;
            }
            if (trainers < trainers_wanted) {
                return std::nullopt;
            }

            const int energy = kDeckCards - pokemon - trainers;
            int special = 0;
            if (!pool.special_energy.empty() && rng.below(2) == 1) {
                const int special_wanted = pick(rng, 0, std::min(kMaxCopies, energy - kMinBasicEnergy));
                for (int tries = 0; tries < 50 && special < special_wanted; ++tries) {
                    const std::string& id = pick_from(rng, pool.special_energy);
                    if (deck.room(db.at(id)) > 0) {
                        deck.add(id, 1);
                        ++special;
                    }
                }
            }
            std::set<EnergyType> needed;
            for (const auto& [id, count] : deck.entries()) {
                for (const Attack& attack : db.at(id).attacks) {
                    for (const EnergyType type : attack.cost) {
                        if (pool.basic_energy.contains(type)) {
                            needed.insert(type);
                        }
                    }
                }
            }
            if (needed.empty()) {
                for (const EnergyType type : types) {
                    if (pool.basic_energy.contains(type)) {
                        needed.insert(type);
                    }
                }
            }
            if (needed.empty() && !pool.basic_energy.empty()) {
                needed.insert(pool.basic_energy.begin()->first);
            }
            if (needed.empty()) {
                return std::nullopt;
            }
            const std::vector<EnergyType> order(needed.begin(), needed.end());
            const int basic = energy - special;
            for (std::size_t i = 0; i < order.size(); ++i) {
                const int share = basic / static_cast<int>(order.size()) + (static_cast<int>(i) < basic % static_cast<int>(order.size()) ? 1 : 0);
                if (share > 0) {
                    deck.add(pool.basic_energy.at(order[i]), share);
                }
            }

            Decklist out = deck.decklist();
            if (!validate_deck(out, db).legal()) {
                return std::nullopt;
            }
            return out;
        }

    } // namespace

    RandomDeckPool random_deck_pool(const CardDB& db) {
        RandomDeckPool pool;
        std::map<std::string, std::size_t> by_signature;
        for (const std::string& id : db.ids()) {
            const CardDef& card = db.at(id);
            if (!readiness_gaps(card).empty()) {
                continue;
            }
            const auto [found, added] = by_signature.emplace(signature(card), pool.cards.size());
            if (added) {
                pool.cards.push_back(id);
            }
            pool.card_of.emplace(id, found->second);
        }
        for (const std::string& id : pool.cards) {
            const CardDef& card = db.at(id);
            if (card.kind == CardKind::Pokemon && card.stage != Stage::None) {
                pool.pokemon.push_back(id);
            } else if (card.kind == CardKind::Trainer) {
                pool.trainers.push_back(id);
            } else if (card.kind == CardKind::Energy && card.energy_kind == EnergyKind::Special) {
                pool.special_energy.push_back(id);
            } else if (card.kind == CardKind::Energy && card.energy_kind == EnergyKind::Basic && card.provides.size() == 1) {
                pool.basic_energy.emplace(card.provides.front(), id);
            }
        }
        return pool;
    }

    Decklist random_deck(const RandomDeckPool& pool, const CardDB& db, Rng& rng) {
        for (int attempt = 0; attempt < kAttempts; ++attempt) {
            if (std::optional<Decklist> deck = try_deck(pool, db, rng)) {
                return *deck;
            }
        }
        throw std::runtime_error("couldn't build a random deck from the pool's complete cards");
    }

} // namespace pokebot
