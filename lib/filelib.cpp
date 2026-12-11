#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cctype>
#include <cstdarg>
#include <cstring>
#include <cerrno>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <dirent.h>
#include <filesystem>

namespace fs = std::filesystem;

#include "filelib.h"

void logPrintf(FILE* log, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    va_list logArguments;
    va_copy(logArguments, arguments);
    vprintf(format, arguments);
    fflush(stdout);
    if (log) {
        vfprintf(log, format, logArguments);
        fflush(log);
    }
    va_end(logArguments);
    va_end(arguments);
}

bool isImagePath(const std::filesystem::path& path) {
    std::string extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char character) {
        return static_cast<char>(std::tolower(character));
    });
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".bmp" ||
        extension == ".tif" || extension == ".tiff";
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

std::string makeTimestamp() {
    const auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    return std::to_string(timestamp);
}

std::string makeDateTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    const std::tm* localTime = std::localtime(&time);
    if (!localTime) {
        return makeTimestamp();
    }
    std::ostringstream stream;
    stream << std::put_time(localTime, "%Y_%m_%d_%H_%M_%S") << "_" << std::setw(3) << std::setfill('0')
        << milliseconds.count();
    return stream.str();
}

std::string makeNumberedName(uint64_t number, const std::string& extension, unsigned width) {
    std::ostringstream stream;
    stream << std::setw(static_cast<int>(width)) << std::setfill('0') << number << extension;
    return stream.str();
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

bool collectFiles(const std::filesystem::path& directory, std::vector<std::filesystem::path>& files) {
    constexpr const char* context = "[collectFiles()]";
    std::error_code error;
    if (!std::filesystem::is_directory(directory, error)) {
        printf("%s ERROR: not a directory: %s\n", context, directory.c_str());
        return false;
    }
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(directory, error)) {
        if (error) {
            printf("%s ERROR: cannot enumerate %s: %s\n", context, directory.c_str(), error.message().c_str());
            return false;
        }
        if (entry.is_regular_file(error)) {
            files.push_back(entry.path());
        }
        if (error) {
            printf("%s ERROR: cannot inspect %s: %s\n", context, entry.path().c_str(), error.message().c_str());
            return false;
        }
    }
    std::sort(files.begin(), files.end());
    return true;
}

// std::vector<std::filesystem::path> collectDirectoryFiles(const std::filesystem::path& directory) {
//     std::vector<std::filesystem::path> files;
//     std::error_code error;
//     for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(directory, error)) {
//         if (error) {
//             return {};
//         }
//         if (entry.is_regular_file(error) && !error) {
//             files.push_back(entry.path().lexically_normal());
//         }
//         error.clear();
//     }
//     std::sort(files.begin(), files.end());
//     return files;
// }


const std::string ON_NEW_FILE = "[newFile()]";
FILE* newFile(const std::string& filepath) {
    const char* filepathC = filepath.c_str();
    FILE* fLogPtr = fopen(filepathC, "w");
    if (!fLogPtr) {
        printf("%s ERROR: error opening %s (errno = %d / %s)\n", ON_NEW_FILE.c_str(), filepathC, errno, std::strerror(errno));
    } else {
        printf("newFile() -->  %s\n", filepathC);
    }

    return fLogPtr;
}

const std::string ON_CLEAR_FILE = "[clearFile()]";
bool clearFile(const std::string& filepath) {
    FILE* fLogPtr = fopen(filepath.c_str(), "w");
    if (!fLogPtr) {
        printf("%s ERROR: error opening %s (errno = %d / %s)\n", ON_CLEAR_FILE.c_str(), filepath.c_str(), errno, std::strerror(errno));
        return false;
    }

    fflush(fLogPtr);
    fclose(fLogPtr);
    return true;
}

const std::string ON_NEW_PATH = "[newPath()]";
std::string newPath(const std::string& path) {
    if (path.empty()) {
        return "";
    }

    try {
        std::filesystem::create_directories(path);
    } catch (const std::exception& e) {
        printf("%s ERROR: error creating log path %s: %s\n", ON_NEW_PATH.c_str(), path.c_str(), e.what());
        return "";
    }

    return path.back() == '/' ? path : path + "/";;
}

