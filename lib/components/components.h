#ifndef BASE_COMPONENTS_H
#define BASE_COMPONENTS_H

#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "lib/config/config.h"
#include "lib/config/config_component.h"
#include "lib/joiner/joiner.h"

class Components;
struct ComponentSpec;

// Starts one component: loads its state from components.config(), takes its dependencies from components.joiner()
// by the keys of spec.deps, keeps the created objects in components and registers its interfaces in
// components.joiner() with spec.key (additional interfaces — with componentInterfaceKey(spec.key, <role>)).
using component_starter_t = bool (*)(const ComponentSpec& spec, Components& components);

// An application is a list of component specs (in the start order); there are no default keys or sections.
struct ComponentSpec {
    component_starter_t                 starter;
    InterfaceKey                        key;
    std::map<std::string, std::string>  sections;   // role → configuration section
    std::map<std::string, InterfaceKey> deps;       // role → interface key
};

// Owns the objects created by component starters (kept in main()) and gives the starters the configuration and the
// joiner (both are owned by the caller and must outlive it). close() runs closers and destroys the objects in the
// reverse order of their addition and clears the joiner; the destructor calls it if it was not called.
class Components {
public:
    Components(const Config& cfg, Joiner& joiner) : cfg_(cfg), joiner_(joiner) {}
    Components(const Components&) = delete;
    Components& operator=(const Components&) = delete;
    ~Components();

    template<typename T>
    T* own(std::unique_ptr<T> object) {
        T* raw = object.get();
        entries_.push_back({std::shared_ptr<void>(std::move(object)), {}});
        return raw;
    }
    void addCloser(std::function<bool()> closer);
    bool close();

    [[nodiscard]] const Config& config() const { return cfg_; }
    [[nodiscard]] Joiner& joiner() const { return joiner_; }

private:
    struct components_entry_t {
        std::shared_ptr<void> object;
        std::function<bool()> closer;
    };

    const Config&                   cfg_;
    Joiner&                         joiner_;
    std::vector<components_entry_t> entries_;
    bool                            closed_ = false;
};

bool startComponents(const std::vector<ComponentSpec>& specs, Components& components);
// Shows every ComponentState registered in components.joiner() in the registration order.
void showComponentStates(const Components& components);

InterfaceKey componentInterfaceKey(const InterfaceKey& componentKey, const std::string& role);
bool specSection(const ComponentSpec& spec, const std::string& role, std::string& section);
bool specHasDependency(const ComponentSpec& spec, const std::string& role);

// Returns the interface registered in components.joiner() with the key of spec.deps[role] (with its
// componentInterfaceKey(..., interfaceRole) when interfaceRole is not empty) or nullptr with an error message.
template<typename T>
T specDependency(const ComponentSpec& spec, const Components& components, const std::string& role,
    const std::string& interfaceRole = "") {
    constexpr const char* onDependency = "[specDependency()]";
    const auto it = spec.deps.find(role);
    if (it == spec.deps.end()) {
        printf("%s ERROR: %s: dependency role '%s' is not specified\n", onDependency, spec.key.c_str(), role.c_str());
        return nullptr;
    }
    const InterfaceKey key = interfaceRole.empty() ? it->second : componentInterfaceKey(it->second, interfaceRole);
    const T dependency = components.joiner().Get<T>(key);
    if (!dependency) {
        printf("%s ERROR: %s: dependency '%s' (%s) is not registered\n", onDependency, spec.key.c_str(), role.c_str(),
            key.c_str());
    }
    return dependency;
}

// Loads the state from components.config() and registers it in components.joiner() with spec.key (with
// ComponentState and ExtraBases bases).
template<typename... ExtraBases, typename T>
bool loadAndJoinComponentState(const ComponentSpec& spec, const Components& components, T* state,
    const char* context) {
    if (!state->load(components.config())) {
        printf("%s ERROR: %s: initial configuration is unavailable\n", context, spec.key.c_str());
        return false;
    }
    if (!joinComponentState<ExtraBases...>(components.joiner(), spec.key, state)) {
        printf("%s ERROR: cannot register %s\n", context, spec.key.c_str());
        return false;
    }
    return true;
}

#endif // BASE_COMPONENTS_H
