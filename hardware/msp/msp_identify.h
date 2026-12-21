#ifndef BASE_HARDWARE_MSP_IDENTIFY_H
#define BASE_HARDWARE_MSP_IDENTIFY_H

#include <cstdint>
#include <string>

#include "msp.h"

inline constexpr uint8_t MSP_UID_WORDS = 3;

// Flight controller identity: API version (MSP_API_VERSION), MCU unique ID (MSP_UID), board (MSP_BOARD_INFO)
// and craft name (MSP_NAME).
struct MspIdentity {
    uint8_t     protocol;
    uint8_t     apiMajor;
    uint8_t     apiMinor;
    bool        hasUid;
    uint32_t    uid[MSP_UID_WORDS];
    std::string boardId;    // 4 characters, e.g. "S7X2"
    std::string craftName;  // may be empty
};

// False when the flight controller doesn't answer MSP_API_VERSION; other fields are optional.
bool mspIdentify(MspClient& msp, uint32_t timeoutMs, MspIdentity& identity);
// 24 hex characters of the UID, empty without it: the key of a flight controller.
std::string mspUidHex(const MspIdentity& identity);

#endif // BASE_HARDWARE_MSP_IDENTIFY_H
