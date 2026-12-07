#include "SearchServer.h"

#include <algorithm>
#include <numeric>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
struct WordMatches {
    std::vector<Entry> entries;
    std::size_t frequency;
};

std::vector<Entry> findMatches(InvertedIndex& index, const std::string& query) {
    std::istringstream input(query);
    std::set<std::string> words;
    for (std::string word; input >> word;) {
        words.insert(word);
    }
    if (words.empty()) {
        return {};
    }

    std::vector<WordMatches> matches;
    for (const auto& word : words) {
        auto entries = index.GetWordCount(word);
        if (entries.empty()) {
            return {};
        }
        const auto frequency = std::accumulate(entries.begin(), entries.end(), std::size_t{0},
            [](std::size_t sum, const Entry& entry) { return sum + entry.count; });
        matches.push_back({std::move(entries), frequency});
    }
    std::stable_sort(matches.begin(), matches.end(),
        [](const WordMatches& left, const WordMatches& right) {
            return left.frequency < right.frequency;
        });

    auto candidates = std::move(matches.front().entries);
    for (std::size_t wordIndex = 1; wordIndex < matches.size() && !candidates.empty(); ++wordIndex) {
        const auto& entries = matches[wordIndex].entries;
        auto candidate = candidates.begin();
        auto entry = entries.begin();
        auto output = candidates.begin();

        // Intersect two lists sorted by document ID and add counts in place.
        while (candidate != candidates.end() && entry != entries.end()) {
            if (candidate->doc_id < entry->doc_id) {
                ++candidate;
            } else if (entry->doc_id < candidate->doc_id) {
                ++entry;
            } else {
                *output++ = {candidate->doc_id, candidate->count + entry->count};
                ++candidate;
                ++entry;
            }
        }
        candidates.erase(output, candidates.end());
    }
    return candidates;
}
}

SearchServer::SearchServer(InvertedIndex& index) : SearchServer(index, 5) {}

SearchServer::SearchServer(InvertedIndex& index, std::size_t responsesLimit)
    : index(index), responsesLimit(responsesLimit) {
    if (responsesLimit == 0) {
        throw std::invalid_argument("responses limit must be positive");
    }
}

std::vector<std::vector<RelativeIndex>> SearchServer::search(const std::vector<std::string>& queries) {
    std::vector<std::size_t> totalMatches;
    return search(queries, totalMatches);
}

std::vector<std::vector<RelativeIndex>> SearchServer::search(const std::vector<std::string>& queries,
                                                            std::vector<std::size_t>& totalMatches) {
    std::vector<std::vector<RelativeIndex>> results;
    std::vector<std::size_t> totals;
    results.reserve(queries.size());
    totals.reserve(queries.size());
    for (const auto& query : queries) {
        auto candidates = findMatches(index, query);
        totals.push_back(candidates.size());
        auto& result = results.emplace_back();
        if (candidates.empty()) {
            continue;
        }
        std::sort(candidates.begin(), candidates.end(), [](const Entry& left, const Entry& right) {
            if (left.count != right.count) {
                return left.count > right.count;
            }
            return left.doc_id < right.doc_id;
        });
        const auto maxCount = static_cast<float>(candidates.front().count);
        const auto limit = std::min(responsesLimit, candidates.size());
        result.reserve(limit);
        for (std::size_t position = 0; position < limit; ++position) {
            const auto& candidate = candidates[position];
            result.push_back({candidate.doc_id, static_cast<float>(candidate.count) / maxCount});
        }
    }
    totalMatches = std::move(totals);
    return results;
}
