#include "cards/effects/program.hpp"

#include <algorithm>
#include <limits>

#include "cards/card/card.hpp"

namespace pokebot {

    namespace {

        using nlohmann::json;

        constexpr int kMaxCount = 60;
        constexpr std::size_t kMaxSteps = 255;
        constexpr std::int16_t kHealAll = std::numeric_limits<std::int16_t>::max();

        std::uint8_t count_of(const json& block, int fallback) {
            const int count = block.value("count", fallback);
            if (count < 0 || count > kMaxCount) {
                throw CardDataError("count must be 0 to 60, not " + std::to_string(count));
            }
            return static_cast<std::uint8_t>(count);
        }

        Zone destination(const json& block) {
            const std::string to = block.value("to", "hand");
            if (to == "hand") {
                return Zone::Hand;
            }
            if (to == "discard") {
                return Zone::Discard;
            }
            if (to == "deck") {
                return Zone::Deck;
            }
            if (to == "bench") {
                return Zone::Bench;
            }
            if (to == "self") {
                return Zone::AttachedEnergy;
            }
            throw CardDataError("unknown destination '" + to + "'");
        }

        Side side_of(const json& block) {
            const std::string player = block.value("player", "you");
            if (player == "you") {
                return Side::You;
            }
            if (player == "opponent") {
                return Side::Opponent;
            }
            if (player == "each") {
                return Side::Each;
            }
            throw CardDataError("unknown player '" + player + "'");
        }

        Zone where_on(const json& block) {
            const std::string on = block.value("on", "any");
            if (on == "any") {
                return Zone::InPlay;
            }
            if (on == "bench") {
                return Zone::Bench;
            }
            if (on == "active") {
                return Zone::Active;
            }
            if (on == "that") {
                return Zone::Subject;
            }
            if (on == "self") {
                return Zone::Self;
            }
            throw CardDataError("\"on\" is \"any\", \"bench\", \"active\", \"self\" or \"that\", not '" + on + "'");
        }

        Side opponent_unless_said(const json& block) {
            return block.contains("player") ? side_of(block) : Side::Opponent;
        }

        void check_known(std::string_view kind, const std::string& name, const std::string& message) {
            const auto& names = language_names().find(kind)->second;
            if (std::find(names.begin(), names.end(), name) == names.end()) {
                throw CardDataError(message);
            }
        }

        LastingSpec lasting_of(const json& block) {
            LastingSpec spec;
            const std::string effect = block.at("effect").get<std::string>();
            check_known("lasting", effect, "unknown lasting effect '" + effect + "'");
            if (effect == "cant_attack") {
                spec.kind = LastingKind::CantAttack;
            } else if (effect == "cant_use_attack") {
                spec.kind = LastingKind::CantUseAttack;
            } else if (effect == "cant_retreat") {
                spec.kind = LastingKind::CantRetreat;
            } else if (effect == "no_items") {
                spec.kind = LastingKind::NoItems;
            } else if (effect == "damage_bonus") {
                spec.kind = LastingKind::DamageBonus;
            } else if (effect == "takes_less") {
                spec.kind = LastingKind::TakesLess;
            } else if (effect == "prevent_damage") {
                spec.kind = LastingKind::PreventDamage;
            } else if (effect == "deals_less") {
                spec.kind = LastingKind::DealsLess;
            } else if (effect == "takes_more") {
                spec.kind = LastingKind::TakesMore;
            } else if (effect == "attack_flip") {
                spec.kind = LastingKind::AttackFlip;
            } else if (effect == "retaliate") {
                spec.kind = LastingKind::Retaliate;
            } else if (effect == "weakness") {
                spec.kind = LastingKind::Weakness;
                spec.attacker_type = energy_type_from_string(block.at("type").get<std::string>());
            } else if (effect == "extra_prizes") {
                spec.kind = LastingKind::ExtraPrizes;
            } else if (effect == "no_weakness") {
                spec.kind = LastingKind::NoWeakness;
            } else if (effect == "no_evolving") {
                spec.kind = LastingKind::NoEvolving;
            } else if (effect == "no_energy_from_hand") {
                spec.kind = LastingKind::NoEnergyFromHand;
            } else if (effect == "end_of_turn_counters") {
                spec.kind = LastingKind::EndOfTurnCounters;
            } else if (effect == "end_of_turn_knock_out") {
                spec.kind = LastingKind::EndOfTurnKnockOut;
            } else if (effect == "end_of_turn_discard") {
                spec.kind = LastingKind::EndOfTurnDiscard;
            } else if (effect == "attach_counters") {
                spec.kind = LastingKind::AttachCounters;
            } else if (effect == "attach_ends_turn") {
                spec.kind = LastingKind::AttachEndsTurn;
            } else if (effect == "no_supporters") {
                spec.kind = LastingKind::NoSupporters;
            } else if (effect == "attack_cost_more") {
                spec.kind = LastingKind::AttackCostMore;
            } else if (effect == "retreat_cost_more") {
                spec.kind = LastingKind::RetreatCostMore;
            } else if (effect == "base_damage") {
                spec.kind = LastingKind::BaseDamage;
            } else if (effect == "end_of_turn_discard_hand") {
                spec.kind = LastingKind::EndOfTurnDiscardHand;
            } else if (effect == "trainer_flip") {
                spec.kind = LastingKind::TrainerFlip;
            } else if (effect == "no_stadiums") {
                spec.kind = LastingKind::NoStadiums;
            } else {
                throw CardDataError("unknown lasting effect '" + effect + "'");
            }

            const std::string until = block.at("until").get<std::string>();
            if (until == "this_turn") {
                spec.until = Until::ThisTurn;
            } else if (until == "opponents_next_turn") {
                spec.until = Until::OpponentsNextTurn;
            } else if (until == "your_next_turn") {
                spec.until = Until::YourNextTurn;
            } else if (until == "end_of_your_next_turn") {
                spec.until = Until::EndOfYourNextTurn;
            } else if (until == "leaves_active") {
                spec.until = Until::LeavesActive;
            } else {
                throw CardDataError("unknown \"until\" '" + until + "'");
            }

            const std::string on = block.value("on", "self");
            if (on == "self") {
                spec.on = LastingOn::Self;
            } else if (on == "defending") {
                spec.on = LastingOn::Defending;
            } else if (on == "player") {
                spec.on = LastingOn::Player;
            } else if (on == "target") {
                spec.on = LastingOn::Target;
            } else {
                throw CardDataError("lasting effects are \"on\" \"self\", \"defending\", \"player\" or \"target\", not '" + on + "'");
            }

            const auto kind_is = [&](std::initializer_list<LastingKind> kinds) {
                return std::find(kinds.begin(), kinds.end(), spec.kind) != kinds.end();
            };
            bool allowed = false;
            switch (spec.on) {
                case LastingOn::Self:
                    allowed = kind_is({LastingKind::CantAttack, LastingKind::CantUseAttack, LastingKind::CantRetreat, LastingKind::DamageBonus, LastingKind::TakesLess,
                                       LastingKind::PreventDamage, LastingKind::TakesMore, LastingKind::Retaliate, LastingKind::NoWeakness, LastingKind::BaseDamage});
                    break;
                case LastingOn::Defending:
                    allowed = kind_is({LastingKind::CantAttack, LastingKind::CantUseAttack, LastingKind::CantRetreat, LastingKind::DealsLess, LastingKind::TakesMore,
                                       LastingKind::AttackFlip, LastingKind::Weakness, LastingKind::ExtraPrizes, LastingKind::NoEnergyFromHand,
                                       LastingKind::EndOfTurnCounters, LastingKind::EndOfTurnKnockOut, LastingKind::EndOfTurnDiscard, LastingKind::AttachCounters,
                                       LastingKind::AttachEndsTurn, LastingKind::AttackCostMore, LastingKind::RetreatCostMore});
                    break;
                case LastingOn::Player:
                    allowed = kind_is({LastingKind::NoItems, LastingKind::DamageBonus, LastingKind::TakesLess, LastingKind::CantAttack, LastingKind::NoEvolving,
                                       LastingKind::NoSupporters, LastingKind::CantRetreat, LastingKind::EndOfTurnDiscardHand, LastingKind::NoStadiums,
                                       LastingKind::ExtraPrizes, LastingKind::TrainerFlip, LastingKind::PreventDamage});
                    break;
                case LastingOn::Target:
                    allowed = kind_is({LastingKind::PreventDamage});
                    break;
            }
            if (!allowed) {
                throw CardDataError("'" + effect + "' doesn't go \"on\" \"" + on + "\"");
            }
            const bool needs_amount = kind_is({LastingKind::TakesLess, LastingKind::DealsLess, LastingKind::TakesMore, LastingKind::DamageBonus, LastingKind::ExtraPrizes,
                                               LastingKind::EndOfTurnCounters, LastingKind::AttachCounters, LastingKind::AttackCostMore,
                                               LastingKind::RetreatCostMore, LastingKind::BaseDamage, LastingKind::EndOfTurnDiscardHand});
            if (spec.until == Until::LeavesActive && !(spec.on == LastingOn::Self && spec.kind == LastingKind::CantUseAttack)) {
                throw CardDataError("\"until\": \"leaves_active\" is for 'cant_use_attack' on \"self\"");
            }
            if ((spec.kind == LastingKind::BaseDamage) != block.contains("attack")) {
                throw CardDataError("'base_damage' names its \"attack\", and only it does");
            }
            if (kind_is({LastingKind::EndOfTurnCounters, LastingKind::EndOfTurnKnockOut, LastingKind::EndOfTurnDiscard, LastingKind::AttachCounters,
                         LastingKind::AttachEndsTurn}) &&
                spec.until != Until::OpponentsNextTurn) {
                throw CardDataError("'" + effect + "' is for \"until\": \"opponents_next_turn\"");
            }
            if (block.contains("coins") && spec.kind != LastingKind::AttackFlip) {
                throw CardDataError("\"coins\" is for 'attack_flip'");
            }
            if (block.contains("from") && !(spec.on == LastingOn::Self && kind_is({LastingKind::PreventDamage, LastingKind::TakesLess}))) {
                throw CardDataError("\"from\" is for 'prevent_damage' and 'takes_less' on \"self\"");
            }
            if (block.contains("target") && !(spec.on == LastingOn::Player && kind_is({LastingKind::TakesLess, LastingKind::CantAttack, LastingKind::CantRetreat,
                                                                                       LastingKind::ExtraPrizes, LastingKind::PreventDamage}))) {
                throw CardDataError("\"target\" is for 'takes_less', 'cant_attack', 'cant_retreat', 'extra_prizes' and 'prevent_damage' on \"player\"");
            }
            if (spec.on == LastingOn::Player && spec.kind == LastingKind::PreventDamage && !block.contains("target")) {
                throw CardDataError("'prevent_damage' on \"player\" names its \"target\" Pokemon");
            }
            spec.while_active = block.value("while_active", false);
            if (spec.while_active && !(spec.on == LastingOn::Player && spec.kind == LastingKind::PreventDamage)) {
                throw CardDataError("\"while_active\" is for 'prevent_damage' on \"player\"");
            }
            spec.filtered = block.contains("from") || block.contains("target");
            spec.this_attack = block.value("this_attack", false);
            if (spec.this_attack && !(spec.on == LastingOn::Self && spec.kind == LastingKind::DamageBonus)) {
                throw CardDataError("\"this_attack\" is for 'damage_bonus' on \"self\"");
            }
            if (needs_amount && block.value("amount", 0) <= 0) {
                throw CardDataError("'" + effect + "' needs a positive \"amount\"");
            }
            spec.only_ex = block.value("only_ex", false);
            spec.prevent_effects = block.value("prevent_effects", false);
            spec.from_basic = block.value("from_basic", false);
            if (block.contains("attacker")) {
                if (spec.kind != LastingKind::DamageBonus) {
                    throw CardDataError("\"attacker\" is for 'damage_bonus'");
                }
                for (const auto& [key, value] : block.at("attacker").items()) {
                    if (key == "rule_box" && !value.get<bool>()) {
                        spec.attacker_no_rule_box = true;
                    } else if (key == "type") {
                        spec.attacker_type = energy_type_from_string(value.get<std::string>());
                    } else {
                        throw CardDataError("damage_bonus's \"attacker\" is {\"rule_box\": false} or {\"type\": ...}");
                    }
                }
            }
            if ((spec.prevent_effects || spec.from_basic) && spec.kind != LastingKind::PreventDamage) {
                throw CardDataError("\"prevent_effects\" and \"from_basic\" are for 'prevent_damage'");
            }
            return spec;
        }

        CustomEffect custom_of(const std::string& name) {
            check_known("custom", name, "unknown custom effect '" + name + "'");
            if (name == "rare_candy") {
                return CustomEffect::RareCandy;
            }
            if (name == "transformation_tome") {
                return CustomEffect::TransformationTome;
            }
            if (name == "tyme") {
                return CustomEffect::Tyme;
            }
            throw CardDataError("unknown custom effect '" + name + "'");
        }

        StageFilter stage_of(const std::string& stage) {
            if (stage == "basic") {
                return StageFilter::Basic;
            }
            if (stage == "stage1") {
                return StageFilter::Stage1;
            }
            if (stage == "stage2") {
                return StageFilter::Stage2;
            }
            if (stage == "evolution") {
                return StageFilter::Evolution;
            }
            throw CardDataError("unknown stage '" + stage + "'");
        }

        TrainerKind trainer_of(const std::string& kind) {
            if (kind == "item") {
                return TrainerKind::Item;
            }
            if (kind == "supporter") {
                return TrainerKind::Supporter;
            }
            if (kind == "stadium") {
                return TrainerKind::Stadium;
            }
            if (kind == "tool") {
                return TrainerKind::Tool;
            }
            throw CardDataError("unknown Trainer kind '" + kind + "'");
        }

        SpecialCondition special_condition_of(const std::string& name) {
            if (name == "asleep") {
                return SpecialCondition::Asleep;
            }
            if (name == "burned") {
                return SpecialCondition::Burned;
            }
            if (name == "confused") {
                return SpecialCondition::Confused;
            }
            if (name == "paralyzed") {
                return SpecialCondition::Paralyzed;
            }
            if (name == "poisoned") {
                return SpecialCondition::Poisoned;
            }
            throw CardDataError("unknown Special Condition '" + name + "'");
        }

