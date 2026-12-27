#include "model.hpp"

#include "defines_base.h"
#include "../../../lib/references/references.hpp"
#include <algorithm>
#include <cstdio>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <vector>

// a failed file operation: the error code and the HTTP status of the reply
struct FilesFailure {
    std::string code;
    std::string message;
    int status;
};

using FilesOperation = bool (*)(const fs::path& root, const Json::Value& body, Json::Value& result, FilesFailure& failure);

static Json::Value list_files(const fs::path& root, const std::string& input);
static Json::Value list_references(const fs::path& root, const std::string& input);
static void register_files_operation(httplib::Server& server, const fs::path& root, const std::string& action, FilesOperation operation);
static bool copy_files_entry(const fs::path& root, const Json::Value& body, Json::Value& result, FilesFailure& failure);
static bool move_files_entry(const fs::path& root, const Json::Value& body, Json::Value& result, FilesFailure& failure);
static bool create_files_entry(const fs::path& root, const Json::Value& body, Json::Value& result, FilesFailure& failure);
static bool delete_files_entry(const fs::path& root, const Json::Value& body, Json::Value& result, FilesFailure& failure);
static bool resolve_files_transfer(const fs::path& root, const Json::Value& body, fs::path& source, fs::path& target, FilesFailure& failure);
static bool copy_files_tree(const fs::path& source, const fs::path& target, FilesFailure& failure);
static bool files_body_strings(const Json::Value& body, std::initializer_list<const char*> names, FilesFailure& failure);
static bool is_path_within(const fs::path& path, const fs::path& base);
static bool is_references_filename(const std::string& name);

void register_files(httplib::Server& server, const fs::path& root) {
    server.Get("/api/files/list", [root](const auto& request, auto& response) {
        const std::string path = param(request, "path");
        try {
            reply(response, list_files(root, path));
        } catch (...) {
            error(response, "INVALID_PATH", "Path unavailable: " + path);
        }
    });
    server.Get("/api/files/references", [root](const auto& request, auto& response) {
        try {
            reply(response, list_references(root, param(request, "path")));
        } catch (const std::exception& exception) {
            error(response, "INVALID_REFERENCES", exception.what());
        }
    });
    register_files_operation(server, root, "copy", copy_files_entry);
    register_files_operation(server, root, "move", move_files_entry);
    register_files_operation(server, root, "create", create_files_entry);
    register_files_operation(server, root, "delete", delete_files_entry);
}

static Json::Value list_files(const fs::path& root, const std::string& input) {
    auto path = safe_path(root, input);
    std::vector<Json::Value> entries;
    for (const auto& entry : fs::directory_iterator(path)) {
        if (entry.is_symlink()) { continue; }
        bool directory = entry.is_directory();
        if (!directory && !entry.is_regular_file()) { continue; }
        Json::Value item(Json::objectValue);
        item["name"] = entry.path().filename().string();
        item["directory"] = directory;
        item["size"] = Json::UInt64(directory ? 0 : entry.file_size());
        item["references"] = !directory && is_references_filename(item["name"].asString());
        entries.push_back(item);
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) {
        if (a["directory"] != b["directory"]) { return a["directory"].asBool(); }
        return a["name"].asString() < b["name"].asString();
    });
    Json::Value result(Json::objectValue);
    result["path"] = path.generic_string();
    result["absolutePath"] = path.generic_string();
    result["entries"] = Json::Value(Json::arrayValue);
    for (const auto& entry : entries) { result["entries"].append(entry); }
    return result;
}

static Json::Value list_references(const fs::path& root, const std::string& input) {
    auto path = safe_path(root, input);
    if (!fs::is_regular_file(path) || !is_references_filename(path.filename().string())) {
        throw std::runtime_error("Not a .references.jlist file");
    }
    std::vector<Reference> references;
    std::string readError;
    if (!readReferencesFile(path.string(), references, readError)) {
        throw std::runtime_error(readError);
    }
    Json::Value result(Json::objectValue);
    result["path"] = path.generic_string();
    result["absolutePath"] = path.generic_string();
    result["entries"] = Json::Value(Json::arrayValue);
    for (const Reference& reference : references) {
        Json::Value item(Json::objectValue);
        item["name"] = reference.key;
        item["type"] = reference.type;
        item["info"] = referenceInfoText(reference);
        item["refs"] = Json::Value(Json::arrayValue);
        for (const ReferenceRange& range : reference.refs) {
            Json::Value jsonRange(Json::objectValue);
            jsonRange["baseRef"] = range.baseRef;
            jsonRange["refStart"] = range.refStart;
            jsonRange["refFinish"] = range.refFinish;
            item["refs"].append(jsonRange);
        }
        result["entries"].append(item);
    }
    return result;
}

