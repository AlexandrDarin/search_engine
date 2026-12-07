#include "InvertedIndex.h"

#include <gtest/gtest.h>

TEST(InvertedIndexTest, IndexesLondonAndBigBenFromSpecification) {
    InvertedIndex index;
    index.UpdateDocumentBase({"london is the capital of great britain",
                              "big ben is the nickname for the great bell of the striking clock"});
    EXPECT_EQ(index.GetWordCount("london"), (std::vector<Entry>{{0, 1}}));
    EXPECT_EQ(index.GetWordCount("the"), (std::vector<Entry>{{0, 1}, {1, 3}}));
}

TEST(InvertedIndexTest, CountsRepeatedWordsInSeveralDocuments) {
    InvertedIndex index;
    index.UpdateDocumentBase({"milk milk milk milk water water", "milk water water",
                              "milk milk milk milk milk water water water water water",
                              "americano cappuccino"});
    EXPECT_EQ(index.GetWordCount("milk"), (std::vector<Entry>{{0, 4}, {1, 1}, {2, 5}}));
    EXPECT_EQ(index.GetWordCount("water"), (std::vector<Entry>{{0, 2}, {1, 2}, {2, 5}}));
    EXPECT_EQ(index.GetWordCount("cappuccino"), (std::vector<Entry>{{3, 1}}));
}

TEST(InvertedIndexTest, ReturnsEmptyForMissingAndPartialWords) {
    InvertedIndex index;
    index.UpdateDocumentBase({"abcdefghijkl", "statement"});
    EXPECT_TRUE(index.GetWordCount("m").empty());
    EXPECT_EQ(index.GetWordCount("statement"), (std::vector<Entry>{{1, 1}}));
}

TEST(InvertedIndexTest, ReplacesDocumentsAndClearsOldCounts) {
    InvertedIndex index;
    index.UpdateDocumentBase({"milk milk", "water"});
    index.UpdateDocumentBase({"", "milk"});
    EXPECT_EQ(index.GetWordCount("milk"), (std::vector<Entry>{{1, 1}}));
    EXPECT_TRUE(index.GetWordCount("water").empty());
    index.UpdateDocumentBase({});
    EXPECT_TRUE(index.GetWordCount("milk").empty());
}

TEST(InvertedIndexTest, IndexesMaximumWordLengthAndDocumentSize) {
    const std::string word(100, 'a');
    const std::string anotherWord(100, 'b');
    std::string document;
    for (int position = 0; position < 999; ++position) {
        document += word + ' ';
    }
    document += anotherWord;
    InvertedIndex index;
    index.UpdateDocumentBase({"", document, word});
    EXPECT_EQ(index.GetWordCount(word), (std::vector<Entry>{{1, 999}, {2, 1}}));
    EXPECT_EQ(index.GetWordCount(anotherWord), (std::vector<Entry>{{1, 1}}));
    EXPECT_TRUE(index.GetWordCount(word.substr(1)).empty());
}

TEST(InvertedIndexTest, MergesParallelCountsInDocumentOrder) {
    std::vector<std::string> documents;
    std::vector<Entry> expected;
    for (std::size_t docId = 0; docId < 64; ++docId) {
        const auto count = docId % 7 + 1;
        auto& document = documents.emplace_back();
        for (std::size_t occurrence = 0; occurrence < count; ++occurrence) {
            document += "water\n\t";
        }
        expected.push_back({docId, count});
    }

    InvertedIndex index;
    for (int attempt = 0; attempt < 3; ++attempt) {
        index.UpdateDocumentBase(documents);
        EXPECT_EQ(index.GetWordCount("water"), expected);
    }
}
