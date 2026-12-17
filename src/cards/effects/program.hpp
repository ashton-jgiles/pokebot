#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "cards/card/card_types.hpp"

namespace pokebot {

    struct CardDef;

    enum class Zone : std::uint8_t {
        Deck,
        Hand,
        Discard,
        AttachedEnergy,
        Bench,
        YourAttachedEnergy,
        DeckTop,
        InPlay,       // the Active Pokemon and the Bench
        TargetEnergy, // Energy attached to the target being worked on (the first, or the current one in a loop)
        ChosenEnergy, // Energy attached to the chosen Pokemon (chosen_pokemon)
        Active,
        Self,            // the Pokemon using the effect
        TargetEvolution, // evolving the target being worked on
        OpponentHand,    // the opponent's hand, revealed to you
        DeckBottom,      // the bottom of the owner's deck
        Subject,         // "that Pokemon": the one a trigger names, or the one the effect last attached Energy to
        ToolsInPlay,     // the Tools attached to every Pokemon in play, both players'
        TargetAttached,  // the Tool and Energy attached to the target being worked on
        LeastHpInPlay,   // the Pokemon in play, both players', with the least HP left (as their card ids)
        OpponentDiscard, // the opponent's discard pile
        DiscardTop,      // the top card of your discard pile
    };

    enum class Side : std::uint8_t {
        You,
        Opponent,
        Each,
    };

    enum class Op : std::uint8_t {
        Damage,
        Draw,
        DiscardHand,
        ShuffleDeck,
        ShuffleHandIntoDeck,
        ChooseCards,
        MoveChosen,
        ChooseBenched,
        SwitchWithChosen,
        AskYesNo,
        JumpUnless,
        Jump,
        ApplySpecialCondition,
        SetDamage,
        AddDamage,
        FlipCoins,
        FlipUntilTails,
        HandToDeckBottom,
        ChooseTargets,
        DamageTargets,
        KnockOutTargets,
        RevealHand,
        PlaceCounters,
        DiscardAllEnergy,
        ReturnSelfToHand,
        ChooseAttack,
        UseChosenAttack,
        AddLasting,
        IgnoreDefenderEffects,
        CountersOnTargets,
        ShuffleSelfIntoDeck,
        RestToBottom,
        RestToDiscard,
        ReturnTargetsToHand,
        ChooseCounterSource,
        MoveCounters,
        CountersOnSelf,
        DiscardStadium,
        EndTurn,                // "your turn ends": the turn ends once this effect is finished
        Recover,                // this Pokemon (from Self) or the chosen targets recover from all Special Conditions
        DiscardThisCard,        // the Tool whose effect this is goes to the discard pile
        ShuffleTargetsIntoDeck, // the chosen Pokemon and their cards go into their owners' decks
        DevolveTargets,         // the highest Stage Evolution card on each chosen Pokemon goes to `to`
        TakePrizes,             // take `max` of your Prize cards
        ExtraPrizes,            // this turn's Knock Outs of the opponent's Pokemon by attacks give `amount` more Prize cards
        SwitchToActive,
        EachTarget,        // the start of a loop over the targets: done, carry on at `jump`
        NextTarget,        // the end of the loop: go back to `jump` for the next target
        ChooseDestination, // the player chooses another of their Pokemon (chosen_pokemon)
        Custom,            // a one-of-a-kind card's own C++ (engine/effects/custom.cpp)
        HealSelf,
        HealTargets,
        IgnoreWeakness,
        IgnoreResistance,
        DrawUntil,
        DiscardTools,
        DiscardRandom,
        DiscardDeckTop,
        TargetEnergyToHand,
        RevealDeck,          // reveal `amount` cards from the deck's top (or `from_bottom`); count those matching `filter` in `value`
        DiscardFromPlay,     // the chosen Pokemon and their cards go to their owners' discard piles, with no Knock Out
        WinGame,             // the player wins the game
        SpreadChosen,        // each chosen card (from `to`) goes onto a Pokemon the player chooses (`from`, `filter`), one at a time
        DiscardAttached,     // the Tools and Energy matching `filter` on each target go to the discard pile
        MultiplyCounters,    // the damage counters on each target become `amount` times as many
        PrizesToDeck,        // your Prize cards go to the bottom of your deck, shuffled, and as many come off the top as new Prize cards
        ShuffleThisIntoDeck, // the Trainer being played goes into your deck, shuffled, instead of the discard pile
        SelfToDeckTop,       // this Pokemon's other cards go to the discard pile, and it goes on top of your deck
        KnockOutChosen,      // the chosen Pokemon (by card id) are Knocked Out, unless effects on them are prevented
        ZeroValue,           // the effect's counted value becomes 0
        SwapIn,              // the first chosen card (from `from`) replaces the top card of this Pokemon (`holder` Self) or the first target; the old top card goes to `to`
        UseSupporter,        // the effect of a Supporter (the top of your discard pile, or the first chosen card) runs as this attack's effect
        BenchSelf,           // the card whose Ability this is goes from your hand onto your Bench
        PrizeFaceUp,         // `side`'s face-down Prize card in the highest slot turns face up; it is the chosen card, and the value is 1 (0 if none)
        LookAtPrize,         // you look at the opponent's face-down Prize card in the highest slot you don't know
        RevealRandomHand,    // a random card from `side`'s hand is shown to both players and added to the chosen cards
        SwapPrizeHand,       // the first chosen card (a Prize card) and the second (from the hand) switch places; the hand card is face up
        ThisToHand,          // the Trainer being played goes into your hand instead of the discard pile
    };

