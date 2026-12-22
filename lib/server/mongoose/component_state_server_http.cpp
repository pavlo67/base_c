#include "component_state_server_http.h"

#include <cstdio>
#include <memory>
#include <utility>

#include "lib/server/server.h"

namespace {
    constexpr const char* ON_LOAD = "[ComponentStateServerHTTP.load()]";
}

bool startServerHTTPComponent(const ComponentSpec& spec, Components& components) {
    constexpr const char* onStart = "[startServerHTTPComponent()]";
    std::string section;
    if (!specSection(spec, "main", section)) {
        return false;
    }
    auto state = std::make_unique<ComponentStateServerHTTP>(section);
    return loadAndJoinComponentState(spec, components, components.own(std::move(state)), onStart);
}

ComponentStateServerHTTP::ComponentStateServerHTTP(std::string section) : section_(std::move(section)) {}

std::vector<std::string> ComponentStateServerHTTP::getConfigSections() const { return {section_}; }

bool ComponentStateServerHTTP::load(const Config& cfg) {
    if (!cfg.loadedOk()) {
        printf("%s ERROR: configuration is unavailable\n", ON_LOAD);
        return false;
    }

    std::string host;
    uint16_t port = 0;
    try {
        const auto node = cfg.get(section_);
        if (!node.IsDefined() || !node.IsMap()) {
            printf("%s ERROR: %s section is missing or is not a map\n", ON_LOAD, section_.c_str());
            return false;
        }
        if (!configSectionHasRequiredKeys(node, section_, {"host", "port"}, ON_LOAD)) {
            return false;
        }
        host = node["host"].as<std::string>();
        port = node["port"].as<uint16_t>();
    } catch (const YAML::Exception& error) {
        printf("%s ERROR: %s\n", ON_LOAD, error.what());
        return false;
    }

    uint32_t hostValue = 0;
    if (!ipV4StringToHost(host, hostValue)) {
        printf("%s ERROR: %s.host must be a valid IPv4 address\n", ON_LOAD, section_.c_str());
        return false;
    }
    if (port == 0) {
        printf("%s ERROR: %s.port must be in 1..65535\n", ON_LOAD, section_.c_str());
        return false;
    }

    {
        std::lock_guard lock(mutex_);
        host_ = std::move(host);
        port_ = port;
        loaded_ = true;
    }
    return true;
}

config_values_t ComponentStateServerHTTP::get() const {
    std::lock_guard lock(mutex_);
    if (!loaded_) {
        return {};
    }
    return {{"host", host_}, {"port", std::to_string(port_)}};
}

void ComponentStateServerHTTP::show() const {
    printComponentState(section_, get());
}

void ComponentStateServerHTTP::test() {
    testSavedInterfaces();
}

void ComponentStateServerHTTP::getServerConfig(uint32_t& host, uint16_t& port) const {
    std::lock_guard lock(mutex_);
    if (!loaded_ || !ipV4StringToHost(host_, host)) {
        host = 0;
        port = 0;
        return;
    }
    port = port_;
}

