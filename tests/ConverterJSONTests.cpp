#include "ConverterJSON.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace {
using Json = nlohmann::json;

class ConverterJSONTest : public testing::Test {
protected:
    void SetUp() override {
        const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto parent = std::filesystem::temp_directory_path();
        for (std::size_t attempt = 0;; ++attempt) {
            root = parent / ("SearchEngineTest-" + std::to_string(timestamp) + "-" +
                             std::to_string(attempt));
            if (std::filesystem::create_directory(root)) {
                break;
            }
        }
        std::filesystem::create_directory(root / "resources");
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove_all(root, error);
    }

    void writeFile(const std::filesystem::path& path, const std::string& contents) const {
        std::ofstream output(root / path, std::ios::binary);
        output << contents;
        output.close();
        ASSERT_TRUE(output) << path;
    }

    void writeConfig(Json settings, Json files = Json::array()) const {
        const Json config{{"config", std::move(settings)}, {"files", std::move(files)}};
        writeFile("config.json", config.dump());
    }

    std::filesystem::path root;
};

TEST_F(ConverterJSONTest, ReadsNameAndConfiguredLimit) {
    writeConfig({{"name", "Portal Search"}, {"version", "0.1"}, {"max_responses", 3}});
    ConverterJSON converter(root);
    EXPECT_EQ(converter.getEngineName(), "Portal Search");
    EXPECT_EQ(converter.GetResponsesLimit(), 3);
}

TEST_F(ConverterJSONTest, DefaultsToFiveResponses) {
    writeConfig({{"name", "Portal Search"}, {"version", "0.1"}});
    EXPECT_EQ(ConverterJSON(root).GetResponsesLimit(), 5);
}

TEST_F(ConverterJSONTest, UsesOneConfigurationPerIndexingPass) {
    writeConfig({{"name", "Portal Search"}, {"version", "0.1"}});
    ConverterJSON initial(root);
    EXPECT_EQ(initial.getUpdateInterval(), std::chrono::seconds{0});
    writeConfig({{"name", "Portal Search"}, {"version", "0.1"},
                 {"update_interval", 2}, {"max_responses", 1}});
    EXPECT_EQ(initial.GetResponsesLimit(), 5);
    ConverterJSON updated(root);
    EXPECT_EQ(updated.getUpdateInterval(), std::chrono::seconds{2});
    EXPECT_EQ(updated.GetResponsesLimit(), 1);
    writeConfig({{"name", "Portal Search"}, {"version", "0.1"}, {"update_interval", 0}});
    EXPECT_EQ(ConverterJSON(root).getUpdateInterval(), std::chrono::seconds{0});
}

TEST_F(ConverterJSONTest, RejectsInvalidUpdateIntervals) {
    const std::vector<Json> intervals{-1, 0.5, "1", false, nullptr, 18446744073709551615ULL};
    for (const auto& interval : intervals) {
        writeConfig({{"name", "Portal Search"}, {"version", "0.1"}, {"update_interval", interval}});
        EXPECT_THROW(ConverterJSON(root).getUpdateInterval(), std::runtime_error);
    }
}

TEST_F(ConverterJSONTest, RejectsMissingOrInvalidNames) {
    writeConfig({{"version", "0.1"}});
    EXPECT_THROW(ConverterJSON(root).getEngineName(), std::runtime_error);
    const std::vector<Json> names{"", " \t", 12, nullptr};
    for (const auto& name : names) {
        writeConfig({{"name", name}, {"version", "0.1"}});
        EXPECT_THROW(ConverterJSON(root).getEngineName(), std::runtime_error);
    }
}

TEST_F(ConverterJSONTest, RejectsInvalidResponseLimits) {
    const std::vector<Json> invalidLimits{0, -1, 1.5, "5", 18446744073709551615ULL};
    for (const auto& limit : invalidLimits) {
        writeConfig({{"name", "Portal Search"}, {"version", "0.1"}, {"max_responses", limit}});
        EXPECT_THROW(ConverterJSON(root).GetResponsesLimit(), std::runtime_error);
    }
}

TEST_F(ConverterJSONTest, ReadsDocumentsWithoutShiftingMissingIds) {
    writeConfig({{"name", "Portal Search"}, {"version", "0.1"}},
                {"resources/first.txt", "resources/missing.txt", "resources/last.txt"});
    writeFile("resources/first.txt", "first document\nsecond line");
    writeFile("resources/last.txt", "last document");
    testing::internal::CaptureStderr();
    const auto documents = ConverterJSON(root).GetTextDocuments();
    const auto error = testing::internal::GetCapturedStderr();
    EXPECT_EQ(documents, (std::vector<std::string>{"first document\nsecond line", "", "last document"}));
    EXPECT_NE(error.find("resources/missing.txt"), std::string::npos);
}