static bool is_references_filename(const std::string& name) {
    constexpr const char* suffix = REFERENCES_FILE_SUFFIX;
    return name.size() >= std::char_traits<char>::length(suffix)
        && name.compare(name.size() - std::char_traits<char>::length(suffix), std::char_traits<char>::length(suffix), suffix) == 0;
}

// POST /api/files/<action> with a JSON object body; the operation result or its failure is the reply
static void register_files_operation(httplib::Server& server, const fs::path& root, const std::string& action, FilesOperation operation) {
    server.Post("/api/files/" + action, [root, operation](const auto& request, auto& response) {
        Json::CharReaderBuilder builder;
        Json::Value body;
        std::string errors;
        std::istringstream input(request.body);
        if (!Json::parseFromStream(builder, input, &body, &errors) || !body.isObject()) {
            error(response, "INVALID_REQUEST", "A JSON object body is required");
            return;
        }
        Json::Value result(Json::objectValue);
        FilesFailure failure;
        if (operation(root, body, result, failure)) {
            reply(response, result);
        } else {
            error(response, failure.code, failure.message, failure.status);
        }
    });
}

// body: {source, target}; a directory is copied recursively
static bool copy_files_entry(const fs::path& root, const Json::Value& body, Json::Value& result, FilesFailure& failure) {
    fs::path source;
    fs::path target;
    if (!resolve_files_transfer(root, body, source, target, failure) || !copy_files_tree(source, target, failure)) {
        return false;
    }
    result["path"] = target.generic_string();
    return true;
}

// body: {source, target}; between file systems the entry is copied and then removed
static bool move_files_entry(const fs::path& root, const Json::Value& body, Json::Value& result, FilesFailure& failure) {
    fs::path source;
    fs::path target;
    if (!resolve_files_transfer(root, body, source, target, failure)) {
        return false;
    }
    std::error_code renameError;
    fs::rename(source, target, renameError);
    if (renameError == std::errc::cross_device_link) {
        if (!copy_files_tree(source, target, failure)) {
            return false;
        }
        std::error_code removeError;
        fs::remove_all(source, removeError);
        if (removeError) {
            failure = {"MOVE_FAILED", "Copied, but cannot remove " + source.generic_string() + ": " + removeError.message(), 500};
            return false;
        }
    } else if (renameError) {
        failure = {"MOVE_FAILED", "Cannot move " + source.generic_string() + " -> " + target.generic_string() + ": " + renameError.message(), 500};
        return false;
    }
    result["path"] = target.generic_string();
    return true;
}

// body: {directory, name, kind}; kind "directory" or "file" (an empty file, as touch creates it)
static bool create_files_entry(const fs::path& root, const Json::Value& body, Json::Value& result, FilesFailure& failure) {
    if (!files_body_strings(body, {"directory", "name", "kind"}, failure)) {
        return false;
    }
    const std::string name = body["name"].asString();
    const std::string kind = body["kind"].asString();
    if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos) {
        failure = {"INVALID_NAME", "Invalid name: " + name, 400};
        return false;
    }
    if (kind != "directory" && kind != "file") {
        failure = {"INVALID_REQUEST", "kind must be directory or file: " + kind, 400};
        return false;
    }
    fs::path directory;
    try {
        directory = safe_path(root, body["directory"].asString());
    } catch (...) {
        failure = {"INVALID_PATH", "Path unavailable: " + body["directory"].asString(), 400};
        return false;
    }
    if (!fs::is_directory(directory)) {
        failure = {"INVALID_PATH", "Not a directory: " + directory.generic_string(), 400};
        return false;
    }
    const fs::path target = directory / name;
    std::error_code existsError;
    if (fs::exists(fs::symlink_status(target, existsError))) {
        failure = {"TARGET_EXISTS", "Target already exists: " + target.generic_string(), 409};
        return false;
    }
    if (kind == "directory") {
        std::error_code createError;
        if (!fs::create_directory(target, createError)) {
            failure = {"CREATE_FAILED", "Cannot create directory " + target.generic_string() + ": " + createError.message(), 500};
            return false;
        }
    } else {
        FILE* file = fopen(target.c_str(), "wx");
        if (!file) {
            failure = {"CREATE_FAILED", "Cannot create file " + target.generic_string(), 500};
            return false;
        }
        fclose(file);
    }
    result["path"] = target.generic_string();
    return true;
}

