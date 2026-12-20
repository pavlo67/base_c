#include "commands_parse.h"

#include <json/json.h>

#include <cstring>
#include <cstdio>
#include <limits>
#include <sstream>
#include <string>
#include <type_traits>

namespace {
const std::string ON_MAKE_COMMAND = "[makeCommand()]";

std::string jsonValue(const Json::Value& value) {
    Json::StreamWriterBuilder builder;
    builder["indentation"] = "";
    return Json::writeString(builder, value);
}

bool fail(std::string& error, const std::string& publicError, const std::string& details) {
    error = publicError;
    printf("%s ERROR: %s\n", ON_MAKE_COMMAND.c_str(), details.c_str());
    return false;
}

size_t fieldSize(FieldType type) {
    switch (type) {
    case FieldType::uint8: case FieldType::int8: case FieldType::boolean: return 1;
    case FieldType::uint16: case FieldType::int16: return 2;
    case FieldType::uint32: case FieldType::int32: case FieldType::float32: return 4;
    case FieldType::uint64: case FieldType::int64: case FieldType::float64: return 8;
    case FieldType::char8byte: return 8;
    case FieldType::char16byte: return 16;
    case FieldType::char24byte: return 24;
    case FieldType::char32byte: return 32;
    case FieldType::char40byte: return 40;
    case FieldType::char48byte: return 48;
    case FieldType::char56byte: return 56;
    case FieldType::char64byte: return 64;
    case FieldType::char96byte: return 96;
    case FieldType::char128byte: return 128;
    case FieldType::char160byte: return 160;
    case FieldType::char192byte: return 192;
    case FieldType::char224byte: return 224;
    case FieldType::char240byte: return 240;
    case FieldType::yamlScalar: return 0;
    case FieldType::none: return 0;
    default: return 0;
    }
}

bool isCharField(FieldType type) {
    return type >= FieldType::char8byte && type <= FieldType::char240byte;
}

template <typename T>
bool appendInteger(const Json::Value& value, std::string& params) {
    T result{};
    if constexpr (std::is_signed_v<T>) {
        if (!value.isInt64()) { return false; }
        const auto number = value.asInt64();
        if (number < static_cast<Json::Int64>(std::numeric_limits<T>::min()) ||
            number > static_cast<Json::Int64>(std::numeric_limits<T>::max())) { return false; }
        result = static_cast<T>(number);
    } else {
        if (!value.isUInt64()) { return false; }
        const auto number = value.asUInt64();
        if (number > static_cast<Json::UInt64>(std::numeric_limits<T>::max())) { return false; }
        result = static_cast<T>(number);
    }
    params.append(reinterpret_cast<const char*>(&result), sizeof(result));
    return true;
}

template <typename T>
bool appendFloat(const Json::Value& value, std::string& params) {
    if (!value.isNumeric()) { return false; }
    const T result = static_cast<T>(value.asDouble());
    params.append(reinterpret_cast<const char*>(&result), sizeof(result));
    return true;
}

bool appendField(const Json::Value& value, FieldType type, std::string& params) {
    switch (type) {
    case FieldType::uint8: return appendInteger<uint8_t>(value, params);
    case FieldType::uint16: return appendInteger<uint16_t>(value, params);
    case FieldType::uint32: return appendInteger<uint32_t>(value, params);
    case FieldType::uint64: return appendInteger<uint64_t>(value, params);
    case FieldType::int8: return appendInteger<int8_t>(value, params);
    case FieldType::int16: return appendInteger<int16_t>(value, params);
    case FieldType::int32: return appendInteger<int32_t>(value, params);
    case FieldType::int64: return appendInteger<int64_t>(value, params);
    case FieldType::float32: return appendFloat<float>(value, params);
    case FieldType::float64: return appendFloat<double>(value, params);
    case FieldType::boolean:
        if (!value.isBool() && (!value.isUInt() || value.asUInt() > 1)) { return false; }
        params.push_back(value.isBool() ? static_cast<char>(value.asBool()) : static_cast<char>(value.asUInt()));
        return true;
    default: break;
    }
    if (!isCharField(type) || !value.isString()) { return false; }
    const size_t size = fieldSize(type);
    const std::string text = value.asString();
    if (text.size() > size) { return false; }
    params.append(text);
    params.append(size - text.size(), '\0');
    return true;
}

bool expectedParamsSize(cmd_id_t id, size_t& result, std::string& error) {
    const cmd_def_t* definition = findCommandDefinition(id);
    if (!definition) {
        return fail(error, "bad command definition", "invalid compact command id=" + std::to_string(id));
    }
    result = 0;
    for (size_t fieldIndex = 0; fieldIndex < 16; ++fieldIndex) {
        const auto type = definition->fields[fieldIndex].type;
        if (type == FieldType::none) { return true; }
        const size_t size = fieldSize(type);
        if (size == 0) {
            return fail(error, "bad command definition", "unsupported field type at index=" + std::to_string(fieldIndex));
        }
        result += size;
    }
    return true;
}
} // namespace

