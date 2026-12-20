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

int readInteger(const Json& settings, const char* key, int fallback, int minimum) {
    const auto value = settings.find(key);
    if (value == settings.end()) {
        return fallback;
    }
    if (!value->is_number_integer() || *value < minimum || *value > std::numeric_limits<int>::max()) {
        throw std::runtime_error(std::string(key) + (minimum == 1
            ? " must be a positive integer" : " must be a non-negative integer"));
    }
    return value->get<int>();
}

bool isValidText(const std::string& text, std::size_t minWords, std::size_t maxWords,
                 std::size_t maxLength = std::string::npos) {
    std::istringstream input(text);
    std::size_t count = 0;
    for (std::string word; input >> word;) {
        if (++count > maxWords || word.size() > maxLength ||
            word.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string::npos) {
            return false;
        }
    }
    return count >= minWords;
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

const ConverterJSON::Config& ConverterJSON::getConfig() {
    if (!config) {
        const auto data = readJson(projectRoot / "config.json", "config file is missing", "config file is empty");
        const auto settings = data.find("config");
        if (settings == data.end() || !settings->is_object() || settings->empty()) {
            throw std::runtime_error("config file is empty");
        }
        const auto version = settings->find("version");
        if (version == settings->end() || *version != ProjectConfig::version) {
            throw std::runtime_error("config.json has incorrect file version");
        }
        const auto name = settings->find("name");
        if (name == settings->end() || !name->is_string() ||
            name->get_ref<const std::string&>().find_first_not_of(" \t\r\n") == std::string::npos) {
            throw std::runtime_error("config.json: 'name' must be a non-empty string");
        }
        config = Config{name->get<std::string>(),
                        readInteger(*settings, "max_responses", 5, 1),
                        std::chrono::seconds{readInteger(*settings, "update_interval", 0, 0)},
                        readStringList(data, "files", "config.json")};
    }
    return *config;
}

std::string ConverterJSON::getEngineName() {
    return getConfig().name;
}

std::chrono::seconds ConverterJSON::getUpdateInterval() {
    return getConfig().updateInterval;
}

std::vector<std::string> ConverterJSON::GetTextDocuments() {
    const auto& paths = getConfig().files;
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
        } else if (!isValidText(content, 0, 1000, 100)) {
            std::cerr << "invalid document: " << path
                      << " (expected up to 1000 lowercase Latin words of at most 100 letters)\n";
            documents.emplace_back();
        } else {
            documents.push_back(std::move(content));
        }
    }
    return documents;
}

int ConverterJSON::GetResponsesLimit() {
    return getConfig().responsesLimit;
}

std::vector<std::string> ConverterJSON::GetRequests() {
    auto requests = readStringList(readJson(projectRoot / "requests.json", "requests file is missing"),
                                   "requests", "requests.json");
    if (requests.size() > 1000) {
        throw std::runtime_error("requests.json: at most 1000 requests allowed");
    }
    for (std::size_t requestId = 0; requestId < requests.size(); ++requestId) {
        if (!isValidText(requests[requestId], 1, 10)) {
            throw std::runtime_error("requests.json: request " + std::to_string(requestId + 1) +
                                     " must contain 1 to 10 lowercase Latin words");
        }
    }
    return requests;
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
