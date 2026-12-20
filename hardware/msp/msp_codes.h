#ifndef BASE_HARDWARE_MSP_CODES_H
#define BASE_HARDWARE_MSP_CODES_H

#include <cstdint>

// Betaflight MSP v1 command codes
inline constexpr uint8_t MSP_RX_MAP         =  64;
inline constexpr uint8_t MSP_OSD_CHAR_WRITE =  87;
inline constexpr uint8_t MSP_BOXIDS         = 119;
inline constexpr uint8_t MSP_STATUS         = 101;
inline constexpr uint8_t MSP_RC             = 105;
inline constexpr uint8_t MSP_ATTITUDE       = 108;
inline constexpr uint8_t MSP_ALTITUDE       = 109;
inline constexpr uint8_t MSP_SET_RAW_RC     = 200;

// custom codes of the previous pilot firmware, absent in the standard Betaflight
inline constexpr uint8_t MSP_TARGET_BBOX = 235;
inline constexpr uint8_t MSP_TARGET_MODE = 236;
inline constexpr uint8_t MSP_BRIEF_INFO  = 237;

#endif // BASE_HARDWARE_MSP_CODES_H
