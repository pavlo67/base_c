#include "msp_betaflight.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "msp_codes.h"

static constexpr uint8_t MSP_STICKS_CNT                 = 4;
static constexpr uint8_t MSP_RC_PAYLOAD_LENGTH_MIN      = 2 * MSP_STICKS_CNT;
static constexpr uint8_t MSP_STATUS_PAYLOAD_LENGTH_MIN  = 16;
static constexpr uint8_t MSP_ATTITUDE_PAYLOAD_LENGTH    = 6;
static constexpr uint8_t MSP_MODE_RANGE_LENGTH          = 4;
static constexpr const char* MSP_RX_MAP_LETTERS         = "AERT1234";  // logical order of MspRxMap

static uint16_t readUint16(const uint8_t* data);
static uint32_t readUint32(const uint8_t* data);
static void     writeUint16(uint8_t* data, uint16_t value);
static bool     checkMessage(const char* context, const MspMessage& message, uint8_t code, uint8_t lengthMin);

uint8_t encodeMspRawRc(const MspRc& rc, const MspRxMap& rxMap, uint8_t payload[MSP_PAYLOAD_LENGTH_MAX]) {
    const uint16_t sticks[MSP_STICKS_CNT] = {rc.roll, rc.pitch, rc.yaw, rc.throttle};
    for (uint8_t i = 0; i < MSP_STICKS_CNT; ++i) { writeUint16(payload + 2 * rxMap.map[i], sticks[i]); }
    for (uint8_t i = 0; i < MSP_RC_AUX_CNT; ++i) { writeUint16(payload + 2 * (MSP_STICKS_CNT + i), rc.aux[i]); }
    return 2 * (MSP_STICKS_CNT + MSP_RC_AUX_CNT);
}

bool decodeMspRc(const MspMessage& message, MspRc& rc) {
    if (!checkMessage("[decodeMspRc()]", message, MSP_RC, MSP_RC_PAYLOAD_LENGTH_MIN)) { return false; }
    rc.roll     = readUint16(message.payload);
    rc.pitch    = readUint16(message.payload + 2);
    rc.yaw      = readUint16(message.payload + 4);
    rc.throttle = readUint16(message.payload + 6);
    for (uint8_t i = 0; i < MSP_RC_AUX_CNT; ++i) {
        const uint8_t offset = 2 * (MSP_STICKS_CNT + i);
        rc.aux[i] = offset + 1 < message.length ? readUint16(message.payload + offset) : 0;
    }
    return true;
}

bool decodeMspRxMap(const MspMessage& message, MspRxMap& rxMap) {
    constexpr const char* onDecode = "[decodeMspRxMap()]";
    if (!checkMessage(onDecode, message, MSP_RX_MAP, MSP_RX_MAP_LENGTH)) { return false; }
    bool used[MSP_RX_MAP_LENGTH] = {};
    for (uint8_t i = 0; i < MSP_RX_MAP_LENGTH; ++i) {
        const uint8_t channel = message.payload[i];
        if (channel >= MSP_RX_MAP_LENGTH || used[channel] || (i < MSP_STICKS_CNT && channel >= MSP_STICKS_CNT)) {
            printf("%s ERROR: wrong map %u %u %u %u %u %u %u %u at position %u\n", onDecode,
                message.payload[0], message.payload[1], message.payload[2], message.payload[3],
                message.payload[4], message.payload[5], message.payload[6], message.payload[7], i);
            return false;
        }
        used[channel] = true;
        rxMap.map[i] = channel;
    }
    return true;
}

// 0 cycleTime u16, 2 i2cErrors u16, 4 sensors u16, 6 flightModeFlags u32, 10 pidProfile u8, 11 load u16,
// 13 gyroCycleTime u16, 15 N u8, 16 flightModeFlags extension [N], 16+N armingDisableFlagsCount u8,
// 17+N armingDisableFlags u32, 21+N rebootRequired u8, ...
bool decodeMspStatus(const MspMessage& message, MspStatus& status) {
    constexpr const char* onDecode = "[decodeMspStatus()]";
    if (!checkMessage(onDecode, message, MSP_STATUS, MSP_STATUS_PAYLOAD_LENGTH_MIN)) { return false; }
    const uint8_t extension = message.payload[15] & MSP_FLIGHT_MODE_EXTENSION_MAX;
    const size_t armingOffset = 16 + extension;
    if (armingOffset + 5 > message.length) {
        printf("%s ERROR: payload length %u is less than %zu\n", onDecode, message.length, armingOffset + 5);
        return false;
    }
    status.cycleTimeUs             = readUint16(message.payload);
    status.sensors                 = readUint16(message.payload + 4);
    status.flightModeFlags         = readUint32(message.payload + 6);
    status.flightModeFlagsExtensionCount = extension;
    std::copy_n(message.payload + 16, extension, status.flightModeFlagsExtension);
    status.armingDisableFlagsCount = message.payload[armingOffset];
    status.armingDisableFlags      = readUint32(message.payload + armingOffset + 1);
    return true;
}

bool decodeMspAttitude(const MspMessage& message, MspAttitude& attitude) {
    if (!checkMessage("[decodeMspAttitude()]", message, MSP_ATTITUDE, MSP_ATTITUDE_PAYLOAD_LENGTH)) { return false; }
    attitude.rollDeg  = static_cast<float>(static_cast<int16_t>(readUint16(message.payload))) / 10.0F;
    attitude.pitchDeg = static_cast<float>(static_cast<int16_t>(readUint16(message.payload + 2))) / 10.0F;
    attitude.yawDeg   = static_cast<float>(static_cast<int16_t>(readUint16(message.payload + 4)));
    return true;
}

