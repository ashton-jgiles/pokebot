#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>

#include <catch2/catch_test_macros.hpp>

#include "core/paths.hpp"

using pokebot::DataPlaces;
using pokebot::find_data_dir;
using pokebot::find_ui_dir;
using pokebot::find_user_dir;
using pokebot::UiPlaces;
using pokebot::UserPlaces;

namespace {

    struct TempDir {
        std::filesystem::path path;

        TempDir() {
            std::random_device rd;
            path = std::filesystem::temp_directory_path() / ("pokebot-test-paths-" + std::to_string(rd()));
            std::filesystem::create_directories(path);
        }

        ~TempDir() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }

        TempDir(const TempDir&) = delete;
        TempDir& operator=(const TempDir&) = delete;

        std::filesystem::path data_at(const std::filesystem::path& where) const {
            const std::filesystem::path data = path / where / "data";
            std::filesystem::create_directories(data / "cards" / "effects");
            return data;
        }

        std::filesystem::path ui_at(const std::filesystem::path& where) const {
            const std::filesystem::path dist = path / where / "ui" / "dist";
            std::filesystem::create_directories(dist);
            std::ofstream(dist / "index.html") << "<!doctype html>";
            return dist;
        }
    };

} // namespace

TEST_CASE("POKEBOT_DATA wins, and must hold card effects", "[paths]") {
    TempDir temp;
    const auto chosen = temp.data_at("chosen");
    temp.data_at("working");
    CHECK(find_data_dir(DataPlaces{chosen, temp.path / "working", temp.path}) == chosen);
    CHECK_THROWS_AS(find_data_dir(DataPlaces{temp.path / "nothing", temp.path / "working", temp.path}), std::runtime_error);
}

TEST_CASE("the working folder's data comes before the program's", "[paths]") {
    TempDir temp;
    const auto working = temp.data_at("working");
    temp.data_at("install");
    CHECK(find_data_dir(DataPlaces{std::nullopt, temp.path / "working", temp.path / "install"}) == working);
}

TEST_CASE("data next to the program, then in the folders above it", "[paths]") {
    TempDir temp;
    const auto installed = temp.data_at("install");
    CHECK(find_data_dir(DataPlaces{std::nullopt, temp.path / "elsewhere", temp.path / "install"}) == installed);

    const auto repo = temp.data_at("repo");
    std::filesystem::create_directories(temp.path / "repo" / "build" / "release" / "tools" / "sim");
    CHECK(find_data_dir(DataPlaces{std::nullopt, temp.path / "elsewhere", temp.path / "repo" / "build" / "release" / "tools" / "sim"}) == repo);
}

TEST_CASE("a data folder without card effects doesn't count, and finding none is an error", "[paths]") {
    TempDir temp;
    std::filesystem::create_directories(temp.path / "working" / "data" / "decks");
    std::filesystem::create_directories(temp.path / "install");
    CHECK_THROWS_AS(find_data_dir(DataPlaces{std::nullopt, temp.path / "working", temp.path / "install"}), std::runtime_error);
}

TEST_CASE("a build of the tests finds the repo's data", "[paths]") {
    const std::filesystem::path repo_data = std::filesystem::path(POKEBOT_SOURCE_DIR) / "data";
    CHECK(std::filesystem::equivalent(find_data_dir(DataPlaces{std::nullopt, repo_data / "no-such-folder", pokebot::program_dir()}), repo_data));
}

TEST_CASE("user files go in POKEBOT_USER_DIR, LOCALAPPDATA, XDG_DATA_HOME or the home folder, in that order", "[paths]") {
    const std::filesystem::path chosen = "chosen";
    const std::filesystem::path local = "local";
    const std::filesystem::path xdg = "xdg";
    const std::filesystem::path home = "home";
    CHECK(find_user_dir(UserPlaces{chosen, local, xdg, home}) == chosen);
    CHECK(find_user_dir(UserPlaces{std::nullopt, local, xdg, home}) == local / "pokebot");
    CHECK(find_user_dir(UserPlaces{std::nullopt, std::nullopt, xdg, home}) == xdg / "pokebot");
    CHECK(find_user_dir(UserPlaces{std::nullopt, std::nullopt, std::nullopt, home}) == home / ".local" / "share" / "pokebot");
    CHECK_THROWS_AS(find_user_dir(UserPlaces{}), std::runtime_error);
}

TEST_CASE("the built UI is found in the working folder, then next to the program and above it", "[paths]") {
    TempDir temp;
    std::filesystem::create_directories(temp.path / "working" / "ui" / "dist");
    std::filesystem::create_directories(temp.path / "repo" / "build" / "release" / "src");
    CHECK_THROWS_AS(find_ui_dir(UiPlaces{temp.path / "working", temp.path / "repo" / "build" / "release" / "src"}), std::runtime_error);

    const auto repo = temp.ui_at("repo");
    CHECK(find_ui_dir(UiPlaces{temp.path / "working", temp.path / "repo" / "build" / "release" / "src"}) == repo);
    const auto working = temp.ui_at("working");
    CHECK(find_ui_dir(UiPlaces{temp.path / "working", temp.path / "repo" / "build" / "release" / "src"}) == working);
}
