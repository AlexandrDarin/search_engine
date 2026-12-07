#pragma once

#include "InvertedIndex.h"

struct RelativeIndex {
    std::size_t doc_id;
    float rank;

    bool operator==(const RelativeIndex& other) const {
        return doc_id == other.doc_id && rank == other.rank;
    }
};

class SearchServer {
public:
    SearchServer(InvertedIndex& index);
    SearchServer(InvertedIndex& index, std::size_t responsesLimit);

    std::vector<std::vector<RelativeIndex>> search(const std::vector<std::string>& queries);
    std::vector<std::vector<RelativeIndex>> search(const std::vector<std::string>& queries,
                                                   std::vector<std::size_t>& totalMatches);

private:
    InvertedIndex& index;
    std::size_t responsesLimit;
};
