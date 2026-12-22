#include "commands_generator.h"

#include <json/json.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>

#include "lib/cpp/cpp.h"

namespace {
    constexpr const char* ON_GENERATE = "[generateCommandsHeader()]";
    constexpr const char* ID_PREFIX = "COMMAND_ID_";

    struct generated_commands_t {
        bool                         baseIndexSet = false;
        uint32_t                     baseIndex = 0;
        std::array<bool, 256>        used{};
        std::array<std::string, 256> definitions{};
        std::set<std::string>        names;
        std::ostringstream           commandIds;
        Json::Value                  messages{Json::arrayValue};
    };

    bool readSource(const commands_source_t& source, const std::map<std::string, uint8_t>& routes,
        generated_commands_t& generated);
    bool readMessage(const commands_source_t& source, Json::ArrayIndex messageIndex, const Json::Value& message,
        const std::map<std::string, uint8_t>& routes, generated_commands_t& generated);
    bool readFields(const commands_source_t& source, Json::ArrayIndex messageIndex, const Json::Value& fields,
        std::ostringstream& body);
    bool fieldValuesValid(const Json::Value& field);
    std::string jsonValue(const Json::Value& value);
    void printMessageError(const commands_source_t& source, Json::ArrayIndex messageIndex, const std::string& text,
        const Json::Value& value);
    void printFieldError(const commands_source_t& source, Json::ArrayIndex messageIndex, Json::ArrayIndex fieldIndex,
        const std::string& text, const Json::Value& value);
}