        CardFilter parse_filter_fields(const json& fields) {
            CardFilter filter;
            for (const auto& [key, value] : fields.items()) {
                check_known("filter", key, "unknown filter field '" + key + "'");
                if (key == "kind") {
                    filter.kind = card_kind_from_string(value.get<std::string>());
                } else if (key == "trainer") {
                    filter.trainer = trainer_of(value.get<std::string>());
                } else if (key == "type") {
                    filter.type = energy_type_from_string(value.get<std::string>());
                } else if (key == "stage") {
                    filter.stage = stage_of(value.get<std::string>());
                } else if (key == "basic") {
                    filter.basic = value.get<bool>();
                } else if (key == "rule_box") {
                    filter.rule_box = value.get<bool>();
                } else if (key == "max_hp") {
                    filter.max_hp = value.get<int>();
                } else if (key == "name") {
                    filter.name = value.get<std::string>();
                } else if (key == "name_prefix") {
                    filter.name_prefix = value.get<std::string>();
                } else if (key == "name_has") {
                    filter.name_has = value.get<std::string>();
                } else if (key == "ancient") {
                    filter.ancient = value.get<bool>();
                } else if (key == "future") {
                    filter.future = value.get<bool>();
                } else if (key == "hp_left_at_most") {
                    filter.hp_left_at_most = value.get<int>();
                } else if (key == "damage_counters") {
                    filter.damage_counters = value.get<int>();
                } else if (key == "has_special_energy") {
                    filter.has_special_energy = value.get<bool>();
                } else if (key == "burned") {
                    filter.burned = value.get<bool>();
                } else if (key == "has_tool") {
                    filter.has_tool = value.get<bool>();
                } else if (key == "tool_name") {
                    filter.tool_name = value.get<std::string>();
                } else if (key == "energy_at_least") {
                    filter.energy_at_least = value.get<int>();
                } else if (key == "energy_at_most") {
                    filter.energy_at_most = value.get<int>();
                } else if (key == "resistance") {
                    filter.resistance = energy_type_from_string(value.get<std::string>());
                } else if (key == "has_energy") {
                    filter.has_energy = {parse_filter_fields(value)};
                } else if (key == "damaged") {
                    filter.damaged = value.get<bool>();
                } else if (key == "not_name") {
                    filter.not_name = value.get<std::string>();
                } else if (key == "not_type") {
                    filter.not_type = energy_type_from_string(value.get<std::string>());
                } else if (key == "tera") {
                    filter.tera = value.get<bool>();
                } else if (key == "special") {
                    filter.special = value.get<bool>();
                } else if (key == "has_attack") {
                    filter.has_attack = value.get<std::string>();
                } else if (key == "mega") {
                    filter.mega = value.get<bool>();
                } else if (key == "has_ability") {
                    filter.has_ability = value.get<std::string>();
                } else if (key == "has_any_ability") {
                    filter.has_any_ability = value.get<bool>();
                } else if (key == "any_of") {
                    for (const auto& option : value) {
                        filter.any_of.push_back(parse_filter_fields(option));
                    }
                } else if (key == "poisoned") {
                    filter.poisoned = value.get<bool>();
                } else if (key == "not_name_prefix") {
                    filter.not_name_prefix = value.get<std::string>();
                } else if (key == "evolves_from") {
                    filter.evolves_from = value.get<std::string>();
                } else {
                    throw CardDataError("unknown filter field '" + key + "'");
                }
            }
            return filter;
        }

        CardFilter parse_filter(const json& block) {
            return block.contains("filter") ? parse_filter_fields(block.at("filter")) : CardFilter{};
        }

        Count parse_count(const json& each) {
            Count count;
            const std::string of = each.at("of").get<std::string>();
            check_known("count", of, "unknown thing to count '" + of + "'");
            if (of == "heads" || of == "moved" || of == "tails" || of == "found") {
                count.kind = CountKind::Value;
            } else if (of == "hand") {
                count.kind = CountKind::Hand;
            } else if (of == "hand_above") {
                count.kind = CountKind::HandAbove;
                count.above = each.at("size").get<int>();
            } else if (of == "discard") {
                count.kind = CountKind::Discard;
            } else if (of == "benched") {
                count.kind = CountKind::Benched;
            } else if (of == "prizes_taken") {
                count.kind = CountKind::PrizesTaken;
            } else if (of == "active_energy") {
                count.kind = CountKind::ActiveEnergy;
            } else if (of == "damage_counters") {
                count.kind = CountKind::DamageCountersOnSelf;
            } else if (of == "target_damage_counters") {
                count.kind = CountKind::TargetDamageCounters;
            } else if (of == "active_damage_counters") {
                count.kind = CountKind::ActiveDamageCounters;
            } else if (of == "in_play") {
                count.kind = CountKind::InPlay;
            } else if (of == "tools_in_play") {
                count.kind = CountKind::ToolsInPlay;
            } else if (of == "energy_in_play") {
                count.kind = CountKind::EnergyInPlay;
            } else if (of == "self_energy") {
                count.kind = CountKind::SelfEnergy;
            } else if (of == "retreat_cost") {
                count.kind = CountKind::RetreatCost;
            } else if (of == "benched_damage_counters") {
                count.kind = CountKind::BenchedDamageCounters;
            } else if (of == "deck") {
                count.kind = CountKind::Deck;
            } else if (of == "prizes_left") {
                count.kind = CountKind::PrizesLeft;
            } else if (of == "special_conditions") {
                count.kind = CountKind::SpecialConditions;
            } else if (of == "damage_counters_in_play") {
                count.kind = CountKind::DamageCountersInPlay;
            } else if (of == "discarded") {
                count.kind = CountKind::Discarded;
            } else if (of == "energy_types") {
                count.kind = CountKind::EnergyTypes;
            } else if (of == "prizes_taken_last_turn") {
                count.kind = CountKind::PrizesTakenLastTurn;
            } else if (of == "damage_taken_last_turn") {
                count.kind = CountKind::DamageTakenLastTurn;
            } else {
                throw CardDataError("unknown thing to count '" + of + "'");
            }
            count.side = side_of(each);
            count.filter = parse_filter(each);
            if (each.contains("holder")) {
                count.holder = parse_filter_fields(each.at("holder"));
            }
            return count;
        }

        Condition parse_condition(const json& item) {
            if (!item.is_object() || item.size() != 1) {
                throw CardDataError("a condition is an object with one key");
            }
            const auto& [key, value] = *item.items().begin();
            check_known("condition", key, "unknown condition '" + key + "'");
            Condition condition;
            if (key == "hand_besides") {
                condition.kind = ConditionKind::HandBesides;
                condition.value = value.get<int>();
            } else if (key == "prizes_exactly") {
                condition.kind = ConditionKind::PrizesExactly;
                condition.value = value.get<int>();
            } else if ((key == "knocked_out_last_turn" || key == "knocked_out_by_attack_last_turn") && value.is_object()) {
                condition.kind = ConditionKind::KnockedOutLastTurnMatching;
                condition.filter = parse_filter_fields(value);
                condition.value = key == "knocked_out_by_attack_last_turn" ? 1 : 0;
            } else if (key == "knocked_out_last_turn") {
                condition.kind = ConditionKind::KnockedOutLastTurn;
            } else if (key == "knocked_out_by_attack_last_turn") {
                condition.kind = ConditionKind::KnockedOutByAttackLastTurn;
            } else if (key == "count_in") {
                condition.kind = ConditionKind::CountBetween;
                condition.count = parse_count(value);
                condition.value = value.value("at_least", 0);
                condition.at_most = value.value("at_most", -1);
                if (!value.contains("at_least") && !value.contains("at_most")) {
                    throw CardDataError("count_in needs \"at_least\" or \"at_most\"");
                }
            } else if (key == "self_affected_by") {
                condition.kind = ConditionKind::SelfAffectedBy;
                for (const json& special : value) {
                    condition.affected.push_back(special_condition_of(special.get<std::string>()));
                }
            } else if (key == "own_stadium_in_play") {
                condition.kind = ConditionKind::OwnStadiumInPlay;
            } else if (key == "all_benched") {
                condition.kind = ConditionKind::AllBenched;
                condition.filter = parse_filter_fields(value);
            } else if (key == "not_first_turn") {
                condition.kind = ConditionKind::NotFirstTurn;
            } else if (key == "all_in_play") {
                condition.kind = ConditionKind::AllInPlay;
                condition.filter = parse_filter_fields(value);
            } else if (key == "promoted_this_turn") {
                condition.kind = ConditionKind::PromotedThisTurn;
            } else if (key == "not_used_last_turn") {
                condition.kind = ConditionKind::NotUsedLastTurn;
                condition.filter.has_attack = value.get<std::string>();
            } else if (key == "second_players_first_turn") {
                condition.kind = ConditionKind::SecondPlayersFirstTurn;
                condition.value = value.is_boolean() && !value.get<bool>() ? 1 : 0;
            } else if (key == "that_is") {
                condition.kind = ConditionKind::SubjectIs;
                condition.filter = parse_filter_fields(value);
            } else if (key == "that_is_self") {
                condition.kind = ConditionKind::SubjectIsSelf;
            } else if (key == "that_active") {
                condition.kind = ConditionKind::SubjectActive;
            } else if (key == "active_affected_by") {
                condition.kind = ConditionKind::ActiveAffectedBy;
                for (const json& special : value) {
                    condition.affected.push_back(special_condition_of(special.get<std::string>()));
                }
            } else if (key == "opponent_stadium_in_play") {
                condition.kind = ConditionKind::OpponentStadiumInPlay;
            } else if (key == "weak_to_opponent_active") {
                condition.kind = ConditionKind::WeakToOpponentActive;
            } else if (key == "damage_taken_at_least") {
                condition.kind = ConditionKind::DamageTakenAtLeast;
                condition.value = value.get<int>();
            } else if (key == "self_active") {
                condition.kind = ConditionKind::SelfActive;
            } else if (key == "self_retreat_exactly") {
                condition.kind = ConditionKind::SelfRetreatExactly;
                condition.value = value.get<int>();
            } else if (key == "your_first_turn") {
                condition.kind = ConditionKind::YourFirstTurn;
            } else if (key == "healed_any") {
                condition.kind = ConditionKind::ValueAtLeast;
                condition.value = 1;
            } else if (key == "hand_has") {
                condition.kind = ConditionKind::HandHas;
                condition.filter = parse_filter_fields(value);
            } else if (key == "bench_has") {
                condition.kind = ConditionKind::BenchHas;
                condition.filter = parse_filter_fields(value);
            } else if (key == "active_is") {
                condition.kind = ConditionKind::ActiveIs;
                condition.filter = parse_filter_fields(value);
            } else if (key == "self_has_energy") {
                condition.kind = ConditionKind::SelfHasEnergy;
                condition.filter = parse_filter_fields(value);
            } else if (key == "has_damaged") {
                condition.kind = ConditionKind::YouHaveDamaged;
                if (value.is_object()) {
                    condition.filter = parse_filter_fields(value);
                } else if (!value.is_boolean() || !value.get<bool>()) {
                    throw CardDataError("has_damaged is true or a filter");
                }
            } else if (key == "active_damaged") {
                condition.kind = ConditionKind::ActiveDamaged;
            } else if (key == "self_is") {
                condition.kind = ConditionKind::SelfIs;
                condition.filter = parse_filter_fields(value);
            } else if (key == "stadium_in_play") {
                condition.kind = ConditionKind::StadiumInPlay;
                if (value.is_object()) {
                    condition.filter = parse_filter_fields(value);
                    condition.value = 1;
                }
            } else if (key == "more_prizes_than_opponent") {
                condition.kind = ConditionKind::MorePrizesThanOpponent;
            } else if (key == "in_play_has") {
                condition.kind = ConditionKind::InPlayHas;
                condition.filter = parse_filter_fields(value);
            } else if (key == "your_energy_has") {
                condition.kind = ConditionKind::YourEnergyHas;
                condition.filter = parse_filter_fields(value);
            } else if (key == "attached_to_active") {
                condition.kind = ConditionKind::AttachedToActive;
            } else if (key == "custom") {
                condition.kind = ConditionKind::Custom;
                condition.custom = custom_of(value.get<std::string>());
            } else if (key == "has_benched") {
                condition.kind = ConditionKind::HasBenched;
            } else if (key == "opponent_has_benched") {
                condition.kind = ConditionKind::OpponentHasBenched;
            } else if (key == "bench_not_full") {
                condition.kind = ConditionKind::BenchNotFull;
            } else if (key == "discard_has") {
                condition.kind = ConditionKind::DiscardHas;
                condition.filter = parse_filter_fields(value);
            } else if (key == "heads_at_least" || key == "moved_at_least" || key == "drew_at_least") {
                condition.kind = ConditionKind::ValueAtLeast;
                condition.value = value.get<int>();
            } else if (key == "opponent_prizes_at_most") {
                condition.kind = ConditionKind::OpponentPrizesAtMost;
                condition.value = value.get<int>();
            } else if (key == "opponent_prizes_exactly") {
                condition.kind = ConditionKind::OpponentPrizesExactly;
                condition.value = value.get<int>();
            } else if (key == "shares_type") {
                condition.kind = ConditionKind::SharesType;
            } else if (key == "self_energy_at_least") {
                condition.kind = ConditionKind::SelfEnergyAtLeast;
                condition.value = value.get<int>();
            } else if (key == "opponent_active_is") {
                condition.kind = ConditionKind::OpponentActiveIs;
                condition.filter = parse_filter_fields(value);
            } else if (key == "opponent_active_damaged") {
                condition.kind = ConditionKind::OpponentActiveDamaged;
            } else if (key == "opponent_active_has") {
                condition.kind = ConditionKind::OpponentActiveHas;
                if (value.get<std::string>() == "any") {
                    condition.value = 1;
                } else {
                    condition.special = special_condition_of(value.get<std::string>());
                }
            } else if (key == "self_damaged") {
                condition.kind = ConditionKind::SelfDamaged;
                condition.value = value.get<bool>() ? 1 : 0;
            } else if (key == "self_has_tool") {
                condition.kind = ConditionKind::SelfHasTool;
                if (value.is_object()) {
                    condition.filter = parse_filter_fields(value);
                }
            } else if (key == "bench_damaged") {
                condition.kind = ConditionKind::BenchDamaged;
            } else if (key == "extra_energy_at_least") {
                condition.kind = ConditionKind::ExtraEnergyAtLeast;
                condition.value = value.get<int>();
            } else if (key == "hand_besides_at_most") {
                condition.kind = ConditionKind::HandBesidesAtMost;
                condition.value = value.get<int>();
            } else if (key == "opponent_discard_has") {
                condition.kind = ConditionKind::OpponentDiscardHas;
                condition.filter = parse_filter_fields(value);
            } else if (key == "opponent_hand_at_most") {
                condition.kind = ConditionKind::OpponentHandAtMost;
                condition.value = value.get<int>();
            } else if (key == "opponent_hand_exactly") {
                condition.kind = ConditionKind::OpponentHandExactly;
                condition.value = value.get<int>();
            } else if (key == "hands_equal") {
                condition.kind = ConditionKind::HandsEqual;
            } else if (key == "self_affected") {
                condition.kind = ConditionKind::SelfAffected;
            } else if (key == "supporter_played") {
                condition.kind = ConditionKind::SupporterPlayed;
                condition.filter = parse_filter_fields(value);
            } else if (key == "opponent_retreat_at_least") {
                condition.kind = ConditionKind::OpponentRetreatAtLeast;
                condition.value = value.get<int>();
            } else if (key == "opponent_retreat_at_most") {
                condition.kind = ConditionKind::OpponentRetreatAtMost;
                condition.value = value.get<int>();
            } else if (key == "opponent_in_play_has") {
                condition.kind = ConditionKind::OpponentInPlayHas;
                condition.filter = parse_filter_fields(value);
            } else if (key == "self_no_energy") {
                condition.kind = ConditionKind::SelfNoEnergy;
            } else if (key == "self_hp_at_most") {
                condition.kind = ConditionKind::SelfHpAtMost;
                condition.value = value.get<int>();
            } else if (key == "self_evolved_from") {
                condition.kind = ConditionKind::SelfEvolvedFrom;
                condition.filter.name = value.get<std::string>();
            } else if (key == "count_at_least") {
                condition.kind = ConditionKind::CountAtLeast;
                condition.count = parse_count(value);
                condition.value = value.at("at_least").get<int>();
            } else if (key == "energy_vs_opponent_active") {
                const std::string how = value.get<std::string>();
                if (how != "same" && how != "more") {
                    throw CardDataError("energy_vs_opponent_active is \"same\" or \"more\"");
                }
                condition.kind = how == "same" ? ConditionKind::EnergySameAsOpponentActive : ConditionKind::EnergyMoreThanOpponentActive;
            } else if (key == "opponent_active_affected") {
                condition.kind = ConditionKind::OpponentActiveAffected;
            } else if (key == "self_healed") {
                condition.kind = ConditionKind::SelfHealed;
            } else if (key == "self_used_last_turn") {
                condition.kind = ConditionKind::SelfUsedLastTurn;
                condition.filter.has_attack = value.get<std::string>();
            } else if (key == "other_used_last_turn") {
                condition.kind = ConditionKind::OtherUsedLastTurn;
                condition.filter = parse_filter_fields(value);
            } else if (key == "opponent_active_knocked_out") {
                condition.kind = ConditionKind::OpponentActiveKnockedOut;
            } else {
                throw CardDataError("unknown condition '" + key + "'");
            }
            return condition;
        }

