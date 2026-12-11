#include "protocol/lab.hpp"

#include <utility>

namespace pokebot::protocol {

    Cards::Cards(CardDB cards, const std::filesystem::path& archetypes)
        : db(std::move(cards)), library(ArchetypeLibrary::load(archetypes, db)), model(library) {}

    std::shared_ptr<const Cards> load_cards(const std::filesystem::path& data) {
        return std::make_shared<const Cards>(CardDB::load(data / "cards" / "generated", data / "cards" / "effects"), data / "archetypes");
    }

} // namespace pokebot::protocol
