#include "model.hpp"
#include <algorithm>
#include <vector>

static Json::Value list_files(const fs::path& root, const std::string& input);

void register_files(httplib::Server& server, const fs::path& root) {
    server.Get("/api/files/list", [root](const auto& request, auto& response) {
        try {
            reply(response, list_files(root, param(request, "path")));
        } catch (...) {
            error(response, "INVALID_PATH", "Path unavailable");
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
        entries.push_back(item);
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        if (a["directory"] != b["directory"]) { return a["directory"].asBool(); }
        return a["name"].asString() < b["name"].asString();
    });
    Json::Value result(Json::objectValue);
    auto relative = path.lexically_relative(root).generic_string();
    result["path"] = relative == "." ? "" : relative;
    result["entries"] = Json::Value(Json::arrayValue);
    for (const auto& entry : entries) { result["entries"].append(entry); }
    return result;
}