        bool uses_op(const json& effects, const std::string& name) {
            for (const auto& block : effects) {
                if (!block.is_object()) {
                    continue;
                }
                if (block.value("op", "") == name) {
                    return true;
                }
                for (const char* list : {"effects", "then", "else"}) {
                    if (block.contains(list) && uses_op(block.at(list), name)) {
                        return true;
                    }
                }
            }
            return false;
        }

        class Compiler {
        public:
            explicit Compiler(bool attack) : attack_(attack) {}

            Program program;

            void add(Op op) {
                Step step;
                step.op = op;
                add(step);
            }

            void add(const Step& step) {
                if (program.size() >= kMaxSteps) {
                    throw CardDataError("an effect can't have more than 255 steps");
                }
                program.push_back(step);
            }

            void blocks(const json& effects) {
                if (!effects.is_array()) {
                    throw CardDataError("effects must be a list");
                }
                for (const auto& block : effects) {
                    one_block(block);
                }
            }

        private:
            bool attack_;

            std::uint8_t here() const { return static_cast<std::uint8_t>(program.size()); }

            void choose_and_move(Zone from, Zone to, std::uint8_t min, std::uint8_t max, const CardFilter& filter, bool reveal = false) {
                Step choose;
                choose.op = Op::ChooseCards;
                choose.from = from;
                choose.to = to;
                choose.min = min;
                choose.max = max;
                choose.filter = filter;
                add(choose);

                Step move;
                move.op = Op::MoveChosen;
                move.from = from;
                move.to = to;
                move.reveal = reveal;
                add(move);
            }

            // "reveal them": the opponent sees the cards found.
            static bool reveal_of(const json& block) {
                const json& reveal = block.value("reveal", json(false));
                if (!reveal.is_boolean()) {
                    throw CardDataError("\"reveal\" must be true or false");
                }
                return reveal.get<bool>();
            }

            void change_damage(Op op, const json& block) {
                if (!attack_) {
                    throw CardDataError("only attacks change their damage");
                }
                Step step;
                step.op = op;
                step.amount = static_cast<std::int16_t>(block.value("amount", 0));
                step.per = static_cast<std::int16_t>(block.value("per", 0));
                if (block.contains("for_each")) {
                    step.count = parse_count(block.at("for_each"));
                } else if (step.per != 0) {
                    throw CardDataError("\"per\" needs \"for_each\"");
                }
                add(step);
            }

            static void counted(const json& block, Step& choose) {
                if (!block.contains("for_each")) {
                    return;
                }
                if (block.contains("count")) {
                    throw CardDataError("a count is \"count\" or \"for_each\", not both");
                }
                choose.count = parse_count(block.at("for_each"));
                choose.per = static_cast<std::int16_t>(block.value("per", 1));
                choose.max = static_cast<std::uint8_t>(kMaxCount);
                choose.each = block.value("up_to", false);
            }

            // "Attach them to your Pokemon in any way you like": choose the cards, then where each one goes.
            void spread(const json& block) {
                const std::string from = block.value("from", "discard");
                const bool theirs = side_of(block) == Side::Opponent;
                if (theirs && from != "discard") {
                    throw CardDataError("attach_spread for the \"opponent\" is from their \"discard\" pile");
                }
                Zone zone = theirs ? Zone::OpponentDiscard : Zone::Discard;
                if (from == "deck") {
                    zone = Zone::Deck;
                } else if (from == "hand") {
                    zone = Zone::Hand;
                } else if (from == "deck_top") {
                    zone = Zone::DeckTop;
                } else if (from == "your_pokemon") {
                    zone = Zone::YourAttachedEnergy;
                } else if (from != "discard") {
                    throw CardDataError("attach_spread is from \"deck\", \"deck_top\", \"discard\", \"hand\" or \"your_pokemon\", not '" + from + "'");
                }
                if ((zone == Zone::DeckTop) != block.contains("look")) {
                    throw CardDataError("attach_spread from \"deck_top\" takes \"look\", and only it does");
                }
                Step choose;
                choose.op = Op::ChooseCards;
                choose.from = zone;
                choose.to = Zone::InPlay;
                choose.filter = parse_filter(block);
                choose.different_types = block.value("different_types", false);
                choose.per_type = static_cast<std::uint8_t>(block.value("per_type", 0));
                choose.amount = static_cast<std::int16_t>(block.value("look", 0));
                if (zone == Zone::YourAttachedEnergy) {
                    const std::string source = block.value("source", "any");
                    if (source == "bench") {
                        choose.holder = Zone::Bench;
                    } else if (source == "self") {
                        choose.holder = Zone::Self;
                    } else if (source == "that") {
                        choose.holder = Zone::Subject;
                    } else if (source == "other") {
                        choose.exclude_self = true;
                    } else if (source != "any") {
                        throw CardDataError("attach_spread from \"your_pokemon\" has \"source\" \"any\", \"bench\", \"self\", \"that\" or \"other\"");
                    }
                } else if (block.contains("source")) {
                    throw CardDataError("\"source\" is for attach_spread from \"your_pokemon\"");
                }
                const std::uint8_t count = count_of(block, 1);
                choose.max = count;
                choose.min = block.value("up_to", false) ? 0 : count;
                if (block.value("any", false) || block.value("all", false)) {
                    if (block.contains("count") || block.contains("for_each") || (block.contains("any") && block.contains("all"))) {
                        throw CardDataError("attach_spread takes \"any\", \"all\", \"count\" or \"for_each\"");
                    }
                    choose.max = static_cast<std::uint8_t>(kMaxCount);
                    choose.min = block.value("all", false) ? choose.max : 0;
                }
                counted(block, choose);
                add(choose);
                Step place;
                place.op = Op::SpreadChosen;
                place.side = theirs ? Side::Opponent : Side::You;
                place.from = where_on(block);
                place.to = zone;
                place.filter = block.contains("target") ? parse_filter_fields(block.at("target")) : CardFilter{};
                add(place);
                if (zone == Zone::Deck && block.value("shuffle", true)) {
                    add(Op::ShuffleDeck);
                }
                if (zone == Zone::DeckTop) {
                    const std::string rest = block.value("rest", "shuffle");
                    if (rest == "shuffle") {
                        add(Op::ShuffleDeck);
                    } else if (rest == "shuffle_bottom") {
                        Step bottom;
                        bottom.op = Op::RestToBottom;
                        bottom.amount = choose.amount;
                        bottom.each = true;
                        add(bottom);
                    } else {
                        throw CardDataError("attach_spread's \"rest\" is \"shuffle\" or \"shuffle_bottom\"");
                    }
                }
            }

            void choose_targets(const json& block, bool needs_energy, Side unless_said = Side::Opponent, bool needs_damage = false) {
                Step choose;
                choose.op = Op::ChooseTargets;
                choose.side = block.contains("player") ? side_of(block) : unless_said;
                if (choose.side == Side::Each) {
                    throw CardDataError("targets belong to \"you\" or \"opponent\"");
                }
                choose.from = where_on(block);
                choose.needs_energy = needs_energy;
                choose.needs_damage = needs_damage;
                if (block.contains("target")) {
                    choose.filter = parse_filter_fields(block.at("target"));
                }
                if (block.value("each", false) || choose.from == Zone::Active) {
                    if (block.contains("targets") || block.contains("up_to")) {
                        throw CardDataError("\"each\" and \"on\": \"active\" take every matching Pokemon, with no \"targets\" or \"up_to\"");
                    }
                    choose.each = true;
                    add(choose);
                    return;
                }
                choose.max = static_cast<std::uint8_t>(block.value("targets", 1));
                choose.min = block.value("up_to", false) ? 0 : choose.max;
                if (choose.max < 1 || choose.max > 6) {
                    throw CardDataError("targets must be 1 to 6");
                }
                add(choose);
            }

            void attack_only(const std::string& op) {
                if (!attack_) {
                    throw CardDataError("only attacks can use \"" + op + "\"");
                }
            }

            static std::int16_t damage_amount(const json& block, const std::string& op, int most) {
                const int amount = block.at("amount").get<int>();
                if (amount <= 0 || amount % 10 != 0 || amount > most) {
                    throw CardDataError(op + "'s \"amount\" is a multiple of 10 from 10 to " + std::to_string(most) + ", not " + std::to_string(amount));
                }
                return static_cast<std::int16_t>(amount);
            }

            static std::int16_t heal_amount(const json& block, const std::string& op) {
                if (!block.value("all", false)) {
                    return damage_amount(block, op, 990);
                }
                if (block.contains("amount")) {
                    throw CardDataError(op + " heals \"all\" or an \"amount\", not both");
                }
                return kHealAll;
            }

            // Choose your Pokemon, then for each one, choose Energy from `from` and attach it.
            void attach_to(const json& block) {
                const std::string from = block.value("from", "discard");
                Zone zone = Zone::Discard;
                if (from == "deck") {
                    zone = Zone::Deck;
                } else if (from == "hand") {
                    zone = Zone::Hand;
                } else if (from != "discard") {
                    throw CardDataError("attach_to is from \"deck\", \"discard\" or \"hand\", not '" + from + "'");
                }
                const int targets = block.value("targets", 1);
                if (targets < 1 || targets > 6) {
                    throw CardDataError("targets must be 1 to 6");
                }

                Step choose;
                choose.op = Op::ChooseTargets;
                choose.side = Side::You;
                choose.from = where_on(block);
                choose.max = static_cast<std::uint8_t>(targets);
                choose.min = block.value("up_to_targets", false) ? 0 : choose.max;
                choose.filter = block.contains("target") ? parse_filter_fields(block.at("target")) : CardFilter{};
                choose.each = block.value("each", false);
                add(choose);

                const std::size_t each = program.size();
                add(Op::EachTarget);
                const std::uint8_t count = count_of(block, 1);
                choose_and_move(zone, Zone::TargetEnergy, block.value("up_to", false) ? 0 : count, count, parse_filter(block));
                program[program.size() - 2].other_types = block.value("other_types", false);
                Step next;
                next.op = Op::NextTarget;
                next.jump = static_cast<std::uint8_t>(each);
                add(next);
                program[each].jump = here();
                if (zone == Zone::Deck && block.value("shuffle", true)) {
                    add(Op::ShuffleDeck);
                }
            }

            // For each of your Pokemon chosen (or this one), you may put a card from your deck that evolves from it onto it.
            void choose_self(const json& block, const std::string& op) {
                if (block.contains("each") || block.contains("targets") || block.contains("up_to") || block.contains("target") || block.contains("player")) {
                    throw CardDataError(op + " \"on\": \"self\" takes no other targets");
                }
                Step choose;
                choose.op = Op::ChooseTargets;
                choose.side = Side::You;
                choose.from = Zone::Self;
                choose.each = true;
                add(choose);
            }

            void from_opponent_hand(const json& block) {
                const std::string to = block.value("to", "discard");
                Zone zone = Zone::Discard;
                if (to == "deck_bottom") {
                    zone = Zone::DeckBottom;
                } else if (to == "bench") {
                    zone = Zone::Bench;
                } else if (to == "deck") {
                    zone = Zone::Deck;
                } else if (to != "discard") {
                    throw CardDataError("from_opponent_hand goes \"to\" \"discard\", \"deck\", \"deck_bottom\" or \"bench\", not '" + to + "'");
                }
                const bool all = block.value("all", false);
                const bool any = block.value("any", false);
                if ((all || any) && (block.contains("count") || block.contains("up_to") || (all && any))) {
                    throw CardDataError("from_opponent_hand takes \"count\" (with \"up_to\"), \"any\" or \"all\"");
                }
                std::uint8_t max = count_of(block, 1);
                std::uint8_t min = block.value("up_to", false) ? 0 : max;
                if (all || any) {
                    max = static_cast<std::uint8_t>(kMaxCount);
                    min = all ? max : 0;
                }
                Step reveal;
                reveal.op = Op::RevealHand;
                reveal.side = Side::Opponent;
                add(reveal);
                choose_and_move(Zone::OpponentHand, zone, min, max, parse_filter(block));
                counted(block, program[program.size() - 2]);
                if (zone == Zone::Deck) {
                    Step shuffle;
                    shuffle.op = Op::ShuffleDeck;
                    shuffle.side = Side::Opponent;
                    add(shuffle);
                }
            }

            void knock_out(const json& block) {
                const std::string on = block.value("on", "any");
                if (on == "both_active") {
                    json opponent = block;
                    opponent["on"] = "active";
                    choose_targets(opponent, false);
                    add(Op::KnockOutTargets);
                    choose_self(json::object(), "knock_out");
                } else if (on == "self") {
                    choose_self(block, "knock_out");
                } else {
                    choose_targets(block, false);
                }
                add(Op::KnockOutTargets);
            }

            void evolve_from_deck(const json& block) {
                if (block.value("on", "any") == "self") {
                    json self = block;
                    self.erase("filter");
                    self.erase("early");
                    self.erase("from");
                    choose_self(self, "evolve_from_deck");
                } else {
                    if (block.contains("player") && side_of(block) != Side::You) {
                        throw CardDataError("evolve_from_deck evolves your own Pokemon");
                    }
                    choose_targets(block, false, Side::You);
                }
                const std::size_t each = program.size();
                add(Op::EachTarget);
                const bool hand = block.value("from", "deck") == "hand";
                choose_and_move(hand ? Zone::Hand : Zone::Deck, Zone::TargetEvolution, 0, 1, parse_filter(block));
                program[program.size() - 2].early = block.value("early", false);
                program[program.size() - 1].early = block.value("early", false);
                Step next;
                next.op = Op::NextTarget;
                next.jump = static_cast<std::uint8_t>(each);
                add(next);
                program[each].jump = here();
                if (!hand && block.value("shuffle", true)) {
                    add(Op::ShuffleDeck);
                }
            }

            void hand_to_deck(const json& block) {
                const std::string to = block.value("to", "deck");
                Zone zone = Zone::Deck;
                if (to == "top") {
                    zone = Zone::DeckTop;
                } else if (to == "bottom") {
                    zone = Zone::DeckBottom;
                } else if (to != "deck") {
                    throw CardDataError("hand_to_deck goes \"to\" \"deck\", \"top\" or \"bottom\", not '" + to + "'");
                }
                const Side side = side_of(block);
                if (side == Side::Each) {
                    throw CardDataError("hand_to_deck is for \"you\" or \"opponent\"");
                }
                std::uint8_t max = count_of(block, 1);
                std::uint8_t min = block.value("up_to", false) ? 0 : max;
                if (block.value("any", false)) {
                    max = static_cast<std::uint8_t>(kMaxCount);
                    min = 0;
                }
                choose_and_move(side == Side::Opponent ? Zone::OpponentHand : Zone::Hand, zone, min, max, parse_filter(block), reveal_of(block));
                program[program.size() - 2].opponent_chooses = side == Side::Opponent;
                program[program.size() - 1].swap = block.value("swap", false);
                if (program.back().swap && zone != Zone::DeckTop) {
                    throw CardDataError("hand_to_deck \"swap\" goes \"to\" \"top\"");
                }
                if (zone == Zone::Deck && block.value("shuffle", true)) {
                    Step shuffle;
                    shuffle.op = Op::ShuffleDeck;
                    shuffle.side = side;
                    add(shuffle);
                }
            }

            void reorder_top(const json& block) {
                const std::uint8_t count = count_of(block, 1);
                Step choose;
                choose.op = Op::ChooseCards;
                choose.from = Zone::DeckTop;
                choose.to = Zone::DeckTop;
                choose.amount = count;
                choose.side = side_of(block);
                choose.min = count;
                choose.max = count;
                add(choose);
                Step move;
                move.op = Op::MoveChosen;
                move.from = Zone::DeckTop;
                move.to = Zone::DeckTop;
                add(move);
                if (block.value("or_bottom", false)) {
                    const std::size_t ask = program.size();
                    add(Op::AskYesNo);
                    Step bottom;
                    bottom.op = Op::RestToBottom;
                    bottom.amount = count;
                    bottom.max = count;
                    bottom.each = true;
                    add(bottom);
                    program[ask].jump = here();
                }
            }