int generateCommandsHeader(const commands_generator_options_t& options) {
    if (options.sources.empty() || options.outputPath.empty() || options.guard.empty()) {
        printf("%s ERROR: sources, output path and guard are required\n", ON_GENERATE);
        return EXIT_FAILURE;
    }
    generated_commands_t generated;
    std::string sourcePaths;
    for (const auto& source : options.sources) {
        if (!readSource(source, options.routes, generated)) {
            return EXIT_FAILURE;
        }
        sourcePaths += (sourcePaths.empty() ? "" : ", ") + source.path;
    }

    std::ofstream output(options.outputPath, std::ios::trunc);
    if (!output) {
        printf("%s ERROR: can't open output file: %s\n", ON_GENERATE, options.outputPath.c_str());
        return EXIT_FAILURE;
    }
    output << "// AUTO-GENERATED from " << sourcePaths << ". DO NOT EDIT.\n\n"
           << "#ifndef " << options.guard << "\n"
           << "#define " << options.guard << "\n\n";
    for (const auto& include : options.includes) {
        output << "#include \"" << include << "\"\n";
    }
    if (!options.includes.empty()) { output << '\n'; }
    if (!options.baseIndexName.empty()) {
        output << "inline constexpr uint32_t " << options.baseIndexName << " = " << generated.baseIndex << ";\n\n";
    }
    output << generated.commandIds.str();
    if (!options.symbolPrefix.empty()) {
        Json::Value root(Json::objectValue);
        root["base_index"] = generated.baseIndex;
        root["messages"] = generated.messages;
        const std::string prefix = options.symbolPrefix;
        output << "\ninline constexpr char " << prefix << "_commands_contract_json[] = \""
               << escapeCpp(jsonValue(root)) << "\";\n\n"
               << "inline constexpr cmd_def_t " << prefix << "_commands[256] = {\n";
        for (const auto& definition : generated.definitions) {
            output << (definition.empty() ? "    {}" : definition) << ",\n";
        }
        output << "};\n\n"
               << "inline constexpr commands_contract_t " << prefix << "_commands_contract{"
               << generated.baseIndex << ", " << prefix << "_commands_contract_json, " << prefix << "_commands};\n";
    }
    output << "\n#endif\n";
    if (!output) {
        printf("%s ERROR: can't write output file: %s\n", ON_GENERATE, options.outputPath.c_str());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

namespace {
    bool readSource(const commands_source_t& source, const std::map<std::string, uint8_t>& routes,
            generated_commands_t& generated) {
        std::ifstream input(source.path);
        if (!input) {
            printf("%s ERROR: can't open input file: %s\n", ON_GENERATE, source.path.c_str());
            return false;
        }
        Json::Value root;
        Json::CharReaderBuilder builder;
        std::string errors;
        if (!Json::parseFromStream(builder, input, &root, &errors)) {
            printf("%s ERROR: can't parse %s: %s\n", ON_GENERATE, source.path.c_str(), errors.c_str());
            return false;
        }
        if (!root.isObject() || !root["base_index"].isUInt() || !root["messages"].isArray()) {
            printf("%s ERROR: %s: root must be object with uint base_index and array messages; value=%s\n",
                ON_GENERATE, source.path.c_str(), jsonValue(root).c_str());
            return false;
        }
        const uint32_t baseIndex = root["base_index"].asUInt();
        if (generated.baseIndexSet && generated.baseIndex != baseIndex) {
            printf("%s ERROR: %s: base_index %u differs from %u of the previous sources\n", ON_GENERATE,
                source.path.c_str(), baseIndex, generated.baseIndex);
            return false;
        }
        generated.baseIndexSet = true;
        generated.baseIndex = baseIndex;
        const Json::Value& messages = root["messages"];
        for (Json::ArrayIndex messageIndex = 0; messageIndex < messages.size(); ++messageIndex) {
            if (!readMessage(source, messageIndex, messages[messageIndex], routes, generated)) {
                return false;
            }
        }
        return true;
    }

    bool readMessage(const commands_source_t& source, Json::ArrayIndex messageIndex, const Json::Value& message,
            const std::map<std::string, uint8_t>& routes, generated_commands_t& generated) {
        if (!message.isObject()) {
            printMessageError(source, messageIndex, "message must be object", message);
            return false;
        }
        if (!message["id"].isUInt()) {
            printMessageError(source, messageIndex, "field 'id' is missing or is not uint", message);
            return false;
        }
        if (!message["name"].isString() || message["name"].asString().empty()) {
            printMessageError(source, messageIndex, "field 'name' is missing or is not non-empty string", message);
            return false;
        }
        if (message.isMember("description") && !message["description"].isString()) {
            printMessageError(source, messageIndex, "field 'description' must be string", message["description"]);
            return false;
        }
        if (message.isMember("mode") && !message["mode"].isBool()) {
            printMessageError(source, messageIndex, "field 'mode' must be bool", message["mode"]);
            return false;
        }
        if (message.isMember("packet") && !message["packet"].isBool()) {
            printMessageError(source, messageIndex, "field 'packet' must be bool", message["packet"]);
            return false;
        }
        const bool packet = message.get("packet", false).asBool();
        if (packet && (message.get("mode", false).asBool() || !message["routes"].isArray() || !message["routes"].empty() ||
                !message["fields"].isNull())) {
            printMessageError(source, messageIndex, "a packet has no mode, routes or fields (its layout is in the description)",
                message);
            return false;
        }
        if (!message["routes"].isArray()) {
            printMessageError(source, messageIndex, "field 'routes' is missing or is not array", message);
            return false;
        }
        unsigned routeBits = 0;
        for (const auto& route : message["routes"]) {
            const auto it = route.isString() ? routes.find(route.asString()) : routes.end();
            if (it == routes.end()) {
                printMessageError(source, messageIndex, "unknown route", route);
                return false;
            }
            routeBits |= it->second;
        }

        const uint32_t id = message["id"].asUInt();
        if (id < generated.baseIndex || id - generated.baseIndex > 254) {
            printMessageError(source, messageIndex, "field 'id' is outside base_index..base_index+254 (base_index=" +
                std::to_string(generated.baseIndex) + "; compact ID 255 is reserved for worker exit)", message["id"]);
            return false;
        }
        const auto index = static_cast<uint8_t>(id - generated.baseIndex);
        if (generated.used[index]) {
            printMessageError(source, messageIndex, "duplicate compact command index " +
                std::to_string(static_cast<unsigned>(index)), message["id"]);
            return false;
        }
        generated.used[index] = true;
        const std::string name = message["name"].asString();
        if (!generated.names.insert(name).second || name.size() >= 32 ||
                message.get("description", "").asString().size() >= 255) {
            printMessageError(source, messageIndex, "duplicate name or name/description exceeds metadata capacity", message);
            return false;
        }
        if (name.rfind(source.namePrefix, 0) != 0 || name.size() <= source.namePrefix.size() ||
                name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_") != std::string::npos) {
            printMessageError(source, messageIndex, "expected " + source.namePrefix + " identifier", message);
            return false;
        }
        if (source.emitIds) {
            generated.commandIds << "inline constexpr cmd_id_t " << ID_PREFIX << name.substr(source.namePrefix.size())
                                 << " = " << static_cast<unsigned>(index) << ";\n";
        }

        const Json::Value& fields = message["fields"];
        if (!fields.isNull() && (!fields.isArray() || fields.size() > 16)) {
            printMessageError(source, messageIndex, "field 'fields' must be array of up to 16 elements when present", fields);
            return false;
        }
        std::ostringstream body;
        body << "    {" << static_cast<unsigned>(index) << ", \"" << escapeCpp(name) << "\", \""
             << escapeCpp(message.get("description", "").asString()) << "\", {";
        if (!readFields(source, messageIndex, fields, body)) {
            return false;
        }
        body << "}, " << routeBits << ", " << (message.get("mode", false).asBool() ? "true" : "false") << ", "
             << (packet ? "true" : "false") << "}";
        generated.definitions[index] = body.str();
        generated.messages.append(message);
        return true;
    }

    // Commands with fewer than 16 fields get an explicit FieldType::none terminator: zero means FieldType::uint8.
    bool readFields(const commands_source_t& source, Json::ArrayIndex messageIndex, const Json::Value& fields,
            std::ostringstream& body) {
        if (!fields.isArray() || fields.empty()) {
            body << "{FieldType::none, \"\", 0, 0}";
            return true;
        }
        for (Json::ArrayIndex fieldIndex = 0; fieldIndex < fields.size(); ++fieldIndex) {
            const Json::Value& field = fields[fieldIndex];
            if (!field.isObject() || !field["type"].isString()) {
                printFieldError(source, messageIndex, fieldIndex, "field definition must be object with string 'type'", field);
                return false;
            }
            if (!field["name"].isString() || field["name"].asString().empty() || field["name"].asString().size() >= 32) {
                printFieldError(source, messageIndex, fieldIndex, "field 'name' must be non-empty string up to 31 bytes", field);
                return false;
            }
            if (field.isMember("optional") && !field["optional"].isBool()) {
                printFieldError(source, messageIndex, fieldIndex, "field 'optional' must be bool", field["optional"]);
                return false;
            }
            size_t size = 0;
            if (!fieldType(field["type"].asString(), size)) {
                printFieldError(source, messageIndex, fieldIndex, "unsupported field 'type'", field["type"]);
                return false;
            }
            if (field.isMember("values") && !fieldValuesValid(field)) {
                printFieldError(source, messageIndex, fieldIndex,
                    "field 'values' must be a non-empty array of non-empty strings of an integer field", field["values"]);
                return false;
            }
            if (fieldIndex != 0) { body << ", "; }
            body << "{FieldType::" << field["type"].asString() << ", \"" << escapeCpp(field["name"].asString()) << "\", "
                 << (field.get("optional", false).asBool() ? 1 : 0) << ", 0}";
        }
        if (fields.size() < 16) { body << ", {FieldType::none, \"\", 0, 0}"; }
        return true;
    }

    // values: the labels of the integer field values 0..N-1 (the client shows them as a list)
    bool fieldValuesValid(const Json::Value& field) {
        const std::string type = field["type"].asString();
        const bool integer = type.rfind("uint", 0) == 0 || type.rfind("int", 0) == 0;
        const Json::Value& values = field["values"];
        if (!integer || !values.isArray() || values.empty()) { return false; }
        for (const auto& value : values) {
            if (!value.isString() || value.asString().empty()) { return false; }
        }
        return true;
    }

    std::string jsonValue(const Json::Value& value) {
        Json::StreamWriterBuilder builder;
        builder["indentation"] = "";
        return Json::writeString(builder, value);
    }

    void printMessageError(const commands_source_t& source, Json::ArrayIndex messageIndex, const std::string& text,
            const Json::Value& value) {
        printf("%s ERROR: %s: messages[%u]: %s; value=%s\n", ON_GENERATE, source.path.c_str(), messageIndex,
            text.c_str(), jsonValue(value).c_str());
    }

    void printFieldError(const commands_source_t& source, Json::ArrayIndex messageIndex, Json::ArrayIndex fieldIndex,
            const std::string& text, const Json::Value& value) {
        printf("%s ERROR: %s: messages[%u].fields[%u]: %s; value=%s\n", ON_GENERATE, source.path.c_str(), messageIndex,
            fieldIndex, text.c_str(), jsonValue(value).c_str());
    }
}
