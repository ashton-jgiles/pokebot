#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "standard/catalog.hpp"
#include "tcg_dex/http_client.hpp"
#include "protocol/lab.hpp"
#include "tcg_dex/tcgdex.hpp"

namespace pokebot::import {

    class DeckLab final : public protocol::Lab {
    public:
        DeckLab(HttpClient& http, std::filesystem::path data, TcgdexOptions options = {});

        protocol::Json catalog(bool download) override;
        protocol::Json search(const std::string& text, const std::string& kind, int limit) override;
        protocol::Json check(const std::string& text, const CardDB& db) override;
        std::shared_ptr<const protocol::Cards> import_cards(const std::vector<std::string>& ids, protocol::Json& report) override;

    private:
        const Catalog& loaded();
        TcgdexOptions offline() const;

        HttpClient& http_;
        std::filesystem::path data_;
        TcgdexOptions options_;
        nlohmann::json corrections_;
        std::optional<Catalog> catalog_;
    };

} // namespace pokebot::import