            void recover_one() {
                const SpecialCondition order[] = {SpecialCondition::Asleep, SpecialCondition::Burned, SpecialCondition::Confused, SpecialCondition::Paralyzed,
                                                  SpecialCondition::Poisoned};
                std::vector<std::size_t> ends;
                for (std::size_t i = 0; i < 5; ++i) {
                    Step has;
                    has.op = Op::JumpUnless;
                    has.condition.kind = ConditionKind::ActiveAffectedBy;
                    has.condition.affected = {order[i]};
                    const std::size_t skip = program.size();
                    add(has);
                    std::size_t ask = program.size();
                    if (i + 1 < 5) {
                        Step later;
                        later.op = Op::JumpUnless;
                        later.condition.kind = ConditionKind::ActiveAffectedBy;
                        later.condition.affected.assign(order + i + 1, order + 5);
                        add(later);
                        ask = program.size();
                        add(Op::AskYesNo);
                        program[ask - 1].jump = here();
                    }
                    Step recover;
                    recover.op = Op::Recover;
                    recover.from = Zone::Active;
                    recover.each = true;
                    recover.special = order[i];
                    add(recover);
                    ends.push_back(program.size());
                    add(Op::Jump);
                    program[skip].jump = here();
                    if (i + 1 < 5) {
                        program[ask].jump = here();
                    }
                }
                for (const std::size_t end : ends) {
                    program[end].jump = here();
                }
            }

            void switch_active(Side side, const CardFilter& filter = CardFilter{}, bool opponent_chooses = false) {
                Step choose;
                choose.op = Op::ChooseBenched;
                choose.side = side;
                choose.filter = filter;
                choose.opponent_chooses = opponent_chooses;
                add(choose);

                Step swap;
                swap.op = Op::SwitchWithChosen;
                swap.side = side;
                add(swap);
            }

