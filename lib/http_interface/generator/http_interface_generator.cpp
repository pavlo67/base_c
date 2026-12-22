#include "http_interface_generator.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <vector>

#include <yaml-cpp/yaml.h>

namespace {
    constexpr const char* ON_GENERATE = "[generateHttpInterface()]";
    constexpr const char* DEFS_PREFIX = "#/$defs/";
    constexpr int ERROR_STATUS_DEFAULT = 400;
    constexpr const char* READ_FAILURE = "return false;";
    constexpr const char* HANDLER_FAILURE = "respondHttpInterfaceError(response, 400, error); return;";

    struct schema_def_t {
        std::string name;
        std::string cpp;
        YAML::Node schema;
    };

    struct endpoint_param_t {
        std::string cpp;        // the C++ type of an inline body property
        std::string name;       // the C++ parameter name
        std::string jsonName;
        YAML::Node schema;
    };

    struct endpoint_t {
        std::string httpMethod;
        std::string path;
        std::string method;
        int errorStatus = ERROR_STATUS_DEFAULT;
        std::string bodyDef;                    // a body $ref definition
        YAML::Node bodySchema;                  // an inline body object
        std::vector<endpoint_param_t> params;   // the inline body properties
        std::string responseDef;
    };

    struct interface_t {
        std::string component;
        std::string interfaceName;
        std::vector<schema_def_t> defs;
        std::vector<endpoint_t> endpoints;
        YAML::Node root;
    };

    struct files_t {
        std::string jsonHeader;
        std::string jsonSource;
        std::string clientHeader;
        std::string clientSource;
        std::string serverHeader;
        std::string serverSource;
        std::string contract;
    };

    bool loadInterface(const std::string& path, interface_t& description, std::string& error);
    bool generateJson(const http_interface_generator_options_t& options, const interface_t& description, files_t& files,
        std::string& error);
    bool generateClient(const http_interface_generator_options_t& options, const interface_t& description,
        files_t& files, std::string& error);
    bool generateServer(const http_interface_generator_options_t& options, const interface_t& description,
        files_t& files, std::string& error);
    void generateContract(const http_interface_generator_options_t& options, const interface_t& description,
        files_t& files);
    bool writeTextFile(const std::filesystem::path& path, const std::string& text);

    bool emitRead(std::ostringstream& out, const interface_t& description, const YAML::Node& schema,
        const std::string& json, const std::string& target, const std::string& path, const std::string& indent,
        const std::string& failure, int& counter, std::string& error);
    bool emitWrite(std::ostringstream& out, const interface_t& description, const YAML::Node& schema,
        const std::string& source, const std::string& target, const std::string& indent, int& counter,
        std::string& error);
    bool emitObjectRead(std::ostringstream& out, const interface_t& description, const YAML::Node& schema,
        const std::string& json, const std::string& targetPrefix, const std::string& path, const std::string& indent,
        const std::string& failure, int& counter, std::string& error);
    std::string methodSignature(const interface_t& description, const endpoint_t& endpoint,
        const std::string& qualifier);
    const schema_def_t* findDef(const interface_t& description, const std::string& name);
    bool refName(const YAML::Node& schema, std::string& name);
    std::string fromJsonName(const std::string& defName);
    std::string toJsonName(const std::string& defName);
    std::string camelCase(const std::string& snake);
    std::string lowerFirst(const std::string& text);
    std::string optionalLiteral(const YAML::Node& schema, const char* key, const char* type);
    std::string stringListLiteral(const std::vector<std::string>& names);
    std::string generatedNotice(const http_interface_generator_options_t& options);
    void removeCppExtensions(YAML::Node node);
    YAML::Node schemaMember(const YAML::Node& schema, const std::string& key);
}

