#ifndef STRLIB_H
#define STRLIB_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>
#include <string>
#include <string_view>

const std::string WHITESPACE = " \n\r\t\f\v ";

std::vector<std::string> split(std::string s, const std::string& delimiter);
std::string              tail(std::string const& src, size_t const length);
void                     trim(std::string& str);


// using cv lib
// inline void              toLowerCase(std::string& str) {
//     std::transform(
//                    str.begin(), str.end(), str.begin(),
//                    [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
// }
// inline void              toUpperCase(std::string& str) {
//     std::transform(
//                    str.begin(), str.end(), str.begin(),
//                    [](unsigned char character) { return static_cast<char>(std::toupper(character)); });
// }


std::string stringMapToMultilineString(const std::map<std::string, std::string>& values);

// ascending numbers as runs: "1..3, 5, 7..8"; "-" for none
std::string formatIntRuns(const std::vector<int>& values);

// single-quoted POSIX shell argument
std::string shellQuote(const std::string& text);
// "<part> (<percent of whole>%)", 0% for whole == 0
std::string formatCountPercent(uint64_t part, uint64_t whole);
// lower-case hex of size bytes
std::string hexOfBytes(const uint8_t* data, size_t size);
// exactly 2 * size hex digits (any case) into size bytes
bool        bytesOfHex(std::string_view hex, uint8_t* data, size_t size);








#endif //STRLIB_H
