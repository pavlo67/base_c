#include "read_writer.h"

#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {
    // Listening loopback socket on an ephemeral port.
    struct Listener {
        int fd = -1;
        uint16_t port = 0;
    };

    Listener listenLoopback() {
        Listener listener;
        listener.fd = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        address.sin_port = 0;
        if (listener.fd < 0 || ::bind(listener.fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
                ::listen(listener.fd, 1) != 0) {
            return listener;
        }
        socklen_t length = sizeof(address);
        getsockname(listener.fd, reinterpret_cast<sockaddr*>(&address), &length);
        listener.port = ntohs(address.sin_port);
        return listener;
    }

    uint64_t elapsedMs(std::chrono::steady_clock::time_point startedAt) {
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - startedAt).count());
    }
}

TEST(ReadWriterTCP, ExchangeTimeoutAndClose) {
    printf("[RW] listen on loopback\n");
    Listener listener = listenLoopback();
    ASSERT_GE(listener.fd, 0);
    ASSERT_NE(listener.port, 0);

    ReadWriterTCP readWriter("127.0.0.1", listener.port);
    ASSERT_FALSE(readWriter.isConnected());
    uint8_t buffer[16];
    ASSERT_EQ(readWriter.read(buffer, sizeof(buffer), 10), ReadWriter::NOT_CONNECTED);

    printf("[RW] connect to 127.0.0.1:%u\n", listener.port);
    ASSERT_TRUE(readWriter.connect());
    ASSERT_TRUE(readWriter.isConnected());
    const int peer = ::accept(listener.fd, nullptr, nullptr);
    ASSERT_GE(peer, 0);

    printf("[RW] write to peer\n");
    const uint8_t request[] = {'$', 'M', '<', 0, 101, 101};
    ASSERT_EQ(readWriter.write(request, sizeof(request)), static_cast<int>(sizeof(request)));
    uint8_t received[sizeof(request)] = {};
    ASSERT_EQ(::recv(peer, received, sizeof(received), MSG_WAITALL), static_cast<ssize_t>(sizeof(request)));
    for (size_t i = 0; i < sizeof(request); ++i) { ASSERT_EQ(received[i], request[i]); }

    printf("[RW] read from peer\n");
    const uint8_t response[] = {1, 2, 3};
    ASSERT_EQ(::send(peer, response, sizeof(response), 0), static_cast<ssize_t>(sizeof(response)));
    ASSERT_EQ(readWriter.read(buffer, sizeof(buffer), 1000), static_cast<int>(sizeof(response)));
    for (size_t i = 0; i < sizeof(response); ++i) { ASSERT_EQ(buffer[i], response[i]); }

    printf("[RW] read timeout\n");
    const auto startedAt = std::chrono::steady_clock::now();
    ASSERT_EQ(readWriter.read(buffer, sizeof(buffer), 100), 0);
    const uint64_t waitedMs = elapsedMs(startedAt);
    ASSERT_GE(waitedMs, 90U);
    ASSERT_LT(waitedMs, 1000U);

    printf("[RW] peer closes\n");
    ::close(peer);
    ASSERT_EQ(readWriter.read(buffer, sizeof(buffer), 1000), ReadWriter::CLOSED);
    ASSERT_FALSE(readWriter.isConnected());
    ::close(listener.fd);
}

TEST(ReadWriterTCP, ConnectFailures) {
    printf("[RW] unknown host\n");
    ReadWriterTCP unknown("host.invalid", 5761);
    ASSERT_FALSE(unknown.connect());

    printf("[RW] refused port\n");
    Listener listener = listenLoopback();
    ASSERT_GE(listener.fd, 0);
    const uint16_t port = listener.port;
    ::close(listener.fd);
    ReadWriterTCP refused("127.0.0.1", port);
    ASSERT_FALSE(refused.connect());
    ASSERT_FALSE(refused.isConnected());
}

