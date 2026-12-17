#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "checks/text_check.hpp"

namespace pokebot::import {

    struct ReviewCard {
        std::string id;
        std::string name;
        std::string error;
        std::string note;
        std::vector<std::string> missing;
        std::vector<TextCheck> checks;
        std::vector<std::string> reasons;
    };

    struct Review {
        std::string batch;
        std::vector<ReviewCard> failed;
        std::vector<ReviewCard> to_look_at;
        std::vector<ReviewCard> rest;
    };

    std::vector<std::string> read_batch(const std::filesystem::path& file);

    Review build_review(const std::string& batch, const std::vector<std::string>& ids, const std::filesystem::path& generated_dir,
                        const std::filesystem::path& effects_dir);

    std::string review_markdown(const Review& review);

} // namespace pokebot::import
