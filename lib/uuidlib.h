#ifndef UUIDLIB_H
#define UUIDLIB_H

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

using UuidBytes = std::array<std::uint8_t, 16>;

// RFC 9562 v7: 48 bits of Unix ms, 12 bits of the sub-ms fraction (monotonic within the process), 62 random bits
bool        makeUuidV7(UuidBytes& uuid);
// 8-4-4-4-12 lower-case hex
std::string uuidText(const UuidBytes& uuid);
// 8-4-4-4-12 or 32 hex digits, any case
bool        parseUuidText(std::string_view text, UuidBytes& uuid);

#endif // UUIDLIB_H
