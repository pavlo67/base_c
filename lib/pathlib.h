#ifndef __PATHLIB_H
#define __PATHLIB_H

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

std::string nameOfFile(const std::string& filepath);
std::string baseOfFile(const std::string& filepath);
std::string pathOfFile(const std::string& filepath);
std::string extOfFile(const std::string& filepath);
std::string extPartOfFile(const std::string& filepath);
std::filesystem::path filePathWithSuffix(const std::filesystem::path& filepath, const std::string& suffix);
std::filesystem::path filePathWithStemSuffix(const std::filesystem::path& filepath, const std::string& stemSuffix);

bool        isImagePath(const std::filesystem::path& path);  // IMAGE_FILE_EXTENSIONS, case-insensitive
bool        parseImageNumber(const std::filesystem::path& path, uint64_t& number);
bool        parsePathNumberPrefix(const std::filesystem::path& path, uint64_t& number, unsigned& width);
std::string makeNumberedName(uint64_t number, const std::string& extension, unsigned width);
bool        isNameUsed(const std::string& name, const std::vector<std::filesystem::path>& firstPaths,
            const std::vector<std::filesystem::path>& secondPaths);
std::string safePathPart(std::string s);
bool        isPathInside(const std::filesystem::path& path, const std::filesystem::path& base);
std::filesystem::path pathAfterLastComponent(const std::filesystem::path& path, const std::string& component);
// the part of path from its last component that starts with prefix (e.g. dataset_avis/_golden/... for "dataset"); empty if none
std::filesystem::path pathFromLastComponentWithPrefix(const std::filesystem::path& path, const std::string& prefix);
// ceiling: the highest directory to check (empty = up to the filesystem root)
bool        findAncestorDirectoryWithFile(const std::filesystem::path& start, const std::string& filename,
            const std::filesystem::path& ceiling, std::filesystem::path& directory);

// a relative path as bytes: not empty, without leading/trailing "/", "//", "." and ".." components, NUL
bool        isCleanRelativePath(std::string_view path);

#endif // __PATHLIB_H
