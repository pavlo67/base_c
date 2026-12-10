#include "model.hpp"
#include <sstream>
#include <stdexcept>

struct TransferFailure {
    std::string code;
    std::string message;
    int status;
};

static bool move_transfer_file(const fs::path& root, const httplib::Request& request, Json::Value& result, TransferFailure& failure);
static bool json_string_body_field(const httplib::Request& request, const char* name, std::string& value);

void register_transfer(httplib::Server& server, const fs::path& root) {
    server.Post("/api/transfer/move", [root](const auto& request, auto& response) {
        Json::Value result(Json::objectValue);
        TransferFailure failure;
        if (move_transfer_file(root, request, result, failure)) {
            reply(response, result);
        } else {
            error(response, failure.code, failure.message, failure.status);
        }
    });
}

static bool move_transfer_file(const fs::path& root, const httplib::Request& request, Json::Value& result, TransferFailure& failure) {
    std::string sourceInput;
    std::string targetInput;
    if (!json_string_body_field(request, "source", sourceInput) || !json_string_body_field(request, "targetDirectory", targetInput)) {
        failure = {"INVALID_REQUEST", "source and targetDirectory JSON strings are required", 400};
        return false;
    }
    fs::path source;
    fs::path targetDirectory;
    try {
        source = safe_path(root, sourceInput);
        targetDirectory = safe_path(root, targetInput);
    } catch (...) {
        failure = {"INVALID_PATH", "Path unavailable: " + sourceInput + " -> " + targetInput, 400};
        return false;
    }
    if (!fs::is_regular_file(source) || !fs::is_directory(targetDirectory)) {
        failure = {"INVALID_PATH", "Source must be a file and target a directory: " + sourceInput + " -> " + targetInput, 400};
        return false;
    }
    const fs::path target = targetDirectory / source.filename();
    if (fs::exists(target)) {
        failure = {"TARGET_EXISTS", "Target already exists: " + target.generic_string(), 409};
        return false;
    }
    std::error_code renameError;
    fs::rename(source, target, renameError);
    if (renameError) {
        failure = {"MOVE_FAILED", "Cannot move " + source.generic_string() + " -> " + target.generic_string() + ": " + renameError.message(), 500};
        return false;
    }
    result["path"] = target.generic_string();
    return true;
}

static bool json_string_body_field(const httplib::Request& request, const char* name, std::string& value) {
    Json::CharReaderBuilder builder;
    Json::Value body;
    std::string errors;
    std::istringstream input(request.body);
    if (!Json::parseFromStream(builder, input, &body, &errors) || !body.isObject() || !body[name].isString()) {
        return false;
    }
    value = body[name].asString();
    return true;
}