TEST_F(ConverterJSONTest, ReadsRequestsInOrder) {
    writeFile("requests.json", R"({"requests":["milk water","sugar"]})");
    EXPECT_EQ(ConverterJSON(root).GetRequests(), (std::vector<std::string>{"milk water", "sugar"}));
}

TEST_F(ConverterJSONTest, ChecksRequestCountAndWordLimits) {
    std::vector<std::string> requests(1000, "one two three four five six seven eight nine ten");
    writeFile("requests.json", Json{{"requests", requests}}.dump());
    EXPECT_EQ(ConverterJSON(root).GetRequests(), requests);
    requests.push_back("extra");
    writeFile("requests.json", Json{{"requests", requests}}.dump());
    EXPECT_THROW(ConverterJSON(root).GetRequests(), std::runtime_error);
}

TEST_F(ConverterJSONTest, ReportsPositionOfInvalidRequest) {
    for (const auto* query : {"", "   ", "Milk", "a1", "a,b", "a b c d e f g h i j k"}) {
        writeFile("requests.json", Json{{"requests", {"milk  water", query}}}.dump());
        try {
            ConverterJSON(root).GetRequests();
            FAIL() << "Accepted invalid request: " << query;
        } catch (const std::runtime_error& error) {
            EXPECT_EQ(std::string(error.what()).find("requests.json: request 2 "), 0U);
        }
    }
}

TEST_F(ConverterJSONTest, AcceptsAnEmptyRequestsArray) {
    writeFile("requests.json", R"({"requests":[]})");
    EXPECT_TRUE(ConverterJSON(root).GetRequests().empty());
}

TEST_F(ConverterJSONTest, RejectsInvalidRequestsArrays) {
    for (const auto* contents : {"{}", R"({"requests":"milk"})", R"({"requests":["milk",4]})"}) {
        writeFile("requests.json", contents);
        try {
            ConverterJSON(root).GetRequests();
            FAIL() << "Expected an exception";
        } catch (const std::runtime_error& error) {
            EXPECT_EQ(std::string(error.what()).find("requests.json: 'requests'"), 0U);
        }
    }
}

TEST_F(ConverterJSONTest, ReportsMissingConfig) {
    try {
        ConverterJSON(root).GetTextDocuments();
        FAIL() << "Expected an exception";
    } catch (const std::runtime_error& error) {
        EXPECT_STREQ(error.what(), "config file is missing");
    }
}

TEST_F(ConverterJSONTest, ReportsMissingConfigSection) {
    writeFile("config.json", R"({"files":[]})");
    try {
        ConverterJSON(root).getEngineName();
        FAIL() << "Expected an exception";
    } catch (const std::runtime_error& error) {
        EXPECT_STREQ(error.what(), "config file is empty");
    }
}

TEST_F(ConverterJSONTest, ReportsEmptyConfigFile) {
    for (const auto* contents : {"", " \r\n\t "}) {
        writeFile("config.json", contents);
        try {
            ConverterJSON(root).getEngineName();
            FAIL() << "Expected an exception";
        } catch (const std::runtime_error& error) {
            EXPECT_STREQ(error.what(), "config file is empty");
        }
    }
}

TEST_F(ConverterJSONTest, ReportsInvalidFilesArrays) {
    for (const auto* contents : {
             R"({"config":{"name":"Portal Search","version":"0.1"}})",
             R"({"config":{"name":"Portal Search","version":"0.1"},"files":{}})",
             R"({"config":{"name":"Portal Search","version":"0.1"},"files":[4]})"}) {
        writeFile("config.json", contents);
        try {
            ConverterJSON(root).GetTextDocuments();
            FAIL() << "Expected an exception";
        } catch (const std::runtime_error& error) {
            EXPECT_EQ(std::string(error.what()).find("config.json: 'files'"), 0U);
        }
    }
}

TEST_F(ConverterJSONTest, IdentifiesMalformedJsonFiles) {
    writeFile("config.json", R"({"config":)");
    writeFile("requests.json", R"({"requests":[)");
    ConverterJSON converter(root);
    try {
        converter.getEngineName();
        FAIL() << "Expected an exception";
    } catch (const std::runtime_error& error) {
        EXPECT_EQ(std::string(error.what()).find("config.json: "), 0U);
    }
    try {
        converter.GetRequests();
        FAIL() << "Expected an exception";
    } catch (const std::runtime_error& error) {
        EXPECT_EQ(std::string(error.what()).find("requests.json: "), 0U);
    }
}

