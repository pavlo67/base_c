#ifndef BASE_HARDWARE_READ_WRITER_H
#define BASE_HARDWARE_READ_WRITER_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Byte stream to a flight controller or a simulator: serial device or TCP connection.
// read() waits for data up to timeoutMs and returns the number of bytes read, 0 on timeout or a negative error code.
// write() sends the whole buffer and returns its length or a negative error code.
class ReadWriter {
public:
    static constexpr int NOT_CONNECTED = -1;
    static constexpr int IO_ERROR      = -2;
    static constexpr int CLOSED        = -3;

    virtual ~ReadWriter() = default;

    virtual bool     connect() = 0;
    virtual void     disconnect() = 0;
    virtual uint16_t requiredBufferLength() const = 0;
    virtual int      read(uint8_t* buffer, uint16_t bufferLength, uint32_t timeoutMs) = 0;
    virtual int      write(const uint8_t* buffer, uint16_t bufferLength) = 0;

    [[nodiscard]] bool isConnected() const { return connected_; }

protected:
    bool connected_ = false;
};

// Shared read/write over a nonblocking file descriptor; subclasses open it in connect().
class ReadWriterFd : public ReadWriter {
public:
    ~ReadWriterFd() override;

    void disconnect() override;
    int  read(uint8_t* buffer, uint16_t bufferLength, uint32_t timeoutMs) override;
    int  write(const uint8_t* buffer, uint16_t bufferLength) override;

protected:
    explicit ReadWriterFd(bool socket) : socket_(socket) {}

    int  fd_ = -1;
    bool socket_;
};

class ReadWriterSerial final : public ReadWriterFd {
public:
    // Devices are tried in order; the first one that opens and accepts the baud rate is used.
    ReadWriterSerial(std::vector<std::string> devices, int baudRate);

    bool     connect() override;
    uint16_t requiredBufferLength() const override { return 512; }

    [[nodiscard]] const std::string& device() const { return device_; }

private:
    std::vector<std::string> devices_;
    std::string              device_;
    int                      baudRate_;
};

class ReadWriterTCP final : public ReadWriterFd {
public:
    ReadWriterTCP(std::string host, uint16_t port);

    bool     connect() override;
    uint16_t requiredBufferLength() const override { return 4096; }

private:
    std::string host_;
    uint16_t    port_;
};

inline constexpr const char* READ_WRITER_TCP_PREFIX = "tcp://";

// "tcp://<host>:<port>" makes ReadWriterTCP, otherwise the address is a comma-separated list of serial devices
// (ReadWriterSerial with baudRate); nullptr on a wrong address.
std::unique_ptr<ReadWriter> makeReadWriter(const std::string& address, int baudRate);

#endif // BASE_HARDWARE_READ_WRITER_H
