#ifndef BASE_COMMANDS_PARSE_H
#define BASE_COMMANDS_PARSE_H

#include <string>

#include <json/json.h>

#include "commands.h"
#include "commands_contract.h"

// MAVLink2Rest JSON → commands of the active contract (setCommandsContract()).
bool parseCommandMessage(const std::string& data, Json::Value& message, std::string& error);
bool makeCommand(const std::string& data, cmd_t& command, std::string& error);
bool command2Atomic(const cmd_t& command, cmd_atomic_t& atomicCommand, std::string& error);
bool makeAtomicCommand(const std::string& data, cmd_atomic_t& command, std::string& error);

#endif // BASE_COMMANDS_PARSE_H
