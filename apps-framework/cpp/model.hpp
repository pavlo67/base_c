#pragma once
#include <httplib.h>
#include <json/json.h>
#include <filesystem>
#include <string>

namespace fs = std::filesystem;
void reply(httplib::Response& response, const Json::Value& value, int status = 200);
void error(httplib::Response& response, const std::string& code, const std::string& message, int status = 400);
fs::path safe_path(const fs::path& root, const std::string& input);
std::string param(const httplib::Request& request, const char* name);