int generateHttpInterface(const http_interface_generator_options_t& options) {
    interface_t description;
    files_t files;
    std::string error;
    try {
        if (!loadInterface(options.descriptionPath, description, error) ||
                !generateJson(options, description, files, error) ||
                !generateClient(options, description, files, error) ||
                !generateServer(options, description, files, error)) {
            printf("%s ERROR: %s: %s\n", ON_GENERATE, options.descriptionPath.c_str(), error.c_str());
            return EXIT_FAILURE;
        }
        generateContract(options, description, files);
    } catch (const std::exception& failure) {
        printf("%s ERROR: %s: %s\n", ON_GENERATE, options.descriptionPath.c_str(), failure.what());
        return EXIT_FAILURE;
    }
    const std::filesystem::path directory(options.outputDirectory);
    const std::string& base = options.baseName;
    const std::vector<std::pair<std::filesystem::path, const std::string*>> outputs{
        {directory / (base + "_json.h"), &files.jsonHeader},
        {directory / (base + "_json.cpp"), &files.jsonSource},
        {directory / (base + "_http_client.h"), &files.clientHeader},
        {directory / (base + "_http_client.cpp"), &files.clientSource},
        {directory / (base + "_http_server.h"), &files.serverHeader},
        {directory / (base + "_http_server.cpp"), &files.serverSource},
        {directory / "contract.yaml", &files.contract},
    };
    for (const auto& [path, text] : outputs) {
        if (!writeTextFile(path, *text)) {
            return EXIT_FAILURE;
        }
        printf("%s written %s\n", ON_GENERATE, path.c_str());
    }
    return EXIT_SUCCESS;
}

namespace {
    bool loadInterface(const std::string& path, interface_t& description, std::string& error) {
        description.root = YAML::LoadFile(path);
        const YAML::Node& root = description.root;
        if (!schemaMember(root, "component").IsScalar() || !schemaMember(root, "interface").IsScalar() || !schemaMember(root, "endpoints").IsMap()) {
            error = "component, interface and endpoints are required";
            return false;
        }
        description.component = schemaMember(root, "component").as<std::string>();
        description.interfaceName = schemaMember(root, "interface").as<std::string>();
        if (schemaMember(root, "$defs").IsDefined()) {
            if (!schemaMember(root, "$defs").IsMap()) {
                error = "$defs must be a map";
                return false;
            }
            for (const auto& item : schemaMember(root, "$defs")) {
                schema_def_t def{.name = item.first.as<std::string>(), .cpp = "", .schema = item.second};
                if (!schemaMember(def.schema, "cpp").IsScalar()) {
                    error = "$defs." + def.name + ".cpp is required";
                    return false;
                }
                def.cpp = schemaMember(def.schema, "cpp").as<std::string>();
                const bool structure = schemaMember(def.schema, "properties").IsMap();
                const bool map = schemaMember(def.schema, "additionalProperties").IsMap();
                if (schemaMember(def.schema, "type").as<std::string>("") != "object" || structure == map) {
                    error = "$defs." + def.name + " must be an object with either properties or additionalProperties";
                    return false;
                }
                description.defs.push_back(std::move(def));
            }
        }
        for (const auto& item : schemaMember(root, "endpoints")) {
            const std::string key = item.first.as<std::string>();
            const YAML::Node node = item.second;
            endpoint_t endpoint;
            const size_t space = key.find(' ');
            if (space == std::string::npos) {
                error = "endpoint " + key + " must be <METHOD> /<path>";
                return false;
            }
            endpoint.httpMethod = key.substr(0, space);
            endpoint.path = key.substr(space + 1);
            if ((endpoint.httpMethod != "GET" && endpoint.httpMethod != "POST" && endpoint.httpMethod != "DELETE") ||
                    endpoint.path.empty() || endpoint.path[0] != '/') {
                error = "endpoint " + key + ": only GET, POST and DELETE with a /path are supported";
                return false;
            }
            if (!schemaMember(node, "method").IsScalar()) {
                error = "endpoint " + key + ": method is required";
                return false;
            }
            endpoint.method = schemaMember(node, "method").as<std::string>();
            endpoint.errorStatus = schemaMember(node, "error_status").as<int>(ERROR_STATUS_DEFAULT);
            if (schemaMember(node, "query").IsDefined()) {
                error = "endpoint " + key + ": query is not supported";
                return false;
            }
            if (schemaMember(node, "body").IsDefined()) {
                if (endpoint.httpMethod != "POST") {
                    error = "endpoint " + key + ": a body is allowed for POST only";
                    return false;
                }
                const YAML::Node body = schemaMember(node, "body");
                if (refName(body, endpoint.bodyDef)) {
                    if (!findDef(description, endpoint.bodyDef)) {
                        error = "endpoint " + key + ": unknown body definition " + endpoint.bodyDef;
                        return false;
                    }
                } else if (schemaMember(body, "type").as<std::string>("") == "object" && schemaMember(body, "properties").IsMap()) {
                    endpoint.bodySchema = body;
                    for (const auto& property : schemaMember(body, "properties")) {
                        const std::string jsonName = property.first.as<std::string>();
                        if (!schemaMember(property.second, "cpp").IsScalar()) {
                            error = "endpoint " + key + ": body." + jsonName + ".cpp is required";
                            return false;
                        }
                        endpoint.params.push_back({.cpp = schemaMember(property.second, "cpp").as<std::string>(),
                            .name = camelCase(jsonName), .jsonName = jsonName, .schema = property.second});
                    }
                } else {
                    error = "endpoint " + key + ": the body must be a $ref or an object with properties";
                    return false;
                }
            }
            if (schemaMember(node, "response").IsDefined() && (!refName(schemaMember(node, "response"), endpoint.responseDef) ||
                    !findDef(description, endpoint.responseDef))) {
                error = "endpoint " + key + ": the response must be a $ref of a definition";
                return false;
            }
            description.endpoints.push_back(std::move(endpoint));
        }
        return true;
    }

