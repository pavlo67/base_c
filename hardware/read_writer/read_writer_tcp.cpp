#include "read_writer.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

ReadWriterTCP::ReadWriterTCP(std::string host, uint16_t port) :
    ReadWriterFd(true), host_(std::move(host)), port_(port) {}

bool ReadWriterTCP::connect() {
    constexpr const char* onConnect = "[ReadWriterTCP.connect()]";
    disconnect();

    addrinfo hints{};
    hints.ai_family   = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* addresses = nullptr;
    const std::string port = std::to_string(port_);
    const int resolved = getaddrinfo(host_.c_str(), port.c_str(), &hints, &addresses);
    if (resolved != 0) {
        printf("%s ERROR: cannot resolve %s:%u (%s)\n", onConnect, host_.c_str(), port_, gai_strerror(resolved));
        return false;
    }

    int error = 0;
    for (const addrinfo* address = addresses; address; address = address->ai_next) {
        const int fd = ::socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (fd < 0) {
            error = errno;
            continue;
        }
        if (::connect(fd, address->ai_addr, address->ai_addrlen) != 0) {
            error = errno;
            ::close(fd);
            continue;
        }
        const int noDelay = 1;
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &noDelay, sizeof(noDelay));
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
        fd_ = fd;
        connected_ = true;
        break;
    }
    freeaddrinfo(addresses);

    if (!connected_) {
        printf("%s ERROR: cannot connect to %s:%u (errno = %d / %s)\n", onConnect, host_.c_str(), port_, error,
            std::strerror(error));
        return false;
    }
    printf("[ReadWriterTCP.connect()] connected to %s:%u\n", host_.c_str(), port_);
    return true;
}
