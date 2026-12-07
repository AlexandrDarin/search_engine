#include "ConverterJSON.h"
#include "ProjectConfig.h"

#include <nlohmann/json.hpp>

#include <array>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace {
using Json = nlohmann::json;

Json readJson(const std::filesystem::path& path, const char* missingMessage,
              const char* emptyMessage = nullptr) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error(missingMessage);
    }
    if (emptyMessage && (input >> std::ws).eof()) {
        throw std::runtime_error(emptyMessage);
    }
    try {
        return Json::parse(input);
    } catch (const Json::parse_error& error) {
        throw std::runtime_error(path.filename().u8string() + ": " + error.what());
    }
}

Json readConfig(const std::filesystem::path& projectRoot) {
    auto config = readJson(projectRoot / "config.json", "config file is missing", "config file is empty");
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

std::vector<std::string> readStringList(const Json& object, const char* key,
                                      const char* filename) {
    const auto list = object.find(key);
    if (list != object.end() && list->is_array()) {
        try {
            return list->get<std::vector<std::string>>();
        } catch (const Json::type_error& error) {
            throw std::runtime_error(std::string(filename) + ": '" + key + "': " + error.what());
        }
    }
    throw std::runtime_error(std::string(filename) + ": '" + key + "' must be an array of strings");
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
    const auto paths = readStringList(readConfig(projectRoot), "files", "config.json");
    std::vector<std::string> documents;
    documents.reserve(paths.size());
    std::array<char, 4096> buffer;
    for (const auto& path : paths) {
        std::ifstream input(projectRoot / std::filesystem::u8path(path), std::ios::binary);
        std::string content;
        while (input) {
            input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            content.append(buffer.data(), static_cast<std::size_t>(input.gcount()));
        }
        // Keep the original position even when a document cannot be read.
        if (input.bad() || !input.eof()) {
            std::cerr << "cannot read document: " << path << '\n';
            documents.emplace_back();
        } else {
            documents.push_back(std::move(content));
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
    return readStringList(readJson(projectRoot / "requests.json", "requests file is missing"),
                          "requests", "requests.json");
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
                if (docId < 0 || !std::isfinite(rank) || rank < 0.0F || rank > 1.0F) {
                    throw std::invalid_argument("invalid document ID or rank for " + key.str());
                }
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
