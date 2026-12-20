#include "SearchServer.h"

#include <gtest/gtest.h>

namespace {
std::vector<std::string> capitalDocuments() {
    return {
        "london is the capital of great britain",
        "paris is the capital of france",
        "berlin is the capital of germany",
        "rome is the capital of italy",
        "madrid is the capital of spain",
        "lisboa is the capital of portugal",
        "bern is the capital of switzerland",
        "moscow is the capital of russia",
        "kiev is the capital of ukraine",
        "minsk is the capital of belarus",
        "astana is the capital of kazakhstan",
        "beijing is the capital of china",
        "tokyo is the capital of japan",
        "bangkok is the capital of thailand",
        "welcome to moscow the capital of russia the third rome",
        "amsterdam is the capital of netherlands",
        "helsinki is the capital of finland",
        "oslo is the capital of norway",
        "stockholm is the capital ofsweden",
        "riga is the capital of latvia",
        "tallinn is the capital of estonia",
        "warsaw is the capital of poland"
    };
}
}

TEST(SearchServerTest, ChecksBothSpellingsOfTheCapitalQuery) {
    InvertedIndex index;
    index.UpdateDocumentBase(capitalDocuments());
    SearchServer server(index);

    // Page 17 prints "ofrussia" as a single word.
    const auto results = server.search({"moscow is the capital ofrussia", "moscow is the capital of russia"});
    ASSERT_EQ(results.size(), 2U);
    EXPECT_TRUE(results[0].empty());
    ASSERT_EQ(results[1].size(), 1U);
    EXPECT_EQ(results[1][0].doc_id, 7U);
    EXPECT_FLOAT_EQ(results[1][0].rank, 1.0F);
}

TEST(SearchServerTest, LimitsCapitalResultsToFiveFullMatches) {
    InvertedIndex index;
    index.UpdateDocumentBase(capitalDocuments());
    SearchServer server(index);
    std::vector<std::size_t> totals;
    const auto results = server.search({"the capital"}, totals);

    EXPECT_EQ(totals, (std::vector<std::size_t>{22}));
    ASSERT_EQ(results.size(), 1U);
    const std::vector<RelativeIndex> expected{
        {14, 1.0F}, {0, 2.0F / 3.0F}, {1, 2.0F / 3.0F}, {2, 2.0F / 3.0F}, {3, 2.0F / 3.0F}
    };
    ASSERT_EQ(results[0].size(), expected.size());
    for (std::size_t position = 0; position < expected.size(); ++position) {
        EXPECT_EQ(results[0][position].doc_id, expected[position].doc_id);
        EXPECT_FLOAT_EQ(results[0][position].rank, expected[position].rank);
    }
}

TEST(SearchServerTest, RanksMilkAndWaterFromSpecification) {
    InvertedIndex index;
    index.UpdateDocumentBase({"milk milk milk milk water water water", "milk water water",
                              "milk milk milk milk milk water water water water water",
                              "americano cappuccino"});
    SearchServer server(index);
    const auto results = server.search({"milk water", "sugar"});
    ASSERT_EQ(results.size(), 2U);
    ASSERT_EQ(results[0].size(), 3U);
    EXPECT_EQ(results[0][0].doc_id, 2U);
    EXPECT_FLOAT_EQ(results[0][0].rank, 1.0F);
    EXPECT_EQ(results[0][1].doc_id, 0U);
    EXPECT_FLOAT_EQ(results[0][1].rank, 0.7F);
    EXPECT_EQ(results[0][2].doc_id, 1U);
    EXPECT_FLOAT_EQ(results[0][2].rank, 0.3F);
    EXPECT_TRUE(results[1].empty());
}

TEST(SearchServerTest, RequiresAllWordsEvenWhenPartialMatchesScoreHigher) {
    InvertedIndex index;
    index.UpdateDocumentBase({"moscow is the capital of russia", "london is the capital of britain",
                              "welcome to moscow the capital of russia the third rome",
                              "moscow moscow moscow moscow moscow moscow moscow"});
    SearchServer server(index);
    EXPECT_EQ(server.search({"moscow is the capital of russia", "moscow london"}),
              (std::vector<std::vector<RelativeIndex>>{{{0, 1.0F}}, {}}));
}

TEST(SearchServerTest, HandlesEmptyQueriesAndUnknownWords) {
    InvertedIndex index;
    index.UpdateDocumentBase({"water"});
    SearchServer server(index);
    std::vector<std::size_t> totals;
    EXPECT_TRUE(server.search({}).empty());
    EXPECT_EQ(server.search({"", " \t ", "water sugar"}, totals),
              (std::vector<std::vector<RelativeIndex>>{{}, {}, {}}));
    EXPECT_EQ(totals, (std::vector<std::size_t>{0, 0, 0}));
}

TEST(SearchServerTest, CountsEachQueryWordOnce) {
    InvertedIndex index;
    index.UpdateDocumentBase({"milk milk water", "milk water water water"});
    SearchServer server(index);
    EXPECT_EQ(server.search({"water milk milk water"}),
              (std::vector<std::vector<RelativeIndex>>{{{1, 1.0F}, {0, 0.75F}}}));
}

TEST(SearchServerTest, LimitsTopFiveAndReportsTotalWithStableTies) {
    InvertedIndex index;
    index.UpdateDocumentBase({"capital city", "capital city", "capital city city", "capital city",
                              "capital city", "capital city", "capital city", "capital"});
    SearchServer server(index);
    std::vector<std::size_t> totals;
    const auto results = server.search({"capital city"}, totals);
    ASSERT_EQ(results.size(), 1U);
    const std::vector<std::size_t> expectedIds{2, 0, 1, 3, 4};
    ASSERT_EQ(results[0].size(), expectedIds.size());
    EXPECT_FLOAT_EQ(results[0][0].rank, 1.0F);
    for (std::size_t position = 0; position < expectedIds.size(); ++position) {
        EXPECT_EQ(results[0][position].doc_id, expectedIds[position]);
    }
    for (std::size_t position = 1; position < expectedIds.size(); ++position) {
        EXPECT_FLOAT_EQ(results[0][position].rank, 2.0F / 3.0F);
    }
    EXPECT_EQ(totals, (std::vector<std::size_t>{7}));
}

TEST(SearchServerTest, AppliesCustomLimitAndSeesReindexing) {
    InvertedIndex index;
    SearchServer server(index, 1);
    index.UpdateDocumentBase({"water", "", "water water"});
    std::vector<std::size_t> totals;
    EXPECT_EQ(server.search({"water"}, totals), (std::vector<std::vector<RelativeIndex>>{{{2, 1.0F}}}));
    EXPECT_EQ(totals, (std::vector<std::size_t>{2}));
    index.UpdateDocumentBase({"water"});
    EXPECT_EQ(server.search({"water"}), (std::vector<std::vector<RelativeIndex>>{{{0, 1.0F}}}));
}
