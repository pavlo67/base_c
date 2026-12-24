#ifndef BASE_CONFIG_SECTION_H
#define BASE_CONFIG_SECTION_H

#include <cmath>
#include <functional>
#include <cstdio>
#include <initializer_list>
#include <map>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "config.h"
#include "lib/joiner/joiner.h"
#include "lib/strlib.h"

using config_values_t = std::map<std::string, std::string>;

inline bool configSectionHasRequiredKeys(const YAML::Node& section, const std::string& sectionName,
        std::initializer_list<const char*> keys, const char* context) {
    for (const char* key : keys) {
        if (!section[key].IsDefined()) {
            printf("%s ERROR: %s.%s is required\n", context, sectionName.c_str(), key);
            return false;
        }
    }
    return true;
}

// section[key] as an int in [low, high]: false with an error message if it's out of the range
inline bool configSectionIntInRange(const YAML::Node& section, const std::string& sectionName, const char* key, int low,
        int high, const char* context, int& value) {
    value = section[key].as<int>();
    if (value < low || value > high) {
        printf("%s ERROR: %s.%s=%d must be in [%d, %d]\n", context, sectionName.c_str(), key, value, low, high);
        return false;
    }
    return true;
}

// section[key] as a finite float in the range from low to high, each bound included or not (an infinite bound is
// no bound): false with an error message if it's out of the range
inline bool configSectionFloatInRange(const YAML::Node& section, const std::string& sectionName, const char* key,
        float low, bool lowIncluded, float high, bool highIncluded, const char* context, float& value) {
    value = section[key].as<float>();
    const bool lowOk = lowIncluded ? value >= low : value > low;
    const bool highOk = highIncluded ? value <= high : value < high;
    if (!std::isfinite(value) || !lowOk || !highOk) {
        printf("%s ERROR: %s.%s=%g must be in %c%g, %g%c\n", context, sectionName.c_str(), key, value,
            lowIncluded ? '[' : '(', low, high, highIncluded ? ']' : ')');
        return false;
    }
    return true;
}

class ComponentState {
public:
    virtual ~ComponentState() = default;

    virtual bool load(const Config& cfg) = 0;
    [[nodiscard]] virtual std::vector<std::string> getConfigSections() const = 0;
    [[nodiscard]] virtual config_values_t get() const = 0;
    virtual void show() const = 0;
    virtual void test() = 0;

    template<typename T, typename TestFunction>
    void saveInterface(T& interface, TestFunction testFunction) {
        interfaceTests_.emplace_back([&interface, testFunction] { testFunction(interface); });
    }

protected:
    void testSavedInterfaces() {
        for (const auto& testFunction : interfaceTests_) {
            testFunction();
        }
    }

private:
    std::vector<std::function<void()>> interfaceTests_;
};

using config_components_t = std::vector<std::pair<std::string, ComponentState*>>;

// Registers a component state always together with its ComponentState base (reload, show and active config sections
// find component states by it); ExtraBases are its other bases to be available from the joiner.
template<typename... ExtraBases, typename T>
[[nodiscard]] bool joinComponentState(Joiner& joiner, const InterfaceKey& key, T* state) {
    static_assert(std::is_base_of_v<ComponentState, T>, "joinComponentState requires a ComponentState");
    return joiner.Set<ExtraBases..., ComponentState>(key, state);
}

inline void printComponentState(const std::string& name, const std::map<std::string, std::string>& values) {
    printf("\n\n%s\n%s\n", name.c_str(), stringMapToMultilineString(values).c_str());
}


#endif // BASE_CONFIG_SECTION_H
