#ifndef BASE_HTTP_INTERFACE_H
#define BASE_HTTP_INTERFACE_H

// Runtime of the generated HTTP interface implementations (http_interface_generator): JSON values with the schema
// checks of the interface description, the standard error object {code, message} and the client requests.

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <system_error>
#include <type_traits>
#include <vector>

#include <json/json.h>

#include "lib/server/server.h"

bool parseJsonText(const std::string& text, Json::Value& json, std::string& error);
std::string writeJsonText(const Json::Value& json);

// A JSON object with the required members and, unless additional is true, no other members.
bool checkJsonObject(const Json::Value& json, const std::string& path, const std::vector<std::string>& required,
    const std::vector<std::string>& known, bool additional, std::string& error);
bool readJsonBoolean(const Json::Value& json, const std::string& path, bool& value, std::string& error);
bool readJsonNumber(const Json::Value& json, const std::string& path, double& value, std::string& error);
bool readJsonString(const Json::Value& json, const std::string& path, std::optional<size_t> minLength,
    std::optional<size_t> maxLength, std::string& value, std::string& error);

// An integer within the schema bounds and the range of T.
template<typename T>
bool readJsonInteger(const Json::Value& json, const std::string& path, std::optional<long long> minimum,
        std::optional<long long> maximum, T& value, std::string& error) {
    static_assert(std::is_integral_v<T> && !std::is_same_v<T, bool>, "readJsonInteger requires an integer type");
    if constexpr (std::is_unsigned_v<T>) {
        if (!json.isUInt64()) {
            error = path + ": must be a non-negative integer";
            return false;
        }
        const unsigned long long number = json.asUInt64();
        if (number > std::numeric_limits<T>::max() ||
                (minimum && *minimum > 0 && number < static_cast<unsigned long long>(*minimum)) ||
                (maximum && (*maximum < 0 || number > static_cast<unsigned long long>(*maximum)))) {
            error = path + ": " + std::to_string(number) + " is out of range";
            return false;
        }
        value = static_cast<T>(number);
    } else {
        if (!json.isInt64()) {
            error = path + ": must be an integer";
            return false;
        }
        const long long number = json.asInt64();
        if (number < std::numeric_limits<T>::min() || number > std::numeric_limits<T>::max() ||
                (minimum && number < *minimum) || (maximum && number > *maximum)) {
            error = path + ": " + std::to_string(number) + " is out of range";
            return false;
        }
        value = static_cast<T>(number);
    }
    return true;
}

template<typename T>
Json::Value integerToJson(T value) {
    static_assert(std::is_integral_v<T> && !std::is_same_v<T, bool>, "integerToJson requires an integer type");
    if constexpr (std::is_unsigned_v<T>) {
        return Json::Value(static_cast<Json::UInt64>(value));
    } else {
        return Json::Value(static_cast<Json::Int64>(value));
    }
}

// A JSON object member name as a map key: an integer key is a decimal number.
template<typename K>
bool readJsonMapKey(const std::string& text, const std::string& path, K& key, std::string& error) {
    if constexpr (std::is_integral_v<K>) {
        const auto result = std::from_chars(text.data(), text.data() + text.size(), key);
        if (text.empty() || result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
            error = path + ": member name " + text + " must be an integer";
            return false;
        }
    } else {
        key = text;
    }
    return true;
}

template<typename K>
std::string mapKeyToText(const K& key) {
    if constexpr (std::is_integral_v<K>) {
        return std::to_string(key);
    } else {
        return key;
    }
}

// Server side: the standard error object (its code follows from the status) and a JSON success response.
void respondHttpInterfaceError(ServerResponse& response, int status, const std::string& message);
void respondHttpInterfaceJson(ServerResponse& response, const Json::Value& json);

// Client side: sends the request to /api/<component><path>; on 200 parses the JSON response (if expected),
// otherwise returns the message of the standard error object or a transport error.
bool requestHttpInterface(const std::string& host, uint16_t port, const std::string& method, const std::string& path,
    const std::string& body, bool responseExpected, Json::Value& json, std::string& error);

#endif // BASE_HTTP_INTERFACE_H
