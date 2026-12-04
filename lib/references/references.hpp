#pragma once

#include <json/json.h>

#include <string>
#include <vector>

struct ReferenceRange {
    std::string baseRef;
    std::string refStart;
    std::string refFinish;
};

struct Reference {
    std::string type;
    std::string key;
    Json::Value info;
    std::vector<ReferenceRange> refs;
};

bool readReferencesFile(const std::string& filepath, std::vector<Reference>& references, std::string& error);
bool writeReferencesFile(const std::string& filepath, const std::vector<Reference>& references, std::string& error);
std::string referencesFilename(const std::string& identifier);
Json::Value referenceToJson(const Reference& reference);
bool referenceFromJson(const Json::Value& value, Reference& reference, std::string& error);
std::string referenceInfoText(const Reference& reference);
