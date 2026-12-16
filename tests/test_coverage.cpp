#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "agents/random/random_agent.hpp"
#include "cards/db/card_db.hpp"
#include "engine/engine.hpp"
#include "harness/match.hpp"
#include "support/real_decks.hpp"

using pokebot::Action;
using pokebot::ActionKind;
using pokebot::CardDef;
using pokebot::CardKind;
using pokebot::CardTable;
using pokebot::GameState;
using test::load_real_decks;

// Milestone 3's sign-off: every card in our decks has its effects written, and random games reach every
// one of them. Mechanics no deck card uses (Burned, Paralyzed, extra attacks, ...) have test-only cards in
// the other engine tests; docs/tests/README.md lists them.
namespace {

    std::string card_key(const CardDef& c) {
        return c.id + " " + c.name;
    }

    std::string attack_key(const CardDef& c, std::size_t attack) {
        return card_key(c) + ": attack " + c.attacks[attack].name;
    }

    std::string ability_key(const CardDef& c, std::size_t ability) {
        return card_key(c) + ": ability " + c.abilities[ability].name;
    }

    // Things our decks can never do, or do too rarely for random games to reach, and why. Each one's effect is still tested with a made-up
    // card, or it has none.
    const std::map<std::string, std::string> kCantHappen = {
        {"SSP-56 Chien-Pao: attack Icicle Loop",
         "costs {W}{W}{C}, but basic-box has 1 Water Energy; tested by \"an Energy attached to the attacker can be put into the hand\""},
        {"SFA-40 Genesect: attack Magnetic Blast", "costs {M}{C}{C}, but alakazam has no Energy that provides {M}; it's only damage"},
        {"TWM-126 Applin: attack Rolling Tackle", "costs {G}{R}, but festival-lead has no Energy that provides {R}; it's only damage"},
        {"JTG-186 Hop's Zacian ex: attack Brave Slash", "costs {M}{M}{M}{C}, but hops-trevenant has no Energy that provides {M}; it's only damage"},
        {"PRE-35 Duskull: attack Come and Get You",
         "costs {P}, but talonflame-dusknoir's only {P} is Neo Upper Energy, which provides it only on a Stage 2; its deck plays Duskull for Cursed Blast"},
        {"PRE-35 Duskull: attack Mumble", "costs {P}{P}, and talonflame-dusknoir has no {P} for a Basic; it's only damage"},
        {"PRE-36 Dusclops: attack Will-O-Wisp", "costs {P}{P}, and talonflame-dusknoir has no {P} for a Stage 1; it's only damage"},
        {"PRE-37 Dusknoir: attack Shadow Bind",
         "rare: costs {P}{P}{C}, which only the deck's single Neo Upper Energy and an Ignition Energy on the same Dusknoir pay; tested by \"the Defending "
         "Pokemon can't retreat during the opponent's next turn only\""},
        {"PFL-114 Empoleon ex: attack Iron Feathers",
         "rare: stevens-metagross plays 2 Piplup into 2 Empoleon ex, and random games seldom put 3 Energy on one; it's only damage"},
    };

    bool is_special_energy(const CardDef& c) {
        return c.kind == CardKind::Energy && c.energy_kind == pokebot::EnergyKind::Special;
    }

    // Everything a player chooses to do with a card. Triggered Abilities and always-on effects aren't
    // chosen, so they're left to their own tests.
    void add_expected(const CardDef& c, std::set<std::string>& out) {
        if (c.kind == CardKind::Pokemon) {
            for (std::size_t i = 0; i < c.attacks.size(); ++i) {
                out.insert(attack_key(c, i));
            }
            for (std::size_t i = 0; i < c.abilities.size(); ++i) {
                if (c.abilities[i].trigger == pokebot::Trigger::None && !c.abilities[i].program.empty()) {
                    out.insert(ability_key(c, i));
                }
            }
        } else if (c.kind == CardKind::Trainer) {
            out.insert(card_key(c));
            if (c.trainer_kind == pokebot::TrainerKind::Stadium && c.trigger == pokebot::Trigger::None && !c.program.empty()) {
                out.insert(card_key(c) + ": action");
            }
        } else if (is_special_energy(c)) {
            out.insert(card_key(c));
        }
    }

