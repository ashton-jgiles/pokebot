#pragma once

#include <filesystem>
#include <optional>

namespace pokebot {

    struct DataPlaces {
        std::optional<std::filesystem::path> chosen;
        std::filesystem::path working_dir;
        std::filesystem::path program_dir;
    };

    struct UserPlaces {
        std::optional<std::filesystem::path> chosen;
        std::optional<std::filesystem::path> local_app_data;
        std::optional<std::filesystem::path> xdg_data_home;
        std::optional<std::filesystem::path> home;
    };

    struct UiPlaces {
        std::filesystem::path working_dir;
        std::filesystem::path program_dir;
    };

    std::filesystem::path find_data_dir(const DataPlaces& places);
    std::filesystem::path find_user_dir(const UserPlaces& places);
    std::filesystem::path find_ui_dir(const UiPlaces& places);

    std::filesystem::path program_dir();
    std::filesystem::path data_dir();
    std::filesystem::path user_dir();
    std::filesystem::path ui_dir();

} // namespace pokebot
