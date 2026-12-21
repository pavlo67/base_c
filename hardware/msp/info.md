# MSP

MSP v1 master over [ReadWriter](../read_writer/info.md) (`hardware_msp`).

- `MspClient`: `sendMessage()`, `readMessage()` (next valid `$M>` / `$M!` frame; noise, wrong headers
  and bad CRC are skipped), `request()` (send, then wait for the same code until the deadline; foreign
  responses, e.g. late answers to earlier timed-out requests, are skipped). Results: `OK`, `TIMEOUT`,
  `NOT_CONNECTED`, `IO_ERROR`, `FC_ERROR` (`$M!`). Not thread-safe: one owner thread per connection.
- `msp_codes.h`: command codes; 235..237 belong to the old custom firmware only.
- `msp_betaflight.h`: `MspRc` (logical AETR + AUX1..8), `MspRxMap`, `MspStatus`, `MspAttitude`, `MspBoxIds`
  and their encode/decode functions. `MSP_SET_RAW_RC` is written in raw channel order through the rx map;
  `MSP_RC` is read back in logical order. Only bit 0 (ARM) of `flightModeFlags` is fixed; other bits
  follow the active boxes: `mspBoxFlagIndex()` finds the bit of a box by its position in `MSP_BOXIDS`, `mspStatusFlag()` reads it
  (bits 32.. come from the `MSP_STATUS` extension bytes).
  Setup: `MspModeRanges` (`MSP_MODE_RANGES` / `MSP_SET_MODE_RANGE`), `MSP_SET_RX_MAP`, `parseMspRxMap()` for Betaflight
  rcmap letters (`"AETR1234"` = `{0, 1, 3, 2, ...}`, `MSP_RX_MAP_AERT` = `"AERT1234"` = `{0, 1, 2, 3, ...}`).
- `msp_identify.h`: `mspIdentify()` (API version, UID, board, craft name), `mspUidHex()` as the key of a flight controller.

Betaflight with `RX_MSP` needs `MSP_SET_RAW_RC` continuously (every ~20 ms), otherwise it reports `RXLOSS`.
Arming also requires low throttle (`MSP_RC_DISARMED`).

`msp_test`: frames over an in-memory ReadWriter and decoding of reference payloads.
