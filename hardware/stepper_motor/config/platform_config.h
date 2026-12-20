#ifndef BASE_CPP_STEPPER_MOTOR_CONFIG_PLATFORM_CONFIG_H
#define BASE_CPP_STEPPER_MOTOR_CONFIG_PLATFORM_CONFIG_H

#include <array>
#include <cstdint>
#include <mutex>
#include <set>
#include <string>
#include "hardware/gpio/component_state_gpio.h"
#include "hardware/stepper_motor/stepper_motor_series.h"
#include "lib/config/config.h"
#include "lib/config/config_component.h"

// Validates source options and derives geared displacement and acceleration in place.
// Call before using the options, and again after changing their source values.
bool stepperMotorOptionsOk(stepper_motor_options_t& options, std::string& error);

bool calculateMotorCalibration(double currentGearRatio, bool currentReversed, int16_t angleCurrentDeg_10,
    int16_t angleRealDeg_10, double& gearRatio, bool& reversed, std::string& error);
class ComponentStateMove final : public ComponentState, public GpioPinsReserver {
public:
    ComponentStateMove(std::string panSection, std::string tiltSection);

    bool load(const Config& cfg) final;
    [[nodiscard]] std::vector<std::string> getConfigSections() const final;
    config_values_t get() const final;
    void show() const final;
    void test() final;

    void getMotors(std::array<StepperMotorRunConfig, 2>& motors) const;
    [[nodiscard]] std::set<unsigned> getPins() const final;

private:
    mutable std::mutex mutex_;
    std::string panSection_;
    std::string tiltSection_;
    std::array<StepperMotorRunConfig, 2> motors_{};
    bool loaded_ = false;
};

#endif // BASE_CPP_STEPPER_MOTOR_CONFIG_PLATFORM_CONFIG_H
