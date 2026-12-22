#include "http_interface.h"

#include <algorithm>
#include <cstdio>
#include <memory>

#include "lib/server/mongoose/mngs_client.h"

namespace {
    constexpr const char* JSON_CONTENT_TYPE = "application/json";

    const char* errorCodeForStatus(int status);
}

bool parseJsonText(const std::string& text, Json::Value& json, std::string& error) {
    Json::CharReaderBuilder builder;
    Json::CharReaderBuilder::strictMode(&builder.settings_);
    const std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
    std::string parseErrors;
    if (!reader->parse(text.data(), text.data() + text.size(), &json, &parseErrors)) {
        error = "invalid JSON: " + parseErrors;
        return false;
    }
    return true;
}

std::string writeJsonText(const Json::Value& json) {
    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    return Json::writeString(writer, json);
}

bool checkJsonObject(const Json::Value& json, const std::string& path, const std::vector<std::string>& required,
        const std::vector<std::string>& known, bool additional, std::string& error) {
    if (!json.isObject()) {
        error = path + ": must be an object";
        return false;
    }
    for (const std::string& name : required) {
        if (!json.isMember(name)) {
            error = path + ": " + name + " is required";
            return false;
        }
    }
    if (!additional) {
        for (const std::string& name : json.getMemberNames()) {
            if (std::find(known.begin(), known.end(), name) == known.end()) {
                error = path + ": unknown member " + name;
                return false;
            }
        }
    }
    return true;
}

bool readJsonBoolean(const Json::Value& json, const std::string& path, bool& value, std::string& error) {
    if (!json.isBool()) {
        error = path + ": must be a boolean";
        return false;
    }
    value = json.asBool();
    return true;
}

bool readJsonNumber(const Json::Value& json, const std::string& path, double& value, std::string& error) {
    if (!json.isNumeric() || json.isBool()) {
        error = path + ": must be a number";
        return false;
    }
    value = json.asDouble();
    return true;
}

bool readJsonString(const Json::Value& json, const std::string& path, std::optional<size_t> minLength,
        std::optional<size_t> maxLength, std::string& value, std::string& error) {
    if (!json.isString()) {
        error = path + ": must be a string";
        return false;
    }
    const std::string text = json.asString();
    if ((minLength && text.size() < *minLength) || (maxLength && text.size() > *maxLength)) {
        error = path + ": length " + std::to_string(text.size()) + " is out of range";
        return false;
    }
    value = text;
    return true;
}

void respondHttpInterfaceError(ServerResponse& response, int status, const std::string& message) {
    printf("[respondHttpInterfaceError()] ERROR: %d %s\n", status, message.c_str());
    Json::Value root(Json::objectValue);
    root["code"] = errorCodeForStatus(status);
    root["message"] = message;
    response.status = status;
    response.contentType = JSON_CONTENT_TYPE;
    response.body = writeJsonText(root) + "\n";
}

void respondHttpInterfaceJson(ServerResponse& response, const Json::Value& json) {
    response.status = 200;
    response.contentType = JSON_CONTENT_TYPE;
    response.body = writeJsonText(json) + "\n";
}

bool requestHttpInterface(const std::string& host, uint16_t port, const std::string& method, const std::string& path,
        const std::string& body, bool responseExpected, Json::Value& json, std::string& error) {
    constexpr const char* onRequest = "[requestHttpInterface()]";
    const HttpClientResponse response = sendHttpRequest(host, port, method, path, body,
        body.empty() ? std::string{} : JSON_CONTENT_TYPE);
    if (response.status == 0) {
        error = std::string(onRequest) + " ERROR: no response to " + method + " " + path + " from " + host + ":" +
            std::to_string(port);
        return false;
    }
    if (response.status != 200) {
        Json::Value errorObject;
        std::string parseError;
        if (parseJsonText(response.body, errorObject, parseError) && errorObject.isObject() &&
                errorObject["message"].isString()) {
            error = errorObject["message"].asString();
        } else {
            error = std::string(onRequest) + " ERROR: " + method + " " + path + ": HTTP " +
                std::to_string(response.status) + " " + response.body;
        }
        return false;
    }
    if (!responseExpected) {
        json = Json::Value();
        return true;
    }
    if (!parseJsonText(response.body, json, error)) {
        error = std::string(onRequest) + " ERROR: " + method + " " + path + ": " + error;
        return false;
    }
    return true;
}

namespace {
    const char* errorCodeForStatus(int status) {
        switch (status) {
            case 400: return "INVALID_REQUEST";
            case 403: return "FORBIDDEN";
            case 404: return "NOT_FOUND";
            case 503: return "UNAVAILABLE";
            default: return status >= 500 ? "INTERNAL_ERROR" : "REQUEST_FAILED";
        }
    }
}
