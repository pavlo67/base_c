#ifndef BASE_HARDWARE_MSP_BETAFLIGHT_H
#define BASE_HARDWARE_MSP_BETAFLIGHT_H

#include <cstdint>
#include <string>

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

// Betaflight rcmap "AERT1234": raw channels in the logical order
inline constexpr MspRxMap MSP_RX_MAP_AERT = {{0, 1, 2, 3, 4, 5, 6, 7}};

// Mode activation ranges (MSP_MODE_RANGES): a mode is on while startUs <= AUX < endUs, steps of 25 us from 900 us.
inline constexpr uint16_t MSP_MODE_RANGE_MIN_US   = 900;
inline constexpr uint16_t MSP_MODE_RANGE_STEP_US  = 25;
inline constexpr uint8_t  MSP_MODE_RANGE_STEP_MAX = 48;  // 2100 us
inline constexpr uint8_t  MSP_MODE_RANGES_MAX     = MSP_PAYLOAD_LENGTH_MAX / 4;

struct MspModeRange {
    uint8_t boxId;      // permanent box ID
    uint8_t auxIndex;   // 0 = AUX1
    uint8_t startStep;
    uint8_t endStep;    // startStep >= endStep: the slot is unused
};

struct MspModeRanges {
    uint8_t      count;
    MspModeRange ranges[MSP_MODE_RANGES_MAX];
};

// Bit 0 of flightModeFlags is always ARM; other bits follow the configured mode boxes.
inline constexpr uint32_t MSP_FLIGHT_MODE_ARM = 0x00000001;

// Permanent box IDs of Betaflight modes (MSP_BOXIDS).
inline constexpr uint8_t MSP_BOX_ARM      = 0;
inline constexpr uint8_t MSP_BOX_ANGLE    = 1;
inline constexpr uint8_t MSP_BOX_HORIZON  = 2;
inline constexpr uint8_t MSP_BOX_FAILSAFE = 27;
inline constexpr uint8_t MSP_BOX_MSP_OVERRIDE = 50;

inline constexpr uint8_t MSP_FLIGHT_MODE_EXTENSION_MAX = 15;

// MSP_BOXIDS: permanent IDs of the active boxes; the position of a box is its bit in MSP_STATUS flightModeFlags.
struct MspBoxIds {
    uint8_t count;
    uint8_t ids[MSP_PAYLOAD_LENGTH_MAX];
};

struct MspStatus {
    uint16_t cycleTimeUs;
    uint16_t sensors;
    uint32_t flightModeFlags;                                          // bits 0..31
    uint8_t  flightModeFlagsExtensionCount;                            // bytes of bits 32..
    uint8_t  flightModeFlagsExtension[MSP_FLIGHT_MODE_EXTENSION_MAX];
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
bool    decodeMspBoxIds(const MspMessage& message, MspBoxIds& boxIds);
bool    decodeMspModeRanges(const MspMessage& message, MspModeRanges& ranges);
// MSP_SET_MODE_RANGE payload for the slot (OR logic, not linked); returns the payload length.
uint8_t encodeMspSetModeRange(uint8_t slot, const MspModeRange& range, uint8_t payload[MSP_PAYLOAD_LENGTH_MAX]);
// MSP_SET_RX_MAP payload; returns the payload length.
uint8_t encodeMspSetRxMap(const MspRxMap& rxMap, uint8_t payload[MSP_PAYLOAD_LENGTH_MAX]);
// Betaflight rcmap letters ("AETR1234", "TAER1234", ...): the letter position is the raw channel; false on a wrong map.
bool    parseMspRxMap(const std::string& letters, MspRxMap& rxMap);
// Range step of an RC value in microseconds (900..2100 us).
uint8_t mspModeRangeStep(uint16_t us);
// Bit index of the box in MSP_STATUS flight mode flags; false when the box is not active.
bool    mspBoxFlagIndex(const MspBoxIds& boxIds, uint8_t boxId, uint8_t& index);
// Flight mode flag by its bit index, including the extension bytes.
bool    mspStatusFlag(const MspStatus& status, uint8_t index);

[[nodiscard]] inline bool mspStatusArmed(const MspStatus& status) {
    return (status.flightModeFlags & MSP_FLIGHT_MODE_ARM) != 0;
}

#endif // BASE_HARDWARE_MSP_BETAFLIGHT_H
