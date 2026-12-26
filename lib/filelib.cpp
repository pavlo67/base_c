#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstring>
#include <cerrno>
#include <fstream>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <filesystem>

namespace fs = std::filesystem;

#include "filelib.h"
#include "defines_base.h"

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
        char name[32];
        snprintf(name, sizeof(name), "%0*u", static_cast<int>(width), candidate);
        const std::filesystem::path candidatePath = parent / name;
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
            (attempt == 0 ? "" : "." + std::to_string(attempt)) + BACKUP_FILE_EXTENSION;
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
            printf("%s ERROR: failed to check %s: %s: %s\n", ON_ENSURE_DIRECTORY.c_str(), label.c_str(), path.c_str(),
                ec.message().c_str());
            return false;
        }

        if (!createIfMissing) {
            printf("%s ERROR: %s does not exist: %s\n", ON_ENSURE_DIRECTORY.c_str(), label.c_str(), path.c_str());
            return false;
        }

        fs::create_directories(path, ec);
        if (ec) {
            printf("%s ERROR: failed to create %s: %s: %s\n", ON_ENSURE_DIRECTORY.c_str(), label.c_str(), path.c_str(),
                ec.message().c_str());
            return false;
        }
    }

    if (!fs::is_directory(path, ec) || ec) {
        printf("%s ERROR: %s is not a directory: %s%s%s\n", ON_ENSURE_DIRECTORY.c_str(), label.c_str(), path.c_str(),
            ec ? ": " : "", ec ? ec.message().c_str() : "");
        return false;
    }

    return true;
}

const std::string ON_ENSURE_NOT_REGULAR_FILE = "[ensureNotRegularFile()]";

bool ensureNotRegularFile(const std::filesystem::path& path, const std::string& label) {
    std::error_code ec;
    if (fs::exists(path, ec) && fs::is_regular_file(path, ec)) {
        printf("%s ERROR: %s must be a directory, but regular file exists: %s\n", ON_ENSURE_NOT_REGULAR_FILE.c_str(),
            label.c_str(), path.c_str());
        return false;
    }
    if (ec) {
        printf("%s ERROR: failed to inspect %s: %s: %s\n", ON_ENSURE_NOT_REGULAR_FILE.c_str(), label.c_str(), path.c_str(),
            ec.message().c_str());
        return false;
    }
    return true;
}

const std::string ON_SAME_FILE_SIZE = "[sameFileSize()]";

bool sameFileSize(const std::filesystem::path& a, const std::filesystem::path& b, bool& same) {
    same = false;
    std::error_code ecA;
    std::error_code ecB;
    const auto sizeA = fs::file_size(a, ecA);
    const auto sizeB = fs::file_size(b, ecB);

    if (ecA) {
        printf("%s ERROR: failed to read file size: %s: %s\n", ON_SAME_FILE_SIZE.c_str(), a.c_str(), ecA.message().c_str());
        return false;
    }
    if (ecB) {
        printf("%s ERROR: failed to read file size: %s: %s\n", ON_SAME_FILE_SIZE.c_str(), b.c_str(), ecB.message().c_str());
        return false;
    }

    same = sizeA == sizeB;
    return true;
}

const std::string ON_REMOVE_FS_PATH = "[removeFsPath()]";

