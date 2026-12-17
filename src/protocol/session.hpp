#pragma once

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "agents/flat_mc/deck_model.hpp"
#include "cards/db/card_db.hpp"
#include "protocol/lab.hpp"
#include "protocol/views.hpp"

namespace pokebot::protocol {

    class ProtocolError : public std::runtime_error {
    public:
        using std::runtime_error::runtime_error;
    };

    struct DeckFolder {
        std::string source;
        std::filesystem::path path;
    };

    ArchetypeLibrary prepared_library(const Decklist& opponent, const std::string& name, const CardDB& db);

    class Session {
    public:
        using Send = std::function<void(const Json& message)>;

        Session(const CardDB& db, const DeckModel& model, std::vector<DeckFolder> decks, const CardTextSource& text, Send send,
                std::filesystem::path replays = {});
        Session(std::shared_ptr<const Cards> cards, std::vector<DeckFolder> decks, const CardTextSource& text, Send send,
                std::filesystem::path replays = {}, Lab* lab = nullptr);
        ~Session();
        Session(const Session&) = delete;
        Session& operator=(const Session&) = delete;

        Json handle(const Json& request);
        void stop();

    private:
        struct Game;

        Json answer(const std::string& type, const Json& request);
        Json hello() const;
        Json decks() const;
        Json card(const Json& request) const;
        Json new_game(const Json& request);
        Json view() const;
        Json act(const Json& request);
        Json advance(const Json& request);
        Json analyze(const Json& request) const;
        Json close();
        Json review() const;
        Json store_replay(const Json& request) const;
        Json list_replays() const;
        Json open_replay(const Json& request);
        std::filesystem::path replay_path(const std::string& name) const;
        Json deck_text(const Json& request) const;
        Json check_deck(const Json& request);
        Json search_cards(const Json& request);
        Json catalog_state(const Json& request);
        Json import_cards(const Json& request);
        Json save_deck(const Json& request);
        Lab& lab() const;

        DeckFolder find_deck(const Json& deck) const;
        Game& game() const;
        void play_agents();
        void play_agent();
        void play(const Action& action);
        Json state() const;

        std::shared_ptr<const CardDB> db_;
        std::shared_ptr<const DeckModel> model_;
        std::vector<DeckFolder> decks_;
        std::filesystem::path replays_;
        const CardTextSource& text_;
        Send send_;
        Lab* lab_ = nullptr;
        std::unique_ptr<Game> game_;
        mutable std::atomic<bool> stop_{false};
    };

} // namespace pokebot::protocol