// body: {path}; a directory is removed with all its contents; neither a file system root nor the application root
static bool delete_files_entry(const fs::path& root, const Json::Value& body, Json::Value& result, FilesFailure& failure) {
    if (!files_body_strings(body, {"path"}, failure)) {
        return false;
    }
    fs::path path;
    try {
        path = safe_path(root, body["path"].asString());
    } catch (...) {
        failure = {"INVALID_PATH", "Path unavailable: " + body["path"].asString(), 400};
        return false;
    }
    std::error_code rootError;
    if (path == path.root_path() || fs::equivalent(path, root, rootError)) {
        failure = {"INVALID_PATH", "Refusing to delete " + path.generic_string(), 400};
        return false;
    }
    std::error_code removeError;
    fs::remove_all(path, removeError);
    if (removeError) {
        failure = {"DELETE_FAILED", "Cannot delete " + path.generic_string() + ": " + removeError.message(), 500};
        return false;
    }
    result["path"] = path.generic_string();
    return true;
}

// target: an existing directory receives the source under its own name, otherwise it is the new path (its parent must exist)
static bool resolve_files_transfer(const fs::path& root, const Json::Value& body, fs::path& source, fs::path& target, FilesFailure& failure) {
    if (!files_body_strings(body, {"source", "target"}, failure)) {
        return false;
    }
    const std::string sourceInput = body["source"].asString();
    const std::string targetInput = body["target"].asString();
    try {
        source = safe_path(root, sourceInput);
        const fs::path requested(targetInput);
        const fs::path candidate = requested.is_absolute() ? requested : root / requested;
        target = fs::is_directory(candidate) ? fs::canonical(candidate) / source.filename() : fs::weakly_canonical(candidate);
    } catch (...) {
        failure = {"INVALID_PATH", "Path unavailable: " + sourceInput + " -> " + targetInput, 400};
        return false;
    }
    if (!fs::is_directory(target.parent_path())) {
        failure = {"INVALID_PATH", "Target directory unavailable: " + target.parent_path().generic_string(), 400};
        return false;
    }
    std::error_code existsError;
    if (fs::exists(fs::symlink_status(target, existsError))) {
        failure = {"TARGET_EXISTS", "Target already exists: " + target.generic_string(), 409};
        return false;
    }
    if (fs::is_directory(source) && is_path_within(target, source)) {
        failure = {"INVALID_PATH", "Cannot put a directory into itself: " + source.generic_string() + " -> " + target.generic_string(), 400};
        return false;
    }
    return true;
}

static bool copy_files_tree(const fs::path& source, const fs::path& target, FilesFailure& failure) {
    std::error_code copyError;
    fs::copy(source, target, fs::copy_options::recursive | fs::copy_options::copy_symlinks, copyError);
    if (copyError) {
        failure = {"COPY_FAILED", "Cannot copy " + source.generic_string() + " -> " + target.generic_string() + ": " + copyError.message(), 500};
        return false;
    }
    return true;
}

static bool files_body_strings(const Json::Value& body, std::initializer_list<const char*> names, FilesFailure& failure) {
    for (const char* name : names) {
        if (!body[name].isString()) {
            failure = {"INVALID_REQUEST", std::string(name) + " JSON string is required", 400};
            return false;
        }
    }
    return true;
}

// both paths are canonical (or weakly canonical)
static bool is_path_within(const fs::path& path, const fs::path& base) {
    auto pathPart = path.begin();
    for (auto basePart = base.begin(); basePart != base.end(); ++basePart, ++pathPart) {
        if (pathPart == path.end() || *pathPart != *basePart) {
            return false;
        }
    }
    return true;
}
