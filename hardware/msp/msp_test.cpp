#include "msp.h"
#include "msp_betaflight.h"
#include "msp_codes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <deque>
#include <vector>

namespace {
    // In-memory byte stream: queued chunks are returned one per read(), writes are recorded.
    class MemoryReadWriter final : public ReadWriter {
    public:
        std::deque<std::vector<uint8_t>> chunks_;
        std::vector<uint8_t> written_;

        bool connect() override { return connected_ = true; }
        void disconnect() override { connected_ = false; }
        uint16_t requiredBufferLength() const override { return 64; }
        int read(uint8_t* buffer, uint16_t bufferLength, uint32_t) override {
            if (!connected_) { return NOT_CONNECTED; }
            if (chunks_.empty()) { return 0; }
            std::vector<uint8_t>& chunk = chunks_.front();
            const size_t n = std::min<size_t>(chunk.size(), bufferLength);
            std::copy_n(chunk.begin(), n, buffer);
            chunk.erase(chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(n));
            if (chunk.empty()) { chunks_.pop_front(); }
            return static_cast<int>(n);
        }
        int write(const uint8_t* buffer, uint16_t bufferLength) override {
            if (!connected_) { return NOT_CONNECTED; }
            written_.insert(written_.end(), buffer, buffer + bufferLength);
            return bufferLength;
        }
    };

    std::vector<uint8_t> responseFrame(uint8_t code, const std::vector<uint8_t>& payload, char direction = '>') {
        std::vector<uint8_t> frame = {'$', 'M', static_cast<uint8_t>(direction), static_cast<uint8_t>(payload.size()), code};
        frame.insert(frame.end(), payload.begin(), payload.end());
        uint8_t crc = 0;
        for (size_t i = 3; i < frame.size(); ++i) { crc ^= frame[i]; }
        frame.push_back(crc);
        return frame;
    }

    MspMessage message(uint8_t code, const std::vector<uint8_t>& payload) {
        MspMessage result{};
        result.code = code;
        result.length = static_cast<uint8_t>(payload.size());
        std::copy(payload.begin(), payload.end(), result.payload);
        return result;
    }
}

TEST(Msp, EncodeV1) {
    printf("[MSP] encode request without payload\n");
    uint8_t frame[MSP_V1_FRAME_LENGTH_MAX];
    ASSERT_EQ(encodeMspV1(MSP_STATUS, nullptr, 0, frame), 6);
    const uint8_t status[] = {'$', 'M', '<', 0, 101, 101};
    for (size_t i = 0; i < sizeof(status); ++i) { ASSERT_EQ(frame[i], status[i]); }

    printf("[MSP] encode request with payload\n");
    const uint8_t payload[] = {0xDC, 0x05};
    ASSERT_EQ(encodeMspV1(MSP_SET_RAW_RC, payload, sizeof(payload), frame), 8);
    const uint8_t rc[] = {'$', 'M', '<', 2, 200, 0xDC, 0x05, 2 ^ 200 ^ 0xDC ^ 0x05};
    for (size_t i = 0; i < sizeof(rc); ++i) { ASSERT_EQ(frame[i], rc[i]); }
}

TEST(Msp, ReadFragmentedAndNoisyFrames) {
    MemoryReadWriter readWriter;
    MspClient client(readWriter);
    ASSERT_TRUE(client.connect());

    printf("[MSP] garbage, wrong start, bad CRC, then a frame split into three chunks\n");
    std::vector<uint8_t> frame = responseFrame(MSP_RC, {1, 2, 3, 4});
    std::vector<uint8_t> badCrc = responseFrame(MSP_RC, {9, 9});
    badCrc.back() ^= 0xFF;
    readWriter.chunks_.push_back({0x00, 'x', '$', 'X', '$', 'M', '<'});
    readWriter.chunks_.push_back(badCrc);
    readWriter.chunks_.push_back({frame.begin(), frame.begin() + 2});
    readWriter.chunks_.push_back({frame.begin() + 2, frame.begin() + 6});
    readWriter.chunks_.push_back({frame.begin() + 6, frame.end()});
    MspMessage received{};
    ASSERT_EQ(client.readMessage(received, 100), MspClient::OK);
    ASSERT_EQ(received.code, MSP_RC);
    ASSERT_FALSE(received.error);
    ASSERT_EQ(received.length, 4);
    for (uint8_t i = 0; i < 4; ++i) { ASSERT_EQ(received.payload[i], i + 1); }

    printf("[MSP] two frames in one chunk\n");
    std::vector<uint8_t> both = responseFrame(MSP_STATUS, {});
    const std::vector<uint8_t> second = responseFrame(MSP_ATTITUDE, {5});
    both.insert(both.end(), second.begin(), second.end());
    readWriter.chunks_.push_back(both);
    ASSERT_EQ(client.readMessage(received, 100), MspClient::OK);
    ASSERT_EQ(received.code, MSP_STATUS);
    ASSERT_EQ(received.length, 0);
    ASSERT_EQ(client.readMessage(received, 100), MspClient::OK);
    ASSERT_EQ(received.code, MSP_ATTITUDE);
    ASSERT_EQ(received.payload[0], 5);

    printf("[MSP] timeout\n");
    ASSERT_EQ(client.readMessage(received, 20), MspClient::TIMEOUT);
}