    void record(const GameState& game, const Action& action, std::set<std::string>& used) {
        switch (action.kind) {
            case ActionKind::PlayTrainer:
            case ActionKind::AttachTool:
                used.insert(card_key(game.def(action.card)));
                break;
            case ActionKind::AttachEnergy:
                if (is_special_energy(game.def(action.card))) {
                    used.insert(card_key(game.def(action.card)));
                }
                break;
            case ActionKind::UseAbility:
                used.insert(ability_key(game.def(action.card), action.amount));
                break;
            case ActionKind::UseStadium:
                used.insert(card_key(game.def(action.card)) + ": action");
                break;
            case ActionKind::Attack:
                used.insert(attack_key(game.def(action.card != pokebot::kNoCard ? action.card : game.player(game.current_player).active->top()), action.amount));
                break;
            case ActionKind::ChooseAttack: // a copy attack running a Benched Pokemon's attack
                used.insert(attack_key(game.def(action.card), action.amount));
                break;
            default:
                break;
        }
    }

} // namespace

TEST_CASE("every card in our decks has its effects written", "[coverage]") {
    const auto real = load_real_decks();
    if (!real) {
        SKIP("no generated card data; run pokebot-import first");
    }
    std::set<std::string> missing;
    for (const auto& deck : real->decks) {
        for (const auto& entry : deck.entries) {
            for (const auto& item : pokebot::missing_effects(real->db.at(pokebot::card_id(entry)))) {
                missing.insert(item);
            }
        }
    }
    std::string list;
    for (const auto& item : missing) {
        list += "\n  " + item;
    }
    INFO("still missing:" << list);
    CHECK(list.empty());
}

TEST_CASE("every card whose text says \"reveal\" reveals what it finds", "[coverage]") {
    const auto real = load_real_decks();
    if (!real) {
        SKIP("no generated card data; run pokebot-import first");
    }
    const auto says_reveal = [](const std::string& text) {
        return text.find("reveal") != std::string::npos;
    };
    const auto reveals = [](const nlohmann::json& effects) {
        const std::string dumped = effects.dump();
        return dumped.find("\"reveal\":true") != std::string::npos || dumped.find("\"op\":\"from_opponent_hand\"") != std::string::npos;
    };
    std::string list;
    for (const auto& deck : real->decks) {
        for (const auto& entry : deck.entries) {
            const CardDef& c = real->db.at(pokebot::card_id(entry));
            if (says_reveal(c.text) && !reveals(c.effects)) {
                list += "\n  " + card_key(c);
            }
            for (const auto& a : c.attacks) {
                if (says_reveal(a.text) && !reveals(a.effects)) {
                    list += "\n  " + card_key(c) + ": attack " + a.name;
                }
            }
            for (const auto& a : c.abilities) {
                if (says_reveal(a.text) && !reveals(a.effects)) {
                    list += "\n  " + card_key(c) + ": ability " + a.name;
                }
            }
        }
    }
    INFO("missing \"reveal\": true:" << list);
    CHECK(list.empty());
}

TEST_CASE("random games use every attack, Ability, Trainer and Special Energy in our decks", "[coverage]") {
    const auto real = load_real_decks();
    if (!real) {
        SKIP("no generated card data; run pokebot-import first");
    }
    std::set<std::string> expected;
    std::set<std::string> used;
    const std::size_t n = real->decks.size();
    for (std::size_t i = 0; i < 4000; ++i) {
        const CardTable table(real->db, real->decks[i % n], real->decks[(i / n) % n]);
        GameState game = pokebot::new_game(table, i);
        if (i < n * n) { // the first n * n games play every pairing
            for (std::size_t card = 0; card < pokebot::kMaxCards; ++card) {
                add_expected(game.def(static_cast<pokebot::CardIndex>(card)), expected);
            }
        }
        pokebot::BiasedRandomAgent agent(i);
        for (int step = 0; step < 20000 && !game.is_over(); ++step) {
            const auto actions = pokebot::legal_actions(game);
            const Action action = pokebot::ask(agent, game, actions);
            record(game, action, used);
            pokebot::apply(game, action);
        }
    }

    std::string never;
    for (const auto& key : expected) {
        if (!used.contains(key) && !kCantHappen.contains(key)) {
            never += "\n  " + key;
        }
    }
    INFO(expected.size() << " things to use; never used in 4,000 games:" << never);
    CHECK(never.empty());
}
