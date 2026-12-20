#pragma once

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class ConverterJSON {
public:
    ConverterJSON();
    explicit ConverterJSON(std::filesystem::path projectRoot);

    std::string getEngineName();
    std::chrono::seconds getUpdateInterval();
    std::vector<std::string> GetTextDocuments();
    int GetResponsesLimit();
    std::vector<std::string> GetRequests();
    void putAnswers(std::vector<std::vector<std::pair<int, float>>> answers);

private:
    struct Config {
        std::string name;
        int responsesLimit;
        std::chrono::seconds updateInterval;
        std::vector<std::string> files;
    };

    const Config& getConfig();

    std::filesystem::path projectRoot;
    std::optional<Config> config;
};
