include(FetchContent)

FetchContent_Declare(
  Catch2
  GIT_REPOSITORY https://github.com/catchorg/Catch2.git
  GIT_TAG        v3.8.1
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(Catch2)

add_executable(pokebot_tests
  test_decklist.cpp
  test_paths.cpp
  test_tcgdex.cpp
  test_convert.cpp
  test_standard.cpp
  test_set_updates.cpp
  test_deck_import.cpp
  test_deck_check.cpp
  test_deck_lab.cpp
  test_translate.cpp
  test_card_text.cpp
  test_review.cpp
  test_card_db.cpp
  test_deck_validator.cpp
  test_engine_state.cpp
  test_engine_setup.cpp
  test_engine_turns.cpp
  test_engine_actions.cpp
  test_engine_attacks.cpp
  test_rules.cpp
  test_engine_events.cpp
  test_effect_program.cpp
  test_engine_effects.cpp
  test_engine_trainers.cpp
  test_engine_conditions.cpp
  test_engine_damage.cpp
  test_engine_targets.cpp
  test_tera.cpp
  test_pool_stages.cpp
  test_crispin.cpp
  test_engine_damage_effects.cpp
  test_engine_protection.cpp
  test_engine_final.cpp
  test_engine_final_more.cpp
  test_engine_final_third.cpp
  test_engine_final_fourth.cpp
  test_engine_final_fifth.cpp
  test_engine_final_sixth.cpp
  test_engine_final_seventh.cpp
  test_engine_disruption.cpp
  test_engine_card_rules.cpp
  test_engine_lasting.cpp
  test_engine_passive.cpp
  test_engine_abilities.cpp
  test_engine_triggers.cpp
  test_engine_energy.cpp
  test_engine_attach.cpp
  test_engine_custom.cpp
  test_engine_knowledge.cpp
  test_observation.cpp
  test_invariants.cpp
  test_agents.cpp
  test_world.cpp
  test_evaluation.cpp
  test_greedy.cpp
  test_arena.cpp
  test_replay.cpp
  test_client.cpp
  test_stress.cpp
  test_random_deck.cpp
  test_coverage.cpp
  test_action_class.cpp
  test_state_hash.cpp
  test_plan.cpp
  test_or_tree.cpp
  test_and_tree.cpp
  test_planner.cpp
  test_planner_lab.cpp
  test_deck_model.cpp
  test_playout.cpp
  test_flat_mc.cpp
  test_info_set.cpp
  test_tree.cpp
  test_macro_actions.cpp
  test_is_mcts.cpp
  test_is_mcts_agent.cpp
  test_endgame_lab.cpp
  test_chance.cpp
  test_expectiminimax.cpp
  test_endgame_solver.cpp
  test_endgame_agent.cpp
  test_weights.cpp
  test_self_play.cpp
  test_weight_fit.cpp
  test_evaluation_lab.cpp
  test_calibration.cpp
  test_store.cpp
  test_ratings.cpp
  test_protocol_views.cpp
  test_protocol_session.cpp
  test_protocol_lab.cpp
  test_protocol_serve.cpp
  test_protocol_replays.cpp
  test_app_bridge.cpp
)
target_link_libraries(pokebot_tests PRIVATE
  pokebot_lib pokebot_import_lib pokebot_warnings Catch2::Catch2WithMain)
# Lets tests find files in the repo (e.g. data/decks) no matter where they run from.
target_compile_definitions(pokebot_tests PRIVATE
  POKEBOT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)
catch_discover_tests(pokebot_tests)
