#ifndef BASE_HTTP_INTERFACE_GENERATOR_H
#define BASE_HTTP_INTERFACE_GENERATOR_H

#include <string>

// The interface description is the apps-framework contract.yaml (base/apps-framework/info.md, section 5) with
// the C++ extensions:
//   interface               the C++ interface class (an abstract class with bool methods ending with std::string& error);
//   $defs.<name>.cpp        the C++ type of a definition: a structure (type: object with properties; snake_case JSON
//                           properties <-> camelCase fields) or a map (type: object with additionalProperties;
//                           an integer key_type is a decimal member name);
//   endpoints.<key>.method  the interface method the endpoint calls;
//   endpoints.<key>.error_status  the HTTP status of the method failure (default 400);
//   <inline body property>.cpp    the C++ type of the method parameter.
// The method parameters: the body $ref definition as one parameter, or each inline body property in its order;
// then the response $ref definition as the output parameter; then std::string& error.
struct http_interface_generator_options_t {
    std::string descriptionPath;
    std::string outputDirectory;
    std::string baseName;            // <baseName>_json.*, <baseName>_http_client.*, <baseName>_http_server.*
    std::string interfaceInclude;    // the header of the interface and its types
    std::string guardPrefix;         // the include guards prefix
};

// Writes the JSON conversions, the HTTP client implementation <interface>Http, the server adapter
// register<interface>HttpServer() and the plain contract.yaml; EXIT_SUCCESS or EXIT_FAILURE.
int generateHttpInterface(const http_interface_generator_options_t& options);

#endif // BASE_HTTP_INTERFACE_GENERATOR_H