bool parseCommandMessage(const std::string& data, Json::Value& message, std::string& error) {
    Json::Value root;
    Json::CharReaderBuilder builder;
    std::string parseErrors;
    std::istringstream input(data);
    if (!Json::parseFromStream(builder, input, &root, &parseErrors)) {
        return fail(error, "invalid JSON", "invalid JSON; parser says: " + parseErrors + "; data=" + data);
    }
    message = root["message"];
    if (!message.isObject()) {
        return fail(error, "MAVLink2Rest message is missing", "root.message must be object; value=" + jsonValue(message));
    }
    return true;
}


bool makeCommand(const std::string& data, cmd_t& command, std::string& error) {
    error.clear();
    const commands_contract_t* contract = commandsContract();
    if (!contract) {
        return fail(error, "commands contract is unavailable", "setCommandsContract() was not called");
    }
    const cmd_def_t* commands = contract->definitions;
    const uint32_t baseIndex = contract->baseIndex;
    Json::Value message;
    if (!parseCommandMessage(data, message, error)) { return false; }

    const bool hasId = message.isMember("id");
    const bool hasType = message.isMember("type");
    uint32_t mavlinkId = 0;
    size_t index = 256;
    if (hasId) {
        if (!message["id"].isUInt()) {
            return fail(error, "invalid message.id", "message.id must be uint; value=" + jsonValue(message["id"]));
        }
        mavlinkId = message["id"].asUInt();
        if (mavlinkId < baseIndex || mavlinkId - baseIndex > 255) {
            return fail(error, "unknown command id", "message.id=" + std::to_string(mavlinkId) + " is outside supported range");
        }
        index = static_cast<size_t>(mavlinkId - baseIndex);
        if (commands[index].name[0] == '\0') {
            return fail(error, "unknown command id", "message.id=" + std::to_string(mavlinkId) + " has no command definition");
        }
    } else if (hasType) {
        if (!message["type"].isString()) {
            return fail(error, "invalid message.type", "message.type must be string; value=" + jsonValue(message["type"]));
        }
        const std::string type = message["type"].asString();
        for (size_t candidate = 0; candidate < 256; ++candidate) {
            if (commands[candidate].name[0] != '\0' && type == commands[candidate].name) {
                index = candidate;
                mavlinkId = static_cast<uint32_t>(baseIndex + candidate);
                break;
            }
        }
        if (index == 256) {
            return fail(error, "unknown command type", "message.type=" + jsonValue(message["type"]) + " was not found");
        }
    } else {
        return fail(error, "MAVLink2Rest message.id/message.type is missing", "message=" + jsonValue(message));
    }

    if (commands[index].id != index || index + baseIndex != mavlinkId) {
        return fail(error, "bad command definition", "compact command metadata mismatch at index=" + std::to_string(index));
    }
    if (hasType && (!message["type"].isString() || message["type"].asString() != commands[index].name)) {
        return fail(error, message["type"].isString() ? "bad request" : "invalid message.type",
                    "message.type does not match command at index=" + std::to_string(index));
    }

    command = {};
    command.id = static_cast<cmd_id_t>(index);
    for (size_t fieldIndex = 0; fieldIndex < 16; ++fieldIndex) {
        const auto& field = commands[index].fields[fieldIndex];
        if (field.type == FieldType::none) { break; }
        if (fieldSize(field.type) == 0) {
            return fail(error, "bad command definition", "unsupported field type at index=" + std::to_string(fieldIndex));
        }
        if (!message.isMember(field.name) && field.enumID != 0) {
            command.params.append(fieldSize(field.type), '\0');
            continue;
        }
        if (!message.isMember(field.name)) {
            return fail(error, "missing field: " + std::string(field.name), "message=" + jsonValue(message));
        }
        if (!appendField(message[field.name], field.type, command.params)) {
            return fail(error, "invalid field: " + std::string(field.name),
                        "field value=" + jsonValue(message[field.name]) + "; command index=" + std::to_string(index));
        }
    }
    return true;
}

bool command2Atomic(const cmd_t& command, cmd_atomic_t& atomicCommand, std::string& error) {
    error.clear();
    const cmd_def_t* definition = findCommandDefinition(command.id);
    if (definition && definition->packet) {
        return fail(error, "not a command", "id=" + std::to_string(command.id) + " is a state packet of the workers");
    }
    size_t expectedSize = 0;
    if (!expectedParamsSize(command.id, expectedSize, error)) { return false; }
    if (command.params.size() != expectedSize) {
        return fail(error, "invalid command payload", "command id=" + std::to_string(command.id) +
                    "; payload size=" + std::to_string(command.params.size()) +
                    "; expected=" + std::to_string(expectedSize));
    }
    if (command.params.size() > 5) { return false; }
    atomicCommand = {};
    atomicCommand.id = static_cast<cmd_atomic_id_t>(command.id);
    if (!command.params.empty()) {
        std::memcpy(atomicCommand.params, command.params.data(), command.params.size());
    }
    return true;
}

bool makeAtomicCommand(const std::string& data, cmd_atomic_t& command, std::string& error) {
    cmd_t fullCommand;
    if (!makeCommand(data, fullCommand, error)) { return false; }
    if (!command2Atomic(fullCommand, command, error)) {
        if (error.empty()) { error = "command payload exceeds atomic size"; }
        return false;
    }
    return true;
}