bool createNextNumberedDirectory(const std::filesystem::path& parent, unsigned width,
        unsigned& number, std::filesystem::path& directory) {
    constexpr const char* context = "[createNextNumberedDirectory()]";
    number = 0;
    directory.clear();
    std::error_code error;
    std::filesystem::directory_iterator entries(parent, error);
    if (error) {
        printf("%s ERROR: cannot read %s: %s\n", context, parent.c_str(), error.message().c_str());
        return false;
    }
    unsigned maximum = 0;
    for (const auto& entry : entries) {
        if (!entry.is_directory(error)) {
            if (error) {
                printf("%s ERROR: cannot inspect %s: %s\n", context, entry.path().c_str(), error.message().c_str());
                return false;
            }
            continue;
        }
        const std::string name = entry.path().filename().string();
        unsigned candidate = 0;
        const auto parsed = std::from_chars(name.data(), name.data() + name.size(), candidate);
        if (parsed.ec == std::errc{} && parsed.ptr == name.data() + name.size()) {
            maximum = std::max(maximum, candidate);
        }
    }
    for (unsigned candidate = maximum + 1; candidate != 0; ++candidate) {
        std::ostringstream name;
        name << std::setw(static_cast<int>(width)) << std::setfill('0') << candidate;
        const std::filesystem::path candidatePath = parent / name.str();
        error.clear();
        if (std::filesystem::create_directory(candidatePath, error)) {
            number = candidate;
            directory = candidatePath;
            return true;
        }
        if (error != std::errc::file_exists) {
            printf("%s ERROR: cannot create %s: %s\n", context, candidatePath.c_str(), error.message().c_str());
            return false;
        }
    }
    printf("%s ERROR: numbered directory range is exhausted in %s\n", context, parent.c_str());
    return false;
}

const std::string ON_READ_FILE_BY_LINES = "[readFileByLines()]";
bool readFileByLines(const std::string& filepath, std::vector<std::string>& lines) {
    std::ifstream inputFile(filepath);
    if (!inputFile.is_open()) {
        printf("%s ERROR: error opening file: %s\n", ON_READ_FILE_BY_LINES.c_str(), filepath.c_str());
        return false;
    }

    std::string line;
    while (getline(inputFile, line)) {
        lines.push_back(line);
    }

    inputFile.close();
    return true;

}

const std::string ON_READ_FILE = "[readFile()]";
bool readFile(const std::string& filepath, std::string& text) {
    std::ifstream inputFile(filepath);
    if (!inputFile.is_open()) {
        printf("%s ERROR: error opening file: %s\n", ON_READ_FILE.c_str(), filepath.c_str());
        return false;
    }

    text.clear();
    std::string line;
    while (getline(inputFile, line)) {
        text += line + "\n";
    }

    inputFile.close();
    return true;
}

bool writeFile(const std::string& filepath, const char* modes, const char* content) {
    FILE *fptr = fopen(filepath.c_str(), modes);  // "a": append
    if (fptr == nullptr) {
        return false;
    } else if (!content) {
        return true;
    }

    int cnt = fprintf(fptr, "%s", content);
    fclose(fptr);

    return (size_t)cnt == strlen(content);
}

bool writeFileWithTimestampBackup(const std::filesystem::path& filepath, const std::string& content,
        std::filesystem::path& backupPath, std::string& error) {
    error.clear();
    backupPath.clear();
    std::error_code fsError;
    const auto status = std::filesystem::status(filepath, fsError);
    if (fsError || !std::filesystem::is_regular_file(status)) {
        error = "source is not a regular file: " + filepath.string();
        if (fsError) { error += ": " + fsError.message(); }
        return false;
    }

    const auto timestamp = std::chrono::system_clock::now().time_since_epoch().count();
    for (unsigned attempt = 0; attempt < 100; ++attempt) {
        const std::string suffix = "." + std::to_string(timestamp) +
            (attempt == 0 ? "" : "." + std::to_string(attempt)) + ".bak";
        const auto candidate = std::filesystem::path(filepath.string() + suffix);
        fsError.clear();
        if (std::filesystem::copy_file(filepath, candidate, std::filesystem::copy_options::none, fsError)) {
            backupPath = candidate;
            break;
        }
        if (fsError != std::errc::file_exists) {
            error = "cannot back up " + filepath.string() + ": " + fsError.message();
            return false;
        }
    }
    if (backupPath.empty()) {
        error = "cannot allocate a unique backup name for " + filepath.string();
        return false;
    }

    const auto temporaryPath = std::filesystem::path(filepath.string() + "." + std::to_string(timestamp) + ".tmp");
    {
        std::ofstream output(temporaryPath, std::ios::binary | std::ios::trunc);
        output.write(content.data(), static_cast<std::streamsize>(content.size()));
        output.close();
        if (!output.good()) {
            error = "cannot write temporary file for " + filepath.string();
            std::filesystem::remove(temporaryPath, fsError);
            return false;
        }
    }
    std::filesystem::permissions(temporaryPath, status.permissions(), fsError);
    if (fsError) {
        error = "cannot preserve permissions for " + filepath.string() + ": " + fsError.message();
        std::filesystem::remove(temporaryPath, fsError);
        return false;
    }
    std::filesystem::rename(temporaryPath, filepath, fsError);
    if (fsError) {
        error = "cannot replace " + filepath.string() + ": " + fsError.message();
        std::filesystem::remove(temporaryPath, fsError);
        return false;
    }
    return true;
}

