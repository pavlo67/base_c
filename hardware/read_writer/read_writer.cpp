#include "read_writer.h"

#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

static int waitForFd(int fd, short events, int timeoutMs);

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
