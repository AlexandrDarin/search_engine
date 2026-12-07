#include "ConverterJSON.h"
#include "InvertedIndex.h"
#include "SearchServer.h"

#include <cstdlib>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

int main() {
    try {
        ConverterJSON converter;
        converter.putAnswers({});
        const auto engineName = converter.getEngineName();
        std::cout << "Starting " << engineName << std::endl;
        const auto limit = converter.GetResponsesLimit();
        auto documents = converter.GetTextDocuments();
        if (!documents.empty() &&
            documents.size() - 1 > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            throw std::runtime_error("too many documents for answers.json");
        }

        InvertedIndex index;
        index.UpdateDocumentBase(std::move(documents));
        SearchServer server(index, static_cast<std::size_t>(limit));
        std::vector<std::size_t> totalMatches;
        const auto results = server.search(converter.GetRequests(), totalMatches);

        std::vector<std::vector<std::pair<int, float>>> answers;
        answers.reserve(results.size());
        for (std::size_t requestId = 0; requestId < results.size(); ++requestId) {
            auto& answer = answers.emplace_back();
            for (const auto& hit : results[requestId]) {
                answer.emplace_back(static_cast<int>(hit.doc_id), hit.rank);
            }
            std::cout << "Request " << requestId + 1 << ": " << totalMatches[requestId]
                      << " found, " << answer.size() << " returned\n";
        }
        converter.putAnswers(std::move(answers));
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
