#include "model.hpp"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

#include <lz4.h>
#include <opencv2/imgcodecs.hpp>

#include "defines_base.h"

static std::string mime(const fs::path& path);
static Json::Value list_viewer_files(const fs::path& root, const std::string& input, const std::string& mimePrefix);
static void send_viewer_content(const fs::path& root, const std::string& input, httplib::Response& response);
static bool decode_plz4(const fs::path& path, std::vector<unsigned char>& encoded);

void register_viewer(httplib::Server& server, const fs::path& root) {
    server.Get("/api/viewer/list", [root](const auto& request, auto& response) {
        try {
            reply(response, list_viewer_files(root, param(request, "path"), param(request, "mimePrefix")));
        } catch (...) {
            error(response, "INVALID_PATH", "Path unavailable");
        }
    });
    server.Get("/api/viewer/content", [root](const auto& request, auto& response) {
        try {
            send_viewer_content(root, param(request, "path"), response);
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
    if (extension == PLZ4_FILE_EXTENSION) { return "image/png"; }
    if (extension == ".json") { return "application/json"; }
    if (extension == ".txt" || extension == ".jlist" || extension == ".yaml" || extension == ".yml" || extension == ".csv" || extension == ".xls") { return "text/plain"; }
    if (extension == ".pdf") { return "application/pdf"; }
    if (extension == ".html" || extension == ".htm") { return "text/html"; }
    if (extension == ".mp4") { return "video/mp4"; }
    if (extension == ".webm") { return "video/webm"; }
    return "application/octet-stream";
}

// mimePrefix: empty for all regular files, otherwise a MIME type prefix such as "image/"
static Json::Value list_viewer_files(const fs::path& root, const std::string& input, const std::string& mimePrefix) {
    auto path = safe_path(root, input);
    std::vector<std::string> names;
    for (const auto& entry : fs::directory_iterator(path)) {
        const std::string type = mime(entry.path());
        if (!entry.is_symlink() && entry.is_regular_file() && type.compare(0, mimePrefix.size(), mimePrefix) == 0) {
            names.push_back(entry.path().filename().string());
        }
    }
    std::sort(names.begin(), names.end());
    Json::Value result(Json::objectValue);
    result["path"] = path.generic_string();
    result["absolutePath"] = path.generic_string();
    result["images"] = Json::Value(Json::arrayValue);
    for (const auto& name : names) { result["images"].append(name); }
    return result;
}

static void send_viewer_content(const fs::path& root, const std::string& input, httplib::Response& response) {
    auto path = safe_path(root, input);
    auto type = mime(path);
    if (!fs::is_regular_file(path)) { throw std::runtime_error("Not file"); }
    if (path.extension() == PLZ4_FILE_EXTENSION) {
        std::vector<unsigned char> encoded;
        if (!decode_plz4(path, encoded)) { throw std::runtime_error("Cannot decode .plz4 file"); }
        response.status = 200;
        response.set_content(reinterpret_cast<const char*>(encoded.data()), encoded.size(), "image/png");
        return;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) { throw std::runtime_error("Read failed"); }
    response.status = 200;
    response.set_content(std::string(std::istreambuf_iterator<char>(file), {}), type);
}

static bool decode_plz4(const fs::path& path, std::vector<unsigned char>& encoded) {
    struct Header {
        uint32_t magic;
        uint32_t version;
        uint32_t width;
        uint32_t height;
        uint32_t type;
        uint32_t uncompressedSize;
        uint32_t compressedSize;
    } header{};
    std::ifstream file(path, std::ios::binary);
    file.read(reinterpret_cast<char*>(&header), sizeof(header));
    if (!file || header.magic != 0x345A4C50U || header.version != 1 || header.width == 0 || header.height == 0
        || header.uncompressedSize == 0 || header.compressedSize == 0) {
        return false;
    }
    std::vector<char> compressed(header.compressedSize);
    file.read(compressed.data(), static_cast<std::streamsize>(compressed.size()));
    if (!file) {
        return false;
    }
    cv::Mat image(static_cast<int>(header.height), static_cast<int>(header.width), static_cast<int>(header.type));
    if (image.empty() || !image.isContinuous() || image.total() * image.elemSize() != header.uncompressedSize) {
        return false;
    }
    if (LZ4_decompress_safe(compressed.data(), reinterpret_cast<char*>(image.data), static_cast<int>(compressed.size()),
        static_cast<int>(header.uncompressedSize)) != static_cast<int>(header.uncompressedSize)) {
        return false;
    }
    return cv::imencode(".png", image, encoded);
}
