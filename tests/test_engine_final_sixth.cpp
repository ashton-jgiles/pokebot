#include <catch2/catch_test_macros.hpp>

#include "agents/world.hpp"
#include "engine/engine.hpp"
#include "engine/internal.hpp"
#include "engine/invariants/invariants.hpp"
#include "engine/knowledge/knowledge.hpp"
#include "engine/observation/observation.hpp"
#include "engine/rules/rules.hpp"
#include "support/test_cards.hpp"
#include "support/test_game.hpp"

using nlohmann::json;
using pokebot::Action;
using pokebot::ActionKind;
using pokebot::CardDB;
using pokebot::CardDef;
using pokebot::CardIndex;
using pokebot::CardTable;
using pokebot::DecisionKind;
using pokebot::EnergyType;
using pokebot::GameState;
using pokebot::kActiveSlot;
using pokebot::kNoCard;

namespace {

    CardDef powered(const char* id, const char* name, const char* fields) {
        CardDef c = test::basic_pokemon(id, name, 300);
        const json j = json::parse(fields);
        pokebot::Ability ability;
        ability.name = "Power";
        ability.text = "test ability";
        ability.passive = j.value("passive", json::array());
        ability.effects = j.value("effects", json::array());
        ability.requirements = j.value("requires", json::array());
        ability.from_hand = j.value("from_hand", false);
        ability.once_per_turn = j.value("once_per_turn", true);
        c.abilities = {ability};
        c.attacks = {test::attack("Hit", {EnergyType::Colorless}, 10)};
        return c;
    }

    CardDef trainer(const char* id, const char* name, pokebot::TrainerKind kind) {
        CardDef c;
        c.id = id;
        c.name = name;
        c.kind = pokebot::CardKind::Trainer;
        c.trainer_kind = kind;
        return c;
    }

    // TST-87 Bot (prize_hand_swap). TST-88 Peeker (looks at a Prize card). TST-89 Purger (may turn a Prize card face up for 80 more).
    // TST-91 Hitter (300 HP). TST-92 Plain Energy. TST-93 Shell (a Fossil, 60 HP). TST-94 Capsule (a Tool). TST-95 Rotom Twin (2 Tools on your
    // Rotom). TST-96 Leader (uses the attacks of the Bench). TST-97 Slammer (Slam, 50). TST-98 Jumper (benched from the hand). TST-99 Damper (Damp).
    CardDB sixth_db() {
        CardDB db;
        db.add(test::basic_pokemon("TST-91", "Hitter", 300));
        db.add(test::basic_energy("TST-92", "Plain", EnergyType::Colorless));
        CardDef shell = trainer("TST-93", "Shell", pokebot::TrainerKind::Item);
        shell.as_pokemon = json{{"hp", 60}, {"type", "colorless"}};
        shell.stage = pokebot::Stage::Basic;
        shell.hp = 60;
        shell.types = {EnergyType::Colorless};
        db.add(shell);
        db.add(trainer("TST-94", "Capsule", pokebot::TrainerKind::Tool));
        db.add(powered("TST-95", "Rotom Twin", R"({"passive": [{"modify": "extra_tool", "applies_to": "yours", "filter": {"name_has": "Rotom"}}]})"));
        db.add(powered("TST-96", "Leader", R"({"passive": [{"modify": "bench_attacks"}]})"));
        CardDef slammer = test::basic_pokemon("TST-97", "Slammer", 300);
        slammer.attacks = {test::attack("Slam", {EnergyType::Colorless}, 50)};
        db.add(slammer);
        db.add(powered("TST-98", "Jumper", R"({"from_hand": true, "requires": [{"in_play_has": {"name": "Leader"}}], "effects": [{"op": "bench_self"}]})"));
        db.add(powered("TST-99", "Damper", R"({"passive": [{"modify": "no_knock_out_abilities", "applies_to": "all"}]})"));
        const auto attacker = [](const char* id, const char* name, const char* effects, pokebot::DamageMod mod) {
            CardDef c = test::basic_pokemon(id, name, 300);
            pokebot::Attack a = test::attack("Prize", {EnergyType::Colorless}, 0);
            a.effects = json::parse(effects);
            a.damage_mod = mod;
            c.attacks = {a};
            return c;
        };
        db.add(attacker("TST-89", "Purger",
                        R"([{"op": "may", "effects": [{"op": "prize_face_up"}]}, {"op": "if", "condition": {"moved_at_least": 1}, "then": [{"op": "add_damage", "amount": 80}]}, {"op": "damage"}])",
                        pokebot::DamageMod::Plus));
        db.add(attacker("TST-88", "Peeker", R"([{"op": "look_at_prize"}])", pokebot::DamageMod::None));
        CardDef bot = trainer("TST-87", "Bot", pokebot::TrainerKind::Item);
        bot.effects = json::parse(R"([{"op": "prize_hand_swap"}])");
        db.add(bot);
        return db;
    }