            void one_block(const json& block) {
                if (!block.is_object() || !block.contains("op")) {
                    throw CardDataError("every effect needs an \"op\"");
                }
                const std::string op = block.at("op").get<std::string>();
                check_known("op", op, "unknown effect op '" + op + "'");
                if (op == "damage") {
                    if (!attack_) {
                        throw CardDataError("only attacks do damage");
                    }
                    add(Op::Damage);
                } else if (op == "draw") {
                    Step draw;
                    draw.op = Op::Draw;
                    draw.max = count_of(block, 1);
                    draw.side = side_of(block);
                    if (block.contains("until")) {
                        const int until = block.at("until").get<int>();
                        if (until < 1 || until > kMaxCount || block.contains("count")) {
                            throw CardDataError("draw's \"until\" is a hand size from 1 to 60, with no \"count\"");
                        }
                        draw.op = Op::DrawUntil;
                        draw.max = static_cast<std::uint8_t>(until);
                    }
                    if (block.contains("for_each")) {
                        if (block.contains("count") || block.contains("until")) {
                            throw CardDataError("draw takes \"count\", \"until\" or \"for_each\"");
                        }
                        draw.count = parse_count(block.at("for_each"));
                    }
                    if (block.contains("until_count")) {
                        draw.op = Op::DrawUntil;
                        draw.count = parse_count(block.at("until_count"));
                    }
                    draw.from_bottom = block.value("bottom", false);
                    add(draw);
                } else if (op == "discard_hand") {
                    add(Op::DiscardHand);
                } else if (op == "shuffle_deck") {
                    Step shuffle;
                    shuffle.op = Op::ShuffleDeck;
                    shuffle.side = side_of(block);
                    if (shuffle.side == Side::Each) {
                        throw CardDataError("shuffle_deck is for \"you\" or \"opponent\"");
                    }
                    add(shuffle);
                } else if (op == "shuffle_hand_into_deck") {
                    Step shuffle;
                    shuffle.op = Op::ShuffleHandIntoDeck;
                    shuffle.side = side_of(block);
                    add(shuffle);
                } else if (op == "search_deck") {
                    choose_and_move(Zone::Deck, destination(block), 0, count_of(block, 1), parse_filter(block), reveal_of(block));
                    if (destination(block) == Zone::AttachedEnergy && program[program.size() - 2].filter.trainer == TrainerKind::Tool && count_of(block, 1) != 1) {
                        throw CardDataError("search_deck attaches 1 Pokemon Tool to this Pokemon");
                    }
                    program[program.size() - 2].different_types = block.value("different_types", false);
                    program[program.size() - 2].other_types = block.value("other_types", false);
                    program[program.size() - 2].any_stage = block.value("any_stage", false);
                    program[program.size() - 2].opponent_names = block.value("opponent_names", false);
                    program[program.size() - 2].self_energy_types = block.value("self_energy_types", false);
                    if (block.contains("for_each")) {
                        if (block.contains("count")) {
                            throw CardDataError("search_deck takes \"count\" or \"for_each\", not both");
                        }
                        Step& choose = program[program.size() - 2];
                        choose.count = parse_count(block.at("for_each"));
                        choose.max = static_cast<std::uint8_t>(kMaxCount);
                    }
                    if (block.value("shuffle", true)) {
                        add(Op::ShuffleDeck);
                    }
                } else if (op == "discard_from_hand") {
                    const std::uint8_t count = count_of(block, 1);
                    choose_and_move(Zone::Hand, Zone::Discard, block.value("up_to", false) ? 0 : count, count, parse_filter(block));
                    if (block.contains("until")) {
                        program[program.size() - 2].count = Count{CountKind::HandAbove, Side::You, CardFilter{}, block.at("until").get<int>(), CardFilter{}};
                        program[program.size() - 2].max = static_cast<std::uint8_t>(kMaxCount);
                    }
                } else if (op == "from_discard") {
                    const std::uint8_t count = count_of(block, 1);
                    const std::uint8_t min = block.value("up_to", false) ? 0 : count;
                    choose_and_move(Zone::Discard, destination(block), min, count, parse_filter(block));
                    counted(block, program[program.size() - 2]);
                } else if (op == "move_attached_energy" && block.value("source", "") == "that") {
                    if (block.value("from", "") != "your_pokemon" || block.value("to", "hand") != "hand" || !block.value("all", false)) {
                        throw CardDataError("move_attached_energy with \"source\" \"that\" moves \"all\" matching Energy from \"your_pokemon\" to the \"hand\"");
                    }
                    choose_and_move(Zone::YourAttachedEnergy, Zone::Hand, static_cast<std::uint8_t>(kMaxCount), static_cast<std::uint8_t>(kMaxCount), parse_filter(block));
                    program[program.size() - 2].holder = Zone::Subject;
                } else if (op == "move_attached_energy") {
                    const std::uint8_t count = count_of(block, 1);
                    const std::uint8_t min = block.value("up_to", false) ? 0 : count;
                    const std::string from = block.value("from", "self");
                    if (from != "self" && from != "your_pokemon") {
                        throw CardDataError("move_attached_energy is from \"self\" or \"your_pokemon\"");
                    }
                    const Zone zone = from == "self" ? Zone::AttachedEnergy : Zone::YourAttachedEnergy;
                    if (block.value("to", "hand") == "that") {
                        choose_and_move(zone, Zone::ChosenEnergy, min, count, parse_filter(block));
                        Step that;
                        that.op = Op::ChooseDestination;
                        that.from = Zone::Subject;
                        program.insert(program.end() - 1, that);
                    } else if (block.value("to", "hand") == "bench") {
                        if (from != "self") {
                            throw CardDataError("move_attached_energy to \"bench\" is from \"self\"");
                        }
                        choose_and_move(zone, Zone::ChosenEnergy, min, count, parse_filter(block));
                        Step bench;
                        bench.op = Op::ChooseDestination;
                        bench.from = Zone::Bench;
                        program.insert(program.end() - 1, bench);
                    } else {
                        choose_and_move(zone, destination(block), min, count, parse_filter(block));
                        counted(block, program[program.size() - 2]);
                    }
                } else if (op == "switch_self") {
                    switch_active(Side::You, parse_filter(block));
                } else if (op == "switch_active") {
                    const Side side = side_of(block);
                    if (side == Side::Each) {
                        throw CardDataError("switch_active is for \"you\" or \"opponent\"");
                    }
                    const std::string chooser = block.value("chooser", "you");
                    if ((chooser != "you" && chooser != "opponent") || (chooser == "opponent" && side != Side::Opponent)) {
                        throw CardDataError("switch_active's \"chooser\" is \"you\", or \"opponent\" when it's the opponent's Pokemon");
                    }
                    switch_active(side, parse_filter(block), chooser == "opponent");
                } else if (op == "discard_from_target") {
                    choose_targets(block, false);
                    const json cards = block.value("cards", json::array());
                    if (!cards.is_array() || cards.empty()) {
                        throw CardDataError("discard_from_target lists its \"cards\" filters");
                    }
                    for (const json& card : cards) {
                        choose_and_move(Zone::TargetAttached, Zone::Discard, 1, 1, parse_filter_fields(card));
                    }
                } else if (op == "knock_out_least_hp") {
                    Step choose;
                    choose.op = Op::ChooseCards;
                    choose.from = Zone::LeastHpInPlay;
                    choose.min = 1;
                    choose.max = 1;
                    choose.exclude_self = block.value("except_self", false);
                    add(choose);
                    add(Op::KnockOutChosen);
                } else if (op == "discard_chosen_tools") {
                    const std::uint8_t count = count_of(block, 1);
                    CardFilter tool;
                    tool.kind = CardKind::Trainer;
                    tool.trainer = TrainerKind::Tool;
                    choose_and_move(Zone::ToolsInPlay, Zone::Discard, block.value("up_to", false) ? 0 : count, count, tool);
                } else if (op == "discard_tools") {
                    Step discard;
                    discard.op = Op::DiscardTools;
                    discard.side = opponent_unless_said(block);
                    add(discard);
                } else if (op == "discard_random" || op == "discard_deck_top") {
                    Step discard;
                    discard.op = op == "discard_random" ? Op::DiscardRandom : Op::DiscardDeckTop;
                    discard.side = op == "discard_random" ? opponent_unless_said(block) : side_of(block);
                    discard.from_bottom = block.value("bottom", false);
                    discard.max = count_of(block, 1);
                    if (block.contains("for_each")) {
                        if (block.contains("count")) {
                            throw CardDataError(op + " takes \"count\" or \"for_each\", not both");
                        }
                        discard.count = parse_count(block.at("for_each"));
                        discard.per = static_cast<std::int16_t>(block.value("per", 1));
                    }
                    const std::string to = block.value("to", "discard");
                    if (to == "deck" && op == "discard_random") {
                        discard.to = Zone::Deck;
                    } else if (to != "discard") {
                        throw CardDataError(op + " goes \"to\" \"discard\"" + (op == "discard_random" ? " or \"deck\"" : ""));
                    }
                    add(discard);
                } else if (op == "special_condition" && block.contains("choose")) {
                    std::vector<std::size_t> ends;
                    const json& options = block.at("choose");
                    for (std::size_t i = 0; i < options.size(); ++i) {
                        Step apply;
                        apply.op = Op::ApplySpecialCondition;
                        apply.special = special_condition_of(options[i].get<std::string>());
                        apply.side = block.contains("player") ? side_of(block) : Side::Opponent;
                        apply.max = 1;
                        if (i + 1 == options.size()) {
                            add(apply);
                            break;
                        }
                        const std::size_t ask = program.size();
                        add(Op::AskYesNo);
                        add(apply);
                        ends.push_back(program.size());
                        add(Op::Jump);
                        program[ask].jump = here();
                    }
                    for (const std::size_t end : ends) {
                        program[end].jump = here();
                    }
                } else if (op == "special_condition") {
                    Step apply;
                    apply.op = Op::ApplySpecialCondition;
                    apply.special = special_condition_of(block.at("condition").get<std::string>());
                    apply.side = block.contains("player") ? side_of(block) : Side::Opponent;
                    if (block.contains("target")) {
                        apply.filter = parse_filter_fields(block.at("target"));
                    }
                    apply.max = count_of(block, 1);
                    add(apply);
                } else if (op == "set_damage") {
                    change_damage(Op::SetDamage, block);
                } else if (op == "add_damage") {
                    change_damage(Op::AddDamage, block);
                } else if (op == "flip_coins") {
                    Step flip;
                    flip.op = Op::FlipCoins;
                    flip.max = count_of(block, 1);
                    flip.each = block.value("tails", false);
                    if (block.contains("for_each")) {
                        if (block.contains("count")) {
                            throw CardDataError("flip_coins takes \"count\" or \"for_each\", not both");
                        }
                        flip.count = parse_count(block.at("for_each"));
                    }
                    add(flip);
                } else if (op == "flip_until_tails") {
                    add(Op::FlipUntilTails);
                } else if (op == "hand_to_deck_bottom") {
                    Step bottom;
                    bottom.op = Op::HandToDeckBottom;
                    bottom.side = side_of(block);
                    add(bottom);
                } else if (op == "search_to_top") {
                    Step choose;
                    choose.op = Op::ChooseCards;
                    choose.from = Zone::Deck;
                    choose.to = Zone::DeckTop;
                    choose.max = count_of(block, 1);
                    choose.filter = parse_filter(block);
                    add(choose);
                    add(Op::ShuffleDeck);
                    Step move;
                    move.op = Op::MoveChosen;
                    move.from = Zone::Deck;
                    move.to = Zone::DeckTop;
                    move.reveal = reveal_of(block);
                    add(move);
                } else if ((op == "damage_to" || op == "counters_to") && block.value("player", "") == "each") {
                    if (!block.value("each", false)) {
                        throw CardDataError("damage_to for \"each\" player hits \"each\" Pokemon");
                    }
                    for (const char* side : {"opponent", "you"}) {
                        json one = block;
                        one["player"] = side;
                        one_block(one);
                    }
                } else if (op == "damage_to") {
                    attack_only(op);
                    choose_targets(block, false);
                    program.back().exclude_self = block.value("except_self", false);
                    const int repeat = block.value("repeat", 1);
                    if (repeat < 1 || repeat > 9 || (repeat > 1 && (block.value("targets", 1) != 1 || block.value("each", false)))) {
                        throw CardDataError("damage_to's \"repeat\" is up to 9 choices of 1 Pokemon");
                    }
                    for (int i = 1; i < repeat; ++i) {
                        Step again = program.back();
                        again.keep_targets = true;
                        add(again);
                    }
                    Step hit;
                    hit.op = Op::DamageTargets;
                    hit.flip_each = block.value("flip_each", false);
                    hit.ignore_target_effects = block.value("ignore_effects", false);
                    hit.amount = static_cast<std::int16_t>(block.value("amount", 0));
                    hit.per = static_cast<std::int16_t>(block.value("per", 0));
                    if (block.contains("flip_for_each")) {
                        if (block.contains("for_each") || hit.per == 0) {
                            throw CardDataError("damage_to's \"flip_for_each\" takes a \"per\" and no \"for_each\"");
                        }
                        Step flip;
                        flip.op = Op::FlipCoins;
                        flip.count = parse_count(block.at("flip_for_each"));
                        add(flip);
                        hit.count.kind = CountKind::Value;
                    } else if (block.contains("for_each")) {
                        hit.count = parse_count(block.at("for_each"));
                    } else if (hit.per != 0) {
                        throw CardDataError("\"per\" needs \"for_each\"");
                    }
                    add(hit);
                } else if (op == "place_counters") {
                    Step place;
                    place.op = Op::PlaceCounters;
                    place.side = opponent_unless_said(block);
                    place.from = where_on(block);
                    place.max = count_of(block, 1);
                    if (place.side == Side::Each) {
                        throw CardDataError("damage counters go on \"you\" or \"opponent\"");
                    }
                    add(place);
                } else if (op == "discard_all_attached_energy") {
                    add(Op::DiscardAllEnergy);
                } else if (op == "return_self_to_hand") {
                    Step back;
                    back.op = Op::ReturnSelfToHand;
                    back.discard_attached = block.value("discard_attached", false);
                    add(back);
                } else if (op == "discard_attached") {
                    if (block.value("on", "any") == "self") {
                        choose_self(json::object(), op);
                    } else {
                        choose_targets(block, false);
                    }
                    Step discard;
                    discard.op = Op::DiscardAttached;
                    discard.filter = parse_filter(block);
                    add(discard);
                } else if (op == "discard_target_energy") {
                    choose_targets(block, true);
                    const std::uint8_t count = count_of(block, 1);
                    choose_and_move(Zone::TargetEnergy, Zone::Discard, count, count, parse_filter(block));
                    if (block.contains("for_each")) {
                        if (block.contains("count")) {
                            throw CardDataError("discard_target_energy takes \"count\" or \"for_each\", not both");
                        }
                        Step& choose = program[program.size() - 2];
                        choose.count = parse_count(block.at("for_each"));
                        choose.min = 0;
                        choose.max = static_cast<std::uint8_t>(kMaxCount);
                    }
                } else if (op == "attach_spread" && (block.contains("look") || block.contains("for_each") || block.contains("any") || block.contains("different_types") ||
                                                     block.contains("per_type") || block.contains("all") || block.value("from", "") == "your_pokemon" ||
                                                     block.value("player", "you") == "opponent")) {
                    spread(block);
                } else if (op == "attach_spread") {
                    const std::string from = block.value("from", "discard");
                    Zone zone = Zone::Discard;
                    if (from == "deck") {
                        zone = Zone::Deck;
                    } else if (from == "hand") {
                        zone = Zone::Hand;
                    } else if (from != "discard") {
                        throw CardDataError("attach_spread is from \"deck\", \"discard\" or \"hand\", not '" + from + "'");
                    }
                    const int rounds = block.value("count", 1);
                    if (rounds < 1 || rounds > 6) {
                        throw CardDataError("attach_spread's \"count\" is 1 to 6");
                    }
                    const CardFilter target = block.contains("target") ? parse_filter_fields(block.at("target")) : CardFilter{};
                    for (int i = 0; i < rounds; ++i) {
                        Step choose;
                        choose.op = Op::ChooseTargets;
                        choose.side = Side::You;
                        choose.from = where_on(block);
                        choose.min = 1;
                        choose.max = 1;
                        choose.filter = target;
                        add(choose);
                        choose_and_move(zone, Zone::TargetEnergy, block.value("up_to", false) ? 0 : 1, 1, parse_filter(block));
                    }
                    if (zone == Zone::Deck && block.value("shuffle", true)) {
                        add(Op::ShuffleDeck);
                    }
                } else if (op == "use_attack") {
                    attack_only(op);
                    const std::string from = block.value("from", "your_bench");
                    if (from != "your_bench" && from != "opponent_active" && from != "opponent_in_play" && from != "discard_top" && from != "opponent_deck_top") {
                        throw CardDataError("use_attack is from \"your_bench\", \"opponent_active\", \"opponent_in_play\", \"discard_top\" or \"opponent_deck_top\"");
                    }
                    Step choose;
                    choose.op = Op::ChooseAttack;
                    choose.filter = parse_filter(block);
                    choose.min = block.value("may", false) ? 0 : 1;
                    if (from == "discard_top") {
                        choose.from = Zone::DiscardTop;
                    } else if (from == "opponent_deck_top") {
                        choose.from = Zone::DeckTop;
                        choose.side = Side::Opponent;
                        choose.amount = static_cast<std::int16_t>(count_of(block, 1));
                    } else {
                        choose.from = from == "opponent_active" ? Zone::Active : (from == "opponent_in_play" ? Zone::InPlay : Zone::Bench);
                    }
                    add(choose);
                    add(Op::UseChosenAttack);
                    if (from == "opponent_deck_top") {
                        Step shuffle;
                        shuffle.op = Op::ShuffleDeck;
                        shuffle.side = Side::Opponent;
                        add(shuffle);
                    }
                } else if (op == "use_supporter") {
                    attack_only(op);
                    const std::string from = block.value("from", "discard_top");
                    CardFilter supporter;
                    supporter.kind = CardKind::Trainer;
                    supporter.trainer = TrainerKind::Supporter;
                    Step use;
                    use.op = Op::UseSupporter;
                    use.filter = supporter;
                    if (from == "opponent_hand") {
                        Step choose;
                        choose.op = Op::ChooseCards;
                        choose.from = Zone::OpponentHand;
                        choose.to = Zone::OpponentHand;
                        choose.min = 0;
                        choose.max = 1;
                        choose.filter = supporter;
                        add(choose);
                        use.from = Zone::OpponentHand;
                    } else if (from == "discard_top") {
                        use.from = Zone::DiscardTop;
                    } else {
                        throw CardDataError("use_supporter is from \"discard_top\" or \"opponent_hand\"");
                    }
                    add(use);
                } else if (op == "swap_in") {
                    const std::string from = block.value("from", "deck");
                    const std::string old_to = block.value("old_to", from);
                    const std::string on = block.value("on", "self");
                    if ((from != "deck" && from != "discard") || (old_to != "deck" && old_to != "discard") || (on != "self" && on != "chosen")) {
                        throw CardDataError("swap_in is \"from\" and \"old_to\" \"deck\" or \"discard\", \"on\" \"self\" or \"chosen\"");
                    }
                    const Zone source = from == "deck" ? Zone::Deck : Zone::Discard;
                    if (on == "chosen") {
                        Step target;
                        target.op = Op::ChooseTargets;
                        target.side = Side::You;
                        target.from = Zone::InPlay;
                        target.min = 1;
                        target.max = 1;
                        if (block.contains("target")) {
                            target.filter = parse_filter_fields(block.at("target"));
                        }
                        add(target);
                    }
                    Step choose;
                    choose.op = Op::ChooseCards;
                    choose.from = source;
                    choose.to = Zone::InPlay;
                    choose.min = source == Zone::Deck ? 0 : 1;
                    choose.max = 1;
                    choose.filter = parse_filter(block);
                    add(choose);
                    Step swap;
                    swap.op = Op::SwapIn;
                    swap.from = source;
                    swap.to = old_to == "deck" ? Zone::Deck : Zone::Discard;
                    swap.holder = on == "self" ? Zone::Self : Zone::InPlay;
                    add(swap);
                    if (source == Zone::Deck || swap.to == Zone::Deck) {
                        add(Op::ShuffleDeck);
                    }
                } else if (op == "prize_face_up") {
                    Step up;
                    up.op = Op::PrizeFaceUp;
                    up.side = side_of(block);
                    if (up.side == Side::Each) {
                        throw CardDataError("prize_face_up is for \"you\" or \"opponent\"");
                    }
                    add(up);
                } else if (op == "look_at_prize") {
                    if (opponent_unless_said(block) != Side::Opponent) {
                        throw CardDataError("look_at_prize looks at your opponent's Prize cards");
                    }
                    add(Op::LookAtPrize);
                } else if (op == "prize_hand_swap") {
                    Step up;
                    up.op = Op::PrizeFaceUp;
                    up.side = Side::Opponent;
                    add(up);
                    Step reveal;
                    reveal.op = Op::RevealRandomHand;
                    reveal.side = Side::Opponent;
                    add(reveal);
                    const std::size_t ask = program.size();
                    add(Op::AskYesNo);
                    Step swap;
                    swap.op = Op::SwapPrizeHand;
                    swap.side = Side::Opponent;
                    add(swap);
                    program[ask].jump = here();
                } else if (op == "bench_self") {
                    add(Op::BenchSelf);
                } else if (op == "each_attach_from_hand") {
                    const std::uint8_t count = count_of(block, 1);
                    for (const Side side : {Side::Opponent, Side::You}) {
                        Step choose;
                        choose.op = Op::ChooseCards;
                        choose.from = side == Side::Opponent ? Zone::OpponentHand : Zone::Hand;
                        choose.to = Zone::InPlay;
                        choose.min = 0;
                        choose.max = count;
                        choose.filter = parse_filter(block);
                        choose.opponent_chooses = side == Side::Opponent;
                        add(choose);
                        Step place;
                        place.op = Op::SpreadChosen;
                        place.side = side;
                        place.from = Zone::InPlay;
                        place.to = choose.from;
                        place.opponent_chooses = side == Side::Opponent;
                        add(place);
                    }
                } else if (op == "reveal_deck") {
                    Step reveal;
                    reveal.op = Op::RevealDeck;
                    reveal.amount = static_cast<std::int16_t>(count_of(block, 1));
                    reveal.from_bottom = block.value("bottom", false);
                    reveal.filter = parse_filter(block);
                    reveal.found_to = block.value("found_to", "discard") == "deck" ? Zone::Deck : Zone::Discard;
                    reveal.rest_to = block.value("rest_to", "deck") == "deck" ? Zone::Deck : Zone::Discard;
                    add(reveal);
                } else if (op == "discard_from_play") {
                    if (block.value("on", "any") == "self") {
                        choose_self(json::object(), op);
                    } else {
                        choose_targets(block, false);
                    }
                    add(Op::DiscardFromPlay);
                } else if (op == "win_game") {
                    add(Op::WinGame);
                } else if (op == "custom") {
                    Step custom;
                    custom.op = Op::Custom;
                    custom.custom = custom_of(block.at("name").get<std::string>());
                    if (custom.custom == CustomEffect::Tyme) {
                        Step choose;
                        choose.op = Op::ChooseCards;
                        choose.from = Zone::Hand;
                        choose.to = Zone::Hand;
                        choose.min = 1;
                        choose.max = 1;
                        choose.filter.kind = CardKind::Pokemon;
                        add(choose);
                    }
                    add(custom);
                } else if (op == "attach_to") {
                    attach_to(block);
                } else if (op == "reveal_hand") {
                    Step reveal;
                    reveal.op = Op::RevealHand;
                    reveal.side = opponent_unless_said(block);
                    if (reveal.side != Side::Opponent) {
                        throw CardDataError("reveal_hand reveals your opponent's hand");
                    }
                    add(reveal);
                } else if (op == "from_opponent_hand") {
                    from_opponent_hand(block);
                } else if (op == "opponent_discards" && block.value("player", "") == "each") {
                    if (!block.contains("until")) {
                        throw CardDataError("opponent_discards for \"each\" player discards \"until\" a hand size");
                    }
                    one_block(json{{"op", "opponent_discards"}, {"until", block.at("until")}});
                    one_block(json{{"op", "discard_from_hand"}, {"until", block.at("until")}});
                } else if (op == "opponent_discards") {
                    const std::uint8_t count = count_of(block, 1);
                    choose_and_move(Zone::OpponentHand, Zone::Discard, count, count, CardFilter{});
                    program[program.size() - 2].opponent_chooses = true;
                    if (block.contains("until")) {
                        program[program.size() - 2].count = Count{CountKind::HandAbove, Side::Opponent, CardFilter{}, block.at("until").get<int>(), CardFilter{}};
                        program[program.size() - 2].max = static_cast<std::uint8_t>(kMaxCount);
                    }
                } else if (op == "knock_out") {
                    knock_out(block);
                } else if (op == "evolve_from_deck") {
                    evolve_from_deck(block);
                } else if (op == "move_energy") {
                    const Side side = side_of(block);
                    if (side == Side::Each) {
                        throw CardDataError("move_energy is for \"you\" or \"opponent\"");
                    }
                    const std::string to = block.value("to", "any");
                    if (to != "any" && to != "bench" && to != "active" && to != "self") {
                        throw CardDataError("move_energy goes \"to\" \"any\", \"bench\", \"active\" or \"self\"");
                    }
                    Step source;
                    source.op = Op::ChooseTargets;
                    source.side = side;
                    source.from = where_on(block);
                    source.min = 1;
                    source.max = 1;
                    source.each = source.from == Zone::Active;
                    source.needs_energy = true;
                    source.exclude_self = to == "self";
                    add(source);
                    choose_and_move(Zone::TargetEnergy, Zone::ChosenEnergy, 1, 1, parse_filter(block));
                    // choose the destination between choosing the Energy and moving it
                    Step destination;
                    destination.op = Op::ChooseDestination;
                    destination.side = side;
                    if (to == "bench") {
                        destination.from = Zone::Bench;
                    } else if (to == "active") {
                        destination.from = Zone::Active;
                    } else if (to == "self") {
                        destination.from = Zone::Self;
                    }
                    program.insert(program.end() - 1, destination);
                } else if (op == "counters_on_self" && block.value("up_to", false)) {
                    add(Op::ZeroValue);
                    std::vector<std::size_t> asks;
                    for (int i = 0; i < count_of(block, 1); ++i) {
                        asks.push_back(program.size());
                        add(Op::AskYesNo);
                        Step put;
                        put.op = Op::CountersOnSelf;
                        put.max = 1;
                        put.each = true;
                        add(put);
                    }
                    for (const std::size_t ask : asks) {
                        program[ask].jump = here();
                    }
                } else if (op == "counters_on_self") {
                    Step put;
                    put.op = Op::CountersOnSelf;
                    put.max = count_of(block, 1);
                    add(put);
                } else if (op == "discard_stadium") {
                    add(Op::DiscardStadium);
                } else if (op == "recover" && block.value("one", false)) {
                    recover_one();
                } else if (op == "recover") {
                    const std::string on = block.value("on", "self");
                    if (on != "self" && on != "targets") {
                        throw CardDataError("recover is \"on\" \"self\" or the \"targets\" chosen before");
                    }
                    Step recover;
                    recover.op = Op::Recover;
                    recover.from = on == "self" ? Zone::Self : Zone::InPlay;
                    add(recover);
                } else if (op == "opponent_energy_to_hand") {
                    choose_targets(block, true);
                    const std::uint8_t count = count_of(block, 1);
                    choose_and_move(Zone::TargetEnergy, Zone::Hand, count, count, parse_filter(block));
                } else if (op == "return_to_hand") {
                    choose_targets(block, false, Side::You);
                    add(Op::ReturnTargetsToHand);
                } else if (op == "shuffle_into_deck") {
                    choose_targets(block, false);
                    Step shuffle;
                    shuffle.op = Op::ShuffleTargetsIntoDeck;
                    shuffle.each = block.value("others", false);
                    shuffle.side = program.back().side;
                    add(shuffle);
                } else if (op == "devolve") {
                    choose_targets(block, false);
                    Step devolve;
                    devolve.op = Op::DevolveTargets;
                    const std::string to = block.value("to", "hand");
                    if (to != "hand" && to != "deck") {
                        throw CardDataError("devolve puts the card in the \"hand\" or the \"deck\"");
                    }
                    devolve.to = to == "hand" ? Zone::Hand : Zone::Deck;
                    const bool any_number = block.value("any_number", false);
                    if (any_number && (block.value("each", false) || block.value("targets", 1) != 1)) {
                        throw CardDataError("devolve's \"any_number\" works on 1 chosen Pokemon");
                    }
                    const std::size_t again = program.size();
                    add(devolve);
                    if (any_number) {
                        Step evolved;
                        evolved.op = Op::JumpUnless;
                        evolved.condition.kind = ConditionKind::TargetEvolved;
                        const std::size_t test = program.size();
                        add(evolved);
                        const std::size_t ask = program.size();
                        add(Op::AskYesNo);
                        Step back;
                        back.op = Op::Jump;
                        back.jump = static_cast<std::uint8_t>(again);
                        add(back);
                        program[test].jump = here();
                        program[ask].jump = here();
                    }
                } else if (op == "take_prizes") {
                    Step take;
                    take.op = Op::TakePrizes;
                    take.max = count_of(block, 1);
                    take.side = side_of(block);
                    add(take);
                } else if (op == "discard_this_card") {
                    add(Op::DiscardThisCard);
                } else if (op == "extra_prizes") {
                    attack_only(op);
                    Step extra;
                    extra.op = Op::ExtraPrizes;
                    extra.amount = static_cast<std::int16_t>(count_of(block, 1));
                    add(extra);
                } else if (op == "lock_attack") {
                    attack_only(op);
                    Step choose;
                    choose.op = Op::ChooseAttack;
                    choose.from = Zone::Active;
                    choose.include_copies = true;
                    choose.min = 1;
                    add(choose);
                    Step lock;
                    lock.op = Op::AddLasting;
                    lock.lasting.kind = LastingKind::CantUseAttack;
                    lock.lasting.on = LastingOn::Defending;
                    lock.lasting.until = Until::OpponentsNextTurn;
                    add(lock);
                } else if (op == "end_turn") {
                    if (attack_) {
                        throw CardDataError("an attack ends the turn already; \"end_turn\" is for Trainers and Abilities");
                    }
                    add(Op::EndTurn);
                } else if (op == "switch_to_active") {
                    add(Op::SwitchToActive);
                } else if (op == "counters_to") {
                    choose_targets(block, false);
                    Step put;
                    put.op = Op::CountersOnTargets;
                    put.max = count_of(block, 1);
                    put.amount = static_cast<std::int16_t>(block.value("until_hp", 0));
                    if (put.amount != 0 && (block.contains("count") || block.contains("for_each"))) {
                        throw CardDataError("counters_to takes \"until_hp\" or a count, not both");
                    }
                    if (block.contains("for_each")) {
                        if (block.contains("count")) {
                            throw CardDataError("counters_to takes \"count\" or \"per\" and \"for_each\", not both");
                        }
                        put.count = parse_count(block.at("for_each"));
                        put.per = static_cast<std::int16_t>(block.value("per", 1));
                    }
                    add(put);
                } else if (op == "target_energy_to_hand") {
                    add(Op::TargetEnergyToHand);
                } else if (op == "choose_one") {
                    const json& options = block.at("options");
                    if (!options.is_array() || options.size() != 2) {
                        throw CardDataError("choose_one has 2 \"options\", each a list of effects");
                    }
                    const std::size_t ask = program.size();
                    add(Op::AskYesNo);
                    program[ask].opponent_chooses = block.value("chooser", "you") == "opponent";
                    blocks(options.at(0));
                    const std::size_t skip = program.size();
                    add(Op::Jump);
                    program[ask].jump = here();
                    blocks(options.at(1));
                    program[skip].jump = here();
                } else if (op == "shuffle_self_into_deck") {
                    add(Op::ShuffleSelfIntoDeck);
                } else if (op == "look_at_top") {
                    const std::uint8_t look = count_of(block, 1);
                    const std::uint8_t take = static_cast<std::uint8_t>(block.value("take", 1));
                    Step choose;
                    choose.op = Op::ChooseCards;
                    choose.from = Zone::DeckTop;
                    choose.to = destination(block);
                    choose.amount = look;
                    choose.side = side_of(block);
                    choose.from_bottom = block.value("bottom", false);
                    choose.min = block.value("up_to", false) ? 0 : take;
                    choose.max = take;
                    if (block.value("any", false)) {
                        choose.min = 0;
                        choose.max = static_cast<std::uint8_t>(kMaxCount);
                    }
                    choose.different_kinds = block.value("different_kinds", false);
                    choose.filter = parse_filter(block);
                    add(choose);
                    Step move;
                    move.op = Op::MoveChosen;
                    move.from = Zone::DeckTop;
                    move.to = choose.to;
                    move.reveal = reveal_of(block);
                    add(move);
                    const std::string rest_to = block.value("rest", "bottom");
                    if (rest_to == "top") {
                        if (choose.from_bottom) {
                            throw CardDataError("look_at_top from the \"bottom\" shuffles the rest (\"rest\": \"shuffle\")");
                        }
                    } else if (choose.from_bottom && rest_to != "shuffle") {
                        throw CardDataError("look_at_top from the \"bottom\" shuffles the rest (\"rest\": \"shuffle\")");
                    }
                    if (rest_to == "shuffle") {
                        Step shuffle;
                        shuffle.op = Op::ShuffleDeck;
                        shuffle.side = choose.side;
                        add(shuffle);
                    } else if (rest_to == "bottom") {
                        Step rest;
                        rest.op = Op::RestToBottom;
                        rest.amount = look;
                        add(rest);
                    } else if (rest_to == "shuffle_bottom") {
                        Step rest;
                        rest.op = Op::RestToBottom;
                        rest.amount = look;
                        rest.each = true;
                        add(rest);
                    } else if (rest_to == "discard") {
                        Step rest;
                        rest.op = Op::RestToDiscard;
                        rest.amount = look;
                        add(rest);
                    } else if (rest_to != "top") {
                        throw CardDataError("look_at_top's \"rest\" is \"bottom\", \"shuffle_bottom\", \"discard\", \"shuffle\" or \"top\"");
                    }
                } else if (op == "attach_from_hand") {
                    const std::uint8_t count = count_of(block, 1);
                    choose_and_move(Zone::Hand, Zone::AttachedEnergy, block.value("up_to", false) ? 0 : count, count, parse_filter(block));
                } else if (op == "move_counters" && block.value("spread", false)) {
                    Step gather;
                    gather.op = Op::MultiplyCounters;
                    gather.side = opponent_unless_said(block);
                    gather.each = true;
                    add(gather);
                    Step place;
                    place.op = Op::PlaceCounters;
                    place.side = gather.side;
                    place.count.kind = CountKind::Value;
                    add(place);
                } else if (op == "move_counters") {
                    const std::size_t loop = program.size();
                    const bool any = block.value("any", false);
                    if (any) {
                        Step left;
                        left.op = Op::JumpUnless;
                        left.condition.kind = ConditionKind::CountAtLeast;
                        left.condition.count.kind = block.value("source_bench", false) ? CountKind::BenchedDamageCounters : CountKind::DamageCountersInPlay;
                        left.condition.count.side = block.value("source_player", "you") == "opponent" ? Side::Opponent : Side::You;
                        left.condition.value = 1;
                        add(left);
                        add(Op::AskYesNo);
                    }
                    Step source;
                    source.op = Op::ChooseCounterSource;
                    if (block.contains("source")) {
                        source.filter = parse_filter_fields(block.at("source"));
                    }
                    source.from = block.value("source_bench", false) ? Zone::Bench : Zone::InPlay;
                    source.side = block.value("source_player", "you") == "opponent" ? Side::Opponent : Side::You;
                    add(source);
                    Step choose;
                    choose.op = Op::ChooseTargets;
                    choose.side = opponent_unless_said(block);
                    choose.from = where_on(block);
                    choose.min = 1;
                    choose.max = 1;
                    add(choose);
                    Step move;
                    move.op = Op::MoveCounters;
                    move.max = block.value("all", false) ? static_cast<std::uint8_t>(kMaxCount) : count_of(block, 1);
                    add(move);
                    if (any) {
                        Step again;
                        again.op = Op::Jump;
                        again.jump = static_cast<std::uint8_t>(loop);
                        add(again);
                        program[loop].jump = here();
                        program[loop + 1].jump = here();
                    }
                } else if (op == "hand_to_deck") {
                    hand_to_deck(block);
                } else if (op == "reorder_top") {
                    reorder_top(block);
                } else if (op == "multiply_counters") {
                    if (block.value("on", "any") == "self") {
                        choose_self(json::object(), op);
                    } else {
                        choose_targets(block, false);
                    }
                    Step multiply;
                    multiply.op = Op::MultiplyCounters;
                    multiply.amount = static_cast<std::int16_t>(block.at("factor").get<int>());
                    if (multiply.amount < 2) {
                        throw CardDataError("multiply_counters needs a \"factor\" of 2 or more");
                    }
                    add(multiply);
                } else if (op == "prizes_to_deck") {
                    add(Op::PrizesToDeck);
                } else if (op == "shuffle_this_into_deck") {
                    if (attack_) {
                        throw CardDataError("shuffle_this_into_deck is for Trainers");
                    }
                    add(Op::ShuffleThisIntoDeck);
                } else if (op == "this_to_hand") {
                    if (attack_) {
                        throw CardDataError("this_to_hand is for Trainers");
                    }
                    add(Op::ThisToHand);
                } else if (op == "self_to_deck_top") {
                    add(Op::SelfToDeckTop);
                } else if (op == "discard_from_your_pokemon") {
                    const std::uint8_t count = count_of(block, 1);
                    choose_and_move(Zone::YourAttachedEnergy, Zone::Discard, block.value("up_to", false) ? 0 : count, count, parse_filter(block));
                    const std::string source = block.value("source", "any");
                    if (source == "bench") {
                        program[program.size() - 2].holder = Zone::Bench;
                    } else if (source != "any") {
                        throw CardDataError("discard_from_your_pokemon has \"source\" \"any\" or \"bench\"");
                    }
                } else if (op == "reveal_from_hand") {
                    choose_and_move(Zone::Hand, Zone::Hand, 0, static_cast<std::uint8_t>(kMaxCount), parse_filter(block), true);
                    program[program.size() - 1].count_types = block.value("count_types", false);
                } else if (op == "ignore_defender_effects") {
                    attack_only(op);
                    add(Op::IgnoreDefenderEffects);
                } else if (op == "ignore_weakness") {
                    attack_only(op);
                    add(Op::IgnoreWeakness);
                } else if (op == "ignore_resistance") {
                    attack_only(op);
                    add(Op::IgnoreResistance);
                } else if (op == "damage_self") {
                    attack_only(op);
                    Step put;
                    put.op = Op::CountersOnSelf;
                    if (block.contains("for_each")) {
                        put.per = static_cast<std::int16_t>(damage_amount(json{{"amount", block.at("per")}}, op, 600) / 10);
                        put.count = parse_count(block.at("for_each"));
                    } else {
                        put.max = static_cast<std::uint8_t>(damage_amount(block, op, 600) / 10);
                    }
                    add(put);
                } else if (op == "heal_self") {
                    Step heal;
                    heal.op = Op::HealSelf;
                    heal.same_as_damage = block.value("same_as_damage", false);
                    if (heal.same_as_damage) {
                        attack_only(op);
                        if (block.contains("amount") || block.contains("all")) {
                            throw CardDataError("heal_self heals \"same_as_damage\", \"all\" or an \"amount\"");
                        }
                    } else {
                        heal.amount = heal_amount(block, op);
                    }
                    add(heal);
                } else if (op == "heal_to" && block.value("player", "") == "each") {
                    json mine = block;
                    mine["player"] = "you";
                    one_block(mine);
                    json theirs = block;
                    theirs["player"] = "opponent";
                    one_block(theirs);
                } else if (op == "heal_to") {
                    choose_targets(block, false, Side::You, true);
                    Step heal;
                    heal.op = Op::HealTargets;
                    heal.amount = heal_amount(block, op);
                    heal.discard_energy = block.value("discard_energy", false);
                    if (block.contains("per")) {
                        if (!block.contains("for_each") || block.value("all", false)) {
                            throw CardDataError("heal_to's \"per\" takes a \"for_each\" and an \"amount\"");
                        }
                        heal.per = static_cast<std::int16_t>(damage_amount(json{{"amount", block.at("per")}}, op, 990));
                        heal.count = parse_count(block.at("for_each"));
                    }
                    add(heal);
                } else if (op == "lasting") {
                    Step step;
                    step.op = Op::AddLasting;
                    step.lasting = lasting_of(block);
                    step.side = side_of(block);
                    step.amount = static_cast<std::int16_t>(block.value("amount", block.value("coins", 0)));
                    if (block.contains("from")) {
                        step.filter = parse_filter_fields(block.at("from"));
                    } else if (block.contains("target")) {
                        step.filter = parse_filter_fields(block.at("target"));
                    }
                    if (block.contains("attack")) {
                        step.filter.has_attack = block.at("attack").get<std::string>();
                    }
                    if (step.lasting.on == LastingOn::Target) {
                        choose_targets(json{{"player", "you"}}, false, Side::You);
                    }
                    const bool own_bonus = step.lasting.on == LastingOn::Self && step.lasting.kind == LastingKind::DamageBonus && !step.lasting.this_attack;
                    if ((step.lasting.on != LastingOn::Player && step.lasting.on != LastingOn::Target && !own_bonus) || step.lasting.kind == LastingKind::CantAttack) {
                        attack_only(op);
                    }
                    if (step.side == Side::Each) {
                        throw CardDataError("a lasting effect is on \"you\" or \"opponent\"");
                    }
                    add(step);
                } else if (op == "may") {
                    const std::size_t ask = program.size();
                    add(Op::AskYesNo);
                    blocks(block.value("effects", json::array()));
                    program[ask].jump = here();
                } else if (op == "if") {
                    const std::size_t test = program.size();
                    Step jump_unless;
                    jump_unless.op = Op::JumpUnless;
                    jump_unless.condition = parse_condition(block.at("condition"));
                    add(jump_unless);
                    blocks(block.value("then", json::array()));
                    if (block.contains("else")) {
                        const std::size_t skip_else = program.size();
                        add(Op::Jump);
                        program[test].jump = here();
                        blocks(block.at("else"));
                        program[skip_else].jump = here();
                    } else {
                        program[test].jump = here();
                    }
                } else {
                    throw CardDataError("unknown effect op '" + op + "'");
                }
            }
        };

