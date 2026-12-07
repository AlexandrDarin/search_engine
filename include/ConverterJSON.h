#pragma once

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

class ConverterJSON {
public:
    ConverterJSON();
    explicit ConverterJSON(std::filesystem::path projectRoot);

    std::string getEngineName();
    std::vector<std::string> GetTextDocuments();
    int GetResponsesLimit();
    std::vector<std::string> GetRequests();
    void putAnswers(std::vector<std::vector<std::pair<int, float>>> answers);

private:
    std::filesystem::path projectRoot;
};