TEST_F(ConverterJSONTest, ReadsEmptyAndLargeDocuments) {
    const std::string word(100, 'a');
    std::string document;
    for (int position = 0; position < 1000; ++position) {
        document += word + '\n';
    }
    writeConfig({{"name", "Portal Search"}, {"version", "0.1"}},
                {"resources/empty.txt", "resources/large.txt"});
    writeFile("resources/empty.txt", "");
    writeFile("resources/large.txt", document);
    testing::internal::CaptureStderr();
    const auto documents = ConverterJSON(root).GetTextDocuments();
    const auto errors = testing::internal::GetCapturedStderr();
    EXPECT_TRUE(errors.empty()) << errors;
    EXPECT_EQ(documents, (std::vector<std::string>{"", document}));
}

TEST_F(ConverterJSONTest, SkipsInvalidDocumentsWithoutChangingIds) {
    writeConfig({{"name", "Portal Search"}, {"version", "0.1"}},
                {"long.txt", "many.txt", "invalid.txt", "valid.txt"});
    writeFile("long.txt", std::string(101, 'a'));
    std::string document;
    for (int position = 0; position < 1001; ++position) {
        document += "word ";
    }
    writeFile("many.txt", document);
    writeFile("invalid.txt", "bad text!");
    writeFile("valid.txt", "milk  water");
    testing::internal::CaptureStderr();
    const auto documents = ConverterJSON(root).GetTextDocuments();
    const auto errors = testing::internal::GetCapturedStderr();
    EXPECT_EQ(documents, (std::vector<std::string>{"", "", "", "milk  water"}));
    for (const auto* path : {"long.txt", "many.txt", "invalid.txt"}) {
        EXPECT_NE(errors.find(path), std::string::npos);
    }
}

TEST_F(ConverterJSONTest, ReportsIncorrectVersion) {
    writeConfig({{"name", "Portal Search"}, {"version", "2.0"}});
    try {
        ConverterJSON(root).GetResponsesLimit();
        FAIL() << "Expected an exception";
    } catch (const std::runtime_error& error) {
        EXPECT_STREQ(error.what(), "config.json has incorrect file version");
    }
}

TEST_F(ConverterJSONTest, ReportsMissingRequests) {
    EXPECT_THROW(ConverterJSON(root).GetRequests(), std::runtime_error);
}

TEST_F(ConverterJSONTest, ReplacesAnswersAndKeepsSingleDocumentRelevance) {
    writeFile("answers.json", R"({"stale":true})");
    ConverterJSON(root).putAnswers({{{2, 1.0F}, {0, 0.5F}}, {{4, 1.0F}}, {}});

    std::ifstream input(root / "answers.json");
    const auto answers = Json::parse(input);
    const auto expected = Json::parse(R"({
        "answers": {
            "request001": {"result": "true", "relevance": [{"docid": 2, "rank": 1.0}, {"docid": 0, "rank": 0.5}]},
            "request002": {"result": "true", "relevance": [{"docid": 4, "rank": 1.0}]},
            "request003": {"result": "false"}
        }
    })");
    EXPECT_EQ(answers, expected);
}

TEST_F(ConverterJSONTest, CreatesEmptyAnswers) {
    ConverterJSON(root).putAnswers({});
    std::ifstream input(root / "answers.json");
    EXPECT_EQ(Json::parse(input), Json::parse(R"({"answers":{}})"));
}

TEST_F(ConverterJSONTest, RejectsInvalidRanksAndKeepsExistingAnswers) {
    const auto expected = Json::parse(R"({"answers":{"request001":{"result":"false"}}})");
    writeFile("answers.json", expected.dump());
    ConverterJSON converter(root);
    const std::vector<std::pair<int, float>> invalidHits{
        {0, std::numeric_limits<float>::quiet_NaN()}, {0, std::numeric_limits<float>::infinity()},
        {0, -0.5F}, {0, 1.5F}, {-1, 1.0F}
    };
    for (const auto& hit : invalidHits) {
        EXPECT_THROW(converter.putAnswers({{hit}}), std::invalid_argument);
    }
    std::ifstream input(root / "answers.json");
    EXPECT_EQ(Json::parse(input), expected);
}

TEST_F(ConverterJSONTest, NumbersTheThousandthRequest) {
    ConverterJSON(root).putAnswers(std::vector<std::vector<std::pair<int, float>>>(1000));
    std::ifstream input(root / "answers.json");
    const auto output = nlohmann::ordered_json::parse(input);
    const auto& answers = output.at("answers");
    ASSERT_EQ(answers.size(), 1000U);
    EXPECT_EQ(answers.begin().key(), "request001");
    auto last = answers.end();
    EXPECT_EQ((--last).key(), "request1000");
}
}
