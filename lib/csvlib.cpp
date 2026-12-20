#include "csvlib.h"

#include <cmath>
#include <cstdio>

std::string csvEscape(const std::string& s) {
    bool needsQuotes = false;
    for (char c : s) {
        if (c == ',' || c == '"' || c == '\n' || c == '\r') {
            needsQuotes = true;
            break;
        }
    }
    if (!needsQuotes) return s;

    std::string out = "\"";
    for (char c : s) {
        if (c == '"') out += "\"\"";
        else out += c;
    }
    out += "\"";
    return out;
}

std::string boolCsv(bool v) {
    return v ? "1" : "0";
}

std::string doubleCsv(double v, int decimals) {
    if (std::isnan(v)) { return ""; }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    return buf;
}