const std::string ON_FIND_EXTENSION = "[findExtension()]";
int findExtension(std::string path, const std::string* exts, int extsCnt) {
    if (extsCnt <= 0) {
        return -1;
    } else if (path.empty()) {
        path = "./";
    }

    DIR *dir = opendir(path.c_str());
    if (!dir) {
        printf("%s ERROR: can't open directory '%s'\n", ON_FIND_EXTENSION.c_str(), path.c_str());
        return -1;
    }

    dirent *ent;
    while ((ent = readdir(dir))) {
        std::string name(ent->d_name);
        for (int i = 0; i < extsCnt; i++) {
            uint32_t extLength = exts[i].length();
            if (name.length() > extLength && name.substr(name.length() - extLength) == exts[i]) {
                closedir(dir);
                return i;
            }
        }
    }

    closedir(dir);
    return -1;
}

const std::string ON_HAS_SUBDIRS = "[hasSubdirs()]";
bool hasSubdirs(std::filesystem::path path) {
    if (!std::filesystem::is_directory(path)) {
        return false;
    }

    auto pathStr = path.string();
    if (pathStr.empty()) {
        pathStr = "./";
    } else if (pathStr.back() != '/') {
        pathStr += "/";
    }

    dirent *ent;
    DIR *dir = opendir(pathStr.c_str());
    if (!dir) {
        printf("%s ERROR: can't open directory '%s'\n", ON_HAS_SUBDIRS.c_str(), pathStr.c_str());
        return false;
    }

    while ((ent = readdir(dir))) {
        std::string name(ent->d_name);
        if (name == "." || name == "..") {
             continue;
        } else if (std::filesystem::is_directory(pathStr + name)) {
            // printf("std::filesystem::is_directory(%s)\n", (pathStr + name).c_str());
            closedir(dir);
            return true;
        }
    }

    closedir(dir);
    return false;
}

const std::string ON_LIST_OF_FILES = "[listOfFiles()]";
std::list<std::string> listOfFiles(const std::string& path, const std::string* exts, int extsCnt, bool dirs, bool files, const std::string& prefix) {
    DIR *dir; dirent *ent; std::list<std::string> fileNames;
    if ((dir = opendir(path.c_str()))) {
        while ((ent = readdir(dir))) {
            if (ent->d_type == DT_REG && files) {
            } else if (ent->d_type == DT_DIR && dirs) {
            } else {
                continue;
            }

            std::string fileName(ent->d_name);
            if (!prefix.empty() && (fileName.length() < prefix.length() || fileName.substr(0, prefix.length()) != prefix)) {
                continue;
            }

            if (extsCnt <= 0) {
                fileNames.emplace_back(fileName);
            } else {
                for (int i = 0; i < extsCnt; i++) {
                    std::string ext = exts[i];
                    if (fileName.length() > ext.length() && fileName.substr(fileName.length() - ext.length()) == ext) {
                        fileNames.emplace_back(fileName);
                    }
                }
            }
        }
        closedir(dir);
        fileNames.sort();
    } else {
        const int error = errno;
        printf("%s ERROR: could not open directory %s: %s\n", ON_LIST_OF_FILES.c_str(), path.c_str(), std::strerror(error));
    }

    return fileNames;
}

const std::string ON_RENAME_PATH = "[renamePath()]";

bool renamePath(const std::string& oldPath, const std::string& newPath) {
    try {
        fs::rename(oldPath, newPath); // Renames and moves the file
        return true;
    } catch (const fs::filesystem_error& ex) {
        printf("%s ERROR: can't rename %s to %s: %s\n", ON_RENAME_PATH.c_str(), oldPath.c_str(), newPath.c_str(), ex.what());
        return false;
    }
}

const std::string ON_ENSURE_DIRECTORY = "[ensureDirectory()]";

