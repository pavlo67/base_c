#include "read_writer.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#include <utility>

static bool baudRateFlag(int baudRate, speed_t& flag);

ReadWriterSerial::ReadWriterSerial(std::vector<std::string> devices, int baudRate) :
    ReadWriterFd(false), devices_(std::move(devices)), baudRate_(baudRate) {}

bool ReadWriterSerial::connect() {
    constexpr const char* onConnect = "[ReadWriterSerial.connect()]";
    disconnect();
    device_.clear();

    speed_t speed = 0;
    if (!baudRateFlag(baudRate_, speed)) {
        printf("%s ERROR: unsupported baud rate %d\n", onConnect, baudRate_);
        return false;
    }
    if (devices_.empty()) {
        printf("%s ERROR: no serial devices are given\n", onConnect);
        return false;
    }

    for (const auto& device : devices_) {
        const int fd = ::open(device.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
        if (fd < 0) {
            printf("%s ERROR: cannot open %s (errno = %d / %s)\n", onConnect, device.c_str(), errno, std::strerror(errno));
            continue;
        }
        termios options{};
        if (tcgetattr(fd, &options) != 0) {
            printf("%s ERROR: cannot get attributes of %s (errno = %d / %s)\n", onConnect, device.c_str(), errno,
                std::strerror(errno));
            ::close(fd);
            continue;
        }
        cfmakeraw(&options);
        options.c_cflag |= CLOCAL | CREAD;
        options.c_cc[VMIN]  = 0;
        options.c_cc[VTIME] = 0;
        if (cfsetispeed(&options, speed) != 0 || cfsetospeed(&options, speed) != 0 ||
                tcsetattr(fd, TCSANOW, &options) != 0) {
            printf("%s ERROR: cannot set %s to %d baud (errno = %d / %s)\n", onConnect, device.c_str(), baudRate_,
                errno, std::strerror(errno));
            ::close(fd);
            continue;
        }
        tcflush(fd, TCIOFLUSH);

        fd_ = fd;
        device_ = device;
        connected_ = true;
        printf("[ReadWriterSerial.connect()] connected to %s at %d baud\n", device_.c_str(), baudRate_);
        return true;
    }
    return false;
}

static bool baudRateFlag(int baudRate, speed_t& flag) {
    static constexpr std::pair<int, speed_t> RATES[] = {
        {9600, B9600}, {19200, B19200}, {38400, B38400}, {57600, B57600}, {115200, B115200},
        {230400, B230400}, {460800, B460800}, {921600, B921600}, {1000000, B1000000}, {2000000, B2000000},
    };
    for (const auto& [rate, value] : RATES) {
        if (rate == baudRate) {
            flag = value;
            return true;
        }
    }
    return false;
}