    enum class StageFilter : std::uint8_t {
        Any,
        Basic,
        Stage1,
        Stage2,
        Evolution,
    };

    struct CardFilter {
        std::optional<CardKind> kind;
        std::optional<TrainerKind> trainer;
        std::optional<EnergyType> type;
        StageFilter stage = StageFilter::Any;
        bool basic = false;
        std::optional<bool> rule_box;
        int max_hp = 0;
        std::string name;
        std::string name_prefix;
        std::string name_has;
        std::string not_name;
        std::optional<EnergyType> not_type;
        std::optional<bool> tera;
        std::optional<bool> special;
        std::string has_attack;
        std::optional<bool> mega;
        std::string has_ability;
        std::optional<bool> has_any_ability;
        std::optional<bool> ancient;
        std::optional<bool> future;
        int hp_left_at_most = 0;
        std::optional<bool> damaged;
        std::optional<int> damage_counters;
        std::optional<bool> has_special_energy;
        std::optional<bool> burned;
        std::optional<bool> has_tool;
        std::string tool_name; // a Pokemon Tool of this name is attached
        int energy_at_least = 0;
        int energy_at_most = -1;
        std::optional<EnergyType> resistance;
        std::vector<CardFilter> has_energy;
        std::vector<CardFilter> any_of;
        std::optional<bool> poisoned;
        std::string not_name_prefix;
        std::string evolves_from;

        bool operator==(const CardFilter&) const = default;
    };

