#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "cards/db/card_db.hpp"
#include "cards/validator/deck_validator.hpp"
#include "checks/text_check.hpp"
#include "convert.hpp"
#include "core/decklist.hpp"
#include "engine/shared/rng.hpp"
#include "standard/review.hpp"
#include "standard/set_updates.hpp"
#include "standard/standard.hpp"
#include "standard/worklist.hpp"
#include "tcg_dex/deck_import.hpp"
#include "tcg_dex/http_client.hpp"
#include "tcg_dex/tcgdex.hpp"
#include "translate.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

    void print_usage() {
        std::cerr << "usage: pokebot-import [--refresh] [--offline] <decklist.txt or directory>...\n"
                     "       pokebot-import [--refresh] [--offline] --standard [--list-missing] [--new CODE,...]\n"
                     "       pokebot-import [--offline] --sets\n"
                     "       pokebot-import [--refresh] [--offline] --rotation [DIRECTORY...]\n"
                     "       pokebot-import [--refresh] [--offline] --check-translations\n"
                     "       pokebot-import [--refresh] [--offline] --audit N [--seed S] [--using WORD,...]\n"
                     "       pokebot-import --card-text [--decks | ID...]\n"
                     "       pokebot-import --worklist\n"
                     "       pokebot-import --review FILE\n"
                     "  a directory means every .txt decklist in it and its subdirectories\n"
                     "  --standard      download every card of every set in sets.json, report how many of the\n"
                     "                  Standard-legal ones have all their effects, and write every Standard-legal\n"
                     "                  printing not already there to data/cards/generated\n"
                     "  --list-missing  with --standard: list every effect still missing\n"
                     "  --commit-translations  with --standard: write each card complete by translation an effects\n"
                     "                  file with its translation, marked \"source\": \"translator\"\n"
                     "  --new CODE,...  with --standard: report the cards first printed in these sets: those with\n"
                     "                  effects, those the translator completes, completes in part or misses, and\n"
                     "                  the sentence shapes it couldn't read\n"
                     "  --sets     download the series again and list the sets not in sets.json, the series not\n"
                     "             searched yet, and the standard_sets corrections TCGdex no longer needs\n"
                     "  --rotation  list the imported cards no longer Standard-legal, and every decklist in\n"
                     "             data/decks, data/archetypes and the directories given that uses one\n"
                     "  --check-translations  translate every hand-written card text and compare it, then all of Standard\n"
                     "  --audit N  print N translated texts of Standard cards, chosen at random\n"
                     "  --seed S   with --audit: the seed of the choice (default 1)\n"
                     "  --card-text [ID...]  write each card's text from its effects, read it back with the translator,\n"
                     "                  and compare, with the facts each text gives and whether the words match;\n"
                     "                  with no ids, every card with its own effects and only the parts that don't\n"
                     "                  come back the same\n"
                     "  --decks    with --card-text: the cards of data/decks and data/archetypes, and only the parts\n"
                     "             that don't come back the same or whose facts disagree\n"
                     "  --worklist  write data/cards/work/worklist.json, every card still missing effects, with its text\n"
                     "             and what the translator read of it, the decks' cards first, and print the counts\n"
                     "  --review FILE  write data/cards/work/review-NNN.md for a batch: its counts, then the cards to\n"
                     "             look at (facts that disagree, a note, parts still missing, and others at random),\n"
                     "             each part's real text beside the written one; exits with 1 if a card doesn't load\n"
                     "  --using WORD,...  with --audit: only texts whose effects use one of these words (an op, a key,\n"
                     "                    key:value, or damage_inside_if)\n"
                     "  --refresh  download every card again, ignoring the cache\n"
                     "  --offline  use only cached files\n";
    }

    void add_decklists(const std::filesystem::path& path, std::vector<std::filesystem::path>& decklists) {
        if (!std::filesystem::is_directory(path)) {
            decklists.push_back(path);
            return;
        }
        std::vector<std::filesystem::path> found;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(path)) {
            if (entry.is_regular_file() && entry.path().extension() == ".txt") {
                found.push_back(entry.path());
            }
        }
        std::sort(found.begin(), found.end());
        decklists.insert(decklists.end(), found.begin(), found.end());
    }

    template <typename T>
    std::optional<T> read_number(std::string_view text) {
        T value{};
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc() || end != text.data() + text.size()) {
            return std::nullopt;
        }
        return value;
    }

    std::vector<std::pair<std::string, nlohmann::json>> read_standard_sets(pokebot::import::TcgdexClient& tcgdex) {
        std::vector<std::pair<std::string, nlohmann::json>> sets;
        for (const std::string& code : tcgdex.set_codes()) {
            sets.emplace_back(code, tcgdex.set_cards(code));
            std::cout << "  " << code << "  " << tcgdex.set_id(code) << "  " << sets.back().second.size() << " cards\n";
        }
        return sets;
    }

    double percent(std::size_t part, std::size_t whole) {
        return whole == 0 ? 0.0 : 100.0 * static_cast<double>(part) / static_cast<double>(whole);
    }

    void print_new_cards(const pokebot::import::NewCards& cards, const std::set<std::string>& codes) {
        std::cout << "\nNew cards, first printed in";
        for (const std::string& code : codes) {
            std::cout << ' ' << code;
        }
        const std::size_t total = cards.with_effects.size() + cards.complete.size() + cards.partial.size() + cards.missing.size() + cards.problems.size();
        std::cout << ": " << total << " distinct cards, and " << cards.reprints << " reprints of cards printed before\n";
        for (const auto& [label, list] : {std::pair{"with an effects file", &cards.with_effects}, std::pair{"complete by the translator", &cards.complete},
                                          std::pair{"completed in part", &cards.partial}, std::pair{"missed by the translator", &cards.missing},
                                          std::pair{"with problems", &cards.problems}}) {
            std::cout << "  " << list->size() << ' ' << label << '\n';
        }
        for (const auto& [label, list] : {std::pair{"Complete by the translator", &cards.complete}, std::pair{"Completed in part", &cards.partial},
                                          std::pair{"Missed by the translator", &cards.missing}, std::pair{"With problems", &cards.problems}}) {
            if (list->empty()) {
                continue;
            }
            std::cout << '\n'
                      << label << ":\n";
            for (const std::string& card : *list) {
                std::cout << "  " << card << '\n';
            }
        }
        if (!cards.shapes.empty()) {
            std::cout << "\nSentences not read, by shape: the cards with it, and those it alone keeps from complete:\n";
            for (std::size_t i = 0; i < cards.shapes.size() && i < 40; ++i) {
                std::cout << std::setw(6) << cards.shapes[i].cards << std::setw(6) << cards.shapes[i].alone << "  " << cards.shapes[i].shape << '\n';
            }
        }
    }

    void print_set(const pokebot::import::SetFacts& set) {
        std::cout << set.name << ", " << (set.release_date.empty() ? "no release date" : set.release_date) << ", " << set.cards << " cards";
        if (set.legal_cards >= 0) {
            std::cout << ", " << set.legal_cards << " Standard-legal";
        }
        std::cout << " (series " << set.series << ")\n";
    }

    int run_sets(pokebot::import::HttpClient& http, const pokebot::import::TcgdexOptions& options, const nlohmann::json& corrections) {
        using namespace pokebot::import;
        TcgdexOptions fresh = options;
        fresh.refresh = !options.offline;
        TcgdexClient live(http, fresh);
        TcgdexClient cached(http, options);
        std::ifstream sets_in(options.sets_file, std::ios::binary);
        if (!sets_in) {
            throw std::runtime_error("cannot open " + options.sets_file.string());
        }
        const nlohmann::json sets_file = nlohmann::json::parse(sets_in);
        std::set<std::string> known;
        for (const auto& [code, id] : sets_file.items()) {
            known.insert(id.get<std::string>());
        }

        const nlohmann::json series_list = live.all_series();
        std::vector<SetFacts> sets;
        for (const std::string& series_id : options.series) {
            for (const nlohmann::json& set : live.series(series_id).value("sets", nlohmann::json::array())) {
                const std::string id = set.value("id", "");
                sets.push_back(set_facts(known.contains(id) ? cached.set_detail(id) : live.set_detail(id), series_id));
            }
        }
        const std::string newest = newest_release(sets_file, sets);
        for (SetFacts& set : sets) {
            if (worth_counting(set, sets_file, newest)) {
                set.legal_cards = count_legal(live.set_cards_by_id(set.id));
            }
        }
        std::vector<CorrectionCheck> checks;
        for (const nlohmann::json& id : corrections.value("standard_sets", nlohmann::json::array())) {
            const nlohmann::json cards = live.set_cards_by_id(id.get<std::string>());
            checks.push_back({id.get<std::string>(), count_legal(cards), static_cast<int>(cards.size()), unmarked_cards(cards)});
        }
        const SetUpdate update = compare_sets(sets_file, options.series, series_list, sets, checks);

        std::cout << sets.size() << " sets in the series searched, " << known.size() << " in " << options.sets_file.generic_string() << ", "
                  << live.network_requests() + cached.network_requests() << " network requests\n";
        if (update.to_add.empty() && update.without_code.empty() && update.not_standard.empty() && update.new_series.empty() &&
            update.corrections_to_drop.empty()) {
            std::cout << "Nothing new.\n";
            return 0;
        }
        if (!update.to_add.empty()) {
            std::cout << "\nTo add to sets.json, in release order:\n";
            for (const SetFacts& set : update.to_add) {
                std::cout << "  \"" << set.code << "\": \"" << set.id << "\",  ";
                print_set(set);
            }
        }
        if (!update.without_code.empty()) {
            std::cout << "\nWith Standard-legal cards but no official code; each needs a code chosen:\n";
            for (const SetFacts& set : update.without_code) {
                std::cout << "  " << set.id << "  ";
                print_set(set);
            }
        }
        if (!update.not_standard.empty()) {
            std::cout << "\nNot marked Standard-legal by TCGdex, released since " << (newest.empty() ? "?" : newest)
                      << "; a set legal by its official date goes into corrections.json's standard_sets:\n";
            for (const SetFacts& set : update.not_standard) {
                std::cout << "  " << set.id << (set.code.empty() ? "" : " " + set.code) << "  ";
                print_set(set);
            }
        }
        if (!update.new_series.empty()) {
            std::cout << "\nSeries TCGdex lists after the newest one searched; their sets aren't searched until it's added:\n";
            for (const auto& [id, name] : update.new_series) {
                std::cout << "  " << id << "  " << name << '\n';
            }
        }
        if (!update.corrections_to_drop.empty()) {
            std::cout << "\nstandard_sets corrections TCGdex no longer needs, since it marks the set's cards legal itself:\n";
            for (const CorrectionCheck& check : update.corrections_to_drop) {
                std::cout << "  " << check.set_id << "  " << check.legal << " of " << check.cards << " cards marked legal\n";
                if (!check.unmarked.empty()) {
                    std::cout << "    still unmarked, each needing its own correction (\"legal\") before this one goes:\n";
                    for (const std::string& card : check.unmarked) {
                        std::cout << "      " << card << '\n';
                    }
                }
            }
        }
        return 0;
    }

    int run_rotation(pokebot::import::TcgdexClient& tcgdex, const nlohmann::json& corrections, const std::filesystem::path& generated_dir,
                     const std::filesystem::path& effects_dir, const std::vector<std::filesystem::path>& folders) {
        using namespace pokebot;
        using namespace pokebot::import;
        const auto sets = read_standard_sets(tcgdex);
        const Coverage coverage = standard_coverage(sets, corrections, effects_dir);
        std::vector<CardDef> generated;
        int unreadable = 0;
        for (const std::filesystem::path& file : card_files(generated_dir)) {
            try {
                std::ifstream in(file, std::ios::binary);
                generated.push_back(nlohmann::json::parse(in).get<CardDef>());
            } catch (const std::exception& e) {
                ++unreadable;
                std::cout << "  can't read " << file.generic_string() << ": " << e.what() << '\n';
            }
        }
        const Rotation rotation = find_rotation(generated, coverage);
        std::cout << '\n'
                  << generated.size() << " imported printings: " << rotation.left.size() << " of cards no longer Standard-legal, " << rotation.kept_by_reprint
                  << " legal through a reprint\n";
        for (const auto& [id, name] : rotation.left) {
            std::cout << "  " << id << ' ' << name << '\n';
        }
        std::vector<std::filesystem::path> lists;
        for (const std::filesystem::path& folder : folders) {
            add_decklists(folder, lists);
        }
        int flagged = 0;
        std::cout << "\nDecklists that use them, of " << lists.size() << ":\n";
        for (const std::filesystem::path& list : lists) {
            Decklist deck;
            try {
                deck = load_decklist(list);
            } catch (const std::exception& e) {
                std::cout << "  " << list.generic_string() << ": can't read it: " << e.what() << '\n';
                continue;
            }
            const std::vector<std::string> entries = rotated_entries(deck, rotation);
            if (entries.empty()) {
                continue;
            }
            ++flagged;
            std::cout << "  " << list.generic_string() << '\n';
            for (const std::string& entry : entries) {
                std::cout << "    " << entry << '\n';
            }
        }
        if (flagged == 0) {
            std::cout << "  none\n";
        }
        return unreadable == 0 ? 0 : 1;
    }

    int run_standard(pokebot::import::TcgdexClient& tcgdex, const nlohmann::json& corrections, const std::filesystem::path& generated_dir,
                     const std::filesystem::path& effects_dir, bool list_missing, bool commit, const std::set<std::string>& new_codes) {
        using namespace pokebot;
        using namespace pokebot::import;
        const auto sets = read_standard_sets(tcgdex);
        const Coverage coverage = standard_coverage(sets, corrections, effects_dir);

        std::cout << '\n'
                  << sets.size() << " sets, " << coverage.printings << " printings, " << tcgdex.network_requests() << " network requests\n";
        std::cout << "Left out, not marked Standard-legal by TCGdex:";
        for (const auto& [code, count] : coverage.not_legal) {
            std::cout << ' ' << code << ' ' << count;
        }
        std::cout << "\nLeft out, no card number: " << coverage.unnumbered << '\n';

        std::cout << '\n'
                  << coverage.cards.size() << " distinct Standard cards\n";
        std::cout << std::setw(10) << "" << std::setw(10) << "complete" << std::setw(10) << "missing" << std::setw(10) << "problems" << std::setw(8) << "total" << '\n';
        std::size_t all[3] = {};
        const auto column = [](const StandardCard& entry) -> std::size_t {
            if (!entry.problems.empty()) {
                return 2;
            }
            return entry.missing.empty() ? 0 : 1;
        };
        for (const auto& [kind, label] : {std::pair{CardKind::Pokemon, "Pokemon"}, std::pair{CardKind::Trainer, "Trainer"}, std::pair{CardKind::Energy, "Energy"}}) {
            std::size_t counts[3] = {};
            for (const StandardCard& entry : coverage.cards) {
                if (entry.card.kind == kind) {
                    ++counts[column(entry)];
                }
            }
            std::cout << std::setw(10) << std::left << label << std::right;
            for (std::size_t i = 0; i < 3; ++i) {
                std::cout << std::setw(10) << counts[i];
                all[i] += counts[i];
            }
            std::cout << std::setw(8) << counts[0] + counts[1] + counts[2] << '\n';
        }
        std::cout << std::setw(10) << std::left << "All" << std::right << std::setw(10) << all[0] << std::setw(10) << all[1] << std::setw(10) << all[2]
                  << std::setw(8) << coverage.cards.size() << '\n';
        std::cout << std::fixed << std::setprecision(1) << "Complete: " << percent(all[0], coverage.cards.size()) << "% of distinct cards\n";
        std::size_t by_translation = 0;
        for (const StandardCard& entry : coverage.cards) {
            if (entry.translated && column(entry) == 0) {
                ++by_translation;
            }
        }
        std::cout << "Complete by translation, committed or not: " << by_translation << '\n';

        std::size_t tera = 0;
        for (const StandardCard& entry : coverage.cards) {
            tera += entry.tera_unchecked ? 1 : 0;
        }
        std::cout << "Pokemon ex whose Tera isn't checked yet: " << tera << '\n';

        std::cout << "\nProblems:\n";
        for (const StandardCard& entry : coverage.cards) {
            for (const std::string& problem : entry.problems) {
                std::cout << "  " << entry.card.id << ' ' << entry.card.name << ": " << problem << '\n';
            }
        }
        if (list_missing) {
            std::cout << "\nMissing effects:\n";
            for (const StandardCard& entry : coverage.cards) {
                for (const std::string& item : entry.missing) {
                    std::cout << "  " << item << '\n';
                }
            }
        }

        if (!new_codes.empty()) {
            print_new_cards(new_cards(coverage, new_codes), new_codes);
        }

        const PoolWrite pool = write_pool(sets, corrections, generated_dir);
        std::cout << "\nThe pool: " << pool.written << " printings written to " << generated_dir.string() << ", " << pool.kept << " already there and kept\n";
        for (const std::string& failure : pool.failed) {
            std::cout << "  not written: " << failure << '\n';
        }
        if (commit) {
            std::cout << commit_translations(coverage, generated_dir, effects_dir) << " translations committed to " << effects_dir.string() << '\n';
        }
        const std::map<std::string, std::string> links = link_reprints(generated_dir, effects_dir);
        const StoredTranslations stored = translate_generated(generated_dir, effects_dir);
        std::cout << links.size() << " printings use the effects of a reprint with the same rules\n";
        std::cout << stored.cards.size() << " cards without effects have a translation, " << stored.complete << " of them with every text read\n";
        for (const std::string& problem : stored.problems) {
            std::cout << "  " << problem << '\n';
        }
        const auto started = std::chrono::steady_clock::now();
        const CardDB db = CardDB::load(generated_dir, effects_dir);
        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - started;
        std::cout << std::setprecision(2) << db.size() << " cards load in " << took.count() << " s\n";
        return pool.failed.empty() ? 0 : 1;
    }

    std::vector<std::string> deck_card_ids(const std::vector<std::filesystem::path>& folders) {
        std::set<std::string> ids;
        for (const std::filesystem::path& folder : folders) {
            std::vector<std::filesystem::path> lists;
            add_decklists(folder, lists);
            for (const std::filesystem::path& list : lists) {
                for (const pokebot::DeckEntry& entry : pokebot::load_decklist(list).entries) {
                    if (const std::string id = pokebot::import::printing_id(entry.set_code, std::to_string(entry.number)); !id.empty()) {
                        ids.insert(id);
                    }
                }
            }
        }
        return {ids.begin(), ids.end()};
    }

    int run_card_text(const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir, const std::vector<std::string>& ids, bool only_problems) {
        using namespace pokebot;
        using namespace pokebot::import;
        const auto read = [](const std::filesystem::path& file) {
            std::ifstream in(file, std::ios::binary);
            return in ? nlohmann::json::parse(in) : nlohmann::json::object();
        };
        const CardDB db = CardDB::load(generated_dir, effects_dir);
        std::vector<std::string> chosen = ids;
        if (chosen.empty()) {
            for (const std::filesystem::path& file : card_files(generated_dir)) {
                chosen.push_back(file.stem().string());
            }
            std::sort(chosen.begin(), chosen.end());
        }
        const std::vector<std::string> results = {"same", "different", "not read", "doesn't load", "not written"};
        std::map<std::string, std::map<std::string, int>> tally;
        std::map<std::string, std::map<std::string, int>> measures;
        for (const std::string& id : chosen) {
            const CardDef* card = db.find(id);
            if (card == nullptr) {
                std::cout << id << ": not imported\n";
                continue;
            }
            const nlohmann::json generated = read(card_file(generated_dir, id));
            std::string source;
            if (std::filesystem::exists(card_file(effects_dir, id))) {
                source = read(card_file(effects_dir, id)).value("source", "") == "translator" ? "committed translation" : "hand-written";
            } else if (generated.contains("same_as")) {
                source = "reprint";
            } else if (generated.contains("translation")) {
                source = "stored translation";
            } else {
                source = "no effects";
            }
            if (ids.empty() && (source == "reprint" || source == "no effects")) {
                continue;
            }
            for (const TextCheck& check : check_card_text(*card)) {
                ++tally[source][check.result];
                if (check.result != "not written" && !check.real.empty()) {
                    ++measures[source]["compared"];
                    measures[source]["facts agree"] += check.facts.empty() ? 1 : 0;
                    measures[source]["same words"] += check.same_wording ? 1 : 0;
                }
                const bool problem = check.result != "same" && check.result != "not written";
                if (ids.empty() && !problem) {
                    continue;
                }
                if (only_problems && !problem && check.facts.empty()) {
                    continue;
                }
                std::cout << check.label << "  [" << source << "]\n";
                std::cout << "  real:       " << check.real << '\n';
                std::cout << "  written:    " << check.written << '\n';
                std::cout << "  round trip: " << check.result << (check.why.empty() ? "" : ": " + check.why) << '\n';
                for (const std::string& fact : check.facts) {
                    std::cout << "  facts:      " << fact << '\n';
                }
                if (check.same_wording) {
                    std::cout << "  wording:    the same\n";
                }
            }
        }
        std::cout << "\nParts, by where the card's effects come from:\n";
        std::cout << std::left << std::setw(24) << "";
        for (const std::string& result : results) {
            std::cout << std::right << std::setw(14) << result;
        }
        std::cout << '\n';
        for (const auto& [source, counts] : tally) {
            std::cout << std::left << std::setw(24) << source;
            for (const std::string& result : results) {
                const auto found = counts.find(result);
                std::cout << std::right << std::setw(14) << (found == counts.end() ? 0 : found->second);
            }
            std::cout << '\n';
        }
        const std::vector<std::string> columns = {"compared", "facts agree", "same words"};
        std::cout << "\nWritten parts beside the real text:\n";
        std::cout << std::left << std::setw(24) << "";
        for (const std::string& column : columns) {
            std::cout << std::right << std::setw(14) << column;
        }
        std::cout << '\n';
        for (const auto& [source, counts] : measures) {
            std::cout << std::left << std::setw(24) << source;
            for (const std::string& column : columns) {
                const auto found = counts.find(column);
                std::cout << std::right << std::setw(14) << (found == counts.end() ? 0 : found->second);
            }
            std::cout << '\n';
        }
        return 0;
    }

    std::vector<std::string> sets_newest_first(const std::filesystem::path& sets_file) {
        std::ifstream in(sets_file, std::ios::binary);
        if (!in) {
            throw std::runtime_error("cannot open " + sets_file.string());
        }
        std::vector<std::string> codes;
        const nlohmann::ordered_json sets = nlohmann::ordered_json::parse(in);
        for (const auto& item : sets.items()) {
            codes.push_back(item.key());
        }
        std::reverse(codes.begin(), codes.end());
        return codes;
    }

    int run_worklist(const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir, const std::vector<std::filesystem::path>& deck_folders) {
        using namespace pokebot;
        using namespace pokebot::import;
        const std::filesystem::path cards_dir = generated_dir.parent_path();
        const CardDB db = CardDB::load(generated_dir, effects_dir);
        const std::vector<std::string> deck_ids = deck_card_ids(deck_folders);
        const std::vector<WorkCard> cards =
            build_worklist(generated_dir, effects_dir, db, sets_newest_first(cards_dir / "sets.json"), {deck_ids.begin(), deck_ids.end()});
        const std::filesystem::path out_file = cards_dir / "work" / "worklist.json";
        std::filesystem::create_directories(out_file.parent_path());
        std::ofstream(out_file, std::ios::binary) << worklist_json(cards).dump(2) << '\n';

        std::map<std::string, int> kinds;
        std::map<std::string, int> groups;
        int in_decks = 0;
        for (const WorkCard& card : cards) {
            ++kinds[card.kind];
            ++groups[card.group];
            in_decks += card.in_decks ? 1 : 0;
        }
        std::cout << cards.size() << " cards to draft, " << in_decks << " of them in the decks, written to " << out_file.generic_string() << '\n';
        std::cout << "\nBy kind:\n";
        for (const auto& [kind, count] : kinds) {
            std::cout << "  " << std::left << std::setw(16) << kind << std::right << std::setw(6) << count << '\n';
        }
        std::vector<std::pair<int, std::string>> largest;
        for (const auto& [group, count] : groups) {
            largest.emplace_back(-count, group);
        }
        std::sort(largest.begin(), largest.end());
        largest.resize(std::min<std::size_t>(largest.size(), 20));
        std::cout << "\nThe 20 largest groups, of " << groups.size() << ":\n";
        for (const auto& [count, group] : largest) {
            std::cout << std::setw(6) << -count << "  " << group << '\n';
        }
        return 0;
    }

    int run_review(const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir, const std::filesystem::path& batch_file) {
        using namespace pokebot::import;
        const std::string batch = batch_file.stem().string();
        const Review review = build_review(batch, read_batch(batch_file), generated_dir, effects_dir);
        const std::filesystem::path out_file = generated_dir.parent_path() / "work" / ("review-" + batch + ".md");
        std::filesystem::create_directories(out_file.parent_path());
        std::ofstream(out_file, std::ios::binary) << review_markdown(review);
        std::cout << "Batch " << batch << ": " << review.failed.size() + review.to_look_at.size() + review.rest.size() << " cards, " << review.failed.size()
                  << " that don't load, " << review.to_look_at.size() << " to look at, written to " << out_file.generic_string() << '\n';
        for (const ReviewCard& card : review.failed) {
            std::cout << "  doesn't load: " << card.id << ": " << card.error << '\n';
        }
        return review.failed.empty() ? 0 : 1;
    }

    std::vector<std::string> translated_parts(const pokebot::CardDef& card, const nlohmann::json& overlay) {
        std::vector<std::string> out;
        const std::string label = card.id + " " + card.name;
        for (const char* list : {"attacks", "abilities"}) {
            if (overlay.contains(list)) {
                for (const auto& [name, fields] : overlay.at(list).items()) {
                    out.push_back(label + ": " + (std::string(list) == "attacks" ? "attack " : "ability ") + name);
                }
            }
        }
        for (const auto& [key, value] : overlay.items()) {
            if (key != "attacks" && key != "abilities") {
                out.push_back(label);
                break;
            }
        }
        return out;
    }

    int run_check_translations(pokebot::import::TcgdexClient& tcgdex, const nlohmann::json& corrections, const std::filesystem::path& generated_dir,
                               const std::filesystem::path& effects_dir) {
        using namespace pokebot;
        using namespace pokebot::import;
        const CardDB db = CardDB::load(generated_dir, effects_dir);
        std::vector<std::string> files;
        for (const std::filesystem::path& file : card_files(effects_dir)) {
            std::ifstream effects_in(file, std::ios::binary);
            if (nlohmann::json::parse(effects_in).value("source", "") != "translator") {
                files.push_back(file.stem().string());
            }
        }
        std::sort(files.begin(), files.end());
        int same = 0;
        int different = 0;
        int unread = 0;
        std::cout << "Hand-written cards, each attack, Ability and card text:\n";
        for (const std::string& id : files) {
            std::ifstream in(card_file(generated_dir, id), std::ios::binary);
            const CardDef card = nlohmann::json::parse(in).get<CardDef>();
            const CardTranslation translation = translate_card(card);
            CardDB translated_db;
            translated_db.add(merge_effects(nlohmann::json(card), translation.overlay).get<CardDef>());
            const auto differences = translation_differences(db.at(card.id), translated_db.at(card.id), translation.overlay);
            for (const std::string& part : translated_parts(card, translation.overlay)) {
                if (std::find(differences.begin(), differences.end(), part) != differences.end()) {
                    ++different;
                    std::cout << "  DIFFERENT  " << part << "\n    translated: " << translation.overlay.dump() << '\n';
                } else {
                    ++same;
                    std::cout << "  same       " << part << '\n';
                }
            }
            for (const auto& [part, why] : translation.unread) {
                ++unread;
                std::cout << "  not read   " << part << ": " << why << '\n';
            }
        }
        std::cout << same + different + unread << " hand-written texts: " << same << " the same, " << different << " different, " << unread << " not read\n";

        std::map<std::string, int> unread_shapes;
        std::map<std::string, int> blocking_shapes;
        int one_unread = 0;
        std::map<std::string, std::pair<int, int>> by_kind;
        std::set<std::string> seen;
        int cards = 0;
        int complete = 0;
        for (const std::string& code : tcgdex.set_codes()) {
            for (const nlohmann::json& tcgdex_card : tcgdex.set_cards(code)) {
                const std::string id = printing_id(code, tcgdex_card.value("localId", ""));
                const nlohmann::json corrected = apply_corrections(tcgdex_card, corrections);
                if (!standard_legal(corrected) || id.empty()) {
                    continue;
                }
                CardDef card;
                try {
                    card = convert_card(corrected, id).card;
                } catch (const std::exception&) {
                    continue;
                }
                if (!seen.insert(card_signature(card)).second) {
                    continue;
                }
                ++cards;
                const CardTranslation translation = translate_card(card);
                complete += translation.unread.empty() ? 1 : 0;
                const auto kind_of = [&](const std::string& part) {
                    if (const std::string prefix = card.id + " " + card.name + ": "; part.starts_with(prefix)) {
                        const std::string rest = part.substr(prefix.size());
                        return rest.substr(0, rest.find(' '));
                    }
                    return std::string(card.kind == CardKind::Energy ? "energy" : card.trainer_kind == TrainerKind::Stadium ? "stadium"
                                                                              : card.trainer_kind == TrainerKind::Tool      ? "tool"
                                                                                                                            : "trainer");
                };
                for (const std::string& part : translated_parts(card, translation.overlay)) {
                    ++by_kind[kind_of(part)].first;
                    ++by_kind[kind_of(part)].second;
                }
                for (const auto& [part, why] : translation.unread) {
                    ++by_kind[kind_of(part)].second;
                    ++unread_shapes[sentence_shape(why)];
                }
                if (translation.unread.size() == 1 && !std::filesystem::exists(card_file(effects_dir, card.id))) {
                    ++one_unread;
                    ++blocking_shapes[sentence_shape(translation.unread.front().second)];
                }
            }
        }
        std::cout << std::fixed << std::setprecision(1) << "\nStandard: " << cards << " distinct cards, " << complete << " with every text read (" << percent(static_cast<std::size_t>(complete), static_cast<std::size_t>(cards))
                  << "%, counting cards with no text)\n";
        for (const auto& [kind, counts] : by_kind) {
            std::cout << "  " << std::setw(8) << std::left << kind << std::right << std::setw(6) << counts.first << " of " << std::setw(5) << counts.second << " texts read ("
                      << percent(static_cast<std::size_t>(counts.first), static_cast<std::size_t>(counts.second)) << "%)\n";
        }
        const auto print_top = [](const std::map<std::string, int>& counts, std::size_t most) {
            std::vector<std::pair<int, std::string>> shapes;
            for (const auto& [shape, count] : counts) {
                shapes.emplace_back(count, shape);
            }
            std::sort(shapes.begin(), shapes.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
            for (std::size_t i = 0; i < shapes.size() && i < most; ++i) {
                std::cout << std::setw(6) << shapes[i].first << "  " << shapes[i].second << '\n';
            }
        };
        std::cout << "The sentences most often not read, by shape:\n";
        print_top(unread_shapes, 30);
        std::cout << "\n"
                  << one_unread << " cards without an effects file have exactly one text not read. The sentence that stops each, by shape:\n";
        print_top(blocking_shapes, 40);
        return different == 0 ? 0 : 1;
    }

    struct AuditItem {
        std::string part;
        std::string text;
        nlohmann::json effects;
    };

    std::vector<AuditItem> audit_items(const pokebot::CardDef& card, const nlohmann::json& overlay) {
        std::vector<AuditItem> out;
        const std::string label = card.id + " " + card.name;
        for (const pokebot::Attack& attack : card.attacks) {
            if (overlay.contains("attacks") && overlay.at("attacks").contains(attack.name)) {
                out.push_back({label + ": attack " + attack.name, attack.text, overlay.at("attacks").at(attack.name)});
            }
        }
        for (const pokebot::Ability& ability : card.abilities) {
            if (overlay.contains("abilities") && overlay.at("abilities").contains(ability.name)) {
                out.push_back({label + ": ability " + ability.name, ability.text, overlay.at("abilities").at(ability.name)});
            }
        }
        nlohmann::json own = overlay;
        own.erase("attacks");
        own.erase("abilities");
        if (!own.empty()) {
            out.push_back({label, card.text, own});
        }
        return out;
    }

    void effect_words(const nlohmann::json& value, std::set<std::string>& out) {
        if (value.is_array()) {
            for (const nlohmann::json& item : value) {
                effect_words(item, out);
            }
            return;
        }
        if (!value.is_object()) {
            return;
        }
        if (value.value("op", "") == "if" && value.contains("then") && value.at("then").is_array() &&
            std::any_of(value.at("then").begin(), value.at("then").end(), [](const nlohmann::json& block) { return block.is_object() && block.value("op", "") == "damage"; })) {
            out.insert("damage_inside_if");
        }
        for (const auto& [key, item] : value.items()) {
            out.insert(key);
            if (item.is_primitive()) {
                const std::string text = item.is_string() ? item.get<std::string>() : item.dump();
                out.insert(key + ":" + text);
                if (key == "op") {
                    out.insert(text);
                }
            } else {
                effect_words(item, out);
            }
        }
    }

    std::vector<std::string> split_list(const std::string& list) {
        std::vector<std::string> out;
        std::size_t from = 0;
        while (from <= list.size()) {
            const std::size_t comma = std::min(list.find(',', from), list.size());
            if (comma > from) {
                out.push_back(list.substr(from, comma - from));
            }
            from = comma + 1;
        }
        return out;
    }

    int run_audit(pokebot::import::TcgdexClient& tcgdex, const nlohmann::json& corrections, const std::filesystem::path& effects_dir, int count, std::uint64_t seed,
                  const std::vector<std::string>& using_words) {
        using namespace pokebot;
        using namespace pokebot::import;
        const Coverage coverage = standard_coverage(read_standard_sets(tcgdex), corrections, effects_dir);
        std::vector<AuditItem> items;
        for (const StandardCard& entry : coverage.cards) {
            if (entry.translated && entry.problems.empty()) {
                for (AuditItem& item : audit_items(entry.card, translate_card(entry.card).overlay)) {
                    std::set<std::string> words;
                    effect_words(item.effects, words);
                    if (using_words.empty() || std::any_of(using_words.begin(), using_words.end(), [&](const std::string& word) { return words.contains(word); })) {
                        items.push_back(std::move(item));
                    }
                }
            }
        }
        Rng rng(seed);
        const std::size_t sample = std::min(items.size(), static_cast<std::size_t>(count));
        for (std::size_t i = 0; i < sample; ++i) {
            std::swap(items[i], items[i + rng.below(static_cast<std::uint32_t>(items.size() - i))]);
        }
        std::cout << "\nAudit: " << sample << " of " << items.size() << " translated texts of Standard cards without an effects file";
        if (!using_words.empty()) {
            std::cout << " using";
            for (std::size_t i = 0; i < using_words.size(); ++i) {
                std::cout << (i == 0 ? " " : ", ") << using_words[i];
            }
        }
        std::cout << ", seed " << seed << '\n';
        for (std::size_t i = 0; i < sample; ++i) {
            std::cout << '\n'
                      << i + 1 << ". " << items[i].part << "\n   text:    " << items[i].text << "\n   effects: " << items[i].effects.dump() << '\n';
        }
        return 0;
    }

} // namespace

