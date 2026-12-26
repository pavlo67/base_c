#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <vector>

#include "volumelib.h"

static constexpr const char* MOUNTINFO_PATH = "/proc/self/mountinfo";
static constexpr const char* DISK_BY_UUID_DIRECTORY = "/dev/disk/by-uuid";

struct mount_entry_t {
    std::uint64_t         device = 0;
    std::string           root;              // the root of the mount within its filesystem
    std::filesystem::path mountPoint;
    std::string           source;
};

static bool        readMountEntries(std::vector<mount_entry_t>& entries);
static std::string unescapeMountField(const std::string& field);
static bool        isPathUnder(const std::filesystem::path& path, const std::filesystem::path& base);
static std::string realPathText(const std::filesystem::path& path);

bool statPath(const std::filesystem::path& path, PathStat& stat) {
    constexpr const char* context = "[statPath()]";
    stat = PathStat{};
    struct stat st{};
    if (lstat(path.c_str(), &st) != 0) {
        if (errno == ENOENT || errno == ENOTDIR) { return true; }
        printf("%s ERROR: %s: %s\n", context, path.c_str(), strerror(errno));
        return false;
    }
    if (S_ISREG(st.st_mode)) {
        stat.type = PathType::regular;
    } else if (S_ISDIR(st.st_mode)) {
        stat.type = PathType::directory;
    } else if (S_ISLNK(st.st_mode)) {
        stat.type = PathType::symlink;
    } else {
        stat.type = PathType::other;
    }
    stat.size = std::uint64_t(st.st_size);
    stat.mtimeNs = std::int64_t(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec;
    stat.device = std::uint64_t(st.st_dev);
    stat.inode = std::uint64_t(st.st_ino);
    return true;
}

bool volumeOfPath(const std::filesystem::path& path, VolumeInfo& volume) {
    constexpr const char* context = "[volumeOfPath()]";
    std::error_code error;
    const std::filesystem::path canonical = std::filesystem::canonical(path, error);
    if (error) {
        printf("%s ERROR: %s: %s\n", context, path.c_str(), error.message().c_str());
        return false;
    }
    struct stat st{};
    if (stat(canonical.c_str(), &st) != 0) {
        printf("%s ERROR: %s: %s\n", context, canonical.c_str(), strerror(errno));
        return false;
    }
    std::vector<mount_entry_t> entries;
    if (!readMountEntries(entries)) { return false; }
    const mount_entry_t* best = nullptr;
    for (const mount_entry_t& entry : entries) {
        if (entry.device != std::uint64_t(st.st_dev) || entry.root != "/") { continue; }
        if (!isPathUnder(canonical, entry.mountPoint)) { continue; }
        if (!best || entry.mountPoint.native().size() > best->mountPoint.native().size()) { best = &entry; }
    }
    if (!best) {
        printf("%s ERROR: %s: no mount of the whole filesystem %u:%u contains it\n", context, canonical.c_str(),
            major(st.st_dev), minor(st.st_dev));
        return false;
    }
    const std::string sourceReal = realPathText(best->source);
    for (const std::filesystem::directory_entry& link : std::filesystem::directory_iterator(DISK_BY_UUID_DIRECTORY,
            error)) {
        struct stat device{};
        if (stat(link.path().c_str(), &device) != 0 || !S_ISBLK(device.st_mode)) { continue; }
        if (device.st_rdev == st.st_dev || (!sourceReal.empty() && realPathText(link.path()) == sourceReal)) {
            volume.uuid = link.path().filename().string();
            volume.mountRoot = best->mountPoint;
            return true;
        }
    }
    printf("%s ERROR: %s: the filesystem %s (%s) has no UUID in %s\n", context, canonical.c_str(),
        best->mountPoint.c_str(), best->source.c_str(), DISK_BY_UUID_DIRECTORY);
    return false;
}

bool mountRootOfVolume(const std::string& uuid, std::filesystem::path& mountRoot, bool& found) {
    found = false;
    const std::filesystem::path link = std::filesystem::path(DISK_BY_UUID_DIRECTORY) / uuid;
    struct stat device{};
    if (stat(link.c_str(), &device) != 0 || !S_ISBLK(device.st_mode)) { return true; }
    const std::string deviceReal = realPathText(link);
    std::vector<mount_entry_t> entries;
    if (!readMountEntries(entries)) { return false; }
    for (const mount_entry_t& entry : entries) {
        if (entry.root != "/") { continue; }
        if (entry.device != std::uint64_t(device.st_rdev) && realPathText(entry.source) != deviceReal) { continue; }
        if (!found || entry.mountPoint.native().size() < mountRoot.native().size()) {
            mountRoot = entry.mountPoint;
            found = true;
        }
    }
    return true;
}

// ------------------------------------------------------------------ helpers

// "36 35 98:0 /mnt1 /mnt/parent rw,noatime master:1 - ext3 /dev/root rw"
static bool readMountEntries(std::vector<mount_entry_t>& entries) {
    constexpr const char* context = "[readMountEntries()]";
    std::ifstream input(MOUNTINFO_PATH);
    if (!input) {
        printf("%s ERROR: cannot read %s\n", context, MOUNTINFO_PATH);
        return false;
    }
    std::string line;
    int lineI = 0;
    while (std::getline(input, line)) {
        lineI++;
        std::istringstream fields(line);
        std::vector<std::string> parts;
        std::string part;
        while (fields >> part) { parts.push_back(part); }
        std::size_t separator = 0;
        for (std::size_t i = 6; i < parts.size(); i++) {
            if (parts[i] == "-") {
                separator = i;
                break;
            }
        }
        unsigned deviceMajor = 0;
        unsigned deviceMinor = 0;
        if (parts.size() < 10 || separator == 0 || separator + 2 >= parts.size() ||
                sscanf(parts[2].c_str(), "%u:%u", &deviceMajor, &deviceMinor) != 2) {
            printf("%s ERROR: %s line %d is malformed: %s\n", context, MOUNTINFO_PATH, lineI, line.c_str());
            return false;
        }
        mount_entry_t entry;
        entry.device = std::uint64_t(makedev(deviceMajor, deviceMinor));
        entry.root = unescapeMountField(parts[3]);
        entry.mountPoint = unescapeMountField(parts[4]);
        entry.source = unescapeMountField(parts[separator + 2]);
        entries.push_back(entry);
    }
    return true;
}

// mountinfo writes space, tab, newline and backslash as \ooo
static std::string unescapeMountField(const std::string& field) {
    std::string text;
    for (std::size_t i = 0; i < field.size(); i++) {
        if (field[i] == '\\' && i + 3 < field.size() && field[i + 1] >= '0' && field[i + 1] <= '7' && field[i + 2] >= '0' && field[i + 2] <= '7' &&
                field[i + 3] >= '0' && field[i + 3] <= '7') {
            text += char((field[i + 1] - '0') * 64 + (field[i + 2] - '0') * 8 + (field[i + 3] - '0'));
            i += 3;
        } else {
            text += field[i];
        }
    }
    return text;
}

static bool isPathUnder(const std::filesystem::path& path, const std::filesystem::path& base) {
    const std::string& p = path.native();
    const std::string& b = base.native();
    if (b == "/") { return true; }
    return p.size() >= b.size() && p.compare(0, b.size(), b) == 0 && (p.size() == b.size() || p[b.size()] == '/');
}

static std::string realPathText(const std::filesystem::path& path) {
    std::error_code error;
    const std::filesystem::path real = std::filesystem::canonical(path, error);
    return error ? std::string() : real.string();
}
