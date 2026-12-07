#include "ConverterJSON.h"
#include "ProjectConfig.h"

#include <nlohmann/json.hpp>

#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace {
using Json = nlohmann::json;

Json readJson(const std::filesystem::path& path, const char* missingMessage) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error(missingMessage);
    }
    try {
        return Json::parse(input);
    } catch (const Json::parse_error& error) {
        throw std::runtime_error(path.filename().u8string() + ": " + error.what());
    }
}

Json readConfig(const std::filesystem::path& projectRoot) {
    auto config = readJson(projectRoot / "config.json", "config file is missing");
    const auto settings = config.find("config");
    if (settings == config.end() || !settings->is_object() || settings->empty()) {
        throw std::runtime_error("config file is empty");
    }
    const auto version = settings->find("version");
    if (version == settings->end() || *version != ProjectConfig::version) {
        throw std::runtime_error("config.json has incorrect file version");
    }
    return config;
}
}

ConverterJSON::ConverterJSON()
    : ConverterJSON(std::filesystem::u8path(ProjectConfig::root)) {}

ConverterJSON::ConverterJSON(std::filesystem::path projectRoot)
    : projectRoot(std::filesystem::absolute(projectRoot)) {}

std::string ConverterJSON::getEngineName() {
    return readConfig(projectRoot).at("config").at("name").get<std::string>();
}

std::vector<std::string> ConverterJSON::GetTextDocuments() {
    const auto paths = readConfig(projectRoot).at("files").get<std::vector<std::string>>();
    std::vector<std::string> documents;
    documents.reserve(paths.size());
    for (const auto& path : paths) {
        std::ifstream input(projectRoot / std::filesystem::u8path(path), std::ios::binary);
        std::ostringstream content;
        if (input) {
            content << input.rdbuf();
        }
        // Keep the original position even when a document cannot be read.
        if (!input || input.bad() || content.bad()) {
            std::cerr << "cannot read document: " << path << '\n';
            documents.emplace_back();
        } else {
            documents.push_back(content.str());
        }
    }
    return documents;
}

int ConverterJSON::GetResponsesLimit() {
    const auto config = readConfig(projectRoot);
    const auto& settings = config.at("config");
    const auto limit = settings.find("max_responses");
    if (limit == settings.end()) {
        return 5;
    }
    if (!limit->is_number_integer() || *limit < 1 || *limit > std::numeric_limits<int>::max()) {
        throw std::runtime_error("max_responses must be a positive integer");
    }
    return limit->get<int>();
}

std::vector<std::string> ConverterJSON::GetRequests() {
    return readJson(projectRoot / "requests.json", "requests file is missing")
        .at("requests").get<std::vector<std::string>>();
}

void ConverterJSON::putAnswers(std::vector<std::vector<std::pair<int, float>>> answers) {
    auto requests = nlohmann::ordered_json::object();
    for (std::size_t requestId = 0; requestId < answers.size(); ++requestId) {
        std::ostringstream key;
        key << "request" << std::setfill('0') << std::setw(3) << requestId + 1;
        const auto& hits = answers[requestId];
        auto& request = requests[key.str()];
        request["result"] = hits.empty() ? "false" : "true";
        if (!hits.empty()) {
            auto& relevance = request["relevance"] = nlohmann::ordered_json::array();
            for (const auto& [docId, rank] : hits) {
                relevance.push_back({{"docid", docId}, {"rank", rank}});
            }
        }
    }

    const nlohmann::ordered_json output{{"answers", std::move(requests)}};
    std::ofstream file(projectRoot / "answers.json", std::ios::trunc);
    file << output.dump(2) << '\n';
    file.close();
    if (!file) {
        throw std::runtime_error("cannot write answers.json");
    }
}
