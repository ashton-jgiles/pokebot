#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "cards/db/card_db.hpp"
#include "support/real_decks.hpp"

using pokebot::CardDef;
using pokebot::CardKind;
using pokebot::Stage;

namespace {

    const std::set<std::string, std::less<>> kCheckedBasics = {"Mega Floette ex"};

    std::string species(std::string_view name) {
        if (name.starts_with("Mega ")) {
            name.remove_prefix(5);
        }
        if (name.ends_with(" ex")) {
            name.remove_suffix(3);
        }
        return std::string(name);
    }

} // namespace

TEST_CASE("no Basic Pokemon in the real pool shares its species with an evolution, unless checked", "[pool]") {
    const auto real = test::load_real_decks();
    if (!real) {
        SKIP("no card data");
    }
    std::map<std::string, std::string> evolutions;
    for (const std::string& id : real->db.ids()) {
        const CardDef& card = real->db.at(id);
        if (card.kind == CardKind::Pokemon && card.stage != Stage::Basic && !card.evolves_from.empty()) {
            evolutions.emplace(species(card.name), card.evolves_from);
        }
    }
    REQUIRE(!evolutions.empty());

    std::vector<std::string> problems;
    for (const std::string& id : real->db.ids()) {
        const CardDef& card = real->db.at(id);
        if (card.kind != CardKind::Pokemon || card.stage != Stage::Basic || kCheckedBasics.contains(card.name)) {
            continue;
        }
        if (const auto found = evolutions.find(species(card.name)); found != evolutions.end()) {
            problems.push_back(id + " " + card.name + " is a Basic, but its species evolves from " + found->second);
        }
    }
    for (const std::string& problem : problems) {
        UNSCOPED_INFO(problem);
    }
    CHECK(problems.empty());

    const CardDef* talonflame = real->db.find("DLR-88");
    if (talonflame != nullptr) {
        CHECK(talonflame->stage == Stage::Stage2);
        CHECK(talonflame->evolves_from == "Fletchinder");
    }
}
