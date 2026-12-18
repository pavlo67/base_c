#ifndef BASE_HARDWARE_MSP_H
#define BASE_HARDWARE_MSP_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include "hardware/read_writer/read_writer.h"

inline constexpr uint16_t MSP_PAYLOAD_LENGTH_MAX  = 255;
inline constexpr uint16_t MSP_V1_FRAME_LENGTH_MAX = MSP_PAYLOAD_LENGTH_MAX + 6;  // '$' 'M' dir length code ... crc

// Encodes an MSP v1 request ("$M<"); returns the frame length.
uint16_t encodeMspV1(uint8_t code, const uint8_t* payload, uint8_t payloadLength, uint8_t frame[MSP_V1_FRAME_LENGTH_MAX]);

struct MspMessage {
    uint8_t code;
    uint8_t length;
    bool    error;  // "$M!" response: the flight controller does not support the request
    uint8_t payload[MSP_PAYLOAD_LENGTH_MAX];
};

// MSP v1 master over a ReadWriter. Not thread-safe: one owner thread per connection.
class MspClient {
public:
    static constexpr int OK            =  0;
    static constexpr int TIMEOUT       = -1;
    static constexpr int NOT_CONNECTED = -2;
    static constexpr int IO_ERROR      = -3;
    static constexpr int FC_ERROR      = -4;

    explicit MspClient(ReadWriter& readWriter);

    bool connect();
    [[nodiscard]] bool isConnected() const { return readWriter_.isConnected(); }

    int sendMessage(uint8_t code, const uint8_t* payload, uint8_t payloadLength);
    // Next valid response frame; malformed bytes are skipped.
    int readMessage(MspMessage& message, uint32_t timeoutMs);
    // Sends the request and waits for the response with the same code; other responses are skipped.
    int request(uint8_t code, const uint8_t* payload, uint8_t payloadLength, MspMessage& response, uint32_t timeoutMs);

private:
    ReadWriter&          readWriter_;
    std::vector<uint8_t> buffer_;
    size_t               begin_ = 0;
    size_t               end_   = 0;

    int  parseFrame(MspMessage& message);
    void compactBuffer();
};

#endif // BASE_HARDWARE_MSP_H