    bool generateJson(const http_interface_generator_options_t& options, const interface_t& description, files_t& files,
            std::string& error) {
        const std::string guard = options.guardPrefix + "_JSON_H";
        std::ostringstream header;
        header << generatedNotice(options) << "#ifndef " << guard << "\n#define " << guard << "\n\n"
            << "#include <string>\n\n#include <json/json.h>\n\n#include \"" << options.interfaceInclude << "\"\n\n"
            << "// JSON conversions of the " << description.interfaceName << " types; path names the value in errors.\n";
        for (const schema_def_t& def : description.defs) {
            header << "bool " << fromJsonName(def.name) << "(const Json::Value& json, const std::string& path, "
                << def.cpp << "& value, std::string& error);\n"
                << "Json::Value " << toJsonName(def.name) << "(const " << def.cpp << "& value);\n";
        }
        header << "\n#endif // " << guard << "\n";
        files.jsonHeader = header.str();

        std::ostringstream source;
        source << generatedNotice(options) << "#include \"" << options.baseName << "_json.h\"\n\n"
            << "#include <type_traits>\n#include <utility>\n\n#include \"lib/http_interface/http_interface.h\"\n";
        for (const schema_def_t& def : description.defs) {
            int counter = 0;
            source << "\nbool " << fromJsonName(def.name) << "(const Json::Value& json, const std::string& path, "
                << def.cpp << "& value, std::string& error) {\n";
            if (schemaMember(def.schema, "properties").IsMap()) {
                if (!emitObjectRead(source, description, def.schema, "json", "value.", "path", "    ", READ_FAILURE, counter,
                        error)) {
                    return false;
                }
            } else if (!emitRead(source, description, def.schema, "json", "value", "path", "    ", READ_FAILURE, counter,
                    error)) {
                return false;
            }
            source << "    return true;\n}\n\nJson::Value " << toJsonName(def.name) << "(const " << def.cpp
                << "& value) {\n";
            if (schemaMember(def.schema, "properties").IsMap()) {
                source << "    Json::Value json(Json::objectValue);\n";
                for (const auto& property : schemaMember(def.schema, "properties")) {
                    const std::string jsonName = property.first.as<std::string>();
                    if (!emitWrite(source, description, property.second, "value." + camelCase(jsonName),
                            "json[\"" + jsonName + "\"]", "    ", counter, error)) {
                        return false;
                    }
                }
            } else {
                source << "    Json::Value json;\n";
                if (!emitWrite(source, description, def.schema, "value", "json", "    ", counter, error)) {
                    return false;
                }
            }
            source << "    return json;\n}\n";
        }
        files.jsonSource = source.str();
        return true;
    }

