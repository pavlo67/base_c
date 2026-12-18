#ifndef BASE_HARDWARE_MSP_BETAFLIGHT_H
#define BASE_HARDWARE_MSP_BETAFLIGHT_H

#include <cstdint>

#include "msp.h"

inline constexpr uint16_t MSP_RC_MIN     = 1000;
inline constexpr uint16_t MSP_RC_MIDDLE  = 1500;
inline constexpr uint16_t MSP_RC_MAX     = 2000;
inline constexpr uint8_t  MSP_RC_AUX_CNT = 8;

// Logical RC channels (after Betaflight rcmap): sticks in microseconds, AUX1..AUX8.
struct MspRc {
    uint16_t roll;
    uint16_t pitch;
    uint16_t yaw;
    uint16_t throttle;
    uint16_t aux[MSP_RC_AUX_CNT];
};

// Sticks centered, throttle and AUX low: the safe disarmed state.
inline constexpr MspRc MSP_RC_DISARMED = {
    MSP_RC_MIDDLE, MSP_RC_MIDDLE, MSP_RC_MIDDLE, MSP_RC_MIN,
    {MSP_RC_MIN, MSP_RC_MIN, MSP_RC_MIN, MSP_RC_MIN, MSP_RC_MIN, MSP_RC_MIN, MSP_RC_MIN, MSP_RC_MIN},
};

inline constexpr uint8_t MSP_RX_MAP_LENGTH = 8;

// MSP_RX_MAP: map[logical] = raw channel; logical 0..3 are roll, pitch, yaw, throttle (AETR...).
struct MspRxMap {
    uint8_t map[MSP_RX_MAP_LENGTH];
};

inline constexpr MspRxMap MSP_RX_MAP_AETR = {{0, 1, 2, 3, 4, 5, 6, 7}};

// Bit 0 of flightModeFlags is always ARM; other bits follow the configured mode boxes.
inline constexpr uint32_t MSP_FLIGHT_MODE_ARM = 0x00000001;

struct MspStatus {
    uint16_t cycleTimeUs;
    uint16_t sensors;
    uint32_t flightModeFlags;
    uint8_t  armingDisableFlagsCount;
    uint32_t armingDisableFlags;
};

struct MspAttitude {
    float rollDeg;
    float pitchDeg;
    float yawDeg;
};

// MSP_SET_RAW_RC payload in raw channel order; returns the payload length.
uint8_t encodeMspRawRc(const MspRc& rc, const MspRxMap& rxMap, uint8_t payload[MSP_PAYLOAD_LENGTH_MAX]);
bool    decodeMspRc(const MspMessage& message, MspRc& rc);
bool    decodeMspRxMap(const MspMessage& message, MspRxMap& rxMap);
bool    decodeMspStatus(const MspMessage& message, MspStatus& status);
bool    decodeMspAttitude(const MspMessage& message, MspAttitude& attitude);

[[nodiscard]] inline bool mspStatusArmed(const MspStatus& status) {
    return (status.flightModeFlags & MSP_FLIGHT_MODE_ARM) != 0;
}

#endif // BASE_HARDWARE_MSP_BETAFLIGHT_H
