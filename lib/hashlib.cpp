#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <vector>

#include <blake3.h>

#include "hashlib.h"
#include "strlib.h"

static constexpr std::size_t HASH_READ_BLOCK = 1 << 20;

bool blake3File(const std::filesystem::path& path, const hash_progress_t& progress, Blake3Hash& hash,
        bool& interrupted) {
    constexpr const char* context = "[blake3File()]";
    interrupted = false;
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) {
        printf("%s ERROR: cannot open %s: %s\n", context, path.c_str(), strerror(errno));
        return false;
    }
    posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
    blake3_hasher hasher;
    blake3_hasher_init(&hasher);
    std::vector<std::uint8_t> buffer(HASH_READ_BLOCK);
    std::uint64_t total = 0;
    while (true) {
        const ssize_t got = ::read(fd, buffer.data(), buffer.size());
        if (got < 0 && errno == EINTR) { continue; }
        if (got < 0) {
            printf("%s ERROR: cannot read %s at byte %llu: %s\n", context, path.c_str(),
                static_cast<unsigned long long>(total), strerror(errno));
            ::close(fd);
            return false;
        }
        if (got == 0) { break; }
        blake3_hasher_update(&hasher, buffer.data(), std::size_t(got));
        total += std::uint64_t(got);
        if (progress && !progress(total)) {
            interrupted = true;
            ::close(fd);
            return false;
        }
    }
    ::close(fd);
    blake3_hasher_finalize(&hasher, hash.data(), hash.size());
    return true;
}

void blake3Bytes(const void* data, std::size_t size, Blake3Hash& hash) {
    blake3_hasher hasher;
    blake3_hasher_init(&hasher);
    blake3_hasher_update(&hasher, data, size);
    blake3_hasher_finalize(&hasher, hash.data(), hash.size());
}

std::string blake3Text(const Blake3Hash& hash) {
    return hexOfBytes(hash.data(), hash.size());
}

bool parseBlake3Text(std::string_view text, Blake3Hash& hash) {
    return bytesOfHex(text, hash.data(), hash.size());
}