    enum class ConditionKind : std::uint8_t {
        HandBesides,
        PrizesExactly,
        KnockedOutLastTurn,
        HasBenched,
        OpponentHasBenched,
        BenchNotFull,
        DiscardHas,
        ValueAtLeast,
        OpponentPrizesAtMost,
        SharesType,
        SelfEnergyAtLeast,
        KnockedOutByAttackLastTurn,
        HandHas,                // a card in your hand (other than the one being played) matches `filter`
        BenchHas,               // one of your Benched Pokemon matches `filter`
        ActiveIs,               // your Active Pokemon matches `filter`
        SelfHasEnergy,          // an Energy attached to this Pokemon matches `filter`
        YouHaveDamaged,         // one of your Pokemon in play matching `filter` has damage counters
        SelfIs,                 // "this Pokemon" matches `filter`
        StadiumInPlay,          // a Stadium is in play
        MorePrizesThanOpponent, // you have more Prize cards left than your opponent
        InPlayHas,              // one of your Pokemon in play matches `filter`
        YourEnergyHas,          // an Energy attached to one of your Pokemon matches `filter`
        AttachedToActive,       // this effect attached Energy to your Active Pokemon
        Custom,                 // a one-of-a-kind card's own requirement (`custom`)
        OpponentActiveIs,
        OpponentActiveDamaged,
        OpponentActiveHas,
        SelfDamaged,
        SelfHasTool,
        BenchDamaged,
        ExtraEnergyAtLeast,
        HandBesidesAtMost,
        ActiveDamaged,
        OpponentDiscardHas,
        OpponentHandExactly,
        OpponentHandAtMost,
        HandsEqual,
        SelfAffected,
        SupporterPlayed,
        OpponentRetreatAtLeast,
        OpponentRetreatAtMost,
        OpponentInPlayHas,
        SelfNoEnergy,
        SelfHpAtMost,
        SelfEvolvedFrom,
        CountAtLeast,
        EnergySameAsOpponentActive,
        EnergyMoreThanOpponentActive,
        OpponentActiveAffected,
        SelfHealed,
        SelfUsedLastTurn,
        OtherUsedLastTurn,
        OpponentActiveKnockedOut,
        CountBetween,
        SelfAffectedBy,
        OwnStadiumInPlay,
        AllBenched,
        PromotedThisTurn,
        KnockedOutLastTurnMatching,
        AllInPlay,
        NotFirstTurn,
        NotUsedLastTurn,
        SecondPlayersFirstTurn,
        SubjectIs,             // "that Pokemon" matches `filter`
        SubjectIsSelf,         // "that Pokemon" is this one
        SubjectActive,         // "that Pokemon" is in the Active Spot
        ActiveAffectedBy,      // your Active Pokemon has one of the `affected` Special Conditions
        OpponentStadiumInPlay, // the Stadium in play is your opponent's
        WeakToOpponentActive,  // this Pokemon is Weak to a type of your opponent's Active Pokemon
        DamageTakenAtLeast,    // this Pokemon took at least `value` damage from the attack this turn
        SelfActive,            // this Pokemon is in the Active Spot
        SelfRetreatExactly,    // this Pokemon's Retreat Cost is exactly `value`
        YourFirstTurn,         // it's your first turn
        OpponentPrizesExactly, // your opponent has exactly `value` Prize cards left
        TargetEvolved,         // the target being worked on is an evolved Pokemon (no name in effects files)
    };

    // The one-of-a-kind cards with their own C++.
    enum class CustomEffect : std::uint8_t {
        RareCandy,
        TransformationTome,
        Tyme, // the opponent guesses the HP of the chosen Pokemon in your hand
    };

    // When a triggered effect happens on its own, without being chosen.
    enum class Trigger : std::uint8_t {
        None,
        PlayedToBench, // an Ability: "when you play this Pokemon from your hand onto your Bench"
        PutOnBench,    // a Stadium: "whenever any player puts a Pokemon onto their Bench during their turn"
        Evolved,
        DamagedByAttack,
        AttachedFromHand,
        KnockedOutByAttack,    // an Ability or a Tool: "if this Pokemon is Knocked Out by damage from an attack from your opponent's Pokemon"
        Checkup,               // once each Pokemon Checkup, after the Special Conditions
        Promoted,              // this Pokemon moved from the Bench to the Active Spot during your turn
        OtherPromoted,         // one of your Pokemon moved from the Bench to the Active Spot during your turn
        ToBench,               // this Pokemon moved from the Active Spot to the Bench during your turn
        OpponentToBench,       // the opponent's Active Pokemon moved to their Bench during their turn
        Attached,              // you attached an Energy card from your hand to 1 of your Pokemon
        OpponentAttached,      // the opponent attached an Energy card from their hand to 1 of their Pokemon
        OpponentEvolved,       // the opponent played a Pokemon from their hand to evolve 1 of their Pokemon
        AnyDamagedByAttack,    // one of your Pokemon was damaged by an attack from the opponent's Pokemon
        AnyKnockedOutByAttack, // one of your Pokemon is Knocked Out by damage from an attack from the opponent's Pokemon
        DiscardedFromDeck,     // during the opponent's turn, their attack, Ability, Item or Supporter discarded this card from your deck
        EndOfTurn,             // a Tool: at the end of its owner's turn, before Pokemon Checkup
    };

    enum class CountKind : std::uint8_t {
        None,
        Value,
        Hand,
        Discard,
        Benched,
        PrizesTaken,
        ActiveEnergy,
        DamageCountersOnSelf,
        TargetDamageCounters,
        ActiveDamageCounters,
        InPlay,
        ToolsInPlay,
        EnergyInPlay,
        SelfEnergy,
        RetreatCost,
        BenchedDamageCounters,
        Deck,
        PrizesLeft,
        SpecialConditions,
        DamageCountersInPlay,
        Discarded, // of the last `value` cards put in the discard pile
        EnergyTypes,
        PrizesTakenLastTurn,
        DamageTakenLastTurn,
        HandAbove,
    };

