#include "read_writer.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

static int waitForFd(int fd, short events, int timeoutMs);

std::unique_ptr<ReadWriter> makeReadWriter(const std::string& address, int baudRate) {
    constexpr const char* onMake = "[makeReadWriter()]";
    const std::string tcpPrefix = READ_WRITER_TCP_PREFIX;
    if (address.rfind(tcpPrefix, 0) == 0) {
        const std::string hostPort = address.substr(tcpPrefix.size());
        const size_t colon = hostPort.rfind(':');
        const std::string portText = colon == std::string::npos ? "" : hostPort.substr(colon + 1);
        char* end = nullptr;
        const unsigned long port = portText.empty() ? 0 : std::strtoul(portText.c_str(), &end, 10);
        if (colon == 0 || port == 0 || port > UINT16_MAX || *end != '\0') {
            printf("%s ERROR: '%s' must be %s<host>:<port>\n", onMake, address.c_str(), READ_WRITER_TCP_PREFIX);
            return nullptr;
        }
        return std::make_unique<ReadWriterTCP>(hostPort.substr(0, colon), static_cast<uint16_t>(port));
    }
    std::vector<std::string> devices;
    size_t begin = 0;
    while (begin <= address.size()) {
        const size_t comma = std::min(address.find(',', begin), address.size());
        const std::string device = address.substr(begin, comma - begin);
        if (device.empty()) {
            printf("%s ERROR: '%s': empty serial device in the list\n", onMake, address.c_str());
            return nullptr;
        }
        devices.push_back(device);
        begin = comma + 1;
    }
    return std::make_unique<ReadWriterSerial>(std::move(devices), baudRate);
}

ReadWriterFd::~ReadWriterFd() {
    ReadWriterFd::disconnect();
}

void ReadWriterFd::disconnect() {
    if (fd_ >= 0) { ::close(fd_); }
    fd_ = -1;
    connected_ = false;
}

int ReadWriterFd::read(uint8_t* buffer, uint16_t bufferLength, uint32_t timeoutMs) {
    constexpr const char* onRead = "[ReadWriterFd.read()]";
    if (fd_ < 0) { return NOT_CONNECTED; }
    if (bufferLength == 0) { return 0; }

    const int ready = waitForFd(fd_, POLLIN, static_cast<int>(timeoutMs));
    if (ready < 0) {
        printf("%s ERROR: poll failed (errno = %d / %s)\n", onRead, errno, std::strerror(errno));
        return IO_ERROR;
    }
    if (ready == 0) { return 0; }

    const ssize_t n = ::read(fd_, buffer, bufferLength);
    if (n > 0) { return static_cast<int>(n); }
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) { return 0; }
    if (n == 0 && !socket_) { return 0; }  // a serial line without data is not a disconnection
    if (n == 0) {
        printf("%s ERROR: connection is closed by the peer\n", onRead);
        disconnect();
        return CLOSED;
    }
    printf("%s ERROR: read failed (errno = %d / %s)\n", onRead, errno, std::strerror(errno));
    return IO_ERROR;
}

int ReadWriterFd::write(const uint8_t* buffer, uint16_t bufferLength) {
    constexpr const char* onWrite = "[ReadWriterFd.write()]";
    constexpr int WRITE_WAIT_MS = 1000;
    if (fd_ < 0) { return NOT_CONNECTED; }

    uint16_t written = 0;
    while (written < bufferLength) {
        const ssize_t n = socket_
            ? ::send(fd_, buffer + written, bufferLength - written, MSG_NOSIGNAL)
            : ::write(fd_, buffer + written, bufferLength - written);
        if (n > 0) {
            written += static_cast<uint16_t>(n);
            continue;
        }
        if (n < 0 && errno == EINTR) { continue; }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (waitForFd(fd_, POLLOUT, WRITE_WAIT_MS) > 0) { continue; }
            printf("%s ERROR: %d of %d bytes are written, output is blocked\n", onWrite, written, bufferLength);
            return IO_ERROR;
        }
        printf("%s ERROR: %d of %d bytes are written (errno = %d / %s)\n", onWrite, written, bufferLength,
            errno, std::strerror(errno));
        if (errno == EPIPE || errno == ECONNRESET) {
            disconnect();
            return CLOSED;
        }
        return IO_ERROR;
    }
    return written;
}

// Returns >0 when the event is ready, 0 on timeout, <0 on error; EINTR is retried within the timeout.
static int waitForFd(int fd, short events, int timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (true) {
        pollfd descriptor{fd, events, 0};
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now()).count();
        const int ready = ::poll(&descriptor, 1, left > 0 ? static_cast<int>(left) : 0);
        if (ready >= 0 || errno != EINTR) { return ready; }
    }
}