int main(int argc, char** argv) {
    using namespace pokebot;
    using namespace pokebot::import;

#ifdef _WIN32
    // Card names contain UTF-8 ("Poké Pad"); tell the Windows console to display it as UTF-8.
    SetConsoleOutputCP(CP_UTF8);
#endif

    TcgdexOptions options;
    const std::filesystem::path generated_dir = "data/cards/generated";
    const std::filesystem::path effects_dir = "data/cards/effects";
    const std::filesystem::path corrections_file = "data/cards/corrections.json";
    const std::filesystem::path archetypes_dir = "data/archetypes";
    std::vector<std::filesystem::path> decklists;
    bool standard = false;
    bool list_missing = false;
    bool commit = false;
    bool check_translations = false;
    bool card_text = false;
    bool decks = false;
    bool worklist = false;
    bool sets_mode = false;
    bool rotation = false;
    std::set<std::string> new_codes;
    std::optional<std::filesystem::path> review_file;
    std::vector<std::string> positional;
    std::optional<int> audit;
    std::optional<std::uint64_t> seed;
    std::vector<std::string> using_words;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--refresh") {
            options.refresh = true;
        } else if (arg == "--standard") {
            standard = true;
        } else if (arg == "--list-missing") {
            list_missing = true;
        } else if (arg == "--commit-translations") {
            commit = true;
        } else if (arg == "--check-translations") {
            check_translations = true;
        } else if (arg == "--card-text") {
            card_text = true;
        } else if (arg == "--decks") {
            decks = true;
        } else if (arg == "--sets") {
            sets_mode = true;
        } else if (arg == "--rotation") {
            rotation = true;
        } else if (arg == "--new" && i + 1 < argc) {
            for (const std::string& code : split_list(argv[++i])) {
                new_codes.insert(code);
            }
            if (new_codes.empty()) {
                print_usage();
                return 2;
            }
        } else if (arg == "--worklist") {
            worklist = true;
        } else if (arg == "--review" && i + 1 < argc) {
            review_file = argv[++i];
        } else if (arg == "--audit" && i + 1 < argc) {
            audit = read_number<int>(argv[++i]);
            if (!audit || *audit < 1) {
                print_usage();
                return 2;
            }
        } else if (arg == "--seed" && i + 1 < argc) {
            seed = read_number<std::uint64_t>(argv[++i]);
            if (!seed) {
                print_usage();
                return 2;
            }
        } else if (arg == "--using" && i + 1 < argc) {
            using_words = split_list(argv[++i]);
            if (using_words.empty()) {
                print_usage();
                return 2;
            }
        } else if (arg == "--offline") {
            options.offline = true;
        } else if (arg.starts_with("--")) {
            print_usage();
            return 2;
        } else {
            positional.push_back(arg);
        }
    }
    if (!card_text && !worklist && !review_file && !rotation) {
        for (const std::string& arg : positional) {
            add_decklists(arg, decklists);
        }
    }
    const int modes = (standard ? 1 : 0) + (check_translations ? 1 : 0) + (audit ? 1 : 0) + (card_text ? 1 : 0) + (worklist ? 1 : 0) + (review_file ? 1 : 0) +
                      (sets_mode ? 1 : 0) + (rotation ? 1 : 0);
    if (modes > 1 || (modes == 0) == decklists.empty() || ((list_missing || commit || !new_codes.empty()) && !standard) || (decks && (!card_text || !positional.empty())) || ((seed || !using_words.empty()) && !audit) ||
        ((worklist || review_file || sets_mode) && !positional.empty()) || (sets_mode && options.refresh)) {
        print_usage();
        return 2;
    }

    try {
        CurlProcessClient http;
        TcgdexClient tcgdex(http, options);
        std::ifstream corrections_in(corrections_file, std::ios::binary);
        if (!corrections_in) {
            throw std::runtime_error("cannot open " + corrections_file.string());
        }
        const nlohmann::json corrections = nlohmann::json::parse(corrections_in);
        if (standard) {
            const std::vector<std::string> codes = tcgdex.set_codes();
            for (const std::string& code : new_codes) {
                if (std::find(codes.begin(), codes.end(), code) == codes.end()) {
                    throw std::runtime_error("--new " + code + ": the set isn't in " + options.sets_file.string());
                }
            }
            return run_standard(tcgdex, corrections, generated_dir, effects_dir, list_missing, commit, new_codes);
        }
        if (sets_mode) {
            return run_sets(http, options, corrections);
        }
        if (rotation) {
            std::vector<std::filesystem::path> folders = {"data/decks", archetypes_dir};
            folders.insert(folders.end(), positional.begin(), positional.end());
            return run_rotation(tcgdex, corrections, generated_dir, effects_dir, folders);
        }
        if (check_translations) {
            return run_check_translations(tcgdex, corrections, generated_dir, effects_dir);
        }
        if (card_text) {
            if (decks) {
                return run_card_text(generated_dir, effects_dir, deck_card_ids({"data/decks", archetypes_dir}), true);
            }
            return run_card_text(generated_dir, effects_dir, positional, false);
        }
        if (review_file) {
            return run_review(generated_dir, effects_dir, *review_file);
        }
        if (worklist) {
            return run_worklist(generated_dir, effects_dir, {"data/decks", archetypes_dir});
        }
        if (audit) {
            return run_audit(tcgdex, corrections, effects_dir, *audit, seed.value_or(1), using_words);
        }

        DeckImporter importer(tcgdex, corrections, CardPlaces{generated_dir, effects_dir});

        for (const auto& path : decklists) {
            std::cout << path.string() << '\n';
            for (const ImportedCard& card : importer.add(load_decklist(path))) {
                if (!card.name.empty()) {
                    std::cout << "  ok    " << card.label << "  " << card.name << '\n';
                }
                if (!card.decklist_name.empty()) {
                    std::cout << "        warning: decklist says \"" << card.decklist_name << "\"\n";
                }
                if (!card.error.empty()) {
                    std::cout << "  FAIL  " << card.label << "  " << card.error << '\n';
                }
            }
        }

        if (!importer.review().empty()) {
            std::cout << "\nNeeds review:\n";
            for (const auto& [card_label, notes] : importer.review()) {
                for (const auto& note : notes) {
                    std::cout << "  " << card_label << ": " << note << '\n';
                }
            }
        }

        std::cout << '\n'
                  << importer.distinct() << " distinct cards, " << tcgdex.network_requests() << " network requests, " << importer.failures()
                  << " failures, " << importer.name_mismatches() << " name mismatches\n";

        importer.finish();
        std::cout << importer.links().size() << " printings use the effects of a reprint with the same rules\n";
        const StoredTranslations& stored = importer.translations();
        std::cout << stored.cards.size() << " cards without effects have a translation, " << stored.complete << " of them with every text read\n";
        for (const std::string& problem : stored.problems) {
            std::cout << "  " << problem << '\n';
        }

        // Load everything back exactly as the engine will, merging effects files.
        const CardDB db = CardDB::load(generated_dir, effects_dir);
        const auto missing = db.missing_effects();
        std::cout << db.size() << " cards load cleanly; " << missing.size() << " attacks/abilities/cards still need effects\n";

        std::cout << "\nDecks:\n";
        for (const auto& path : decklists) {
            const Readiness readiness = importer.readiness(load_decklist(path), db);
            std::cout << "  " << path.string() << ": " << readiness.ready << " of " << readiness.cards << " cards ready, " << readiness.translated
                      << " of them by translation\n";
            for (const auto& line : readiness.lines) {
                std::cout << "    " << line << '\n';
            }
            if (path.parent_path().filename() == "decks" && !std::filesystem::exists(archetypes_dir / path.stem())) {
                std::cout << "    no archetype folder " << (archetypes_dir / path.stem()).string() << ": agents can't recognise this deck as an opponent\n";
            }
        }

        // Check every deck against the deck-building rules.
        std::cout << "\nDeck legality:\n";
        int illegal_decks = 0;
        for (const auto& path : decklists) {
            const DeckValidation validation = validate_deck(load_decklist(path), db);
            if (validation.legal()) {
                std::cout << "  legal    " << path.string() << '\n';
            } else {
                ++illegal_decks;
                std::cout << "  ILLEGAL  " << path.string() << '\n';
                for (const auto& problem : validation.problems) {
                    std::cout << "           - " << problem << '\n';
                }
            }
        }

        return (importer.failures() == 0 && illegal_decks == 0) ? 0 : 1;
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