bool decodeMspBoxIds(const MspMessage& message, MspBoxIds& boxIds) {
    if (!checkMessage("[decodeMspBoxIds()]", message, MSP_BOXIDS, 1)) { return false; }
    boxIds.count = message.length;
    std::copy_n(message.payload, message.length, boxIds.ids);
    return true;
}

bool decodeMspModeRanges(const MspMessage& message, MspModeRanges& ranges) {
    if (!checkMessage("[decodeMspModeRanges()]", message, MSP_MODE_RANGES, MSP_MODE_RANGE_LENGTH)) { return false; }
    ranges.count = message.length / MSP_MODE_RANGE_LENGTH;
    for (uint8_t i = 0; i < ranges.count; ++i) {
        const uint8_t* data = message.payload + MSP_MODE_RANGE_LENGTH * i;
        ranges.ranges[i] = {data[0], data[1], data[2], data[3]};
    }
    return true;
}

uint8_t encodeMspSetModeRange(uint8_t slot, const MspModeRange& range, uint8_t payload[MSP_PAYLOAD_LENGTH_MAX]) {
    payload[0] = slot;
    payload[1] = range.boxId;
    payload[2] = range.auxIndex;
    payload[3] = range.startStep;
    payload[4] = range.endStep;
    payload[5] = 0;              // mode logic: OR
    payload[6] = MSP_BOX_ARM;    // linked to: none (ARM can't be a link target)
    return 7;
}

uint8_t encodeMspSetRxMap(const MspRxMap& rxMap, uint8_t payload[MSP_PAYLOAD_LENGTH_MAX]) {
    std::copy_n(rxMap.map, MSP_RX_MAP_LENGTH, payload);
    return MSP_RX_MAP_LENGTH;
}

bool parseMspRxMap(const std::string& letters, MspRxMap& rxMap) {
    constexpr const char* onParse = "[parseMspRxMap()]";
    // "AETR" is the short form of "AETR1234"
    std::string full = letters;
    if (full.size() == MSP_STICKS_CNT) { full += MSP_RX_MAP_LETTERS + MSP_STICKS_CNT; }
    if (full.size() != MSP_RX_MAP_LENGTH) {
        printf("%s ERROR: '%s' must have %u or %u letters\n", onParse, letters.c_str(), MSP_STICKS_CNT,
            MSP_RX_MAP_LENGTH);
        return false;
    }
    MspRxMap candidate{};
    bool used[MSP_RX_MAP_LENGTH] = {};
    for (uint8_t raw = 0; raw < MSP_RX_MAP_LENGTH; ++raw) {
        const char letter = static_cast<char>(full[raw] >= 'a' && full[raw] <= 'z' ? full[raw] - 'a' + 'A' : full[raw]);
        const char* found = std::strchr(MSP_RX_MAP_LETTERS, letter);
        if (letter == '\0' || !found) {
            printf("%s ERROR: '%s': wrong letter '%c' at position %u\n", onParse, letters.c_str(), full[raw], raw);
            return false;
        }
        const auto logical = static_cast<uint8_t>(found - MSP_RX_MAP_LETTERS);
        if (used[logical]) {
            printf("%s ERROR: '%s': letter '%c' is repeated\n", onParse, letters.c_str(), full[raw]);
            return false;
        }
        used[logical] = true;
        candidate.map[logical] = raw;
    }
    for (uint8_t i = 0; i < MSP_STICKS_CNT; ++i) {
        if (candidate.map[i] >= MSP_STICKS_CNT) {
            printf("%s ERROR: '%s': sticks must take the first %u positions\n", onParse, letters.c_str(),
                MSP_STICKS_CNT);
            return false;
        }
    }
    rxMap = candidate;
    return true;
}

uint8_t mspModeRangeStep(uint16_t us) {
    const uint16_t constrained = std::clamp<uint16_t>(us, MSP_MODE_RANGE_MIN_US,
        MSP_MODE_RANGE_MIN_US + MSP_MODE_RANGE_STEP_US * MSP_MODE_RANGE_STEP_MAX);
    return static_cast<uint8_t>((constrained - MSP_MODE_RANGE_MIN_US) / MSP_MODE_RANGE_STEP_US);
}

bool mspBoxFlagIndex(const MspBoxIds& boxIds, uint8_t boxId, uint8_t& index) {
    for (uint8_t i = 0; i < boxIds.count; ++i) {
        if (boxIds.ids[i] == boxId) {
            index = i;
            return true;
        }
    }
    return false;
}

bool mspStatusFlag(const MspStatus& status, uint8_t index) {
    if (index < 32) { return (status.flightModeFlags & (uint32_t{1} << index)) != 0; }
    const unsigned byte = (index - 32U) / 8U;
    if (byte >= status.flightModeFlagsExtensionCount) { return false; }
    return (status.flightModeFlagsExtension[byte] & (1U << ((index - 32U) % 8U))) != 0;
}

static uint16_t readUint16(const uint8_t* data) {
    return static_cast<uint16_t>(data[0] | data[1] << 8);
}

static uint32_t readUint32(const uint8_t* data) {
    return uint32_t{data[0]} | uint32_t{data[1]} << 8 | uint32_t{data[2]} << 16 | uint32_t{data[3]} << 24;
}

static void writeUint16(uint8_t* data, uint16_t value) {
    data[0] = static_cast<uint8_t>(value & 0xFF);
    data[1] = static_cast<uint8_t>(value >> 8);
}

static bool checkMessage(const char* context, const MspMessage& message, uint8_t code, uint8_t lengthMin) {
    if (message.code != code || message.error) {
        printf("%s ERROR: message code %u (error %d) instead of %u\n", context, message.code, message.error, code);
        return false;
    }
    if (message.length < lengthMin) {
        printf("%s ERROR: payload length %u is less than %u\n", context, message.length, lengthMin);
        return false;
    }
    return true;
}
