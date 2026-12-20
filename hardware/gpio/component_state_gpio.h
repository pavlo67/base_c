#ifndef BASE_HARDWARE_GPIO_COMPONENT_STATE_GPIO_H
#define BASE_HARDWARE_GPIO_COMPONENT_STATE_GPIO_H

#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "gpio.h"
#include "lib/config/config_component.h"

// A component that uses GPIO pins outside ComponentStateGPIO (they are reserved there).
class GpioPinsReserver {
public:
    virtual ~GpioPinsReserver() = default;
    [[nodiscard]] virtual std::set<unsigned> getPins() const = 0;
};

class ComponentStateGPIO : public ComponentState {
public:
    ComponentStateGPIO(std::string section, std::set<unsigned> reservedPins);

    virtual bool load(const Config& cfg);
    [[nodiscard]] std::vector<std::string> getConfigSections() const final;
    [[nodiscard]] config_values_t get() const final;
    void show() const final;
    void test() final;

    int setPinMode(const std::string& name, GpioMode mode);
    int writePin(const std::string& name, unsigned level);
    int readPin(const std::string& name);
    int getPin(const std::string& name, unsigned& pin) const;
    [[nodiscard]] bool usesPin(unsigned pin) const;

protected:
    mutable std::mutex mutex_;
    std::string section_;

private:
    std::map<std::string, unsigned> pins_;
    std::set<unsigned> reservedPins_;
    bool loaded_ = false;
};

#endif // BASE_HARDWARE_GPIO_COMPONENT_STATE_GPIO_H