TEST(ReadWriterSerial, ExchangeOverPseudoTerminal) {
    printf("[RW] open pseudo terminal\n");
    const int master = posix_openpt(O_RDWR | O_NOCTTY);
    ASSERT_GE(master, 0);
    ASSERT_EQ(grantpt(master), 0);
    ASSERT_EQ(unlockpt(master), 0);
    const char* slave = ptsname(master);
    ASSERT_NE(slave, nullptr);

    printf("[RW] connect skipping a missing device, then %s\n", slave);
    ReadWriterSerial readWriter({"/dev/missing_serial_device", slave}, 115200);
    ASSERT_TRUE(readWriter.connect());
    ASSERT_EQ(readWriter.device(), slave);

    printf("[RW] write and read\n");
    const uint8_t request[] = {'$', 'M', '<', 0, 105, 105};
    ASSERT_EQ(readWriter.write(request, sizeof(request)), static_cast<int>(sizeof(request)));
    uint8_t received[sizeof(request)] = {};
    size_t receivedLength = 0;
    while (receivedLength < sizeof(received)) {
        const ssize_t n = ::read(master, received + receivedLength, sizeof(received) - receivedLength);
        ASSERT_GT(n, 0);
        receivedLength += static_cast<size_t>(n);
    }
    for (size_t i = 0; i < sizeof(request); ++i) { ASSERT_EQ(received[i], request[i]); }

    const uint8_t response[] = {7, 8, 9, 10};
    ASSERT_EQ(::write(master, response, sizeof(response)), static_cast<ssize_t>(sizeof(response)));
    uint8_t buffer[16];
    ASSERT_EQ(readWriter.read(buffer, sizeof(buffer), 1000), static_cast<int>(sizeof(response)));
    for (size_t i = 0; i < sizeof(response); ++i) { ASSERT_EQ(buffer[i], response[i]); }

    printf("[RW] read timeout\n");
    ASSERT_EQ(readWriter.read(buffer, sizeof(buffer), 50), 0);
    readWriter.disconnect();
    ASSERT_FALSE(readWriter.isConnected());
    ::close(master);
}

TEST(ReadWriterSerial, ConnectFailures) {
    printf("[RW] unsupported baud rate\n");
    ReadWriterSerial wrongRate({"/dev/null"}, 12345);
    ASSERT_FALSE(wrongRate.connect());

    printf("[RW] no devices\n");
    ReadWriterSerial none({}, 115200);
    ASSERT_FALSE(none.connect());

    printf("[RW] missing device\n");
    ReadWriterSerial missing({"/dev/missing_serial_device"}, 115200);
    ASSERT_FALSE(missing.connect());
}

TEST(ReadWriter, MakeByAddress) {
    printf("[RW] tcp://127.0.0.1:5761 makes a TCP connection\n");
    auto readWriter = makeReadWriter("tcp://127.0.0.1:5761", 115200);
    ASSERT_NE(dynamic_cast<ReadWriterTCP*>(readWriter.get()), nullptr);
    printf("[RW] serial devices list\n");
    readWriter = makeReadWriter("/dev/ttyACM0,/dev/ttyACM1", 115200);
    ASSERT_NE(dynamic_cast<ReadWriterSerial*>(readWriter.get()), nullptr);
    printf("[RW] wrong addresses\n");
    ASSERT_EQ(makeReadWriter("tcp://127.0.0.1", 115200), nullptr);
    ASSERT_EQ(makeReadWriter("tcp://127.0.0.1:0", 115200), nullptr);
    ASSERT_EQ(makeReadWriter("tcp://:5761", 115200), nullptr);
    ASSERT_EQ(makeReadWriter("tcp://127.0.0.1:57x", 115200), nullptr);
    ASSERT_EQ(makeReadWriter("/dev/ttyACM0,", 115200), nullptr);
    ASSERT_EQ(makeReadWriter("", 115200), nullptr);
}
