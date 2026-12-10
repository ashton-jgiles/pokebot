#include "review.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <exception>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

#include <nlohmann/json.hpp>

#include "cards/db/card_db.hpp"
#include "engine/shared/rng.hpp"

namespace pokebot::import {

    namespace {

        using nlohmann::json;

        std::string trimmed(const std::string& line) {
            const auto first = line.find_first_not_of(" \t\r");
            if (first == std::string::npos) {
                return "";
            }
            return line.substr(first, line.find_last_not_of(" \t\r") - first + 1);
        }

        std::uint64_t batch_seed(const std::string& batch) {
            std::uint64_t seed = 0;
            std::from_chars(batch.data(), batch.data() + batch.size(), seed);
            return seed;
        }

        bool compared(const TextCheck& check) {
            return check.result != "not written" && !check.real.empty();
        }

        ReviewCard review_card(const std::string& id, const std::filesystem::path& generated_dir, const std::filesystem::path& effects_dir) {
            ReviewCard out;
            out.id = id;
            const std::filesystem::path generated_file = generated_dir / (id + ".json");
            const std::filesystem::path effects_file = effects_dir / (id + ".json");
            if (!std::filesystem::exists(generated_file)) {
                out.error = "not a card in the pool";
                return out;
            }
            try {
                const json card = card_with_effects(generated_file, effects_dir);
                out.name = card.value("name", "");
                if (!std::filesystem::exists(effects_file)) {
                    out.error = "no effects file";
                    return out;
                }
                {
                    std::ifstream in(effects_file, std::ios::binary);
                    out.note = json::parse(in).value("note", "");
                }
                CardDB one;
                one.add(card.get<CardDef>());
                const CardDef& loaded = one.at(id);
                out.missing = readiness_gaps(loaded);
                out.checks = check_card_text(loaded);
            } catch (const std::exception& e) {
                out.error = e.what();
                return out;
            }
            if (std::any_of(out.checks.begin(), out.checks.end(), [](const TextCheck& check) { return !check.facts.empty(); })) {
                out.reasons.emplace_back("the facts disagree");
            }
            if (!out.note.empty()) {
                out.reasons.emplace_back("it has a note");
            }
            if (!out.missing.empty()) {
                out.reasons.emplace_back("parts are still missing");
            }
            return out;
        }

        void write_card(std::ostringstream& out, const ReviewCard& card) {
            out << "### " << card.id << ' ' << card.name << "\n\n";
            if (!card.reasons.empty()) {
                out << "Why:";
                for (std::size_t i = 0; i < card.reasons.size(); ++i) {
                    out << (i == 0 ? " " : "; ") << card.reasons[i];
                }
                out << ".\n\n";
            }
            if (!card.note.empty()) {
                out << "Note: " << card.note << "\n\n";
            }
            for (const std::string& missing : card.missing) {
                out << "Still missing: " << missing << "\n\n";
            }
            for (const TextCheck& check : card.checks) {
                const std::string part = check.label.size() > card.id.size() + card.name.size() + 3 ? check.label.substr(card.id.size() + card.name.size() + 3) : "card";
                out << "**" << part << "**, round trip: " << check.result << (check.why.empty() ? "" : " (" + check.why + ")") << "\n\n";
                out << "- Real: " << check.real << '\n';
                out << "- Written: " << check.written << '\n';
                for (const std::string& fact : check.facts) {
                    out << "- Facts: " << fact << '\n';
                }
                if (check.same_wording) {
                    out << "- Wording: the same\n";
                }
                out << '\n';
            }
        }

    } // namespace

    std::vector<std::string> read_batch(const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            throw std::runtime_error("cannot open " + file.string());
        }
        std::vector<std::string> ids;
        std::set<std::string> seen;
        for (std::string line; std::getline(in, line);) {
            const std::string id = trimmed(line);
            if (id.empty()) {
                continue;
            }
            if (!seen.insert(id).second) {
                throw std::runtime_error(file.filename().string() + ": " + id + " is in the batch twice");
            }
            ids.push_back(id);
        }
        if (ids.empty()) {
            throw std::runtime_error(file.filename().string() + ": no cards");
        }
        return ids;
    }

    Review build_review(const std::string& batch, const std::vector<std::string>& ids, const std::filesystem::path& generated_dir,
                        const std::filesystem::path& effects_dir) {
        Review out;
        out.batch = batch;
        std::vector<ReviewCard> cards;
        for (const std::string& id : ids) {
            cards.push_back(review_card(id, generated_dir, effects_dir));
        }
        std::size_t flagged = 0;
        std::vector<std::size_t> others;
        for (std::size_t i = 0; i < cards.size(); ++i) {
            if (!cards[i].error.empty()) {
                continue;
            }
            if (cards[i].reasons.empty()) {
                others.push_back(i);
            } else {
                ++flagged;
            }
        }
        const std::size_t target = std::max<std::size_t>(10, (ids.size() + 4) / 5);
        const std::size_t chosen = std::min(others.size(), target > flagged ? target - flagged : 0);
        Rng rng(batch_seed(batch));
        for (std::size_t i = 0; i < chosen; ++i) {
            std::swap(others[i], others[i + rng.below(static_cast<std::uint32_t>(others.size() - i))]);
            cards[others[i]].reasons.emplace_back("chosen at random");
        }
        for (ReviewCard& card : cards) {
            if (!card.error.empty()) {
                out.failed.push_back(std::move(card));
            } else if (!card.reasons.empty()) {
                out.to_look_at.push_back(std::move(card));
            } else {
                out.rest.push_back(std::move(card));
            }
        }
        return out;
    }

    std::string review_markdown(const Review& review) {
        const std::size_t loaded = review.to_look_at.size() + review.rest.size();
        std::map<std::string, int> results;
        int parts = 0;
        int checked = 0;
        int facts_agree = 0;
        int same_words = 0;
        for (const auto* list : {&review.to_look_at, &review.rest}) {
            for (const ReviewCard& card : *list) {
                for (const TextCheck& check : card.checks) {
                    ++parts;
                    ++results[check.result];
                    if (compared(check)) {
                        ++checked;
                        facts_agree += check.facts.empty() ? 1 : 0;
                        same_words += check.same_wording ? 1 : 0;
                    }
                }
            }
        }
        std::ostringstream out;
        out << "# Batch " << review.batch << "\n\n";
        out << loaded + review.failed.size() << " cards, " << review.failed.size() << " that don't load; " << parts << " parts.";
        out << " Round trip:";
        bool first = true;
        for (const char* result : {"same", "different", "not read", "doesn't load", "not written"}) {
            if (const auto found = results.find(result); found != results.end()) {
                out << (first ? " " : ", ") << found->second << ' ' << result;
                first = false;
            }
        }
        out << (first ? " none" : "") << ". Of " << checked << " parts beside their real text, the facts agree on " << facts_agree << " and the words are the same on "
            << same_words << ".\n\n";
        if (!review.failed.empty()) {
            out << "## Cards that don't load (" << review.failed.size() << ")\n\n";
            for (const ReviewCard& card : review.failed) {
                out << "- **" << card.id << (card.name.empty() ? "" : " " + card.name) << "**: " << card.error << '\n';
            }
            out << '\n';
        }
        out << "## To look at (" << review.to_look_at.size() << " of " << loaded << ")\n\n";
        for (const ReviewCard& card : review.to_look_at) {
            write_card(out, card);
        }
        out << "## The rest (" << review.rest.size() << ")\n\n";
        for (const ReviewCard& card : review.rest) {
            write_card(out, card);
        }
        return out.str();
    }

} // namespace pokebot::import