TEST(Msp, LongFramesThroughSmallBuffer) {
    MemoryReadWriter readWriter;
    MspClient client(readWriter);
    ASSERT_TRUE(client.connect());
    printf("[MSP] 20 maximal frames with byte noise between them\n");
    std::vector<uint8_t> payload(MSP_PAYLOAD_LENGTH_MAX);
    for (size_t i = 0; i < payload.size(); ++i) { payload[i] = static_cast<uint8_t>(i); }
    std::vector<uint8_t> stream;
    for (int i = 0; i < 20; ++i) {
        const std::vector<uint8_t> frame = responseFrame(static_cast<uint8_t>(i), payload);
        stream.insert(stream.end(), frame.begin(), frame.end());
        stream.push_back('$');
    }
    for (size_t i = 0; i < stream.size(); i += 100) {
        readWriter.chunks_.push_back({stream.begin() + static_cast<std::ptrdiff_t>(i),
            stream.begin() + static_cast<std::ptrdiff_t>(std::min(i + 100, stream.size()))});
    }
    for (int i = 0; i < 20; ++i) {
        MspMessage received{};
        ASSERT_EQ(client.readMessage(received, 100), MspClient::OK) << "frame #" << i;
        ASSERT_EQ(received.code, i);
        ASSERT_EQ(received.length, MSP_PAYLOAD_LENGTH_MAX);
        ASSERT_EQ(received.payload[254], 254);
    }
}

TEST(Msp, RequestSkipsForeignResponses) {
    MemoryReadWriter readWriter;
    MspClient client(readWriter);
    MspMessage response{};
    printf("[MSP] request before connect\n");
    ASSERT_EQ(client.request(MSP_STATUS, nullptr, 0, response, 10), MspClient::NOT_CONNECTED);
    ASSERT_TRUE(client.connect());

    printf("[MSP] foreign response, then the expected one\n");
    readWriter.chunks_.push_back(responseFrame(MSP_RC, {1, 2}));
    readWriter.chunks_.push_back(responseFrame(MSP_STATUS, {7}));
    ASSERT_EQ(client.request(MSP_STATUS, nullptr, 0, response, 100), MspClient::OK);
    ASSERT_EQ(response.code, MSP_STATUS);
    ASSERT_EQ(response.payload[0], 7);
    const std::vector<uint8_t> expected = {'$', 'M', '<', 0, MSP_STATUS, MSP_STATUS};
    ASSERT_EQ(readWriter.written_, expected);

    printf("[MSP] error response\n");
    readWriter.chunks_.push_back(responseFrame(MSP_TARGET_MODE, {}, '!'));
    ASSERT_EQ(client.request(MSP_TARGET_MODE, nullptr, 0, response, 100), MspClient::FC_ERROR);
    ASSERT_TRUE(response.error);

    printf("[MSP] no response\n");
    ASSERT_EQ(client.request(MSP_RC, nullptr, 0, response, 20), MspClient::TIMEOUT);
}

TEST(MspBetaflight, RawRcUsesRxMap) {
    printf("[MSP] encode RC with TAER map\n");
    MspRc rc = MSP_RC_DISARMED;
    rc.roll = 1100;
    rc.pitch = 1200;
    rc.yaw = 1300;
    rc.throttle = 1050;
    rc.aux[0] = 1900;
    const MspRxMap taer = {{1, 2, 3, 0, 4, 5, 6, 7}};
    uint8_t payload[MSP_PAYLOAD_LENGTH_MAX];
    ASSERT_EQ(encodeMspRawRc(rc, taer, payload), 24);
    const uint16_t raw[] = {1050, 1100, 1200, 1300, 1900, 1000};
    for (size_t i = 0; i < std::size(raw); ++i) {
        ASSERT_EQ(payload[2 * i] | payload[2 * i + 1] << 8, raw[i]) << "raw channel " << i;
    }

    printf("[MSP] decode MSP_RC in logical order\n");
    MspRc decoded{};
    ASSERT_TRUE(decodeMspRc(message(MSP_RC, {0x4C, 0x04, 0xB0, 0x04, 0x14, 0x05, 0x1A, 0x04, 0x6C, 0x07}), decoded));
    ASSERT_EQ(decoded.roll, 1100);
    ASSERT_EQ(decoded.pitch, 1200);
    ASSERT_EQ(decoded.yaw, 1300);
    ASSERT_EQ(decoded.throttle, 1050);
    ASSERT_EQ(decoded.aux[0], 1900);
    ASSERT_EQ(decoded.aux[1], 0);
    ASSERT_FALSE(decodeMspRc(message(MSP_RC, {1, 2, 3}), decoded));
}

