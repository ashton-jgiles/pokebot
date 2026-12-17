add_library(pokebot_import_lib STATIC
  tcg_dex/http_client.cpp
  tcg_dex/tcgdex.cpp
  convert.cpp
  standard/catalog.cpp
  checks/deck_check.cpp
  tcg_dex/deck_import.cpp
  labs/deck_lab.cpp
  standard/standard.cpp
  translate.cpp
  checks/text_check.cpp
  standard/worklist.cpp
  standard/review.cpp
  standard/set_updates.cpp
)
target_include_directories(pokebot_import_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(pokebot_import_lib
  PUBLIC pokebot_lib nlohmann_json::nlohmann_json
  PRIVATE pokebot_warnings)

add_executable(pokebot-import main.cpp)
target_link_libraries(pokebot-import PRIVATE pokebot_import_lib pokebot_warnings)
