#include "msp.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

static constexpr size_t MSP_V1_HEADER_LENGTH = 5;  // '$' 'M' direction length code

static uint32_t remainingMs(std::chrono::steady_clock::time_point deadline);

MspClient::MspClient(ReadWriter& readWriter) :
    readWriter_(readWriter),
    buffer_(std::max<size_t>(readWriter.requiredBufferLength(), 2 * MSP_V1_FRAME_LENGTH_MAX)) {}

bool MspClient::connect() {
    begin_ = end_ = 0;
    return readWriter_.connect();
}

int MspClient::sendMessage(uint8_t code, const uint8_t* payload, uint8_t payloadLength) {
    if (!readWriter_.isConnected()) { return NOT_CONNECTED; }
    uint8_t frame[MSP_V1_FRAME_LENGTH_MAX];
    const uint16_t frameLength = encodeMspV1(code, payload, payloadLength, frame);
    const int written = readWriter_.write(frame, frameLength);
    if (written != frameLength) {
        printf("[MspClient.sendMessage()] ERROR: code %u: frame of %u bytes is not written (result %d)\n",
            code, frameLength, written);
        return IO_ERROR;
    }
    return OK;
}

int MspClient::readMessage(MspMessage& message, uint32_t timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        if (parseFrame(message)) { return OK; }
        if (!readWriter_.isConnected()) { return NOT_CONNECTED; }
        const uint32_t leftMs = remainingMs(deadline);
        compactBuffer();
        const int n = readWriter_.read(buffer_.data() + end_, static_cast<uint16_t>(
            std::min<size_t>(buffer_.size() - end_, UINT16_MAX)), leftMs);
        if (n < 0) {
            printf("[MspClient.readMessage()] ERROR: read failed (result %d)\n", n);
            return n == ReadWriter::NOT_CONNECTED || n == ReadWriter::CLOSED ? NOT_CONNECTED : IO_ERROR;
        }
        end_ += static_cast<size_t>(n);
        if (n == 0 && leftMs == 0) { return TIMEOUT; }
    }
}

int MspClient::request(uint8_t code, const uint8_t* payload, uint8_t payloadLength, MspMessage& response,
        uint32_t timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    const int sent = sendMessage(code, payload, payloadLength);
    if (sent != OK) { return sent; }
    while (true) {
        const int result = readMessage(response, remainingMs(deadline));
        if (result != OK) { return result; }
        if (response.code == code) { return response.error ? FC_ERROR : OK; }
        printf("[MspClient.request()] ERROR: response code %u is skipped while waiting for code %u\n",
            response.code, code);
    }
}

// Returns 1 when a frame is extracted into message, 0 when more data is needed.
int MspClient::parseFrame(MspMessage& message) {
    constexpr const char* onParse = "[MspClient.parseFrame()]";
    while (begin_ < end_) {
        if (buffer_[begin_] != '$') {
            ++begin_;
            continue;
        }
        const size_t available = end_ - begin_;
        if (available >= 2 && buffer_[begin_ + 1] != 'M') {
            printf("%s ERROR: wrong frame start: $%c\n", onParse, buffer_[begin_ + 1]);
            ++begin_;
            continue;
        }
        if (available >= 3 && buffer_[begin_ + 2] != '>' && buffer_[begin_ + 2] != '!') {
            printf("%s ERROR: wrong frame direction: $M%c\n", onParse, buffer_[begin_ + 2]);
            ++begin_;
            continue;
        }
        if (available < MSP_V1_HEADER_LENGTH) { return 0; }
        const uint8_t length = buffer_[begin_ + 3];
        const size_t frameLength = MSP_V1_HEADER_LENGTH + length + 1;
        if (available < frameLength) { return 0; }

        uint8_t crc = 0;
        for (size_t i = 3; i < frameLength - 1; ++i) { crc ^= buffer_[begin_ + i]; }
        if (crc != buffer_[begin_ + frameLength - 1]) {
            printf("%s ERROR: wrong CRC for code %u: %u != %u\n", onParse, buffer_[begin_ + 4], crc,
                buffer_[begin_ + frameLength - 1]);
            ++begin_;
            continue;
        }
        message.error  = buffer_[begin_ + 2] == '!';
        message.length = length;
        message.code   = buffer_[begin_ + 4];
        std::memcpy(message.payload, buffer_.data() + begin_ + MSP_V1_HEADER_LENGTH, length);
        begin_ += frameLength;
        return 1;
    }
    begin_ = end_ = 0;
    return 0;
}

void MspClient::compactBuffer() {
    if (begin_ == 0) { return; }
    std::memmove(buffer_.data(), buffer_.data() + begin_, end_ - begin_);
    end_ -= begin_;
    begin_ = 0;
}

uint16_t encodeMspV1(uint8_t code, const uint8_t* payload, uint8_t payloadLength, uint8_t frame[MSP_V1_FRAME_LENGTH_MAX]) {
    frame[0] = '$';
    frame[1] = 'M';
    frame[2] = '<';
    frame[3] = payloadLength;
    frame[4] = code;
    if (payloadLength > 0) { std::memcpy(frame + MSP_V1_HEADER_LENGTH, payload, payloadLength); }
    const uint16_t frameLength = MSP_V1_HEADER_LENGTH + payloadLength + 1;
    uint8_t crc = 0;
    for (uint16_t i = 3; i < frameLength - 1; ++i) { crc ^= frame[i]; }
    frame[frameLength - 1] = crc;
    return frameLength;
}

static uint32_t remainingMs(std::chrono::steady_clock::time_point deadline) {
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline - std::chrono::steady_clock::now()).count();
    return left > 0 ? static_cast<uint32_t>(left) : 0;
}
