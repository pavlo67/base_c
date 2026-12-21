#include "msp_identify.h"

#include <cstdio>

#include "msp_codes.h"

static constexpr uint8_t MSP_API_VERSION_LENGTH = 3;
static constexpr uint8_t MSP_BOARD_ID_LENGTH    = 4;

static uint32_t readUint32(const uint8_t* data);

bool mspIdentify(MspClient& msp, uint32_t timeoutMs, MspIdentity& identity) {
    identity = {};
    MspMessage response{};
    int result = msp.request(MSP_API_VERSION, nullptr, 0, response, timeoutMs);
    if (result != MspClient::OK || response.length < MSP_API_VERSION_LENGTH) {
        printf("[mspIdentify()] ERROR: MSP_API_VERSION request failed (result %d, length %u)\n", result,
            response.length);
        return false;
    }
    identity.protocol = response.payload[0];
    identity.apiMajor = response.payload[1];
    identity.apiMinor = response.payload[2];

    result = msp.request(MSP_UID, nullptr, 0, response, timeoutMs);
    if (result == MspClient::OK && response.length >= 4 * MSP_UID_WORDS) {
        for (uint8_t i = 0; i < MSP_UID_WORDS; ++i) { identity.uid[i] = readUint32(response.payload + 4 * i); }
        identity.hasUid = true;
    }
    result = msp.request(MSP_BOARD_INFO, nullptr, 0, response, timeoutMs);
    if (result == MspClient::OK && response.length >= MSP_BOARD_ID_LENGTH) {
        identity.boardId.assign(reinterpret_cast<const char*>(response.payload), MSP_BOARD_ID_LENGTH);
    }
    result = msp.request(MSP_NAME, nullptr, 0, response, timeoutMs);
    if (result == MspClient::OK) {
        identity.craftName.assign(reinterpret_cast<const char*>(response.payload), response.length);
        while (!identity.craftName.empty() && identity.craftName.back() == '\0') { identity.craftName.pop_back(); }
    }
    return true;
}

std::string mspUidHex(const MspIdentity& identity) {
    if (!identity.hasUid) { return ""; }
    char text[8 * MSP_UID_WORDS + 1];
    std::snprintf(text, sizeof(text), "%08X%08X%08X", static_cast<unsigned>(identity.uid[0]),
        static_cast<unsigned>(identity.uid[1]), static_cast<unsigned>(identity.uid[2]));
    return text;
}

// helpers -------------------------------------------------------------------------------------------------

static uint32_t readUint32(const uint8_t* data) {
    return uint32_t{data[0]} | uint32_t{data[1]} << 8 | uint32_t{data[2]} << 16 | uint32_t{data[3]} << 24;
}
