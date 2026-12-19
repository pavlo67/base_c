#ifndef BASE_COMMANDS_GENERATOR_H
#define BASE_COMMANDS_GENERATOR_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

struct commands_source_t {
    std::string path;         // commands JSON: {"base_index": N, "messages": [...]}
    std::string namePrefix;   // every message name starts with it; it's dropped from the ID constant names
    bool        emitIds;      // emit COMMAND_ID_<name> constants of this source
};

struct commands_generator_options_t {
    std::vector<commands_source_t>  sources;        // the same base_index, unique compact IDs and names
    std::map<std::string, uint8_t>  routes;         // "routes" names → cmd_def_t.routes bits
    std::string                     outputPath;
    std::string                     guard;
    std::vector<std::string>        includes;       // headers included by the output
    std::string                     baseIndexName;  // non-empty: emit the base index constant
    std::string                     symbolPrefix;   // non-empty: emit <prefix>_commands_contract with all sources
};

// Writes the header with the commands IDs and, optionally, the merged contract; EXIT_SUCCESS or EXIT_FAILURE.
int generateCommandsHeader(const commands_generator_options_t& options);

#endif // BASE_COMMANDS_GENERATOR_H
