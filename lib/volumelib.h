#ifndef VOLUMELIB_H
#define VOLUMELIB_H

#include <cstdint>
#include <filesystem>
#include <string>

enum class PathType { none, regular, directory, symlink, other };

struct PathStat {                            // lstat: a symlink is reported as itself
    PathType      type = PathType::none;     // none = the path does not exist
    std::uint64_t size = 0;
    std::int64_t  mtimeNs = 0;               // ns of Unix time
    std::uint64_t device = 0;
    std::uint64_t inode = 0;
};

struct VolumeInfo {
    std::string           uuid;              // the filesystem UUID from /dev/disk/by-uuid
    std::filesystem::path mountRoot;         // where the volume is mounted
};

// A missing path is not an error: type = none.
bool statPath(const std::filesystem::path& path, PathStat& stat);
// The volume that holds the existing path; fails when the volume has no UUID (tmpfs, overlay...).
bool volumeOfPath(const std::filesystem::path& path, VolumeInfo& volume);
// The mount root of the attached volume with this UUID; found = false when it is not attached.
bool mountRootOfVolume(const std::string& uuid, std::filesystem::path& mountRoot, bool& found);

#endif // VOLUMELIB_H
