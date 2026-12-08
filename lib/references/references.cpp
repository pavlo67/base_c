#include "references.hpp"

#include "defines_base.h"

#include <fstream>
#include <sstream>

static bool referenceRangeFromJson(const Json::Value& value, ReferenceRange& range, std::string& error);
static Json::Value referenceRangeToJson(const ReferenceRange& range);

bool readReferencesFile(const std::string& filepath, std::vector<Reference>& references, std::string& error) {
    std::ifstream file(filepath);
    if (!file) {
        error = "cannot open " + filepath;
        return false;
    }
    references.clear();
    std::string line;
    unsigned lineNumber = 0;
    Json::CharReaderBuilder builder;
    while (std::getline(file, line)) {
        ++lineNumber;
        if (line.empty()) {
            continue;
        }
        Json::Value value;
        std::string parseErrors;
        std::istringstream input(line);
        if (!Json::parseFromStream(builder, input, &value, &parseErrors)) {
            error = "line #" + std::to_string(lineNumber) + " is not JSON: " + parseErrors;
            return false;
        }
        Reference reference;
        if (!referenceFromJson(value, reference, error)) {
            error = "line #" + std::to_string(lineNumber) + ": " + error;
            return false;
        }
        references.push_back(reference);
    }
    return true;
}

bool writeReferencesFile(const std::string& filepath, const std::vector<Reference>& references, std::string& error) {
    std::ofstream file(filepath);
    if (!file) {
        error = "cannot write " + filepath;
        return false;
    }
    Json::StreamWriterBuilder builder;
    builder["indentation"] = "";
    for (const Reference& reference : references) {
        file << Json::writeString(builder, referenceToJson(reference)) << '\n';
        if (!file) {
            error = "cannot write a reference to " + filepath;
            return false;
        }
    }
    return true;
}

std::string referencesFilename(const std::string& identifier) {
    return identifier + REFERENCES_FILE_SUFFIX;
}

Json::Value referenceToJson(const Reference& reference) {
    Json::Value value(Json::arrayValue);
    value.append(reference.type);
    value.append(reference.key);
    value.append(reference.info);
    Json::Value refs(Json::arrayValue);
    for (const ReferenceRange& range : reference.refs) {
        refs.append(referenceRangeToJson(range));
    }
    value.append(refs);
    return value;
}

bool referenceFromJson(const Json::Value& value, Reference& reference, std::string& error) {
    if (!value.isArray() || value.size() != 4) {
        error = "reference must be a four-element JSON array [type, key, info, refs]";
        return false;
    }
    if (!value[0].isString() || !value[1].isString() || !value[3].isArray()) {
        error = "reference type and key must be strings and refs must be an array";
        return false;
    }
    reference.type = value[0].asString();
    reference.key = value[1].asString();
    reference.info = value[2];
    reference.refs.clear();
    for (const Json::Value& rangeValue : value[3]) {
        ReferenceRange range;
        if (!referenceRangeFromJson(rangeValue, range, error)) {
            return false;
        }
        reference.refs.push_back(range);
    }
    return true;
}

std::string referenceInfoText(const Reference& reference) {
    Json::StreamWriterBuilder builder;
    builder["indentation"] = "";
    return Json::writeString(builder, reference.info);
}

static bool referenceRangeFromJson(const Json::Value& value, ReferenceRange& range, std::string& error) {
    if (!value.isArray() || value.size() != 3 || !value[0].isString() || !value[1].isString() || !value[2].isString()) {
        error = "each refs item must be [baseRef, refStart, refFinish] strings";
        return false;
    }
    range.baseRef = value[0].asString();
    range.refStart = value[1].asString();
    range.refFinish = value[2].asString();
    return true;
}

static Json::Value referenceRangeToJson(const ReferenceRange& range) {
    Json::Value value(Json::arrayValue);
    value.append(range.baseRef);
    value.append(range.refStart);
    value.append(range.refFinish);
    return value;
}