        Program compile(const nlohmann::json& effects, bool attack) {
            if (!effects.is_array()) {
                throw CardDataError("effects must be a list");
            }
            try {
                Compiler compiler(attack);
                const bool placed = uses_op(effects, "damage");
                const bool ignores = uses_op(effects, "ignore_defender_effects") || uses_op(effects, "ignore_weakness") || uses_op(effects, "ignore_resistance");
                if (attack && !placed && (uses_op(effects, "set_damage") || uses_op(effects, "add_damage") || (ignores && !uses_op(effects, "damage_to")))) {
                    throw CardDataError("an attack that changes its damage must place a \"damage\" step");
                }
                if (attack && !placed) {
                    compiler.add(Op::Damage);
                }
                compiler.blocks(effects);
                return compiler.program;
            } catch (const nlohmann::json::exception& e) {
                throw CardDataError(std::string("badly formed effect: ") + e.what());
            }
        }

        bool stage_matches(StageFilter stage, const CardDef& card) {
            switch (stage) {
                case StageFilter::Any:
                    return true;
                case StageFilter::Basic:
                    return card.stage == Stage::Basic;
                case StageFilter::Stage1:
                    return card.stage == Stage::Stage1;
                case StageFilter::Stage2:
                    return card.stage == Stage::Stage2;
                case StageFilter::Evolution:
                    return card.stage == Stage::Stage1 || card.stage == Stage::Stage2;
            }
            return false;
        }

    } // namespace