    bool generateClient(const http_interface_generator_options_t& options, const interface_t& description,
            files_t& files, std::string& error) {
        const std::string guard = options.guardPrefix + "_HTTP_CLIENT_H";
        const std::string className = description.interfaceName + "Http";
        std::ostringstream header;
        header << generatedNotice(options) << "#ifndef " << guard << "\n#define " << guard << "\n\n"
            << "#include <cstdint>\n#include <string>\n\n#include \"" << options.interfaceInclude << "\"\n\n"
            << "// " << description.interfaceName << " over HTTP: the requests to /api/" << description.component
            << " of register" << description.interfaceName << "HttpServer().\n"
            << "class " << className << " : public " << description.interfaceName << " {\npublic:\n"
            << "    " << className << "(std::string host, uint16_t port);\n\n";
        for (const endpoint_t& endpoint : description.endpoints) {
            header << "    " << methodSignature(description, endpoint, "") << " override;\n";
        }
        header << "\nprivate:\n    std::string host_;\n    uint16_t port_ = 0;\n};\n\n#endif // " << guard << "\n";
        files.clientHeader = header.str();

        std::ostringstream source;
        source << generatedNotice(options) << "#include \"" << options.baseName << "_http_client.h\"\n\n"
            << "#include <utility>\n\n#include \"" << options.baseName << "_json.h\"\n"
            << "#include \"lib/http_interface/http_interface.h\"\n\n"
            << className << "::" << className << "(std::string host, uint16_t port) : host_(std::move(host)), "
            << "port_(port) {}\n";
        for (const endpoint_t& endpoint : description.endpoints) {
            int counter = 0;
            const std::string path = "/api/" + description.component + endpoint.path;
            source << "\n" << methodSignature(description, endpoint, className + "::") << " {\n";
            std::string body = "std::string{}";
            if (!endpoint.bodyDef.empty()) {
                source << "    const Json::Value body = " << toJsonName(endpoint.bodyDef) << "("
                    << lowerFirst(endpoint.bodyDef) << ");\n";
                body = "writeJsonText(body)";
            } else if (endpoint.bodySchema.IsMap()) {
                source << "    Json::Value body(Json::objectValue);\n";
                for (const endpoint_param_t& param : endpoint.params) {
                    if (!emitWrite(source, description, param.schema, param.name, "body[\"" + param.jsonName + "\"]",
                            "    ", counter, error)) {
                        return false;
                    }
                }
                body = "writeJsonText(body)";
            }
            const bool response = !endpoint.responseDef.empty();
            source << "    Json::Value json;\n    if (!requestHttpInterface(host_, port_, \"" << endpoint.httpMethod
                << "\", \"" << path << "\", " << body << ", " << (response ? "true" : "false")
                << ", json, error)) {\n        return false;\n    }\n";
            if (response) {
                const schema_def_t* def = findDef(description, endpoint.responseDef);
                source << "    " << def->cpp << " received{};\n    if (!" << fromJsonName(def->name)
                    << "(json, \"response\", received, error)) {\n        return false;\n    }\n    "
                    << lowerFirst(def->name) << " = std::move(received);\n";
            }
            source << "    return true;\n}\n";
        }
        files.clientSource = source.str();
        return true;
    }

