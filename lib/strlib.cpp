#include <unistd.h>

#include "strlib.h"
#include <cstdarg>
#include <cstdio>

std::vector<std::string> split(std::string s, const std::string& delimiter) {
    std::vector<std::string> res;
    while (!s.empty()) {
        // TODO!!! str.find_first_not_of(delimiter);

        size_t pos = s.find(delimiter);
        // printf("%lu / '%s' / %s\n", pos, delimiter.c_str(), s.c_str());
        if (pos >= s.length() || pos == std::string::npos) {
            res.push_back(s);
            break;
        }

        res.push_back(s.substr(0,pos));
        s = s.substr(pos+1);
    }
    return res;
}


void trim(std::string& str) {
    size_t first = str.find_first_not_of(WHITESPACE);
    if (std::string::npos == first) {
        str.clear(); // String is all whitespace
        return;
    }
    str.erase(0, first);

    size_t last = str.find_last_not_of(WHITESPACE);
    if (std::string::npos != last) {
        str.erase(last + 1);
    }
}

std::string stringMapToMultilineString(const std::map<std::string, std::string>& values) {
    std::string text;
    for (const auto& [name, value] : values) {
        text += name + ": " + value + '\n';
    }
    return text;
}

std::string tail(std::string const& src, size_t const length) {
    if (length >= src.size()) { return src; }
    return src.substr(src.size() - length);
}

std::string formatIntRuns(const std::vector<int>& values) {
    std::string text;
    for (size_t valueI = 0; valueI < values.size(); ++valueI) {
        const size_t runFirst = valueI;
        while (valueI + 1 < values.size() && values[valueI + 1] == values[valueI] + 1) {
            ++valueI;
        }
        if (!text.empty()) {
            text += ", ";
        }
        text += std::to_string(values[runFirst]);
        if (valueI > runFirst) {
            text += ".." + std::to_string(values[valueI]);
        }
    }
    return text.empty() ? "-" : text;
}

std::string shellQuote(const std::string& text) {
    std::string quoted = "'";
    for (const char character : text) {
        if (character == '\'') {
            quoted += "'\\''";
        } else {
            quoted += character;
        }
    }
    return quoted + "'";
}

std::string formatCountPercent(uint64_t part, uint64_t whole) {
    char text[64];
    snprintf(text, sizeof(text), "%llu (%.0f%%)", static_cast<unsigned long long>(part),
        whole > 0 ? 100.0 * double(part) / double(whole) : 0.0);
    return text;
}

std::string hexOfBytes(const uint8_t* data, size_t size) {
    constexpr const char* digits = "0123456789abcdef";
    std::string text(size * 2, '0');
    for (size_t i = 0; i < size; i++) {
        text[2 * i] = digits[data[i] >> 4];
        text[2 * i + 1] = digits[data[i] & 0x0F];
    }
    return text;
}

static int hexDigitValue(char character);

bool bytesOfHex(std::string_view hex, uint8_t* data, size_t size) {
    if (hex.size() != size * 2) { return false; }
    for (size_t i = 0; i < size; i++) {
        const int high = hexDigitValue(hex[2 * i]);
        const int low = hexDigitValue(hex[2 * i + 1]);
        if (high < 0 || low < 0) { return false; }
        data[i] = uint8_t((high << 4) | low);
    }
    return true;
}

static int hexDigitValue(char character) {
    if (character >= '0' && character <= '9') { return character - '0'; }
    if (character >= 'a' && character <= 'f') { return character - 'a' + 10; }
    if (character >= 'A' && character <= 'F') { return character - 'A' + 10; }
    return -1;
}
