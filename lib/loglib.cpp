#include <cctype>
#include <chrono>
#include <cstdarg>
#include <ctime>
#include <iterator>

#include "loglib.h"

static void printLogArguments(FILE* log, bool console, const char* format, va_list arguments);

void logPrintf(FILE* log, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    printLogArguments(log, true, format, arguments);
    va_end(arguments);
}

void logFilePrintf(FILE* log, const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    printLogArguments(log, false, format, arguments);
    va_end(arguments);
}

bool isProgressLine(const char* text) {
    if (!text || *text != '#') { return false; }
    const char* position = text + 1;
    if (!std::isdigit(static_cast<unsigned char>(*position))) { return false; }
    while (std::isdigit(static_cast<unsigned char>(*position))) { ++position; }
    if (*position != '/') { return false; }
    ++position;
    return std::isdigit(static_cast<unsigned char>(*position));
}

std::string makeTimestamp() {
    const auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    return std::to_string(timestamp);
}

std::string makeDateTimestamp() {
    const auto now = std::chrono::system_clock::now();
    const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    const std::tm* localTime = std::localtime(&time);
    if (!localTime) {
        return makeTimestamp();
    }
    char dateTime[std::size("yyyy_mm_dd_hh_mm_ss")];
    std::strftime(dateTime, sizeof(dateTime), "%Y_%m_%d_%H_%M_%S", localTime);
    char timestamp[sizeof(dateTime) + 8];
    snprintf(timestamp, sizeof(timestamp), "%s_%03lld", dateTime, static_cast<long long>(milliseconds.count()));
    return timestamp;
}

std::string formatTimeCustom(std::time_t t) {
    char timeString[std::size("yyyy-mm-ddThh:mm:ss")];
    std::strftime(std::data(timeString), std::size(timeString),"%FT%T", std::localtime(&t));
    return timeString;
}

std::string formatTimeForPath(std::time_t t) {
    char timeString[std::size("yyyy_mm_dd_hh_mm_ss")];
    std::strftime(std::data(timeString), std::size(timeString), "%Y_%m_%d_%H_%M_%S", std::localtime(&t));
    return timeString;
}

// the formatted text to stdout (if console) and to log (if not nullptr, progress lines are skipped)
static void printLogArguments(FILE* log, bool console, const char* format, va_list arguments) {
    constexpr size_t BUFFER_SIZE = 1024;
    char buffer[BUFFER_SIZE];
    va_list retryArguments;
    va_copy(retryArguments, arguments);
    const int length = vsnprintf(buffer, BUFFER_SIZE, format, arguments);
    if (length < 0) {
        va_end(retryArguments);
        return;
    }
    std::string large;
    const char* text = buffer;
    if (static_cast<size_t>(length) >= BUFFER_SIZE) {
        large.resize(static_cast<size_t>(length) + 1);
        vsnprintf(large.data(), large.size(), format, retryArguments);
        text = large.c_str();
    }
    va_end(retryArguments);

    if (console) {
        fputs(text, stdout);
        fflush(stdout);
    }
    if (log && !isProgressLine(text)) {
        fputs(text, log);
        fflush(log);
    }
}
