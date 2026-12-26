#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sys/random.h>

#include "strlib.h"
#include "uuidlib.h"

static bool randomBytes(std::uint8_t* data, std::size_t size);

bool makeUuidV7(UuidBytes& uuid) {
    static std::mutex mutex;
    static std::uint64_t lastStamp = 0;  // ms << 12 | sub-ms fraction

    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const std::uint64_t ns = std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(now).count());
    const std::uint64_t ms = ns / 1000000;
    const std::uint64_t fraction = (ns % 1000000) * 4096 / 1000000;
    std::uint64_t stamp = (ms << 12) | fraction;
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (stamp <= lastStamp) { stamp = lastStamp + 1; }
        lastStamp = stamp;
    }
    if (!randomBytes(uuid.data() + 8, 8)) { return false; }
    const std::uint64_t stampMs = stamp >> 12;
    for (int i = 0; i < 6; i++) {
        uuid[i] = std::uint8_t(stampMs >> (8 * (5 - i)));
    }
    uuid[6] = std::uint8_t(0x70 | ((stamp >> 8) & 0x0F));
    uuid[7] = std::uint8_t(stamp & 0xFF);
    uuid[8] = std::uint8_t(0x80 | (uuid[8] & 0x3F));
    return true;
}

std::string uuidText(const UuidBytes& uuid) {
    const std::string hex = hexOfBytes(uuid.data(), uuid.size());
    return hex.substr(0, 8) + "-" + hex.substr(8, 4) + "-" + hex.substr(12, 4) + "-" + hex.substr(16, 4) + "-" +
        hex.substr(20);
}

bool parseUuidText(std::string_view text, UuidBytes& uuid) {
    std::string hex;
    if (text.size() == 36) {
        if (text[8] != '-' || text[13] != '-' || text[18] != '-' || text[23] != '-') { return false; }
        for (std::size_t i = 0; i < text.size(); i++) {
            if (i != 8 && i != 13 && i != 18 && i != 23) { hex += text[i]; }
        }
    } else {
        hex = std::string(text);
    }
    return bytesOfHex(hex, uuid.data(), uuid.size());
}

// ------------------------------------------------------------------ helpers

static bool randomBytes(std::uint8_t* data, std::size_t size) {
    std::size_t done = 0;
    while (done < size) {
        const ssize_t got = getrandom(data + done, size - done, 0);
        if (got < 0 && errno == EINTR) { continue; }
        if (got < 0) {
            printf("[randomBytes()] ERROR: getrandom: %s\n", strerror(errno));
            return false;
        }
        done += std::size_t(got);
    }
    return true;
}
