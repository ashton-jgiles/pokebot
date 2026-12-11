cmake_minimum_required(VERSION 3.25)

project(pokebot
  VERSION 0.1.0
  DESCRIPTION "Search-based AI for the Pokemon TCG"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MINGW)
  add_link_options(-static)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(POKEBOT_BUILD_TESTS "Build the test suite" ON)
option(POKEBOT_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
if(WIN32)
  set(POKEBOT_APP_DEFAULT ON)
else()
  set(POKEBOT_APP_DEFAULT OFF)
endif()
option(POKEBOT_BUILD_APP "Build the app (pokebot-app)" ${POKEBOT_APP_DEFAULT})

# Shared warning settings, applied to every pokebot target.
add_library(pokebot_warnings INTERFACE)
if(MSVC)
  target_compile_options(pokebot_warnings INTERFACE /W4 /permissive-)
  if(POKEBOT_WARNINGS_AS_ERRORS)
    target_compile_options(pokebot_warnings INTERFACE /WX)
  endif()
else()
  target_compile_options(pokebot_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)
  if(POKEBOT_WARNINGS_AS_ERRORS)
    target_compile_options(pokebot_warnings INTERFACE -Werror)
  endif()
endif()

include(FetchContent)
FetchContent_Declare(
  nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

if(POKEBOT_BUILD_APP)
  set(WEBVIEW_BUILD_SHARED_LIBRARY OFF)
  set(WEBVIEW_BUILD_STATIC_LIBRARY OFF)
  if(MINGW)
    set(WEBVIEW_USE_COMPAT_MINGW ON)
  endif()
  FetchContent_Declare(
    webview
    GIT_REPOSITORY https://github.com/webview/webview
    GIT_TAG 0.12.0
    GIT_SHALLOW TRUE
    SYSTEM
  )
  FetchContent_MakeAvailable(webview)
endif()

add_subdirectory(src)
add_subdirectory(tools/import)
add_subdirectory(tools/sim)

if(POKEBOT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