    bool matches(const CardFilter& filter, const CardDef& card) {
        if (filter.kind && card.kind != *filter.kind) {
            return false;
        }
        if (filter.resistance && (!card.resistance || card.resistance->type != *filter.resistance)) {
            return false;
        }
        if (filter.trainer && card.trainer_kind != *filter.trainer) {
            return false;
        }
        if (!filter.name.empty() && card.name != filter.name) {
            return false;
        }
        if (!filter.name_prefix.empty() && card.name.rfind(filter.name_prefix, 0) != 0) {
            return false;
        }
        if (!filter.not_name.empty() && card.name == filter.not_name) {
            return false;
        }
        if (!filter.not_name_prefix.empty() && card.name.rfind(filter.not_name_prefix, 0) == 0) {
            return false;
        }
        if (!filter.evolves_from.empty() && card.evolves_from != filter.evolves_from) {
            return false;
        }
        if (!filter.name_has.empty() && card.name.find(filter.name_has) == std::string::npos) {
            return false;
        }
        if (filter.ancient && card.ancient != *filter.ancient) {
            return false;
        }
        if (filter.future && card.future != *filter.future) {
            return false;
        }
        if (filter.not_type) {
            const auto& types = card.kind == CardKind::Energy ? card.provides : card.types;
            if (std::find(types.begin(), types.end(), *filter.not_type) != types.end()) {
                return false;
            }
        }
        if (!stage_matches(filter.stage, card)) {
            return false;
        }
        if (filter.basic) {
            const bool basic = card.kind == CardKind::Pokemon ? card.stage == Stage::Basic : card.energy_kind == EnergyKind::Basic;
            if (!basic) {
                return false;
            }
        }
        if (filter.rule_box && card.rules.ex != *filter.rule_box) {
            return false;
        }
        if (filter.tera && card.rules.tera != *filter.tera) {
            return false;
        }
        if (filter.special && (card.kind == CardKind::Energy && card.energy_kind == EnergyKind::Special) != *filter.special) {
            return false;
        }
        if (filter.mega && card.rules.mega != *filter.mega) {
            return false;
        }
        if (filter.has_any_ability && card.abilities.empty() == *filter.has_any_ability) {
            return false;
        }
        if (!filter.has_ability.empty() &&
            std::none_of(card.abilities.begin(), card.abilities.end(), [&](const Ability& ability) { return ability.name == filter.has_ability; })) {
            return false;
        }
        if (!filter.has_attack.empty() &&
            std::none_of(card.attacks.begin(), card.attacks.end(), [&](const Attack& attack) { return attack.name == filter.has_attack; })) {
            return false;
        }
        if (filter.max_hp > 0 && (card.kind != CardKind::Pokemon || card.hp > filter.max_hp)) {
            return false;
        }
        if (filter.type) {
            const auto& types = card.kind == CardKind::Energy ? card.provides : card.types;
            if (std::find(types.begin(), types.end(), *filter.type) == types.end()) {
                return false;
            }
        }
        if (!filter.any_of.empty()) {
            return std::any_of(filter.any_of.begin(), filter.any_of.end(), [&card](const CardFilter& option) {
                return matches(option, card);
            });
        }
        return true;
    }

    Program compile_attack(const nlohmann::json& effects) {
        return compile(effects, true);
    }

    Program compile_trainer(const nlohmann::json& effects) {
        return compile(effects, false);
    }

    CardFilter compile_filter(const nlohmann::json& fields) {
        try {
            return parse_filter_fields(fields);
        } catch (const nlohmann::json::exception& e) {
            throw CardDataError(std::string("badly formed filter: ") + e.what());
        }
    }

    std::vector<Condition> compile_conditions(const nlohmann::json& requirements) {
        if (!requirements.is_array()) {
            throw CardDataError("requires must be a list");
        }
        try {
            std::vector<Condition> conditions;
            for (const auto& item : requirements) {
                conditions.push_back(parse_condition(item));
            }
            return conditions;
        } catch (const nlohmann::json::exception& e) {
            throw CardDataError(std::string("badly formed condition: ") + e.what());
        }
    }

    std::vector<ConditionalProvides> compile_provides_when(const nlohmann::json& provides_when) {
        if (!provides_when.is_array()) {
            throw CardDataError("provides_when must be a list");
        }
        try {
            std::vector<ConditionalProvides> result;
            for (const auto& item : provides_when) {
                ConditionalProvides entry;
                entry.holder = item.contains("holder") ? parse_filter_fields(item.at("holder")) : CardFilter{};
                for (const auto& unit : item.at("provides")) {
                    if (unit.is_array()) {
                        EnergyMask mask = 0;
                        for (const auto& type : unit) {
                            mask = static_cast<EnergyMask>(mask | energy_mask(energy_type_from_string(type.get<std::string>())));
                        }
                        entry.provides.push_back(mask);
                        continue;
                    }
                    const std::string name = unit.get<std::string>();
                    entry.provides.push_back(name == "any" ? kAnyEnergy : energy_mask(energy_type_from_string(name)));
                }
                result.push_back(std::move(entry));
            }
            return result;
        } catch (const nlohmann::json::exception& e) {
            throw CardDataError(std::string("badly formed provides_when: ") + e.what());
        }
    }

    std::vector<Modifier> compile_passive(const nlohmann::json& passive) {
        if (!passive.is_array()) {
            throw CardDataError("passive must be a list");
        }
        try {
            std::vector<Modifier> modifiers;
            for (const auto& item : passive) {
                Modifier m;
                const std::string what = item.at("modify").get<std::string>();
                check_known("modify", what, "unknown thing to modify '" + what + "'");
                if (what == "max_hp") {
                    m.what = Modifies::MaxHp;
                } else if (what == "retreat_cost") {
                    m.what = Modifies::RetreatCost;
                } else if (what == "weakness_type") {
                    m.what = Modifies::WeaknessType;
                } else if (what == "damage_dealt") {
                    m.what = Modifies::DamageDealt;
                } else if (what == "bench_size") {
                    m.what = Modifies::BenchSize;
                } else if (what == "damage_taken") {
                    m.what = Modifies::DamageTaken;
                } else if (what == "prevent_damage") {
                    m.what = Modifies::PreventDamage;
                } else if (what == "prevent_effects") {
                    m.what = Modifies::PreventEffects;
                } else if (what == "prevent_bench_counters") {
                    m.what = Modifies::PreventBenchCounters;
                } else if (what == "no_abilities") {
                    m.what = Modifies::NoAbilities;
                } else if (what == "cant_attack") {
                    m.what = Modifies::CantAttack;
                } else if (what == "no_play") {
                    m.what = Modifies::NoPlay;
                } else if (what == "no_ace_spec") {
                    m.what = Modifies::NoAceSpec;
                } else if (what == "prizes_given") {
                    m.what = Modifies::PrizesGiven;
                } else if (what == "attacks_per_turn") {
                    m.what = Modifies::AttacksPerTurn;
                } else if (what == "special_condition_immune") {
                    m.what = Modifies::SpecialConditionImmune;
                } else if (what == "evolve_same_turn") {
                    m.what = Modifies::EvolveSameTurn;
                } else if (what == "evolve_early") {
                    m.what = Modifies::EvolveEarly;
                } else if (what == "energy_provides") {
                    m.what = Modifies::EnergyProvides;
                } else if (what == "attack_cost") {
                    m.what = Modifies::AttackCost;
                } else if (what == "survive_knock_out") {
                    m.what = Modifies::SurviveKnockOut;
                } else if (what == "poison_counters") {
                    m.what = Modifies::PoisonCounters;
                } else if (what == "burn_counters") {
                    m.what = Modifies::BurnCounters;
                } else if (what == "no_heal") {
                    m.what = Modifies::NoHeal;
                } else if (what == "weakness_times") {
                    m.what = Modifies::WeaknessTimes;
                } else if (what == "ignore_defender_effects") {
                    m.what = Modifies::IgnoreDefenderEffects;
                } else if (what == "attack_first_turn") {
                    m.what = Modifies::AttackFirstTurn;
                } else if (what == "no_tools") {
                    m.what = Modifies::NoTools;
                } else if (what == "keep_confusion") {
                    m.what = Modifies::KeepConfusion;
                } else if (what == "no_counter_moves") {
                    m.what = Modifies::NoCounterMoves;
                } else if (what == "evolve_any") {
                    m.what = Modifies::EvolveAny;
                } else if (what == "extra_type") {
                    m.what = Modifies::ExtraType;
                } else if (what == "knock_out_flip_prize") {
                    m.what = Modifies::KnockOutFlipPrize;
                } else if (what == "to_hand_on_knock_out") {
                    m.what = Modifies::ToHandOnKnockOut;
                } else if (what == "retreat_flip") {
                    m.what = Modifies::RetreatFlip;
                } else if (what == "no_return_to_hand") {
                    m.what = Modifies::NoReturnToHand;
                } else if (what == "bench_attacks") {
                    m.what = Modifies::BenchAttacks;
                } else if (what == "earlier_attacks") {
                    m.what = Modifies::EarlierAttacks;
                } else if (what == "no_knock_out_abilities") {
                    m.what = Modifies::NoKnockOutAbilities;
                } else if (what == "extra_tool") {
                    m.what = Modifies::ExtraTool;
                } else if (what == "heal_double") {
                    m.what = Modifies::HealDouble;
                } else {
                    throw CardDataError("unknown thing to modify '" + what + "'");
                }

                const std::string to = item.value("applies_to", "holder");
                if (to == "holder") {
                    m.to = AppliesTo::Holder;
                } else if (to == "yours") {
                    m.to = AppliesTo::Yours;
                } else if (to == "opponents") {
                    m.to = AppliesTo::Opponents;
                } else if (to == "all") {
                    m.to = AppliesTo::All;
                } else {
                    throw CardDataError("unknown \"applies_to\" '" + to + "'");
                }

                m.add = item.value("add", 0);
                if (item.contains("set")) {
                    m.set = item.at("set").get<int>();
                }
                for (const json& type : item.value("types", json::array())) {
                    m.types.push_back(energy_type_from_string(type.get<std::string>()));
                }
                if (item.contains("type")) {
                    m.type = energy_type_from_string(item.at("type").get<std::string>());
                }
                m.filter = parse_filter(item);
                m.only_if_poisoned = item.value("if_poisoned", false);
                m.only_with_tera = item.value("if_tera_in_play", false);
                m.from = item.contains("from") ? parse_filter_fields(item.at("from")) : CardFilter{};
                m.against = item.contains("against") ? parse_filter_fields(item.at("against")) : CardFilter{};
                m.cards = item.contains("cards") ? parse_filter_fields(item.at("cards")) : CardFilter{};
                if ((m.what == Modifies::NoPlay) != item.contains("cards")) {
                    throw CardDataError("no_play takes \"cards\", and only no_play does");
                }
                m.only_if_active = item.value("if_active", false);
                m.only_if_benched = item.value("if_benched", false);
                m.only_target_active = item.value("target_active", false);
                m.only_target_benched = item.value("target_benched", false);
                m.only_if_target_energy = item.value("if_energy_attached", false);
                m.only_if_holder_tool = item.value("if_holder_tool", false);
                m.only_vs_ex = item.value("only_vs_ex", false);
                m.only_with_stadium = item.value("if_stadium", "");
                m.except_ability = item.value("except", "");
                m.energy = item.contains("energy") ? parse_filter_fields(item.at("energy")) : CardFilter{};
                m.evolution = item.contains("evolution") ? parse_filter_fields(item.at("evolution")) : CardFilter{};
                m.conditions = compile_conditions(item.value("if", json::array()));
                if (m.what == Modifies::AttackCost || m.what == Modifies::MaxHp || m.what == Modifies::DamageDealt) {
                    m.per = item.value("per", 0);
                    if (item.contains("for_each")) {
                        m.count = parse_count(item.at("for_each"));
                    } else if (m.per != 0) {
                        throw CardDataError("\"per\" needs \"for_each\"");
                    }
                } else if (item.contains("per") || item.contains("for_each")) {
                    throw CardDataError("only attack_cost, max_hp and damage_dealt take \"per\" and \"for_each\"");
                }
                if (m.what == Modifies::AttackCost) {
                    m.attack = item.value("attack", "");
                    m.less_any = item.value("less_any", 0);
                    const std::string ignore = item.value("ignore", "none");
                    if (ignore == "colorless") {
                        m.ignore = CostIgnore::Colorless;
                    } else if (ignore == "all") {
                        m.ignore = CostIgnore::All;
                    } else if (ignore != "none") {
                        throw CardDataError("attack_cost \"ignore\" is \"colorless\" or \"all\", not '" + ignore + "'");
                    }
                    if (item.contains("cost")) {
                        std::vector<EnergyType> cost;
                        for (const auto& unit : item.at("cost")) {
                            cost.push_back(energy_type_from_string(unit.get<std::string>()));
                        }
                        m.cost = cost;
                    }
                } else if (item.contains("attack") || item.contains("less_any") || item.contains("ignore") || item.contains("cost")) {
                    throw CardDataError("only attack_cost takes \"attack\", \"less_any\", \"ignore\" or \"cost\"");
                }
                const bool survive = m.what == Modifies::SurviveKnockOut;
                const bool taken = m.what == Modifies::DamageTaken;
                if ((item.contains("if_full_hp") && !survive) || (item.contains("flip") && !survive && m.what != Modifies::PreventDamage) ||
                    (item.contains("from_opponent") && !survive && !taken) || (item.contains("discard") && !survive && !taken) ||
                    ((item.contains("abilities") || item.contains("only_abilities")) && m.what != Modifies::PreventEffects)) {
                    throw CardDataError(
                        "\"if_full_hp\" is for survive_knock_out, \"flip\" for it and prevent_damage, \"from_opponent\" and \"discard\" for it and "
                        "damage_taken, \"abilities\" and \"only_abilities\" for prevent_effects");
                }
                m.if_full_hp = item.value("if_full_hp", false);
                m.flip = item.value("flip", false);
                m.from_opponent = item.value("from_opponent", false);
                m.discard = item.value("discard", false);
                m.abilities = item.value("abilities", false);
                m.only_abilities = item.value("only_abilities", false);
                m.no_stack = item.value("no_stack", false);
                m.at_least = item.value("at_least", 0);
                if (m.at_least != 0 && m.what != Modifies::PreventDamage) {
                    throw CardDataError("\"at_least\" is for prevent_damage");
                }
                if (item.contains("trainers")) {
                    const std::string trainers = item.at("trainers").get<std::string>();
                    if (m.what != Modifies::PreventEffects || (trainers != "items_supporters" && trainers != "supporters")) {
                        throw CardDataError("prevent_effects \"trainers\" is \"items_supporters\" or \"supporters\"");
                    }
                    m.trainers = trainers == "supporters" ? 2 : 1;
                }
                if (item.contains("condition")) {
                    if (m.what != Modifies::SpecialConditionImmune) {
                        throw CardDataError("only special_condition_immune takes \"condition\"");
                    }
                    m.condition = special_condition_of(item.at("condition").get<std::string>());
                }
                if (m.what == Modifies::AttacksPerTurn && !m.set) {
                    throw CardDataError("'attacks_per_turn' needs \"set\"");
                }
                if (m.what == Modifies::EnergyProvides && (!m.set || !m.type)) {
                    throw CardDataError("'energy_provides' needs \"set\" (how many) and a \"type\"");
                }
                if (m.what == Modifies::BenchSize && !m.set) {
                    throw CardDataError("'bench_size' needs \"set\"");
                }
                const bool prevents = m.what == Modifies::PreventDamage || m.what == Modifies::PreventEffects || m.what == Modifies::PreventBenchCounters ||
                                      m.what == Modifies::NoAbilities || m.what == Modifies::NoAceSpec || m.what == Modifies::SpecialConditionImmune ||
                                      m.what == Modifies::EvolveSameTurn || m.what == Modifies::EnergyProvides || m.what == Modifies::EvolveEarly ||
                                      m.what == Modifies::NoPlay || m.what == Modifies::CantAttack || m.what == Modifies::NoHeal || m.what == Modifies::IgnoreDefenderEffects ||
                                      m.what == Modifies::AttackFirstTurn || m.what == Modifies::NoTools || m.what == Modifies::KeepConfusion ||
                                      m.what == Modifies::NoCounterMoves || m.what == Modifies::EvolveAny || m.what == Modifies::KnockOutFlipPrize ||
                                      m.what == Modifies::ToHandOnKnockOut || m.what == Modifies::RetreatFlip || m.what == Modifies::NoReturnToHand ||
                                      m.what == Modifies::BenchAttacks || m.what == Modifies::EarlierAttacks || m.what == Modifies::NoKnockOutAbilities ||
                                      m.what == Modifies::ExtraTool || m.what == Modifies::HealDouble;
                if ((m.what == Modifies::ExtraType) != !m.types.empty()) {
                    throw CardDataError("'extra_type' names its \"types\", and only it does");
                }
                if (m.what == Modifies::AttackCost && m.add == 0 && m.per == 0 && m.less_any == 0 && m.ignore == CostIgnore::None && !m.cost) {
                    throw CardDataError("'attack_cost' needs \"add\", \"per\", \"less_any\", \"ignore\" or \"cost\"");
                }
                if (!prevents && m.what != Modifies::AttackCost && m.what != Modifies::SurviveKnockOut && (m.what == Modifies::WeaknessType ? !m.type : (m.what != Modifies::ExtraType && m.add == 0 && !m.set && m.per == 0))) {
                    throw CardDataError("'" + what + "' needs " + (m.what == Modifies::WeaknessType ? "a \"type\"" : "\"add\" or \"set\""));
                }
                modifiers.push_back(m);
            }
            return modifiers;
        } catch (const nlohmann::json::exception& e) {
            throw CardDataError(std::string("badly formed passive effect: ") + e.what());
        }
    }

