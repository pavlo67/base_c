#include "model.hpp"
#include <stdexcept>

void reply(httplib::Response& response, const Json::Value& value, int status) {
    Json::StreamWriterBuilder writer;
    writer["indentation"] = "";
    response.status = status;
    response.set_content(Json::writeString(writer, value), "application/json");
}

void error(httplib::Response& response, const std::string& code, const std::string& message, int status) {
    Json::Value value(Json::objectValue);
    value["code"] = code;
    value["message"] = message;
    reply(response, value, status);
}

fs::path safe_path(const fs::path& root, const std::string& input) {
    fs::path relative(input);
    if (relative.is_absolute()) { throw std::runtime_error("Absolute path"); }
    auto path = fs::canonical(root / relative);
    auto a = root.begin();
    auto b = path.begin();
    for (; a != root.end(); ++a, ++b) {
        if (b == path.end() || *a != *b) { throw std::runtime_error("Outside root"); }
    }
    return path;
}

std::string param(const httplib::Request& request, const char* name) {
    return request.has_param(name) ? request.get_param_value(name) : "";
}
