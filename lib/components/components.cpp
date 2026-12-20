#include "components.h"

#include <cstdio>

Components::~Components() {
    (void)close();
}

void Components::addCloser(std::function<bool()> closer) {
    entries_.push_back({{}, std::move(closer)});
}

bool Components::close() {
    if (closed_) {
        return true;
    }
    closed_ = true;
    bool ok = true;
    for (auto it = entries_.rbegin(); it != entries_.rend(); ++it) {
        if (it->closer && !it->closer()) {
            ok = false;
        }
        it->object.reset();
    }
    entries_.clear();
    joiner_.Clear();
    return ok;
}

bool startComponents(const std::vector<ComponentSpec>& specs, Components& components) {
    constexpr const char* onStart = "[startComponents()]";
    for (size_t index = 0; index < specs.size(); ++index) {
        const ComponentSpec& spec = specs[index];
        if (!spec.starter || spec.key.empty()) {
            printf("%s ERROR: component spec #%zu (%s) has no starter or key\n", onStart, index, spec.key.c_str());
            return false;
        }
        if (!spec.starter(spec, components)) {
            printf("%s ERROR: cannot start component #%zu (%s)\n", onStart, index, spec.key.c_str());
            return false;
        }
    }
    return true;
}

void showComponentStates(const Components& components) {
    for (const auto& [key, state] : components.joiner().GetAllNamed<ComponentState*>()) {
        (void)key;
        state->show();
    }
}

InterfaceKey componentInterfaceKey(const InterfaceKey& componentKey, const std::string& role) {
    return componentKey + "." + role;
}

bool specSection(const ComponentSpec& spec, const std::string& role, std::string& section) {
    const auto it = spec.sections.find(role);
    if (it == spec.sections.end() || it->second.empty()) {
        printf("[specSection()] ERROR: %s: configuration section role '%s' is not specified\n", spec.key.c_str(),
            role.c_str());
        return false;
    }
    section = it->second;
    return true;
}

bool specHasDependency(const ComponentSpec& spec, const std::string& role) {
    return spec.deps.find(role) != spec.deps.end();
}