bool ensureDirectory(const std::filesystem::path& path, const std::string& label, bool createIfMissing) {
    std::error_code ec;

    if (!fs::exists(path, ec)) {
        if (ec) {
            std::cout << ON_ENSURE_DIRECTORY << " ERROR: failed to check " << label << ": " << path << ": " << ec.message() << "\n";
            return false;
        }

        if (!createIfMissing) {
            std::cout << ON_ENSURE_DIRECTORY << " ERROR: " << label << " does not exist: " << path << "\n";
            return false;
        }

        fs::create_directories(path, ec);
        if (ec) {
            std::cout << ON_ENSURE_DIRECTORY << " ERROR: failed to create " << label << ": " << path << ": " << ec.message() << "\n";
            return false;
        }
    }

    if (!fs::is_directory(path, ec) || ec) {
        std::cout << ON_ENSURE_DIRECTORY << " ERROR: " << label << " is not a directory: " << path;
        if (ec) { std::cout << ": " << ec.message(); }
        std::cout << "\n";
        return false;
    }

    return true;
}

const std::string ON_ENSURE_NOT_REGULAR_FILE = "[ensureNotRegularFile()]";

bool ensureNotRegularFile(const std::filesystem::path& path, const std::string& label) {
    std::error_code ec;
    if (fs::exists(path, ec) && fs::is_regular_file(path, ec)) {
        std::cout << ON_ENSURE_NOT_REGULAR_FILE << " ERROR: " << label << " must be a directory, but regular file exists: " << path << "\n";
        return false;
    }
    if (ec) {
        std::cout << ON_ENSURE_NOT_REGULAR_FILE << " ERROR: failed to inspect " << label << ": " << path << ": " << ec.message() << "\n";
        return false;
    }
    return true;
}

