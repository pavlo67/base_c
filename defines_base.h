#ifndef DEFINES_BASE_H
#define DEFINES_BASE_H

#include <string>

extern std::string COMMIT;

inline constexpr const char* CONFIG_FILENAME = "machina.yaml";
inline constexpr const char* LOG_DIRECTORY = "_log";
inline constexpr const char* LOG_REMOTE_DIRECTORY = "_log_remote";
inline constexpr const char* TMP_DIRECTORY = "_tmp";
inline constexpr const char* REFERENCES_FILE_SUFFIX = ".references.jlist";
inline constexpr const char* BACKUP_FILE_EXTENSION = ".bak";
inline constexpr const char* UNDONE_FILE_EXTENSION = ".undone";
inline constexpr const char* NEW_FILE_EXTENSION = ".new";
inline constexpr const char* OFF_DIRECTORY_PREFIX = "off_";

// #define POINTS_LOG     false
// #if POINTS_LOG
// #define POINT(label1, label2) printf("%d-%d\n", label1, label2);
// #else
// #define POINT(label1, label2)
// #endif
//
// #define JSON_ERROR         false
// #define TIMING_LOG         true

#define STEPPER_MOTOR_PROBE_VERBOSE false
#define STEPPER_MOTOR_PROBE_HARDWARE_PWM false

#endif // DEFINES_BASE_H