    struct Count {
        CountKind kind = CountKind::None;
        Side side = Side::You;
        CardFilter filter;
        int above = 0;
        CardFilter holder; // energy_in_play: only Energy attached to Pokemon that match

        bool operator==(const Count&) const = default;
    };

    struct Condition {
        ConditionKind kind = ConditionKind::HandBesides;
        int value = 0;
        CardFilter filter;
        CustomEffect custom = CustomEffect::RareCandy;
        SpecialCondition special = SpecialCondition::Poisoned;
        Count count;
        int at_most = -1;
        std::vector<SpecialCondition> affected;

        bool operator==(const Condition&) const = default;
    };

    enum class LastingKind : std::uint8_t {
        CantAttack,
        CantUseAttack,
        CantRetreat,
        NoItems,
        DamageBonus,
        TakesLess,
        PreventDamage,
        DealsLess,
        TakesMore,
        AttackFlip,
        Retaliate,   // damage counters on the Attacking Pokemon when the opponent's attack damages this one
        Weakness,    // the Pokemon's Weakness type is `attacker_type`
        ExtraPrizes, // a Knock Out of the Pokemon gives `amount` more Prize cards
        NoWeakness,
        NoEvolving,           // the player can't play Pokemon from their hand to evolve
        NoEnergyFromHand,     // no Energy can be attached to the Pokemon from the hand
        EndOfTurnCounters,    // at the end of the turn, `amount` worth of damage counters on the Pokemon
        EndOfTurnKnockOut,    // at the end of the turn, the Pokemon is Knocked Out
        EndOfTurnDiscard,     // at the end of the turn, the Pokemon and its cards go to the discard pile
        AttachCounters,       // when an Energy card is attached from the hand to the Pokemon, `amount` damage counters on it
        AttachEndsTurn,       // when an Energy card is attached from the hand to the Pokemon, the turn ends
        NoSupporters,         // the player can't play Supporter cards from their hand
        AttackCostMore,       // the Pokemon's attacks cost `amount` Colorless more
        RetreatCostMore,      // the Pokemon's Retreat Cost is `amount` Colorless more
        BaseDamage,           // the base damage of the Pokemon's attack named in the step's `has_attack` filter is `amount`
        EndOfTurnDiscardHand, // at the end of the turn, the player discards their hand if it has `amount` cards or more
        NoStadiums,           // the player can't play Stadium cards from their hand
        TrainerFlip,          // the player flips a coin for each Trainer they play from their hand: on tails it's discarded unused
    };

    enum class Until : std::uint8_t {
        ThisTurn,
        OpponentsNextTurn,
        YourNextTurn,
        EndOfYourNextTurn,
        LeavesActive, // until the Pokemon leaves the Active Spot
    };

    enum class LastingOn : std::uint8_t {
        Self,
        Defending,
        Player,
        Target, // the Pokemon the effect chose
    };

    struct LastingSpec {
        LastingKind kind = LastingKind::CantAttack;
        Until until = Until::ThisTurn;
        LastingOn on = LastingOn::Self;
        bool only_ex = false;
        bool prevent_effects = false;
        bool from_basic = false;
        bool attacker_no_rule_box = false;
        std::optional<EnergyType> attacker_type;
        bool filtered = false;
        bool this_attack = false;
        bool while_active = false; // the effect ends once the Pokemon that made it isn't its owner's Active Pokemon

        bool operator==(const LastingSpec&) const = default;
    };

