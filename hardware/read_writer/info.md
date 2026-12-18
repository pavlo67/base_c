# ReadWriter

Byte stream to a flight controller or simulator (`hardware_read_writer`).

- `ReadWriterTCP(host, port)`: `getaddrinfo`, `TCP_NODELAY`, nonblocking socket.
- `ReadWriterSerial(devices, baudRate)`: tries devices in order; raw 8N1, baud rates 9600..2000000
  from a fixed table (others are rejected).
- `read(buffer, length, timeoutMs)`: waits with `poll()`; returns bytes, `0` on timeout, or
  `NOT_CONNECTED` / `IO_ERROR` / `CLOSED`. A closed TCP peer disconnects the object.
- `write()` sends the whole buffer (waits up to 1 s while output is blocked); no `SIGPIPE`.
- `connect()` reconnects (closes the previous descriptor); the destructor closes it.

`read_writer_test`: TCP on a loopback ephemeral port and serial over a pseudo terminal.
