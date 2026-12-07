#include "InvertedIndex.h"

#include <exception>
#include <sstream>
#include <thread>
#include <utility>

void InvertedIndex::UpdateDocumentBase(std::vector<std::string> inputDocs) {
    std::vector<std::map<std::string, std::size_t>> documentCounts(inputDocs.size());
    std::vector<std::exception_ptr> errors(inputDocs.size());
    std::vector<std::thread> workers;
    workers.reserve(inputDocs.size());

    try {
        for (std::size_t docId = 0; docId < inputDocs.size(); ++docId) {
            workers.emplace_back([&, docId] {
                try {
                    std::istringstream document(inputDocs[docId]);
                    auto& counts = documentCounts[docId];
                    for (std::string word; document >> word;) {
                        ++counts[word];
                    }
                } catch (...) {
                    errors[docId] = std::current_exception();
                }
            });
        }
    } catch (...) {
        for (auto& worker : workers) {
            worker.join();
        }
        throw;
    }

    for (auto& worker : workers) {
        worker.join();
    }

    // Merge in document order so each word's entries are sorted by ID.
    std::map<std::string, std::vector<Entry>> dictionary;
    for (std::size_t docId = 0; docId < inputDocs.size(); ++docId) {
        if (errors[docId]) {
            std::rethrow_exception(errors[docId]);
        }
        for (const auto& [word, count] : documentCounts[docId]) {
            dictionary[word].push_back({docId, count});
        }
    }
    docs = std::move(inputDocs);
    freq_dictionary.swap(dictionary);
}

std::vector<Entry> InvertedIndex::GetWordCount(const std::string& word) {
    const auto found = freq_dictionary.find(word);
    if (found == freq_dictionary.end()) {
        return {};
    }
    return found->second;
}