    struct Step {
        Op op = Op::Damage;
        std::uint8_t min = 0;
        std::uint8_t max = 0;
        Zone from = Zone::Deck;
        Zone to = Zone::Hand;
        Side side = Side::You;
        CardFilter filter;
        Condition condition;
        SpecialCondition special = SpecialCondition::Poisoned;
        std::int16_t amount = 0;
        std::int16_t per = 0;
        Count count;
        bool needs_energy = false;
        bool needs_damage = false;
        bool each = false;
        bool opponent_chooses = false;
        bool from_bottom = false;    // ChooseCards: the bottom cards of the deck, not the top
        bool same_as_damage = false; // HealSelf: as much as this attack's damage did
        LastingSpec lasting;
        CustomEffect custom = CustomEffect::RareCandy;
        std::uint8_t jump = 0;
        bool reveal = false;                // MoveChosen: the opponent sees the cards ("reveal them")
        bool exclude_self = false;          // ChooseTargets: never the Pokemon using the effect
        bool keep_targets = false;          // ChooseTargets: add to the targets already chosen, which may be chosen again
        bool flip_each = false;             // DamageTargets: a coin for each target; only heads are damaged
        bool include_copies = false;        // ChooseAttack: attacks that copy attacks too
        bool different_types = false;       // ChooseCards: no two chosen cards are the same type
        bool other_types = false;           // ChooseCards: only Energy of a type other than the Energy this effect has moved, and none if it moved none
        Zone found_to = Zone::Discard;      // RevealDeck: where the matching cards go
        Zone rest_to = Zone::Discard;       // RevealDeck: where the others go
        Zone holder = Zone::InPlay;         // ChooseCards from YourAttachedEnergy: on the Bench, Self, Subject, or anywhere (InPlay)
        std::uint8_t per_type = 0;          // ChooseCards: at most this many chosen cards of each type
        bool different_kinds = false;       // ChooseCards: no two chosen cards of the same kind (Pokemon, Trainer, Energy)
        bool early = false;                 // evolving: allowed on the first turn and on a Pokemon put into play this turn
        bool swap = false;                  // MoveChosen to DeckTop: the top card goes into the hand first
        bool any_stage = false;             // ChooseCards to the Bench: Evolution Pokemon too
        bool opponent_names = false;        // ChooseCards: only a card named like one of the opponent's Pokemon in play
        bool self_energy_types = false;     // ChooseCards: only Pokemon of a type of a Basic Energy attached to this Pokemon
        bool count_types = false;           // MoveChosen: the working value is the number of different types among the cards
        bool discard_energy = false;        // HealTargets: each Pokemon healed this way discards all its Energy
        bool discard_attached = false;      // ReturnSelfToHand: the attached cards go to the discard pile instead
        bool ignore_target_effects = false; // DamageTargets: the damage isn't affected by Weakness, Resistance or any effects on the targets

        bool operator==(const Step&) const = default;
    };

    using Program = std::vector<Step>;

    // An always-on change to a rule question, from a Tool, a Stadium or a passive Ability.
    enum class Modifies : std::uint8_t {
        MaxHp,
        RetreatCost,
        WeaknessType,
        DamageDealt, // attacks by the Pokemon do `add` more to the opponent's Active (before Weakness)
        BenchSize,   // a player's Bench can hold `set` Pokemon
        DamageTaken,
        PreventDamage,
        PreventEffects,
        PreventBenchCounters,
        NoAbilities,
        NoAceSpec,
        NoPlay,     // the opponent can't play matching cards from their hand
        CantAttack, // the Pokemon can't attack
        PrizesGiven,
        AttacksPerTurn,
        SpecialConditionImmune,
        EvolveSameTurn,
        EvolveEarly, // the Pokemon can evolve during your first turn or the turn it was played
        EnergyProvides,
        AttackCost,            // attacks cost `add` (or `per` for each of `count`) Colorless more, or as `ignore`, `less_any` and `cost` say
        SurviveKnockOut,       // "if this Pokemon would be Knocked Out by damage from an attack, it is not Knocked Out, and its remaining HP becomes 10"
        PoisonCounters,        // Poison puts `add` more damage counters on the Pokemon during Pokemon Checkup
        BurnCounters,          // Burn puts `add` more damage counters on the Pokemon during Pokemon Checkup
        NoHeal,                // the Pokemon can't be healed
        WeaknessTimes,         // Weakness is x`set` instead of x2 for the Active Pokemon
        IgnoreDefenderEffects, // the Pokemon's attack damage isn't affected by any effects on the opponent's Active Pokemon
        AttackFirstTurn,       // the Pokemon can attack during the first turn of a player who went first
        NoTools,               // Pokemon Tools have no effect
        KeepConfusion,         // Confused Pokemon stay Confused when they evolve or devolve
        NoCounterMoves,        // damage counters can't be moved from one Pokemon to another
        EvolveAny,             // the Pokemon can evolve into cards matching `evolution` from the hand
        ExtraType,             // the Pokemon is also of `type`
        KnockOutFlipPrize,     // when the opponent's Active Pokemon is Knocked Out, its owner's opponent flips a coin: heads, 1 more Prize card
        ToHandOnKnockOut,      // Knocked Out by the opponent's attack, the Pokemon goes into its owner's hand and its attached cards are discarded
        RetreatFlip,           // the Pokemon flips a coin to retreat: on tails it doesn't retreat and nothing is discarded
        NoReturnToHand,        // the Pokemon in play and its attached cards can't be put into a hand
        BenchAttacks,          // the Pokemon can use the attacks of its owner's Benched Pokemon
        EarlierAttacks,        // the evolved Pokemon can use the attacks of the cards under it
        NoKnockOutAbilities,   // Abilities that need their own Pokemon to be Knocked Out don't work
        ExtraTool,             // the Pokemon may have a second Tool attached
        HealDouble,            // the amount healed from the Pokemon is doubled
    };

