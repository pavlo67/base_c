#include "commands_contract.h"

#include <atomic>

namespace {
    std::atomic<const commands_contract_t*> activeContract{nullptr};
}

void setCommandsContract(const commands_contract_t* contract) {
    activeContract.store(contract, std::memory_order_release);
}

const commands_contract_t* commandsContract() {
    return activeContract.load(std::memory_order_acquire);
}

const cmd_def_t* findCommandDefinition(cmd_id_t id) {
    const commands_contract_t* contract = commandsContract();
    if (!contract || id > 255) {
        return nullptr;
    }
    const cmd_def_t& definition = contract->definitions[id];
    if (definition.name[0] == '\0' || definition.id != id) {
        return nullptr;
    }
    return &definition;
}

bool isModeCommand(cmd_id_t id) {
    const cmd_def_t* definition = findCommandDefinition(id);
    return definition && definition->mode;
}

bool isPacket(cmd_id_t id) {
    const cmd_def_t* definition = findCommandDefinition(id);
    return definition && definition->packet;
}

uint8_t commandRoutes(cmd_id_t id) {
    const cmd_def_t* definition = findCommandDefinition(id);
    return definition ? definition->routes : 0;
}