bool removeFsPath(const std::filesystem::path& path, const std::string& reason) {
    std::error_code ec;
    if (!fs::remove(path, ec) || ec) {
        printf("%s ERROR: failed to remove %s: %s%s%s\n", ON_REMOVE_FS_PATH.c_str(), reason.c_str(), path.c_str(),
            ec ? ": " : "", ec ? ec.message().c_str() : "");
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
    if (!ec) { return true; }

    const std::string renameError = ec.message();
    ec.clear();

    fs::copy_file(srcPath, dstPath, fs::copy_options::overwrite_existing, ec);
    if (ec) {
        printf("%s ERROR: failed to move generated file: %s -> %s; rename: %s; copy: %s\n", ON_MOVE_FILE_REPLACING.c_str(),
            srcPath.c_str(), dstPath.c_str(), renameError.c_str(), ec.message().c_str());
        return false;
    }

    fs::remove(srcPath, ec);
    if (ec) {
        printf("%s ERROR: failed to remove source after copy: %s: %s\n", ON_MOVE_FILE_REPLACING.c_str(), srcPath.c_str(),
            ec.message().c_str());
        return false;
    }

    return true;
}

bool isFileOlderThan(const std::filesystem::path& path, std::chrono::seconds age, bool& older, std::string& error) {
    older = false;
    error.clear();
    std::error_code filesystemError;
    const std::filesystem::file_time_type modified = std::filesystem::last_write_time(path, filesystemError);
    if (filesystemError) {
        error = "cannot read modification time of " + path.string() + ": " + filesystemError.message();
        return false;
    }
    older = std::filesystem::file_time_type::clock::now() - modified > age;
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
        printf("%s ERROR: failed to remove directory: %s: %s\n", ON_CLEANUP_DIRECTORY.c_str(), dirPath.c_str(),
            ec.message().c_str());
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

bool replaceFileKeepingBackup(const std::filesystem::path& filepath, const std::filesystem::path& newFilepath,
        std::filesystem::path& backupPath) {
    constexpr const char* ON_REPLACE = "[replaceFileKeepingBackup()]";
    backupPath.clear();
    std::error_code error;
    const bool exists = fs::exists(filepath, error);
    if (error) {
        printf("%s ERROR: cannot inspect %s: %s\n", ON_REPLACE, filepath.c_str(), error.message().c_str());
        return false;
    }
    if (exists) {
        if (!uniqueTimestampedPath(filepath, BACKUP_FILE_EXTENSION, backupPath)) {
            return false;
        }
        fs::rename(filepath, backupPath, error);
        if (error) {
            printf("%s ERROR: cannot move %s to %s: %s\n", ON_REPLACE, filepath.c_str(), backupPath.c_str(),
                error.message().c_str());
            backupPath.clear();
            return false;
        }
    }
    fs::rename(newFilepath, filepath, error);
    if (error) {
        printf("%s ERROR: cannot move %s to %s: %s\n", ON_REPLACE, newFilepath.c_str(), filepath.c_str(),
            error.message().c_str());
        if (!backupPath.empty()) {
            std::error_code restoreError;
            fs::rename(backupPath, filepath, restoreError);
            if (restoreError) {
                printf("%s ERROR: cannot restore %s from %s: %s\n", ON_REPLACE, filepath.c_str(), backupPath.c_str(),
                    restoreError.message().c_str());
            }
        }
        return false;
    }
    return true;
}

bool restoreLatestBackup(const std::filesystem::path& filepath, std::filesystem::path& backupPath,
        std::filesystem::path& undonePath) {
    constexpr const char* ON_RESTORE = "[restoreLatestBackup()]";
    undonePath.clear();
    if (!findLatestBackup(filepath, backupPath)) {
        return false;
    }
    if (backupPath.empty()) {
        printf("%s ERROR: no backups of %s\n", ON_RESTORE, filepath.c_str());
        return false;
    }
    std::error_code error;
    const bool exists = fs::exists(filepath, error);
    if (error) {
        printf("%s ERROR: cannot inspect %s: %s\n", ON_RESTORE, filepath.c_str(), error.message().c_str());
        return false;
    }
    if (exists) {
        if (!uniqueTimestampedPath(filepath, UNDONE_FILE_EXTENSION, undonePath)) {
            return false;
        }
        fs::rename(filepath, undonePath, error);
        if (error) {
            printf("%s ERROR: cannot move %s to %s: %s\n", ON_RESTORE, filepath.c_str(), undonePath.c_str(),
                error.message().c_str());
            undonePath.clear();
            return false;
        }
    }
    fs::rename(backupPath, filepath, error);
    if (error) {
        printf("%s ERROR: cannot move %s to %s: %s\n", ON_RESTORE, backupPath.c_str(), filepath.c_str(),
            error.message().c_str());
        if (!undonePath.empty()) {
            std::error_code restoreError;
            fs::rename(undonePath, filepath, restoreError);
            if (restoreError) {
                printf("%s ERROR: cannot restore %s from %s: %s\n", ON_RESTORE, filepath.c_str(), undonePath.c_str(),
                    restoreError.message().c_str());
            }
        }
        return false;
    }
    return true;
}

bool findLatestBackup(const std::filesystem::path& filepath, std::filesystem::path& backupPath) {
    constexpr const char* ON_FIND = "[findLatestBackup()]";
    backupPath.clear();
    const fs::path directory = filepath.has_parent_path() ? filepath.parent_path() : fs::path(".");
    const std::string prefix = filepath.filename().string() + ".";
    const std::string extension = BACKUP_FILE_EXTENSION;
    uint64_t timestampBest = 0;
    uint64_t attemptBest = 0;
    std::error_code error;
    for (const fs::directory_entry& entry : fs::directory_iterator(directory, error)) {
        const std::string name = entry.path().filename().string();
        if (name.size() <= prefix.size() + extension.size() || name.rfind(prefix, 0) != 0
        || name.compare(name.size() - extension.size(), extension.size(), extension) != 0) {
            continue;
        }
        const std::string stamp = name.substr(prefix.size(), name.size() - prefix.size() - extension.size());
        uint64_t timestamp = 0;
        uint64_t attempt = 0;
        const char* const end = stamp.data() + stamp.size();
        auto parsed = std::from_chars(stamp.data(), end, timestamp);
        if (parsed.ec != std::errc{}) {
            continue;
        }
        if (parsed.ptr != end) {
            if (*parsed.ptr != '.') {
                continue;
            }
            parsed = std::from_chars(parsed.ptr + 1, end, attempt);
            if (parsed.ec != std::errc{} || parsed.ptr != end) {
                continue;
            }
        }
        if (backupPath.empty() || timestamp > timestampBest || (timestamp == timestampBest && attempt > attemptBest)) {
            backupPath = entry.path();
            timestampBest = timestamp;
            attemptBest = attempt;
        }
    }
    if (error) {
        printf("%s ERROR: cannot enumerate %s: %s\n", ON_FIND, directory.c_str(), error.message().c_str());
        backupPath.clear();
        return false;
    }
    return true;
}

bool uniqueTimestampedPath(const std::filesystem::path& filepath, const std::string& extension,
        std::filesystem::path& uniquePath) {
    constexpr unsigned ATTEMPTS_MAX = 100;
    const auto timestamp = std::chrono::system_clock::now().time_since_epoch().count();
    std::error_code error;
    for (unsigned attempt = 0; attempt < ATTEMPTS_MAX; ++attempt) {
        uniquePath = filepath.string() + "." + std::to_string(timestamp) +
            (attempt == 0 ? "" : "." + std::to_string(attempt)) + extension;
        if (!fs::exists(uniquePath, error) && !error) {
            return true;
        }
    }
    printf("[uniqueTimestampedPath()] ERROR: cannot allocate a unique %s name for %s\n", extension.c_str(),
        filepath.c_str());
    uniquePath.clear();
    return false;
}

bool renameNoReplace(const std::filesystem::path& srcPath, const std::filesystem::path& dstPath, bool& exists) {
    constexpr const char* context = "[renameNoReplace()]";
    exists = false;
    if (renameat2(AT_FDCWD, srcPath.c_str(), AT_FDCWD, dstPath.c_str(), RENAME_NOREPLACE) == 0) { return true; }
    if (errno == EEXIST) {
        exists = true;
        printf("%s ERROR: %s exists already\n", context, dstPath.c_str());
        return false;
    }
    if (errno != EINVAL && errno != ENOSYS) {
        printf("%s ERROR: %s -> %s: %s\n", context, srcPath.c_str(), dstPath.c_str(), strerror(errno));
        return false;
    }
    // the filesystem has no RENAME_NOREPLACE: a hard link fails on an existing target
    if (link(srcPath.c_str(), dstPath.c_str()) == 0) {
        if (unlink(srcPath.c_str()) != 0) {
            printf("%s ERROR: %s is linked as %s, but not unlinked: %s\n", context, srcPath.c_str(), dstPath.c_str(),
                strerror(errno));
            return false;
        }
        return true;
    }
    if (errno == EEXIST) {
        exists = true;
        printf("%s ERROR: %s exists already\n", context, dstPath.c_str());
        return false;
    }
    // no hard links either (FAT): check, then rename
    struct stat st{};
    if (lstat(dstPath.c_str(), &st) == 0) {
        exists = true;
        printf("%s ERROR: %s exists already\n", context, dstPath.c_str());
        return false;
    }
    if (rename(srcPath.c_str(), dstPath.c_str()) != 0) {
        printf("%s ERROR: %s -> %s: %s\n", context, srcPath.c_str(), dstPath.c_str(), strerror(errno));
        return false;
    }
    return true;
}

bool copyFileSynced(const std::filesystem::path& srcPath, const std::filesystem::path& dstPath) {
    constexpr const char* context = "[copyFileSynced()]";
    const int src = open(srcPath.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (src < 0) {
        printf("%s ERROR: cannot open %s: %s\n", context, srcPath.c_str(), strerror(errno));
        return false;
    }
    struct stat st{};
    if (fstat(src, &st) != 0) {
        printf("%s ERROR: cannot stat %s: %s\n", context, srcPath.c_str(), strerror(errno));
        close(src);
        return false;
    }
    const int dst = open(dstPath.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, st.st_mode & 0777);
    if (dst < 0) {
        printf("%s ERROR: cannot create %s: %s\n", context, dstPath.c_str(), strerror(errno));
        close(src);
        return false;
    }
    std::vector<char> buffer(1 << 20);
    bool ok = true;
    unsigned long long copied = 0;
    while (ok) {
        const ssize_t got = read(src, buffer.data(), buffer.size());
        if (got < 0 && errno == EINTR) { continue; }
        if (got < 0) {
            printf("%s ERROR: cannot read %s at byte %llu: %s\n", context, srcPath.c_str(), copied, strerror(errno));
            ok = false;
            break;
        }
        if (got == 0) { break; }
        ssize_t written = 0;
        while (written < got) {
            const ssize_t put = write(dst, buffer.data() + written, size_t(got - written));
            if (put < 0 && errno == EINTR) { continue; }
            if (put < 0) {
                printf("%s ERROR: cannot write %s at byte %llu: %s\n", context, dstPath.c_str(), copied,
                    strerror(errno));
                ok = false;
                break;
            }
            written += put;
        }
        copied += (unsigned long long)got;
    }
    const struct timespec times[2] = {st.st_atim, st.st_mtim};
    if (ok && futimens(dst, times) != 0) {
        printf("%s ERROR: cannot set the times of %s: %s\n", context, dstPath.c_str(), strerror(errno));
        ok = false;
    }
    if (ok && fsync(dst) != 0) {
        printf("%s ERROR: cannot sync %s: %s\n", context, dstPath.c_str(), strerror(errno));
        ok = false;
    }
    close(src);
    if (close(dst) != 0 && ok) {
        printf("%s ERROR: cannot close %s: %s\n", context, dstPath.c_str(), strerror(errno));
        ok = false;
    }
    if (!ok) {
        unlink(dstPath.c_str());
        return false;
    }
    return syncDirectory(dstPath.parent_path());
}

bool syncDirectory(const std::filesystem::path& directory) {
    constexpr const char* context = "[syncDirectory()]";
    const int fd = open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) {
        printf("%s ERROR: cannot open %s: %s\n", context, directory.c_str(), strerror(errno));
        return false;
    }
    const bool ok = fsync(fd) == 0 || errno == EINVAL;  // some filesystems do not sync directories
    if (!ok) { printf("%s ERROR: cannot sync %s: %s\n", context, directory.c_str(), strerror(errno)); }
    close(fd);
    return ok;
}