    enum class CostIgnore : std::uint8_t {
        None,
        Colorless,
        All,
    };

    enum class AppliesTo : std::uint8_t {
        Holder,    // the Pokemon the Tool is attached to, or the Pokemon with the Ability
        Yours,     // every Pokemon in play of the card's owner
        Opponents, // every Pokemon in play of the owner's opponent
        All,       // every Pokemon in play
    };

    struct Modifier {
        Modifies what = Modifies::MaxHp;
        AppliesTo to = AppliesTo::Holder;
        int add = 0;
        std::optional<int> set;
        std::optional<EnergyType> type;
        std::vector<EnergyType> types; // ExtraType: the Pokemon is each of these types
        CardFilter filter;
        bool only_if_poisoned = false;
        bool only_with_tera = false; // only for a player with a Tera Pokemon in play
        CardFilter from;
        CardFilter against;
        CardFilter cards;
        bool only_if_active = false;
        bool only_if_benched = false;
        bool only_target_active = false;
        bool only_target_benched = false;
        bool only_if_target_energy = false;
        bool only_if_holder_tool = false;
        bool only_vs_ex = false;
        std::string only_with_stadium;
        std::string except_ability;
        CardFilter energy;
        CardFilter evolution;
        std::string attack;
        std::vector<Condition> conditions;
        int per = 0;
        Count count;
        int less_any = 0;
        CostIgnore ignore = CostIgnore::None;
        std::optional<std::vector<EnergyType>> cost;
        bool if_full_hp = false;
        bool flip = false;
        bool from_opponent = false;
        bool discard = false;
        std::optional<SpecialCondition> condition;
        bool abilities = false;
        bool only_abilities = false; // PreventEffects: the opponent's Abilities, not their attacks
        bool no_stack = false;       // "the effect of X doesn't stack": copies of this passive count once
        int at_least = 0;            // PreventDamage: only damage of at least this much
        std::uint8_t trainers = 0;   // PreventEffects: 1 for the opponent's Items and Supporters, 2 for their Supporters

        bool operator==(const Modifier&) const = default;
    };

    bool matches(const CardFilter& filter, const CardDef& card);
    Program compile_attack(const nlohmann::json& effects);
    Program compile_trainer(const nlohmann::json& effects);
    std::vector<Condition> compile_conditions(const nlohmann::json& requirements);
    std::vector<Modifier> compile_passive(const nlohmann::json& passive);
    CardFilter compile_filter(const nlohmann::json& fields);

    // A Special Energy that provides something else when attached to a Pokemon that matches `holder`.
    struct ConditionalProvides {
        CardFilter holder;
        std::vector<EnergyMask> provides;

        bool operator==(const ConditionalProvides&) const = default;
    };

    std::vector<ConditionalProvides> compile_provides_when(const nlohmann::json& provides_when);
    Trigger trigger_from_string(const std::string& name);
    const std::map<std::string, std::vector<std::string>, std::less<>>& language_names();
    const char* to_string(Trigger trigger);
    const char* to_string(Op op);

} // namespace pokebot