    Trigger trigger_from_string(const std::string& name) {
        if (name == "none") {
            return Trigger::None;
        }
        check_known("trigger", name, "unknown trigger '" + name + "'");
        if (name == "played_to_bench") {
            return Trigger::PlayedToBench;
        }
        if (name == "put_on_bench") {
            return Trigger::PutOnBench;
        }
        if (name == "evolved") {
            return Trigger::Evolved;
        }
        if (name == "damaged_by_attack") {
            return Trigger::DamagedByAttack;
        }
        if (name == "attached_from_hand") {
            return Trigger::AttachedFromHand;
        }
        if (name == "knocked_out_by_attack") {
            return Trigger::KnockedOutByAttack;
        }
        for (const Trigger trigger : {Trigger::Checkup, Trigger::Promoted, Trigger::OtherPromoted, Trigger::ToBench, Trigger::OpponentToBench, Trigger::Attached,
                                      Trigger::OpponentAttached, Trigger::OpponentEvolved, Trigger::AnyDamagedByAttack, Trigger::AnyKnockedOutByAttack,
                                      Trigger::DiscardedFromDeck, Trigger::EndOfTurn}) {
            if (name == to_string(trigger)) {
                return trigger;
            }
        }
        throw CardDataError("unknown trigger '" + name + "'");
    }

    const std::map<std::string, std::vector<std::string>, std::less<>>& language_names() {
        static const std::map<std::string, std::vector<std::string>, std::less<>> names = {
            {"op",
             {"damage",
              "draw",
              "discard_hand",
              "shuffle_deck",
              "shuffle_hand_into_deck",
              "search_deck",
              "discard_from_hand",
              "from_discard",
              "move_attached_energy",
              "switch_self",
              "switch_active",
              "discard_tools",
              "discard_chosen_tools",
              "discard_from_target",
              "knock_out_least_hp",
              "discard_random",
              "discard_deck_top",
              "special_condition",
              "set_damage",
              "add_damage",
              "flip_coins",
              "flip_until_tails",
              "hand_to_deck_bottom",
              "search_to_top",
              "damage_to",
              "place_counters",
              "discard_all_attached_energy",
              "return_self_to_hand",
              "discard_target_energy",
              "attach_spread",
              "use_attack",
              "custom",
              "attach_to",
              "evolve_from_deck",
              "knock_out",
              "reveal_hand",
              "from_opponent_hand",
              "opponent_discards",
              "move_energy",
              "counters_on_self",
              "discard_stadium",
              "end_turn",
              "recover",
              "discard_this_card",
              "shuffle_into_deck",
              "return_to_hand",
              "devolve",
              "take_prizes",
              "extra_prizes",
              "lock_attack",
              "opponent_energy_to_hand",
              "switch_to_active",
              "counters_to",
              "target_energy_to_hand",
              "choose_one",
              "shuffle_self_into_deck",
              "look_at_top",
              "attach_from_hand",
              "move_counters",
              "ignore_defender_effects",
              "ignore_weakness",
              "ignore_resistance",
              "damage_self",
              "heal_self",
              "heal_to",
              "lasting",
              "may",
              "if",
              "reveal_deck",
              "discard_from_play",
              "win_game",
              "discard_attached",
              "hand_to_deck",
              "reorder_top",
              "multiply_counters",
              "prizes_to_deck",
              "shuffle_this_into_deck",
              "self_to_deck_top",
              "discard_from_your_pokemon",
              "reveal_from_hand",
              "swap_in",
              "use_supporter",
              "bench_self",
              "each_attach_from_hand",
              "prize_face_up",
              "look_at_prize",
              "prize_hand_swap",
              "this_to_hand"}},
            {"condition",
             {"hand_besides",
              "prizes_exactly",
              "knocked_out_last_turn",
              "knocked_out_by_attack_last_turn",
              "hand_has",
              "bench_has",
              "active_is",
              "self_has_energy",
              "has_damaged",
              "active_damaged",
              "self_is",
              "stadium_in_play",
              "more_prizes_than_opponent",
              "in_play_has",
              "your_energy_has",
              "attached_to_active",
              "custom",
              "has_benched",
              "opponent_has_benched",
              "bench_not_full",
              "discard_has",
              "heads_at_least",
              "moved_at_least",
              "drew_at_least",
              "opponent_prizes_at_most",
              "shares_type",
              "self_energy_at_least",
              "opponent_active_is",
              "opponent_active_damaged",
              "opponent_active_has",
              "self_damaged",
              "self_has_tool",
              "bench_damaged",
              "extra_energy_at_least",
              "hand_besides_at_most",
              "opponent_discard_has",
              "opponent_hand_exactly",
              "opponent_hand_at_most",
              "hands_equal",
              "self_affected",
              "supporter_played",
              "opponent_retreat_at_least",
              "opponent_retreat_at_most",
              "opponent_in_play_has",
              "self_no_energy",
              "self_hp_at_most",
              "self_evolved_from",
              "count_at_least",
              "energy_vs_opponent_active",
              "opponent_active_affected",
              "self_healed",
              "self_used_last_turn",
              "other_used_last_turn",
              "opponent_active_knocked_out",
              "count_in",
              "self_affected_by",
              "own_stadium_in_play",
              "all_benched",
              "promoted_this_turn",
              "all_in_play",
              "not_first_turn",
              "not_used_last_turn",
              "second_players_first_turn",
              "that_is",
              "that_is_self",
              "that_active",
              "active_affected_by",
              "opponent_stadium_in_play",
              "weak_to_opponent_active",
              "damage_taken_at_least",
              "self_active",
              "self_retreat_exactly",
              "your_first_turn",
              "healed_any",
              "opponent_prizes_exactly"}},
            {"count",
             {"heads",
              "moved",
              "deck",
              "prizes_left",
              "special_conditions",
              "damage_counters_in_play",
              "discarded",
              "energy_types",
              "prizes_taken_last_turn",
              "damage_taken_last_turn",
              "hand_above",
              "tails",
              "found",
              "hand",
              "discard",
              "benched",
              "prizes_taken",
              "active_energy",
              "damage_counters",
              "target_damage_counters",
              "active_damage_counters",
              "in_play",
              "tools_in_play",
              "energy_in_play",
              "self_energy",
              "retreat_cost",
              "benched_damage_counters"}},
            {"filter",
             {"kind",
              "trainer",
              "type",
              "stage",
              "basic",
              "rule_box",
              "max_hp",
              "name",
              "name_prefix",
              "name_has",
              "ancient",
              "future",
              "hp_left_at_most",
              "damage_counters",
              "has_special_energy",
              "burned",
              "has_tool",
              "tool_name",
              "has_energy",
              "energy_at_least",
              "energy_at_most",
              "resistance",
              "damaged",
              "not_name",
              "not_type",
              "tera",
              "special",
              "has_attack",
              "mega",
              "has_ability",
              "has_any_ability",
              "any_of",
              "poisoned",
              "not_name_prefix",
              "evolves_from"}},
            {"lasting",
             {"cant_attack", "cant_use_attack", "cant_retreat", "no_items", "damage_bonus", "takes_less", "prevent_damage", "deals_less", "takes_more", "attack_flip",
              "retaliate", "weakness", "extra_prizes", "no_weakness", "no_evolving", "no_energy_from_hand", "end_of_turn_counters", "end_of_turn_knock_out",
              "end_of_turn_discard", "attach_counters", "attach_ends_turn", "no_supporters", "attack_cost_more", "retreat_cost_more", "base_damage",
              "end_of_turn_discard_hand", "no_stadiums", "trainer_flip"}},
            {"modify",
             {"max_hp",
              "retreat_cost",
              "weakness_type",
              "damage_dealt",
              "bench_size",
              "damage_taken",
              "prevent_damage",
              "prevent_effects",
              "prevent_bench_counters",
              "no_abilities",
              "no_ace_spec",
              "no_play",
              "cant_attack",
              "prizes_given",
              "attacks_per_turn",
              "special_condition_immune",
              "evolve_same_turn",
              "evolve_early",
              "energy_provides",
              "attack_cost",
              "survive_knock_out",
              "poison_counters",
              "burn_counters",
              "no_heal",
              "weakness_times",
              "ignore_defender_effects",
              "attack_first_turn",
              "no_tools",
              "keep_confusion",
              "no_counter_moves",
              "evolve_any",
              "extra_type",
              "knock_out_flip_prize",
              "to_hand_on_knock_out",
              "retreat_flip",
              "no_return_to_hand",
              "bench_attacks",
              "earlier_attacks",
              "no_knock_out_abilities",
              "extra_tool",
              "heal_double"}},
            {"trigger",
             {"played_to_bench", "put_on_bench", "evolved", "damaged_by_attack", "attached_from_hand", "knocked_out_by_attack", "checkup", "promoted", "other_promoted",
              "to_bench", "opponent_to_bench", "attached", "opponent_attached", "opponent_evolved", "any_damaged_by_attack", "any_knocked_out_by_attack",
              "discarded_from_deck", "end_of_turn"}},
            {"custom", {"rare_candy", "transformation_tome", "tyme"}},
        };
        return names;
    }

    const char* to_string(Trigger trigger) {
        switch (trigger) {
            case Trigger::None:
                return "none";
            case Trigger::PlayedToBench:
                return "played_to_bench";
            case Trigger::PutOnBench:
                return "put_on_bench";
            case Trigger::Evolved:
                return "evolved";
            case Trigger::DamagedByAttack:
                return "damaged_by_attack";
            case Trigger::AttachedFromHand:
                return "attached_from_hand";
            case Trigger::KnockedOutByAttack:
                return "knocked_out_by_attack";
            case Trigger::Checkup:
                return "checkup";
            case Trigger::Promoted:
                return "promoted";
            case Trigger::OtherPromoted:
                return "other_promoted";
            case Trigger::ToBench:
                return "to_bench";
            case Trigger::OpponentToBench:
                return "opponent_to_bench";
            case Trigger::Attached:
                return "attached";
            case Trigger::OpponentAttached:
                return "opponent_attached";
            case Trigger::OpponentEvolved:
                return "opponent_evolved";
            case Trigger::AnyDamagedByAttack:
                return "any_damaged_by_attack";
            case Trigger::AnyKnockedOutByAttack:
                return "any_knocked_out_by_attack";
            case Trigger::DiscardedFromDeck:
                return "discarded_from_deck";
            case Trigger::EndOfTurn:
                return "end_of_turn";
        }
        return "none";
    }

    const char* to_string(Op op) {
        switch (op) {
            case Op::Damage:
                return "damage";
            case Op::Draw:
                return "draw";
            case Op::DiscardHand:
                return "discard hand";
            case Op::ShuffleDeck:
                return "shuffle deck";
            case Op::ShuffleHandIntoDeck:
                return "shuffle hand into deck";
            case Op::ChooseCards:
                return "choose cards";
            case Op::MoveChosen:
                return "move chosen";
            case Op::ChooseBenched:
                return "choose Benched";
            case Op::SwitchWithChosen:
                return "switch with chosen";
            case Op::AskYesNo:
                return "ask yes/no";
            case Op::JumpUnless:
                return "jump unless";
            case Op::Jump:
                return "jump";
            case Op::ApplySpecialCondition:
                return "apply Special Condition";
            case Op::SetDamage:
                return "set damage";
            case Op::AddDamage:
                return "add damage";
            case Op::FlipCoins:
                return "flip coins";
            case Op::FlipUntilTails:
                return "flip until tails";
            case Op::HandToDeckBottom:
                return "hand to bottom of deck";
            case Op::ChooseTargets:
                return "choose targets";
            case Op::DamageTargets:
                return "damage targets";
            case Op::KnockOutTargets:
                return "knock out targets";
            case Op::RevealHand:
                return "reveal hand";
            case Op::PlaceCounters:
                return "place damage counters";
            case Op::DiscardAllEnergy:
                return "discard all Energy";
            case Op::ReturnSelfToHand:
                return "return to hand";
            case Op::ChooseAttack:
                return "choose an attack";
            case Op::UseChosenAttack:
                return "use the chosen attack";
            case Op::AddLasting:
                return "add a lasting effect";
            case Op::IgnoreDefenderEffects:
                return "ignore effects on the defender";
            case Op::CountersOnTargets:
                return "damage counters on targets";
            case Op::ShuffleSelfIntoDeck:
                return "shuffle into deck";
            case Op::RestToBottom:
                return "rest to the bottom of the deck";
            case Op::RestToDiscard:
                return "rest to the discard pile";
            case Op::ReturnTargetsToHand:
                return "return to hand";
            case Op::ChooseCounterSource:
                return "choose where damage counters come from";
            case Op::MoveCounters:
                return "move damage counters";
            case Op::CountersOnSelf:
                return "damage counters on this Pokemon";
            case Op::DiscardStadium:
                return "discard the Stadium";
            case Op::EndTurn:
                return "end the turn";
            case Op::Recover:
                return "recover from Special Conditions";
            case Op::DiscardThisCard:
                return "discard this card";
            case Op::ShuffleTargetsIntoDeck:
                return "shuffle into deck";
            case Op::DevolveTargets:
                return "devolve";
            case Op::TakePrizes:
                return "take Prize cards";
            case Op::ExtraPrizes:
                return "take more Prize cards";
            case Op::SwitchToActive:
                return "switch into the Active Spot";
            case Op::EachTarget:
                return "for each target";
            case Op::NextTarget:
                return "next target";
            case Op::ChooseDestination:
                return "choose where to move it";
            case Op::Custom:
                return "custom";
            case Op::HealSelf:
                return "heal this Pokemon";
            case Op::HealTargets:
                return "heal targets";
            case Op::IgnoreWeakness:
                return "ignore Weakness";
            case Op::IgnoreResistance:
                return "ignore Resistance";
            case Op::DrawUntil:
                return "draw until";
            case Op::DiscardTools:
                return "discard Pokemon Tools";
            case Op::DiscardRandom:
                return "discard random cards from the hand";
            case Op::DiscardDeckTop:
                return "discard from the top of the deck";
            case Op::TargetEnergyToHand:
                return "Energy from the target to the hand";
            case Op::RevealDeck:
                return "reveal cards from the deck";
            case Op::DiscardFromPlay:
                return "discard Pokemon from play";
            case Op::WinGame:
                return "win the game";
            case Op::SpreadChosen:
                return "attach the chosen cards in any way";
            case Op::DiscardAttached:
                return "discard attached cards";
            case Op::MultiplyCounters:
                return "multiply damage counters";
            case Op::PrizesToDeck:
                return "Prize cards to the deck";
            case Op::ShuffleThisIntoDeck:
                return "shuffle this card into the deck";
            case Op::SelfToDeckTop:
                return "this Pokemon to the top of the deck";
            case Op::KnockOutChosen:
                return "Knock Out the chosen Pokemon";
            case Op::ZeroValue:
                return "start counting from 0";
            case Op::SwapIn:
                return "put a card in place of a Pokemon's top card";
            case Op::UseSupporter:
                return "use a Supporter's effect";
            case Op::BenchSelf:
                return "put this card from the hand onto the Bench";
            case Op::PrizeFaceUp:
                return "turn a Prize card face up";
            case Op::LookAtPrize:
                return "look at a Prize card";
            case Op::RevealRandomHand:
                return "reveal a random card from a hand";
            case Op::SwapPrizeHand:
                return "switch a Prize card with a card from the hand";
            case Op::ThisToHand:
                return "put this card into the hand";
        }
        return "unknown op";
    }

} // namespace pokebot