    bool generateServer(const http_interface_generator_options_t& options, const interface_t& description,
            files_t& files, std::string& error) {
        const std::string guard = options.guardPrefix + "_HTTP_SERVER_H";
        const std::string functionName = "register" + description.interfaceName + "HttpServer";
        std::ostringstream header;
        header << generatedNotice(options) << "#ifndef " << guard << "\n#define " << guard << "\n\n"
            << "#include \"" << options.interfaceInclude << "\"\n\n"
            << "// Adds the HTTP handlers of /api/" << description.component << " (before the server start) that call "
            << "implementation;\n// it must live while the server runs.\n"
            << "void " << functionName << "(" << description.interfaceName << "& implementation);\n\n"
            << "#endif // " << guard << "\n";
        files.serverHeader = header.str();

        std::ostringstream source;
        source << generatedNotice(options) << "#include \"" << options.baseName << "_http_server.h\"\n\n"
            << "#include <exception>\n#include <string>\n#include <type_traits>\n#include <utility>\n\n"
            << "#include \"" << options.baseName << "_json.h\"\n#include \"lib/http_interface/http_interface.h\"\n"
            << "#include \"lib/server/mongoose/mngs.h\"\n\n"
            << "void " << functionName << "(" << description.interfaceName << "& implementation) {\n";
        for (const endpoint_t& endpoint : description.endpoints) {
            int counter = 0;
            const std::string path = "/api/" + description.component + endpoint.path;
            const std::string context = "[" + functionName + "() " + endpoint.httpMethod + " " + endpoint.path + "]";
            source << "    addServerHTTPHandler(HTTP_METHOD::" << endpoint.httpMethod << ", \"" << path
                << "\", [&implementation](const ServerRequest& request, ServerResponse& response) {\n"
                << "        static_cast<void>(request);\n"
                << "        constexpr const char* context = \"" << context << "\";\n"
                << "        try {\n            std::string error;\n";
            std::vector<std::string> arguments;
            if (!endpoint.bodyDef.empty() || endpoint.bodySchema.IsMap()) {
                source << "            Json::Value body;\n            if (!parseJsonText(request.body, body, error)) {\n"
                    << "                respondHttpInterfaceError(response, 400, error);\n                return;\n"
                    << "            }\n";
            }
            if (!endpoint.bodyDef.empty()) {
                const schema_def_t* def = findDef(description, endpoint.bodyDef);
                const std::string name = lowerFirst(def->name);
                source << "            " << def->cpp << " " << name << "{};\n            if (!" << fromJsonName(def->name)
                    << "(body, \"body\", " << name << ", error)) {\n"
                    << "                respondHttpInterfaceError(response, 400, error);\n                return;\n"
                    << "            }\n";
                arguments.push_back(name);
            } else if (endpoint.bodySchema.IsMap()) {
                for (const endpoint_param_t& param : endpoint.params) {
                    source << "            " << param.cpp << " " << param.name << "{};\n";
                    arguments.push_back(param.name);
                }
                if (!emitObjectRead(source, description, endpoint.bodySchema, "body", "", "std::string(\"body\")",
                        "            ", HANDLER_FAILURE, counter, error)) {
                    return false;
                }
            }
            if (!endpoint.responseDef.empty()) {
                const schema_def_t* def = findDef(description, endpoint.responseDef);
                source << "            " << def->cpp << " " << lowerFirst(def->name) << "{};\n";
                arguments.push_back(lowerFirst(def->name));
            }
            arguments.push_back("error");
            source << "            if (!implementation." << endpoint.method << "(";
            for (size_t index = 0; index < arguments.size(); ++index) {
                source << (index == 0 ? "" : ", ") << arguments[index];
            }
            source << ")) {\n                respondHttpInterfaceError(response, " << endpoint.errorStatus
                << ", error);\n                return;\n            }\n";
            if (!endpoint.responseDef.empty()) {
                source << "            respondHttpInterfaceJson(response, " << toJsonName(endpoint.responseDef) << "("
                    << lowerFirst(endpoint.responseDef) << "));\n";
            } else {
                source << "            response.status = 200;\n            response.body.clear();\n";
            }
            source << "        } catch (const std::exception& failure) {\n"
                << "            respondHttpInterfaceError(response, 500, std::string(context) + \" ERROR: \" + "
                << "failure.what());\n        } catch (...) {\n"
                << "            respondHttpInterfaceError(response, 500, std::string(context) + \" ERROR: unknown "
                << "failure\");\n        }\n    });\n";
        }
        source << "}\n";
        files.serverSource = source.str();
        return true;
    }

    void generateContract(const http_interface_generator_options_t& options, const interface_t& description,
            files_t& files) {
        YAML::Node contract = YAML::Clone(description.root);
        contract.remove("interface");
        for (auto item : contract["endpoints"]) {
            item.second.remove("method");
            item.second.remove("error_status");
        }
        removeCppExtensions(contract);
        YAML::Emitter emitter;
        emitter << contract;
        files.contract = "# Generated by http_interface_generator from " + options.descriptionPath +
            ": do not edit.\n# The apps-framework contract of the " + description.interfaceName + " HTTP interface.\n\n" +
            emitter.c_str() + "\n";
    }

