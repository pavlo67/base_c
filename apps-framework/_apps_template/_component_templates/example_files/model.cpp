#include "model.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

static constexpr const char* LIST_PATH = "/api/example_files/list";
static constexpr const char* INVALID_PATH_CODE = "INVALID_PATH";

static Json::Value listDirectory(const fs::path& root, const std::string& input);
static fs::path directoryInsideRoot(const fs::path& root, const std::string& input);

void register_example_files(httplib::Server& server, const fs::path& root) {
    server.Get(LIST_PATH, [root](const httplib::Request& request, httplib::Response& response) {
        const std::string path = param(request, "path");
        try {
            reply(response, listDirectory(root, path));
        } catch (const std::exception& exception) {
            printf("[register_example_files()] ERROR: path \"%s\": %s\n", path.c_str(), exception.what());
            error(response, INVALID_PATH_CODE, "Path unavailable: " + path);
        }
    });
}

// input: a path relative to root; the result path is relative to root as well ("" for root)
static Json::Value listDirectory(const fs::path& root, const std::string& input) {
    const fs::path directory = directoryInsideRoot(root, input);
    std::vector<Json::Value> entries;
    for (const fs::directory_entry& entry : fs::directory_iterator(directory)) {
        if (entry.is_symlink()) {
            continue;
        }
        const bool isDirectory = entry.is_directory();
        if (!isDirectory && !entry.is_regular_file()) {
            continue;
        }
        Json::Value item(Json::objectValue);
        item["name"] = entry.path().filename().string();
        item["directory"] = isDirectory;
        item["size"] = Json::UInt64(isDirectory ? 0 : entry.file_size());
        entries.push_back(item);
    }
    std::sort(entries.begin(), entries.end(), [](const Json::Value& a, const Json::Value& b) {
        if (a["directory"] != b["directory"]) {
            return a["directory"].asBool();
        }
        return a["name"].asString() < b["name"].asString();
    });
    Json::Value result(Json::objectValue);
    const fs::path relativePath = directory.lexically_relative(fs::canonical(root));
    result["path"] = relativePath == "." ? "" : relativePath.generic_string();
    result["entries"] = Json::Value(Json::arrayValue);
    for (const Json::Value& entry : entries) {
        result["entries"].append(entry);
    }
    return result;
}

// the canonical directory of input; symlinks are resolved before the root containment check
static fs::path directoryInsideRoot(const fs::path& root, const std::string& input) {
    if (fs::path(input).is_absolute()) {
        throw std::runtime_error("absolute path");
    }
    const fs::path canonicalRoot = fs::canonical(root);
    const fs::path directory = fs::canonical(canonicalRoot / input);
    const fs::path relativePath = directory.lexically_relative(canonicalRoot);
    if (relativePath.empty() || *relativePath.begin() == "..") {
        throw std::runtime_error("outside the root directory");
    }
    if (!fs::is_directory(directory)) {
        throw std::runtime_error("not a directory");
    }
    return directory;
}
