#include <catch2/catch_test_macros.hpp>

#include "engine/engine.hpp"
#include "engine/internal.hpp"
#include "engine/invariants/invariants.hpp"
#include "engine/rules/rules.hpp"
#include "support/test_cards.hpp"
#include "support/test_game.hpp"

using nlohmann::json;
using pokebot::ActionKind;
using pokebot::CardDB;
using pokebot::CardDef;
using pokebot::CardIndex;
using pokebot::CardTable;
using pokebot::EnergyType;
using pokebot::GameState;
using pokebot::kActiveSlot;

namespace {

    CardDef trainer(const char* id, const char* name, pokebot::TrainerKind kind, const char* effects) {
        CardDef c;
        c.id = id;
        c.name = name;
        c.kind = pokebot::CardKind::Trainer;
        c.trainer_kind = kind;
        c.effects = json::parse(effects);
        return c;
    }

    // TST-61 Hitter (300 HP). TST-62 Plain Energy. TST-63 Legendary Test (a Stadium: healing is doubled). TST-64 Training (draw 2, then back to
    // the hand with a Legendary Stadium in play). TST-65 Rice (heal 30 from the Active, and 30 more for each Rice in the discard pile).
    // TST-66 Cap (a Tool whose attack attaches a Basic Energy from the deck to each of your Pokemon with a Cap). TST-68 Curser (when the
    // opponent attaches an Energy to a Pokemon, put 2 damage counters on it).
    CardDB seventh_db() {
        CardDB db;
        db.add(test::basic_pokemon("TST-61", "Hitter", 300));
        db.add(test::basic_energy("TST-62", "Plain", EnergyType::Colorless));
        CardDef stadium = trainer("TST-63", "Legendary Test", pokebot::TrainerKind::Stadium, "[]");
        stadium.passive = json::parse(R"([{"modify": "heal_double", "applies_to": "all"}])");
        db.add(stadium);
        db.add(trainer("TST-64", "Training", pokebot::TrainerKind::Supporter,
                       R"([{"op": "draw", "count": 2}, {"op": "if", "condition": {"drew_at_least": 1}, "then": [{"op": "if", "condition": {"stadium_in_play": {"name_has": "Legendary"}}, "then": [{"op": "this_to_hand"}]}]}])"));
        db.add(trainer("TST-65", "Rice", pokebot::TrainerKind::Item,
                       R"([{"op": "heal_to", "on": "active", "amount": 30, "per": 30, "for_each": {"of": "discard", "filter": {"name": "Rice"}}}])"));
        CardDef cap = trainer("TST-66", "Cap", pokebot::TrainerKind::Tool, "[]");
        cap.attack_holder = json::object();
        pokebot::Attack gift = test::attack("Gift", {EnergyType::Colorless}, 0);
        gift.effects = json::parse(R"([{"op": "attach_to", "from": "deck", "each": true, "target": {"tool_name": "Cap"}, "filter": {"kind": "energy", "basic": true}}])");
        cap.attacks = {gift};
        db.add(cap);
        CardDef curser = test::basic_pokemon("TST-68", "Curser", 300);
        pokebot::Ability curse;
        curse.name = "Curse";
        curse.text = "test ability";
        curse.trigger = pokebot::trigger_from_string("opponent_attached");
        curse.once_per_turn = false;
        curse.effects = json::parse(R"([{"op": "counters_to", "on": "that", "count": 2}])");
        curser.abilities = {curse};
        db.add(curser);
        return db;
    }

    const pokebot::Decklist kSeventhDeck = test::deck({{4, 61}, {32, 62}, {4, 63}, {4, 64}, {4, 65}, {4, 66}, {4, 67}, {4, 68}});

    // Turn 2. Both players have Hitter Active with 1 Energy and nothing on the Bench.
    struct SeventhFixture {
        CardDB db = [] {
            CardDB out = seventh_db();
            out.add(test::basic_pokemon("TST-67", "Benchmon", 300));
            return out;
        }();
        CardTable table{db, kSeventhDeck, kSeventhDeck};
        GameState game = pokebot::new_game(table, 71);
        int me = 0;
        int them = 0;

        SeventhFixture() {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            for (const int p : {me, them}) {
                test::set_active(game, p, "TST-61");
                test::clear_bench(game, p);
                test::attach_from_deck(game, p, kActiveSlot, "TST-62");
            }
        }
        SeventhFixture(const SeventhFixture&) = delete;
        SeventhFixture& operator=(const SeventhFixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }

        void choose_all() {
            for (int i = 0; i < 8 && game.current_player == me && !game.is_over() && game.decision().kind == pokebot::DecisionKind::ChooseCards; ++i) {
                const bool more = test::offers(pokebot::legal_actions(game), ActionKind::ChooseCard);
                pokebot::apply(game, test::find_action(game, more ? ActionKind::ChooseCard : ActionKind::ChooseDone));
            }
        }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

} // namespace

TEST_CASE("a heal that counts cards in the discard pile, doubled by a Stadium", "[final]") {
    SeventhFixture f;
    f.mine().stadium = test::take_from_deck(f.game, f.me, "TST-63");
    f.mine().discard.push_back(test::take_from_deck(f.game, f.me, "TST-65"));
    f.mine().active->damage_counters = 20;
    test::put_in_hand(f.game, f.me, "TST-65");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-65"));
    CHECK(f.mine().active->damage_counters == 8);
    f.check_cards();
}

TEST_CASE("a Supporter goes back to the hand instead of the discard pile while a Legendary Stadium is in play", "[final]") {
    SeventhFixture f;
    f.mine().stadium = test::take_from_deck(f.game, f.me, "TST-63");
    const CardIndex training = test::put_in_hand(f.game, f.me, "TST-64");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-64"));
    CHECK(f.mine().hand.contains(training));
    CHECK_FALSE(f.mine().discard.contains(training));
    f.check_cards();
}

TEST_CASE("a Tool's attack attaches Energy from the deck to each of your Pokemon with that Tool", "[final]") {
    SeventhFixture f;
    f.mine().active->tool = test::take_from_deck(f.game, f.me, "TST-66");
    test::add_to_bench(f.game, f.me, "TST-67");
    f.mine().bench[0].tool = test::take_from_deck(f.game, f.me, "TST-66");
    test::add_to_bench(f.game, f.me, "TST-67");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::Attack, "TST-66"));
    f.choose_all();
    CHECK(f.mine().active->energy.size() == 2);
    CHECK(f.mine().bench[0].energy.size() == 1);
    CHECK(f.mine().bench[1].energy.empty());
    f.check_cards();
}

TEST_CASE("when one of two triggered Abilities wins the game, the other one doesn't start", "[final]") {
    SeventhFixture f;
    test::add_to_bench(f.game, f.them, "TST-68");
    test::add_to_bench(f.game, f.them, "TST-68");
    auto& prizes = f.game.player(f.them).prizes;
    while (prizes.size() > 1) {
        f.game.player(f.them).discard.push_back(prizes.pop_back());
    }
    f.mine().active->damage_counters = 28;
    test::put_in_hand(f.game, f.me, "TST-62");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::AttachEnergy, "TST-62"));
    CHECK(f.game.is_over());
    CHECK(f.game.pending.empty());
    CHECK(f.game.effects.empty());
    f.check_cards();
}
