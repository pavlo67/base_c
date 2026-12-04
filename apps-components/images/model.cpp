#include "model.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

static std::string mime(const fs::path& path);
static Json::Value list_images(const fs::path& root, const std::string& input);
static void send_image(const fs::path& root, const std::string& input, httplib::Response& response);

void register_images(httplib::Server& server, const fs::path& root) {
    server.Get("/api/images/list", [root](const auto& request, auto& response) {
        try {
            reply(response, list_images(root, param(request, "path")));
        } catch (...) {
            error(response, "INVALID_PATH", "Path unavailable");
        }
    });
    server.Get("/api/images/content", [root](const auto& request, auto& response) {
        try {
            send_image(root, param(request, "path"), response);
        } catch (...) {
            error(response, "INVALID_PATH", "Path unavailable");
        }
    });
}

static std::string mime(const fs::path& path) {
    auto extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
        return std::tolower(c);
    });
    if (extension == ".jpg" || extension == ".jpeg") { return "image/jpeg"; }
    if (extension == ".png") { return "image/png"; }
    if (extension == ".gif") { return "image/gif"; }
    if (extension == ".webp") { return "image/webp"; }
    return "";
}

static Json::Value list_images(const fs::path& root, const std::string& input) {
    auto path = safe_path(root, input);
    std::vector<std::string> names;
    for (const auto& entry : fs::directory_iterator(path)) {
        if (!entry.is_symlink() && entry.is_regular_file() && !mime(entry.path()).empty()) {
            names.push_back(entry.path().filename().string());
        }
    }
    std::sort(names.begin(), names.end());
    Json::Value result(Json::objectValue);
    auto relative = path.lexically_relative(root).generic_string();
    result["path"] = relative == "." ? "" : relative;
    result["absolutePath"] = path.generic_string();
    result["images"] = Json::Value(Json::arrayValue);
    for (const auto& name : names) { result["images"].append(name); }
    return result;
}

static void send_image(const fs::path& root, const std::string& input, httplib::Response& response) {
    auto path = safe_path(root, input);
    auto type = mime(path);
    if (type.empty() || !fs::is_regular_file(path)) { throw std::runtime_error("Not image"); }
    std::ifstream file(path, std::ios::binary);
    if (!file) { throw std::runtime_error("Read failed"); }
    response.status = 200;
    response.set_content(std::string(std::istreambuf_iterator<char>(file), {}), type);
}
