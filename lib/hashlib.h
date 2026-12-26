#ifndef HASHLIB_H
#define HASHLIB_H

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

using Blake3Hash = std::array<std::uint8_t, 32>;

// Called after every read block with the bytes hashed so far; false = interrupt.
using hash_progress_t = std::function<bool(std::uint64_t bytes)>;

// BLAKE3 of the whole file; interrupted = true (and false returned) when progress said stop.
bool        blake3File(const std::filesystem::path& path, const hash_progress_t& progress, Blake3Hash& hash,
            bool& interrupted);
void        blake3Bytes(const void* data, std::size_t size, Blake3Hash& hash);
std::string blake3Text(const Blake3Hash& hash);
bool        parseBlake3Text(std::string_view text, Blake3Hash& hash);

#endif // HASHLIB_H
