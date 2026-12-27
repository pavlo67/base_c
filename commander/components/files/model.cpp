#include "model.hpp"

#include "defines_base.h"
#include "../../../lib/references/references.hpp"
#include <algorithm>
#include <stdexcept>
#include <vector>

static Json::Value list_files(const fs::path& root, const std::string& input);
static Json::Value list_references(const fs::path& root, const std::string& input);
static bool is_references_filename(const std::string& name);

void register_files(httplib::Server& server, const fs::path& root) {
    server.Get("/api/files/list", [root](const auto& request, auto& response) {
        const std::string path = param(request, "path");
        try {
            reply(response, list_files(root, path));
        } catch (...) {
            error(response, "INVALID_PATH", "Path unavailable: " + path);
        }
    });
    server.Get("/api/files/references", [root](const auto& request, auto& response) {
        try {
            reply(response, list_references(root, param(request, "path")));
        } catch (const std::exception& exception) {
            error(response, "INVALID_REFERENCES", exception.what());
        }
    });
}

static Json::Value list_files(const fs::path& root, const std::string& input) {
    auto path = safe_path(root, input);
    std::vector<Json::Value> entries;
    for (const auto& entry : fs::directory_iterator(path)) {
        if (entry.is_symlink()) { continue; }
        bool directory = entry.is_directory();
        if (!directory && !entry.is_regular_file()) { continue; }
        Json::Value item(Json::objectValue);
        item["name"] = entry.path().filename().string();
        item["directory"] = directory;
        item["size"] = Json::UInt64(directory ? 0 : entry.file_size());
        item["references"] = !directory && is_references_filename(item["name"].asString());
        entries.push_back(item);
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        if (a["directory"] != b["directory"]) { return a["directory"].asBool(); }
        return a["name"].asString() < b["name"].asString();
    });
    Json::Value result(Json::objectValue);
    result["path"] = path.generic_string();
    result["absolutePath"] = path.generic_string();
    result["entries"] = Json::Value(Json::arrayValue);
    for (const auto& entry : entries) { result["entries"].append(entry); }
    return result;
}

static Json::Value list_references(const fs::path& root, const std::string& input) {
    auto path = safe_path(root, input);
    if (!fs::is_regular_file(path) || !is_references_filename(path.filename().string())) {
        throw std::runtime_error("Not a .references.jlist file");
    }
    std::vector<Reference> references;
    std::string readError;
    if (!readReferencesFile(path.string(), references, readError)) {
        throw std::runtime_error(readError);
    }
    Json::Value result(Json::objectValue);
    result["path"] = path.generic_string();
    result["absolutePath"] = path.generic_string();
    result["entries"] = Json::Value(Json::arrayValue);
    for (const Reference& reference : references) {
        Json::Value item(Json::objectValue);
        item["name"] = reference.key;
        item["type"] = reference.type;
        item["info"] = referenceInfoText(reference);
        item["refs"] = Json::Value(Json::arrayValue);
        for (const ReferenceRange& range : reference.refs) {
            Json::Value jsonRange(Json::objectValue);
            jsonRange["baseRef"] = range.baseRef;
            jsonRange["refStart"] = range.refStart;
            jsonRange["refFinish"] = range.refFinish;
            item["refs"].append(jsonRange);
        }
        result["entries"].append(item);
    }
    return result;
}

static bool is_references_filename(const std::string& name) {
    constexpr const char* suffix = REFERENCES_FILE_SUFFIX;
    return name.size() >= std::char_traits<char>::length(suffix)
        && name.compare(name.size() - std::char_traits<char>::length(suffix), std::char_traits<char>::length(suffix), suffix) == 0;
}