TEST(MspBetaflight, RxMap) {
    printf("[MSP] valid and invalid rx maps\n");
    MspRxMap rxMap{};
    ASSERT_TRUE(decodeMspRxMap(message(MSP_RX_MAP, {1, 2, 3, 0, 4, 5, 6, 7}), rxMap));
    ASSERT_EQ(rxMap.map[3], 0);
    ASSERT_FALSE(decodeMspRxMap(message(MSP_RX_MAP, {0, 0, 2, 3, 4, 5, 6, 7}), rxMap));
    ASSERT_FALSE(decodeMspRxMap(message(MSP_RX_MAP, {4, 1, 2, 3, 0, 5, 6, 7}), rxMap));
    ASSERT_FALSE(decodeMspRxMap(message(MSP_RX_MAP, {0, 1, 2, 3}), rxMap));
    ASSERT_FALSE(decodeMspRxMap(message(MSP_RC, {0, 1, 2, 3, 4, 5, 6, 7}), rxMap));
}

TEST(MspBetaflight, Status) {
    printf("[MSP] status with 1 extension byte of flight mode flags\n");
    std::vector<uint8_t> payload = {
        0xE8, 0x03,             // cycle time 1000
        0, 0,                   // i2c errors
        0x21, 0x00,             // sensors
        0x03, 0x00, 0x00, 0x00, // flight mode flags: ARM | box 1
        0,                      // pid profile
        5, 0,                   // load
        0, 0,                   // gyro cycle time
        1, 0xAA,                // extension
        26,                     // arming disable flags count
        0x04, 0x00, 0x00, 0x80, // arming disable flags
        0,                      // reboot required
    };
    MspStatus status{};
    ASSERT_TRUE(decodeMspStatus(message(MSP_STATUS, payload), status));
    ASSERT_EQ(status.cycleTimeUs, 1000);
    ASSERT_EQ(status.sensors, 0x21);
    ASSERT_EQ(status.flightModeFlags, 3U);
    ASSERT_TRUE(mspStatusArmed(status));
    ASSERT_EQ(status.armingDisableFlagsCount, 26);
    ASSERT_EQ(status.armingDisableFlags, 0x80000004U);
    ASSERT_EQ(status.flightModeFlagsExtensionCount, 1);
    ASSERT_TRUE(mspStatusFlag(status, 1));
    ASSERT_FALSE(mspStatusFlag(status, 2));
    ASSERT_FALSE(mspStatusFlag(status, 32));    // extension 0xAA: bits 33, 35, 37, 39
    ASSERT_TRUE(mspStatusFlag(status, 33));
    ASSERT_TRUE(mspStatusFlag(status, 39));
    ASSERT_FALSE(mspStatusFlag(status, 40));

    printf("[MSP] truncated status\n");
    payload.resize(18);
    ASSERT_FALSE(decodeMspStatus(message(MSP_STATUS, payload), status));
}

TEST(MspBetaflight, Attitude) {
    printf("[MSP] attitude -12.5, 3.0, 270\n");
    MspAttitude attitude{};
    ASSERT_TRUE(decodeMspAttitude(message(MSP_ATTITUDE, {0x83, 0xFF, 0x1E, 0x00, 0x0E, 0x01}), attitude));
    ASSERT_FLOAT_EQ(attitude.rollDeg, -12.5F);
    ASSERT_FLOAT_EQ(attitude.pitchDeg, 3.0F);
    ASSERT_FLOAT_EQ(attitude.yawDeg, 270.0F);
}

TEST(MspBetaflight, BoxIds) {
    printf("[MSP] box ids ARM, ANGLE, HORIZON, FAILSAFE\n");
    MspBoxIds boxIds{};
    ASSERT_TRUE(decodeMspBoxIds(message(MSP_BOXIDS, {0, 1, 2, 27}), boxIds));
    ASSERT_EQ(boxIds.count, 4);
    uint8_t index = 0;
    ASSERT_TRUE(mspBoxFlagIndex(boxIds, MSP_BOX_ARM, index));
    ASSERT_EQ(index, 0);
    ASSERT_TRUE(mspBoxFlagIndex(boxIds, MSP_BOX_ANGLE, index));
    ASSERT_EQ(index, 1);
    ASSERT_TRUE(mspBoxFlagIndex(boxIds, MSP_BOX_FAILSAFE, index));
    ASSERT_EQ(index, 3);
    ASSERT_FALSE(mspBoxFlagIndex(boxIds, MSP_BOX_MSP_OVERRIDE, index));
    ASSERT_FALSE(decodeMspBoxIds(message(MSP_BOXIDS, {}), boxIds));
}
