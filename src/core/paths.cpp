#include "core/paths.hpp"

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace pokebot {

    namespace {

        bool holds_data(const std::filesystem::path& dir) {
            std::error_code error;
            return std::filesystem::is_directory(dir / "cards" / "effects", error);
        }

        bool holds_ui(const std::filesystem::path& dir) {
            std::error_code error;
            return std::filesystem::is_regular_file(dir / "index.html", error);
        }

        std::optional<std::filesystem::path> environment(const char* name) {
#ifdef _WIN32
            const std::wstring wide(name, name + std::char_traits<char>::length(name));
            const wchar_t* value = _wgetenv(wide.c_str());
#else
            const char* value = std::getenv(name);
#endif
            if (value == nullptr || *value == 0) {
                return std::nullopt;
            }
            return std::filesystem::path(value);
        }

    } // namespace

    std::filesystem::path find_data_dir(const DataPlaces& places) {
        if (places.chosen) {
            if (!holds_data(*places.chosen)) {
                throw std::runtime_error("POKEBOT_DATA is " + places.chosen->string() + ", which has no cards/effects");
            }
            return *places.chosen;
        }
        std::vector<std::filesystem::path> looked{places.working_dir / "data"};
        if (holds_data(looked.back())) {
            return looked.back();
        }
        for (std::filesystem::path dir = places.program_dir; !dir.empty(); dir = dir.parent_path()) {
            looked.push_back(dir / "data");
            if (holds_data(looked.back())) {
                return looked.back();
            }
            if (dir.parent_path() == dir) {
                break;
            }
        }
        std::string message = "no data folder (one with cards/effects) in";
        for (const std::filesystem::path& dir : looked) {
            message += " " + dir.string();
        }
        throw std::runtime_error(message + "; set POKEBOT_DATA to choose one");
    }

    std::filesystem::path find_user_dir(const UserPlaces& places) {
        if (places.chosen) {
            return *places.chosen;
        }
        if (places.local_app_data) {
            return *places.local_app_data / "pokebot";
        }
        if (places.xdg_data_home) {
            return *places.xdg_data_home / "pokebot";
        }
        if (places.home) {
            return *places.home / ".local" / "share" / "pokebot";
        }
        throw std::runtime_error("no folder for user files: set POKEBOT_USER_DIR");
    }

    std::filesystem::path find_ui_dir(const UiPlaces& places) {
        std::vector<std::filesystem::path> looked{places.working_dir / "ui" / "dist"};
        if (holds_ui(looked.back())) {
            return looked.back();
        }
        for (std::filesystem::path dir = places.program_dir; !dir.empty(); dir = dir.parent_path()) {
            looked.push_back(dir / "ui" / "dist");
            if (holds_ui(looked.back())) {
                return looked.back();
            }
            if (dir.parent_path() == dir) {
                break;
            }
        }
        std::string message = "no built UI (ui/dist with index.html) in";
        for (const std::filesystem::path& dir : looked) {
            message += " " + dir.string();
        }
        throw std::runtime_error(message + "; build it with: npm --prefix ui run build");
    }

    std::filesystem::path program_dir() {
#ifdef _WIN32
        std::wstring buffer(MAX_PATH, L'\0');
        for (;;) {
            const DWORD size = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
            if (size == 0) {
                break;
            }
            if (size < buffer.size()) {
                buffer.resize(size);
                return std::filesystem::path(buffer).parent_path();
            }
            buffer.resize(buffer.size() * 2);
        }
#else
        std::error_code error;
        const std::filesystem::path program = std::filesystem::read_symlink("/proc/self/exe", error);
        if (!error) {
            return program.parent_path();
        }
#endif
        return std::filesystem::current_path();
    }

    std::filesystem::path data_dir() {
        return find_data_dir(DataPlaces{environment("POKEBOT_DATA"), {}, program_dir()});
    }

    std::filesystem::path user_dir() {
#ifdef _WIN32
        const std::optional<std::filesystem::path> local_app_data = environment("LOCALAPPDATA");
#else
        const std::optional<std::filesystem::path> local_app_data;
#endif
        return find_user_dir(UserPlaces{environment("POKEBOT_USER_DIR"), local_app_data, environment("XDG_DATA_HOME"), environment("HOME")});
    }

    std::filesystem::path ui_dir() {
        return find_ui_dir(UiPlaces{{}, program_dir()});
    }

} // namespace pokebot
