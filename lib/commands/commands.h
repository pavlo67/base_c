#ifndef BASE_COMMANDS_H
#define BASE_COMMANDS_H

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cstdint>
#include <string>

typedef uint16_t cmd_id_t;

enum class FieldType : uint8_t {
    uint8       = 0,
    uint16      = 1,
    uint32      = 2,
    uint64      = 3,
    int8        = 4,
    int16       = 5,
    int32       = 6,
    int64       = 7,
    float32     = 8,
    float64     = 9,
    char8byte   = 10,
    char16byte  = 11,
    char24byte  = 12,
    char32byte  = 13,
    char40byte  = 14,
    char48byte  = 15,
    char56byte  = 16,
    char64byte  = 17,
    char96byte  = 18,
    char128byte = 19,
    char160byte = 20,
    char192byte = 21,
    char224byte = 22,
    char240byte = 23,
    yamlScalar  = 24,
    boolean     = 25,
    none        = 0xFF,
};

typedef struct {
    FieldType type;
    char      name[32];
    uint16_t  enumID;
    uint16_t  printFormatID;
} cmd_field_def_t;

// routes: bit mask of command receivers, its bits are defined by the application (0: handled by control itself);
// mode: the command selects an application mode;
// packet: a state packet exchanged by workers through their registers, not a command (see below)
typedef struct {
    cmd_id_t        id;
    char            name[32];
    char            description[255];
    cmd_field_def_t fields[16];
    uint8_t         routes;
    bool            mode;
    bool            packet;
} cmd_def_t;


typedef uint8_t  cmd_atomic_id_t;

#pragma pack(push, 1)
    typedef struct {
        cmd_atomic_id_t id;
        uint8_t         params[5];
        uint16_t        sequence_;
    } cmd_atomic_t;
#pragma pack(pop)

typedef struct {
    cmd_id_t    id;
    std::string params;
} cmd_t;

typedef struct {
    cmd_id_t  id;
    char      apiKey[32];
} os_cmd_t;

static_assert(sizeof(cmd_atomic_t) == 8, "Помилка: тип atomic_cmd_t не є 64-бітним");
static_assert(std::atomic<cmd_atomic_t>::is_always_lock_free, "Помилка: тип atomic_cmd_t не є lock-free");

enum class CommandResult : uint8_t { complete = 0, failed = 1, ignored = 2, unavailable = 3, clipped = 4, deferred = 5 };

inline uint64_t packCommand(const cmd_atomic_t& command, uint16_t sequence) {
    uint64_t value = command.id | (uint64_t{sequence} << 48);
    for (unsigned i = 0; i < 5; ++i) { value |= uint64_t{command.params[i]} << (8 * (i + 1)); }
    return value;
}

inline cmd_atomic_t unpackCommand(uint64_t value) {
    cmd_atomic_t command{};
    command.id = static_cast<cmd_atomic_id_t>(value);
    command.sequence_ = static_cast<uint16_t>(value >> 48);
    for (unsigned i = 0; i < 5; ++i) { command.params[i] = static_cast<uint8_t>(value >> (8 * (i + 1))); }
    return command;
}

// A register value is either a command or a state packet; both carry the compact ID in the low 8 bits.
// Command: cmd_atomic_t, 40 bits of params and a 16-bit sequence; the receiver executes each new sequence once
// and acknowledges it by commandState().
// State packet: 56 bits of payload, its layout is defined by the packet itself (see its description); no sequence
// and no acknowledgment: the writer overwrites the register with the current state and the reader takes the latest one.
inline cmd_atomic_id_t packetId(uint64_t packet) { return static_cast<cmd_atomic_id_t>(packet); }

inline uint16_t commandSequence(uint64_t value) { return static_cast<uint16_t>(value >> 48); }

inline bool commandAcknowledged(uint64_t command, uint64_t state) {
    return static_cast<uint8_t>(command) == static_cast<uint8_t>(state) && commandSequence(command) == commandSequence(state);
}

inline int16_t commandAngle(const cmd_atomic_t& command, unsigned offset) {
    int16_t angle = 0;
    std::memcpy(&angle, command.params + offset, sizeof(angle));
    return angle;
}

inline uint16_t commandUint16(const cmd_atomic_t& command, unsigned offset) {
    uint16_t value = 0;
    std::memcpy(&value, command.params + offset, sizeof(value));
    return value;
}

inline int32_t commandInt32(const cmd_atomic_t& command, unsigned offset) {
    int32_t value = 0;
    std::memcpy(&value, command.params + offset, sizeof(value));
    return value;
}

inline float commandFloat32(const cmd_atomic_t& command, unsigned offset) {
    float value = 0;
    std::memcpy(&value, command.params + offset, sizeof(value));
    return value;
}

inline uint64_t commandState(uint64_t command, CommandResult result, float pan = 0, float tilt = 0) {
    cmd_atomic_t state{};
    state.id = static_cast<cmd_atomic_id_t>(command);
    const float angles[2]{pan, tilt};
    for (unsigned i = 0; i < 2; ++i) {
        double value = std::round(static_cast<double>(angles[i]) * 100.0);
        if (!std::isfinite(value)) { value = 0; result = CommandResult::failed; }
        if (value < INT16_MIN || value > INT16_MAX) {
            if (result == CommandResult::complete) { result = CommandResult::clipped; }
        }
        const auto angle = static_cast<int16_t>(std::clamp(value, double{INT16_MIN}, double{INT16_MAX}));
        std::memcpy(state.params + i * 2, &angle, sizeof(angle));
    }
    state.params[4] = static_cast<uint8_t>(result);
    return packCommand(state, commandSequence(command));
}

#endif // BASE_COMMANDS_H