    bool writeTextFile(const std::filesystem::path& path, const std::string& text) {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output << text;
        output.close();
        if (!output) {
            printf("[writeTextFile()] ERROR: cannot write %s\n", path.c_str());
            return false;
        }
        return true;
    }

    // Code that reads json into target (an lvalue of the C++ type) and returns false with error on failure.
    bool emitRead(std::ostringstream& out, const interface_t& description, const YAML::Node& schema,
            const std::string& json, const std::string& target, const std::string& path, const std::string& indent,
            const std::string& failure, int& counter, std::string& error) {
        const std::string fail = indent + "    " + failure + "\n" + indent + "}\n";
        std::string def;
        if (refName(schema, def)) {
            if (!findDef(description, def)) {
                error = "unknown definition " + def;
                return false;
            }
            out << indent << "if (!" << fromJsonName(def) << "(" << json << ", " << path << ", " << target
                << ", error)) {\n" << fail;
            return true;
        }
        const std::string type = schemaMember(schema, "type").as<std::string>("");
        if (type == "integer") {
            out << indent << "if (!readJsonInteger(" << json << ", " << path << ", "
                << optionalLiteral(schema, "minimum", "long long") << ", "
                << optionalLiteral(schema, "maximum", "long long") << ", " << target << ", error)) {\n" << fail;
        } else if (type == "number") {
            out << indent << "if (!readJsonNumber(" << json << ", " << path << ", " << target << ", error)) {\n" << fail;
        } else if (type == "boolean") {
            out << indent << "if (!readJsonBoolean(" << json << ", " << path << ", " << target << ", error)) {\n"
                << fail;
        } else if (type == "string") {
            out << indent << "if (!readJsonString(" << json << ", " << path << ", "
                << optionalLiteral(schema, "minLength", "size_t") << ", "
                << optionalLiteral(schema, "maxLength", "size_t") << ", " << target << ", error)) {\n" << fail;
        } else if (type == "array" && schemaMember(schema, "items").IsMap()) {
            const std::string n = std::to_string(++counter);
            out << indent << "if (!" << json << ".isArray()) {\n" << indent << "    error = " << path
                << " + \": must be an array\";\n" << fail
                << indent << target << ".clear();\n"
                << indent << "for (Json::ArrayIndex index" << n << " = 0; index" << n << " < " << json << ".size(); ++index"
                << n << ") {\n"
                << indent << "    std::remove_reference_t<decltype(" << target << ")>::value_type item" << n << "{};\n";
            if (!emitRead(out, description, schemaMember(schema, "items"), json + "[index" + n + "]", "item" + n,
                    path + " + \"[\" + std::to_string(index" + n + ") + \"]\"", indent + "    ", failure, counter, error)) {
                return false;
            }
            out << indent << "    " << target << ".push_back(std::move(item" << n << "));\n" << indent << "}\n";
        } else if (type == "object" && schemaMember(schema, "additionalProperties").IsMap() && !schemaMember(schema, "properties").IsDefined()) {
            const std::string n = std::to_string(++counter);
            out << indent << "if (!" << json << ".isObject()) {\n" << indent << "    error = " << path
                << " + \": must be an object\";\n" << fail
                << indent << target << ".clear();\n"
                << indent << "for (const std::string& name" << n << " : " << json << ".getMemberNames()) {\n"
                << indent << "    using map" << n << "_t = std::remove_reference_t<decltype(" << target << ")>;\n"
                << indent << "    map" << n << "_t::key_type key" << n << "{};\n"
                << indent << "    if (!readJsonMapKey(name" << n << ", " << path << ", key" << n << ", error)) {\n"
                << indent << "        " << failure << "\n" << indent << "    }\n"
                << indent << "    map" << n << "_t::mapped_type item" << n << "{};\n";
            if (!emitRead(out, description, schemaMember(schema, "additionalProperties"), json + "[name" + n + "]", "item" + n,
                    path + " + \".\" + name" + n, indent + "    ", failure, counter, error)) {
                return false;
            }
            out << indent << "    " << target << ".emplace(std::move(key" << n << "), std::move(item" << n << "));\n"
                << indent << "}\n";
        } else {
            error = "unsupported schema of " + target + " (nested objects must be $defs)";
            return false;
        }
        return true;
    }