    const pokebot::Decklist kSixthDeck = test::deck({{4, 87}, {4, 88}, {4, 89}, {4, 91}, {16, 92}, {4, 93}, {4, 94}, {4, 95}, {4, 96}, {4, 97}, {4, 98}, {4, 99}});

    // Turn 2. Both players have Hitter Active with 1 Energy and nothing on the Bench.
    struct SixthFixture {
        CardDB db = sixth_db();
        CardTable table{db, kSixthDeck, kSixthDeck};
        GameState game = pokebot::new_game(table, 61);
        int me = 0;
        int them = 0;

        SixthFixture() {
            test::play_setup(game);
            test::end_turns(game, 1);
            me = game.current_player;
            them = pokebot::opponent_of(me);
            for (const int p : {me, them}) {
                test::set_active(game, p, "TST-91");
                test::clear_bench(game, p);
                test::attach_from_deck(game, p, kActiveSlot, "TST-92");
            }
        }
        SixthFixture(const SixthFixture&) = delete;
        SixthFixture& operator=(const SixthFixture&) = delete;

        pokebot::PlayerState& mine() { return game.player(me); }

        void check_cards() const {
            CHECK(test::cards_accounted_for(game.player(0)) == 60);
            CHECK(test::cards_accounted_for(game.player(1)) == 60);
            CHECK(pokebot::check_invariants(game).empty());
        }
    };

} // namespace

TEST_CASE("a Fossil is played onto the Bench as a Basic Pokemon and can be discarded from play", "[final]") {
    SixthFixture f;
    const CardIndex shell = test::put_in_hand(f.game, f.me, "TST-93");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayBasic, "TST-93"));
    REQUIRE(f.mine().bench.size() == 1);
    CHECK(f.mine().bench[0].top() == shell);
    f.check_cards();
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::DiscardFromPlay, "TST-93"));
    CHECK(f.mine().bench.empty());
    CHECK(f.mine().discard.contains(shell));
    f.check_cards();
}

TEST_CASE("a second Tool on a Pokemon an extra_tool passive names", "[final]") {
    SixthFixture f;
    test::set_active(f.game, f.me, "TST-95");
    test::put_in_hand(f.game, f.me, "TST-94");
    test::put_in_hand(f.game, f.me, "TST-94");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::AttachTool, "TST-94", kActiveSlot));
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::AttachTool, "TST-94", kActiveSlot));
    CHECK(f.mine().active->tool != kNoCard);
    CHECK(f.mine().active->tool2 != kNoCard);
    CHECK_FALSE(pokebot::rules::can_attach_tool(f.game, *f.mine().active));
    f.check_cards();
}

TEST_CASE("the attacks of a Benched Pokemon are offered with that Pokemon as the source", "[final]") {
    SixthFixture f;
    test::set_active(f.game, f.me, "TST-96");
    test::attach_from_deck(f.game, f.me, kActiveSlot, "TST-92");
    test::add_to_bench(f.game, f.me, "TST-97");
    const CardIndex slammer = f.mine().bench[0].top();
    const Action slam = test::find_action(f.game, ActionKind::Attack, "TST-97");
    CHECK(slam.card == slammer);
    pokebot::apply(f.game, slam);
    CHECK(f.game.player(f.them).active->damage_counters == 5);
    f.check_cards();
}

