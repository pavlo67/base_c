#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdio>

#include "pathlib.h"
#include "defines_base.h"

std::string nameOfFile(const std::string& filepath) {

    // TODO!!! backslash delimiter in windows

    int pos = filepath.find_last_of("/");
    if (pos >= 0) {
        return filepath.substr(pos + 1);
    }

    return filepath;
}

std::string baseOfFile(const std::string& filepath) {
    std::string filename = nameOfFile(filepath);

    int pos = filename.find_last_of(".");
    if (pos >= 0) {
        return filename.substr(0, pos);
    }

    return filename;
}

std::string extOfFile(const std::string& filepath) {
    std::string filename = nameOfFile(filepath);

    auto pos = filename.find_last_of('.');
    if (pos != std::string::npos) {
        return filename.substr(pos + 1);
    }

    return "";
}

std::string extPartOfFile(const std::string& filepath) {
    std::string filename = nameOfFile(filepath);

    auto pos = filename.find_last_of('.');
    if (pos != std::string::npos) {
        return filename.substr(pos);
    }

    return "";
}

std::string pathOfFile(const std::string& filepath) {

    // TODO!!! backslash delimiter in windows

    int pos = filepath.find_last_of("/");
    if (pos >= 0) {
        return filepath.substr(0, pos + 1);
    }

    return "";
}

std::filesystem::path filePathWithSuffix(const std::filesystem::path& filepath, const std::string& suffix) {
    return filepath.parent_path() / (filepath.stem().string() + "." + suffix);
}

std::filesystem::path filePathWithStemSuffix(const std::filesystem::path& filepath, const std::string& stemSuffix) {
    return filepath.parent_path() / (filepath.stem().string() + stemSuffix + filepath.extension().string());
}

bool isImagePath(const std::filesystem::path& path) {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return std::find(IMAGE_FILE_EXTENSIONS.begin(), IMAGE_FILE_EXTENSIONS.end(), extension) != IMAGE_FILE_EXTENSIONS.end();
}

bool parseImageNumber(const std::filesystem::path& path, uint64_t& number) {
    const std::string stem = path.stem().string();
    if (stem.empty() || !std::all_of(stem.begin(), stem.end(), [](unsigned char character) { return std::isdigit(character); })) {
        return false;
    }
    const auto result = std::from_chars(stem.data(), stem.data() + stem.size(), number);
    return result.ec == std::errc{} && result.ptr == stem.data() + stem.size();
}

bool parsePathNumberPrefix(const std::filesystem::path& path, uint64_t& number, unsigned& width) {
    const std::string stem = path.stem().string();
    size_t digitsEnd = 0;
    while (digitsEnd < stem.size() && std::isdigit(static_cast<unsigned char>(stem[digitsEnd]))) {
        ++digitsEnd;
    }
    if (digitsEnd == 0) {
        return false;
    }
    const auto result = std::from_chars(stem.data(), stem.data() + digitsEnd, number);
    if (result.ec != std::errc{} || result.ptr != stem.data() + digitsEnd) {
        return false;
    }
    width = static_cast<unsigned>(digitsEnd);
    return true;
}

std::string makeNumberedName(uint64_t number, const std::string& extension, unsigned width) {
    char digits[32];
    snprintf(digits, sizeof(digits), "%0*llu", static_cast<int>(width), static_cast<unsigned long long>(number));
    return digits + extension;
}

bool isNameUsed(const std::string& name, const std::vector<std::filesystem::path>& firstPaths,
                const std::vector<std::filesystem::path>& secondPaths) {
    const auto contains = [&name](const std::vector<std::filesystem::path>& paths) {
        return std::any_of(paths.begin(), paths.end(), [&name](const std::filesystem::path& path) {
            return path.filename().string() == name;
        });
    };
    return contains(firstPaths) || contains(secondPaths);
}

std::string safePathPart(std::string s) {
    for (char& c : s) {
        const bool ok = (c >= 'a' && c <= 'z') ||
                        (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') ||
                        c == '.' || c == '_' || c == '-';
        if (!ok) { c = '_'; }
    }
    if (s.empty()) { return "file"; }
    return s;
}

bool isPathInside(const std::filesystem::path& path, const std::filesystem::path& base) {
    std::error_code error;
    const std::filesystem::path absolutePath = std::filesystem::absolute(path, error).lexically_normal();
    if (error) { return false; }
    const std::filesystem::path absoluteBase = std::filesystem::absolute(base, error).lexically_normal();
    if (error) { return false; }
    const std::filesystem::path relative = absolutePath.lexically_relative(absoluteBase);
    return !relative.empty() && *relative.begin() != "..";
}

bool findAncestorDirectoryWithFile(const std::filesystem::path& start, const std::string& filename,
        const std::filesystem::path& ceiling, std::filesystem::path& directory) {
    std::error_code error;
    std::filesystem::path current = std::filesystem::absolute(start, error).lexically_normal();
    if (error) { return false; }
    if (current.filename().empty() && current.has_relative_path()) {
        current = current.parent_path();
    }
    std::filesystem::path top;
    if (!ceiling.empty()) {
        top = std::filesystem::absolute(ceiling, error).lexically_normal();
        if (error) { return false; }
        if (top.filename().empty() && top.has_relative_path()) { top = top.parent_path(); }
    }
    while (true) {
        if (std::filesystem::is_regular_file(current / filename, error)) {
            directory = current;
            return true;
        }
        if (!current.has_relative_path() || (!top.empty() && current == top)) { return false; }
        current = current.parent_path();
    }
}

// the part of path after its last component equal to component; the whole relative path if there is no such component
std::filesystem::path pathAfterLastComponent(const std::filesystem::path& path, const std::string& component) {
    const std::filesystem::path normal = path.lexically_normal();
    std::filesystem::path after = normal.relative_path();
    std::filesystem::path current;
    bool found = false;
    for (const std::filesystem::path& part : normal.relative_path()) {
        if (part == component) {
            current.clear();
            found = true;
            continue;
        }
        current /= part;
    }
    return found ? current : after;
}

std::filesystem::path pathFromLastComponentWithPrefix(const std::filesystem::path& path, const std::string& prefix) {
    std::filesystem::path current;
    bool found = false;
    for (const std::filesystem::path& part : path.lexically_normal().relative_path()) {
        if (!prefix.empty() && part.string().starts_with(prefix)) {
            current.clear();
            found = true;
        }
        current /= part;
    }
    return found ? current : std::filesystem::path();
}

bool isCleanRelativePath(std::string_view path) {
    if (path.empty() || path.front() == '/' || path.back() == '/') { return false; }
    size_t start = 0;
    while (start <= path.size()) {
        size_t end = path.find('/', start);
        if (end == std::string_view::npos) { end = path.size(); }
        const std::string_view component = path.substr(start, end - start);
        if (component.empty() || component == "." || component == "..") { return false; }
        if (component.find('\0') != std::string_view::npos) { return false; }
        start = end + 1;
    }
    return true;
}
