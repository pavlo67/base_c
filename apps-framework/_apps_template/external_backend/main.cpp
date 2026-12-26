#include "app.hpp"

#include <httplib.h>
#include <json/json.h>

#include <cstdio>
#include <memory>
#include <string>

static constexpr const char* HOST = "127.0.0.1";
static constexpr int PORT = 8090;
// the API component of the frontend-only application ../frontend (its API_COMPONENT)
static constexpr const char* COMMANDS_PATH = "/api/example/commands";
static constexpr const char* COMMAND_PATH = "/api/example/command";
static constexpr int ECHO_COMMAND_ID = 0;
static constexpr int ADD_COMMAND_ID = 1;
static constexpr int MODE_COMMAND_ID = 2;

static void registerExampleRoutes(httplib::Server& server, const fs::path& root);
static Json::Value commandList();
static void executeCommand(const httplib::Request& request, httplib::Response& response);
static Json::Value commandDescription(int id, const char* name, const char* description);
static Json::Value fieldDescription(const char* name, const char* type);
static bool parseJson(const std::string& text, Json::Value& value, std::string& parseError);

int main(int argc, char** argv) {
    return runApp(argc, argv, "external_backend", HOST, PORT, registerExampleRoutes);
}

static void registerExampleRoutes(httplib::Server& server, const fs::path&) {
    server.Get(COMMANDS_PATH, [](const httplib::Request&, httplib::Response& response) {
        reply(response, commandList());
    });
    server.Post(COMMAND_PATH, executeCommand);
}

// the dynamic commands list (apps-framework js/dynamic-commands.yaml)
static Json::Value commandList() {
    Json::Value result(Json::objectValue);
    result["base_index"] = 0;
    result["messages"] = Json::Value(Json::arrayValue);
    Json::Value echo = commandDescription(ECHO_COMMAND_ID, "echo", "returns the text");
    echo["fields"].append(fieldDescription("text", "string"));
    result["messages"].append(echo);
    Json::Value add = commandDescription(ADD_COMMAND_ID, "add", "returns the sum");
    add["fields"].append(fieldDescription("a", "int32"));
    add["fields"].append(fieldDescription("b", "int32"));
    result["messages"].append(add);
    Json::Value mode = commandDescription(MODE_COMMAND_ID, "mode", "sets the mode, returns an empty response");
    Json::Value modeField = fieldDescription("mode", "uint8");
    modeField["values"].append("off");
    modeField["values"].append("on");
    mode["fields"].append(modeField);
    result["messages"].append(mode);
    return result;
}

static void executeCommand(const httplib::Request& request, httplib::Response& response) {
    constexpr const char* CONTEXT = "[executeCommand()]";
    Json::Value body;
    std::string parseError;
    if (!parseJson(request.body, body, parseError) || !body.isObject() || !body["message"].isObject()
            || !body["message"]["id"].isInt()) {
        printf("%s ERROR: invalid body %s\n", CONTEXT, parseError.c_str());
        error(response, "INVALID_REQUEST", "the body must be {message: {id, <field>: <value>...}}");
        return;
    }
    const Json::Value& message = body["message"];
    const int id = message["id"].asInt();
    if (id == ECHO_COMMAND_ID && message["text"].isString()) {
        Json::Value result(Json::objectValue);
        result["text"] = message["text"];
        reply(response, result);
    } else if (id == ADD_COMMAND_ID && message["a"].isInt() && message["b"].isInt()) {
        Json::Value result(Json::objectValue);
        result["sum"] = message["a"].asInt64() + message["b"].asInt64();
        reply(response, result);
    } else if (id == MODE_COMMAND_ID && message["mode"].isUInt() && message["mode"].asUInt() <= 1) {
        printf("mode: %s\n", message["mode"].asUInt() == 1 ? "on" : "off");
    } else {
        printf("%s ERROR: unknown command or invalid fields, id %d\n", CONTEXT, id);
        error(response, "INVALID_COMMAND", "unknown command or invalid fields: id " + std::to_string(id));
    }
}

static Json::Value commandDescription(int id, const char* name, const char* description) {
    Json::Value command(Json::objectValue);
    command["id"] = id;
    command["name"] = name;
    command["description"] = description;
    command["fields"] = Json::Value(Json::arrayValue);
    return command;
}

static Json::Value fieldDescription(const char* name, const char* type) {
    Json::Value field(Json::objectValue);
    field["name"] = name;
    field["type"] = type;
    return field;
}

static bool parseJson(const std::string& text, Json::Value& value, std::string& parseError) {
    Json::CharReaderBuilder builder;
    std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
    return reader->parse(text.data(), text.data() + text.size(), &value, &parseError);
}