    // Code that writes source (an expression of the C++ type) into target (a Json::Value lvalue).
    bool emitWrite(std::ostringstream& out, const interface_t& description, const YAML::Node& schema,
            const std::string& source, const std::string& target, const std::string& indent, int& counter,
            std::string& error) {
        std::string def;
        if (refName(schema, def)) {
            if (!findDef(description, def)) {
                error = "unknown definition " + def;
                return false;
            }
            out << indent << target << " = " << toJsonName(def) << "(" << source << ");\n";
            return true;
        }
        const std::string type = schemaMember(schema, "type").as<std::string>("");
        if (type == "integer") {
            out << indent << target << " = integerToJson(" << source << ");\n";
        } else if (type == "number") {
            out << indent << target << " = Json::Value(static_cast<double>(" << source << "));\n";
        } else if (type == "boolean") {
            out << indent << target << " = Json::Value(static_cast<bool>(" << source << "));\n";
        } else if (type == "string") {
            out << indent << target << " = Json::Value(" << source << ");\n";
        } else if (type == "array" && schemaMember(schema, "items").IsMap()) {
            const std::string n = std::to_string(++counter);
            out << indent << target << " = Json::Value(Json::arrayValue);\n"
                << indent << "for (const auto& item" << n << " : " << source << ") {\n"
                << indent << "    Json::Value json" << n << ";\n";
            if (!emitWrite(out, description, schemaMember(schema, "items"), "item" + n, "json" + n, indent + "    ", counter, error)) {
                return false;
            }
            out << indent << "    " << target << ".append(std::move(json" << n << "));\n" << indent << "}\n";
        } else if (type == "object" && schemaMember(schema, "additionalProperties").IsMap() && !schemaMember(schema, "properties").IsDefined()) {
            const std::string n = std::to_string(++counter);
            out << indent << target << " = Json::Value(Json::objectValue);\n"
                << indent << "for (const auto& [key" << n << ", item" << n << "] : " << source << ") {\n"
                << indent << "    Json::Value json" << n << ";\n";
            if (!emitWrite(out, description, schemaMember(schema, "additionalProperties"), "item" + n, "json" + n, indent + "    ",
                    counter, error)) {
                return false;
            }
            out << indent << "    " << target << "[mapKeyToText(key" << n << ")] = std::move(json" << n << ");\n"
                << indent << "}\n";
        } else {
            error = "unsupported schema of " + source + " (nested objects must be $defs)";
            return false;
        }
        return true;
    }

    // Code that checks an object with properties and reads each present property into targetPrefix + camelCase name.
    bool emitObjectRead(std::ostringstream& out, const interface_t& description, const YAML::Node& schema,
            const std::string& json, const std::string& targetPrefix, const std::string& path, const std::string& indent,
            const std::string& failure, int& counter, std::string& error) {
        std::vector<std::string> required;
        std::vector<std::string> known;
        if (schemaMember(schema, "required").IsSequence()) {
            for (const auto& name : schemaMember(schema, "required")) {
                required.push_back(name.as<std::string>());
            }
        }
        for (const auto& property : schemaMember(schema, "properties")) {
            known.push_back(property.first.as<std::string>());
        }
        const bool additional = schemaMember(schema, "additionalProperties").IsScalar() && schemaMember(schema, "additionalProperties").as<bool>();
        out << indent << "if (!checkJsonObject(" << json << ", " << path << ", " << stringListLiteral(required) << ", "
            << stringListLiteral(known) << ", " << (additional ? "true" : "false") << ", error)) {\n"
            << indent << "    " << failure << "\n" << indent << "}\n";
        for (const auto& property : schemaMember(schema, "properties")) {
            const std::string jsonName = property.first.as<std::string>();
            out << indent << "if (" << json << ".isMember(\"" << jsonName << "\")) {\n";
            if (!emitRead(out, description, property.second, json + "[\"" + jsonName + "\"]",
                    targetPrefix + camelCase(jsonName), path + " + \"." + jsonName + "\"", indent + "    ", failure,
                    counter, error)) {
                return false;
            }
            out << indent << "}\n";
        }
        return true;
    }