TEST_CASE("an Ability used from the hand puts its Pokemon onto the Bench", "[final]") {
    SixthFixture f;
    test::put_in_hand(f.game, f.me, "TST-98");
    CHECK_FALSE(test::offers(pokebot::legal_actions(f.game), ActionKind::UseAbility));
    test::add_to_bench(f.game, f.me, "TST-96");
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::UseAbility, "TST-98", pokebot::kHandSlot));
    REQUIRE(f.mine().bench.size() == 2);
    CHECK(f.game.def(f.mine().bench[1].top()).id == "TST-98");
    f.check_cards();
}

TEST_CASE("Damp turns off the Abilities that need a Knock Out", "[final]") {
    SixthFixture f;
    CHECK_FALSE(pokebot::rules::knock_out_abilities_lost(f.game));
    test::add_to_bench(f.game, f.them, "TST-99");
    CHECK(pokebot::rules::knock_out_abilities_lost(f.game));
}

TEST_CASE("a Prize card turned face up is seen by both players and gives the attack its bonus", "[final]") {
    SixthFixture f;
    test::set_active(f.game, f.me, "TST-89");
    test::attach_from_deck(f.game, f.me, kActiveSlot, "TST-92");
    pokebot::apply(f.game, Action{ActionKind::Attack, kNoCard, kActiveSlot, 0});
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseYesNo);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::AnswerYes));
    REQUIRE(f.mine().face_up_prizes.size() == 1);
    const CardIndex up = f.mine().face_up_prizes[0];
    CHECK(f.mine().prizes.contains(up));
    CHECK(f.game.player(f.them).active->damage_counters == 8);
    CHECK(pokebot::knows_where(f.game, f.them, up));
    const pokebot::Observation seen = pokebot::observe(f.game, f.them);
    REQUIRE(seen.player(f.me).prizes.size() == 1);
    CHECK(seen.player(f.me).prizes[0].card == up);
    CHECK(seen.player(f.me).face_up_prizes.contains(up));
    f.check_cards();
}

TEST_CASE("a Prize card looked at is known only to the player who looked, and a world puts it back in its slot", "[final]") {
    SixthFixture f;
    test::set_active(f.game, f.me, "TST-88");
    test::attach_from_deck(f.game, f.me, kActiveSlot, "TST-92");
    const CardIndex last = f.game.player(f.them).prizes[f.game.player(f.them).prizes.size() - 1];
    pokebot::apply(f.game, Action{ActionKind::Attack, kNoCard, kActiveSlot, 0});
    CHECK(pokebot::knows_where(f.game, f.me, last));
    CHECK_FALSE(pokebot::knows_where(f.game, f.them, last));
    CHECK(f.game.player(f.them).face_up_prizes.empty());
    const pokebot::Observation seen = pokebot::observe(f.game, f.me);
    REQUIRE(seen.player(f.them).prizes.size() == 1);
    CHECK(seen.player(f.them).prizes[0].card == last);
    pokebot::Rng rng(7);
    const pokebot::World world(seen, rng);
    const auto& prizes = world.game().player(f.them).prizes;
    CHECK(prizes[prizes.size() - 1] == last);
    CHECK(pokebot::observe(world.game(), f.me) == seen);
    f.check_cards();
}

TEST_CASE("a random card from the opponent's hand can switch places with the Prize card turned face up", "[final]") {
    SixthFixture f;
    REQUIRE_FALSE(f.game.player(f.them).hand.empty());
    test::put_in_hand(f.game, f.me, "TST-87");
    const CardIndex last = f.game.player(f.them).prizes[f.game.player(f.them).prizes.size() - 1];
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::PlayTrainer, "TST-87"));
    REQUIRE(f.game.decision().kind == DecisionKind::ChooseYesNo);
    pokebot::apply(f.game, test::find_action(f.game, ActionKind::AnswerYes));
    const auto& theirs = f.game.player(f.them);
    REQUIRE(theirs.face_up_prizes.size() == 1);
    CHECK(theirs.face_up_prizes[0] != last);
    CHECK(theirs.prizes.contains(theirs.face_up_prizes[0]));
    CHECK(theirs.hand.contains(last));
    CHECK(pokebot::knows_where(f.game, f.me, last));
    f.check_cards();
}