std::string safePathPart(std::string s) {
    for (char& c : s) {
        const bool ok = (c >= 'a' && c <= 'z') ||
                        (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') ||
                        c == '.' || c == '_' || c == '-';
        if (!ok) c = '_';
    }
    if (s.empty()) return "file";
    return s;
}

const std::string ON_SAME_FILE_SIZE = "[sameFileSize()]";

bool sameFileSize(const std::filesystem::path& a, const std::filesystem::path& b, bool& same) {
    same = false;
    std::error_code ecA;
    std::error_code ecB;
    const auto sizeA = fs::file_size(a, ecA);
    const auto sizeB = fs::file_size(b, ecB);

    if (ecA) {
        std::cout << ON_SAME_FILE_SIZE << " ERROR: failed to read file size: " << a << ": " << ecA.message() << "\n";
        return false;
    }
    if (ecB) {
        std::cout << ON_SAME_FILE_SIZE << " ERROR: failed to read file size: " << b << ": " << ecB.message() << "\n";
        return false;
    }

    same = sizeA == sizeB;
    return true;
}

const std::string ON_REMOVE_FS_PATH = "[removeFsPath()]";

bool removeFsPath(const std::filesystem::path& path, const std::string& reason) {
    std::error_code ec;
    if (!fs::remove(path, ec) || ec) {
        std::cout << ON_REMOVE_FS_PATH << " ERROR: failed to remove " << reason << ": " << path;
        if (ec) { std::cout << ": " << ec.message(); }
        std::cout << "\n";
        return false;
    }
    return true;
}

constexpr const char* ON_SAME_FILE_CONTENT = "[sameFileContent()]";

bool sameFileContent(const std::filesystem::path& a, const std::filesystem::path& b, bool& same) {
    same = false;
    std::error_code error;
    const uintmax_t aSize = std::filesystem::file_size(a, error);
    if (error) {
        printf("%s ERROR: cannot stat %s: %s\n", ON_SAME_FILE_CONTENT, a.c_str(), error.message().c_str());
        return false;
    }
    const uintmax_t bSize = std::filesystem::file_size(b, error);
    if (error) {
        printf("%s ERROR: cannot stat %s: %s\n", ON_SAME_FILE_CONTENT, b.c_str(), error.message().c_str());
        return false;
    }
    if (aSize != bSize) {
        return true;
    }
    std::ifstream aStream(a, std::ios::binary);
    std::ifstream bStream(b, std::ios::binary);
    if (!aStream || !bStream) {
        printf("%s ERROR: cannot open %s or %s\n", ON_SAME_FILE_CONTENT, a.c_str(), b.c_str());
        return false;
    }
    std::array<char, 65536> aBuffer{};
    std::array<char, 65536> bBuffer{};
    while (aStream && bStream) {
        aStream.read(aBuffer.data(), aBuffer.size());
        bStream.read(bBuffer.data(), bBuffer.size());
        const std::streamsize aCount = aStream.gcount();
        const std::streamsize bCount = bStream.gcount();
        if (aCount != bCount || !std::equal(aBuffer.begin(), aBuffer.begin() + aCount, bBuffer.begin())) {
            return true;
        }
    }
    same = true;
    return true;
}

const std::string ON_MOVE_FILE_REPLACING = "[moveFileReplacing()]";

bool moveFileReplacing(const std::filesystem::path& srcPath, const std::filesystem::path& dstPath) {
    std::error_code ec;

    fs::rename(srcPath, dstPath, ec);
    if (!ec) return true;

    const std::string renameError = ec.message();
    ec.clear();

    fs::copy_file(srcPath, dstPath, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        std::cout << ON_MOVE_FILE_REPLACING << " ERROR: failed to move generated file: " << srcPath << " -> " << dstPath
                  << "; rename: " << renameError
                  << "; copy: " << ec.message() << "\n";
        return false;
    }

    fs::remove(srcPath, ec);
    if (ec) {
        std::cout << ON_MOVE_FILE_REPLACING << " ERROR: failed to remove source after copy: " << srcPath
                  << ": " << ec.message() << "\n";
        return false;
    }

    return true;
}

const std::string ON_COPY_FILE_REPLACING = "[copyFileReplacing()]";
constexpr const char* ERROR_COLOR = "\033[31m";
constexpr const char* COLOR_RESET = "\033[0m";

bool copyFileReplacing(const std::filesystem::path& srcPath, const std::filesystem::path& dstPath) {
    std::error_code error;
    std::filesystem::copy_file(srcPath, dstPath, std::filesystem::copy_options::overwrite_existing, error);
    if (error) {
        printf("%s%s ERROR: failed to copy %s -> %s: %s%s\n", ERROR_COLOR, ON_COPY_FILE_REPLACING.c_str(),
            srcPath.c_str(), dstPath.c_str(), error.message().c_str(), COLOR_RESET);
        return false;
    }
    return true;
}

bool removeFilesWithExtension(const std::filesystem::path& directory, const std::string& extension,
        std::string& error) {
    error.clear();
    std::error_code filesystemError;
    std::filesystem::directory_iterator entries(directory, filesystemError);
    if (filesystemError) {
        error = "cannot enumerate " + directory.string() + ": " + filesystemError.message();
        return false;
    }
    for (const std::filesystem::directory_entry& entry : entries) {
        if (!entry.is_regular_file(filesystemError)) {
            if (filesystemError) {
                error = "cannot inspect " + entry.path().string() + ": " + filesystemError.message();
                return false;
            }
            continue;
        }
        if (entry.path().extension() != extension) {
            continue;
        }
        if (!std::filesystem::remove(entry.path(), filesystemError)) {
            error = "cannot remove " + entry.path().string();
            if (filesystemError) {
                error += ": " + filesystemError.message();
            }
            return false;
        }
    }
    return true;
}

const std::string ON_CLEANUP_DIRECTORY = "[cleanupDirectory()]";

bool cleanupDirectory(const std::filesystem::path& dirPath) {
    std::error_code ec;
    fs::remove_all(dirPath, ec);
    if (ec) {
        std::cout << ON_CLEANUP_DIRECTORY << " ERROR: failed to remove directory: " << dirPath
                  << ": " << ec.message() << "\n";
        return false;
    }
    return true;
}

constexpr const char* ON_CREATE_UNIQUE_DIRECTORY = "[createUniqueDirectory()]";
bool createUniqueDirectory(const std::filesystem::path& parent, const std::string& prefix,
                           std::filesystem::path& directory) {
    if (prefix.empty() || prefix.find_first_of("/\\") != std::string::npos) {
        printf("%s ERROR: prefix must be a nonempty path component\n", ON_CREATE_UNIQUE_DIRECTORY);
        return false;
    }
    if (!ensureDirectory(parent, "capture directory")) { return false; }
    const auto timestamp = std::chrono::system_clock::now().time_since_epoch().count();
    for (unsigned attempt = 0; attempt < 100; ++attempt) {
        const auto candidate = parent / (prefix + std::to_string(timestamp) + "_" + std::to_string(attempt));
        std::error_code error;
        if (std::filesystem::create_directory(candidate, error)) {
            directory = candidate;
            return true;
        }
        if (error) {
            printf("%s ERROR: %s\n", ON_CREATE_UNIQUE_DIRECTORY, error.message().c_str());
            return false;
        }
    }
    printf("%s ERROR: cannot reserve a unique directory\n", ON_CREATE_UNIQUE_DIRECTORY);
    return false;
}