    std::string methodSignature(const interface_t& description, const endpoint_t& endpoint,
            const std::string& qualifier) {
        std::vector<std::string> params;
        if (!endpoint.bodyDef.empty()) {
            const schema_def_t* def = findDef(description, endpoint.bodyDef);
            params.push_back("const " + def->cpp + "& " + lowerFirst(def->name));
        }
        for (const endpoint_param_t& param : endpoint.params) {
            params.push_back((param.cpp == "std::string" ? "const std::string&" : param.cpp) + " " + param.name);
        }
        if (!endpoint.responseDef.empty()) {
            const schema_def_t* def = findDef(description, endpoint.responseDef);
            params.push_back(def->cpp + "& " + lowerFirst(def->name));
        }
        params.push_back("std::string& error");
        std::string signature = "bool " + qualifier + endpoint.method + "(";
        for (size_t index = 0; index < params.size(); ++index) {
            signature += (index == 0 ? "" : ", ") + params[index];
        }
        return signature + ")";
    }

    const schema_def_t* findDef(const interface_t& description, const std::string& name) {
        for (const schema_def_t& def : description.defs) {
            if (def.name == name) {
                return &def;
            }
        }
        return nullptr;
    }

    bool refName(const YAML::Node& schema, std::string& name) {
        if (!schema.IsMap() || !schemaMember(schema, "$ref").IsScalar()) {
            return false;
        }
        const std::string ref = schemaMember(schema, "$ref").as<std::string>();
        const std::string prefix = DEFS_PREFIX;
        if (ref.rfind(prefix, 0) != 0) {
            return false;
        }
        name = ref.substr(prefix.size());
        return true;
    }

    std::string fromJsonName(const std::string& defName) {
        return lowerFirst(defName) + "FromJson";
    }

    std::string toJsonName(const std::string& defName) {
        return lowerFirst(defName) + "ToJson";
    }

    std::string camelCase(const std::string& snake) {
        std::string result;
        bool upper = false;
        for (const char character : snake) {
            if (character == '_') {
                upper = !result.empty();
                continue;
            }
            result += upper ? static_cast<char>(std::toupper(static_cast<unsigned char>(character))) : character;
            upper = false;
        }
        return result;
    }

    std::string lowerFirst(const std::string& text) {
        std::string result = text;
        if (!result.empty()) {
            result[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(result[0])));
        }
        return result;
    }

    std::string optionalLiteral(const YAML::Node& schema, const char* key, const char* type) {
        const YAML::Node value = schemaMember(schema, key);
        if (!value.IsScalar()) {
            return "std::nullopt";
        }
        return std::string("std::optional<") + type + ">{" + value.as<std::string>() + "}";
    }

    std::string stringListLiteral(const std::vector<std::string>& names) {
        std::string literal = "std::vector<std::string>{";
        for (size_t index = 0; index < names.size(); ++index) {
            literal += (index == 0 ? "\"" : ", \"") + names[index] + "\"";
        }
        return literal + "}";
    }

    std::string generatedNotice(const http_interface_generator_options_t& options) {
        return "// Generated by http_interface_generator from " + options.descriptionPath + ": do not edit.\n\n";
    }

    void removeCppExtensions(YAML::Node node) {
        if (node.IsMap()) {
            node.remove("cpp");
            for (auto item : node) {
                removeCppExtensions(item.second);
            }
        } else if (node.IsSequence()) {
            for (auto item : node) {
                removeCppExtensions(item);
            }
        }
    }

    // The member of a map node, or an undefined node: reading a missing key of a const node throws in yaml-cpp.
    YAML::Node schemaMember(const YAML::Node& schema, const std::string& key) {
        if (!schema.IsDefined() || !schema.IsMap()) {
            return YAML::Node(YAML::NodeType::Undefined);
        }
        for (const auto& item : schema) {
            if (item.first.as<std::string>() == key) {
                return item.second;
            }
        }
        return YAML::Node(YAML::NodeType::Undefined);
    }
}
