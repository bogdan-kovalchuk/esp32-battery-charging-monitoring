#pragma once

// Decisions of the I2C stress test with and without LoRa transmission. Free of <Arduino.h>, so
// the host tests in test/test_native build it with a plain compiler.

#include <stdint.h>

namespace stress {

constexpr int MIN_READS_IN_SCAN = 300; // I2C-02 and I2C-03: conversions while a Wi-Fi scan runs
constexpr int MIN_READS_ON_AIR = 30;   // I2C-03: conversions while a scan runs and a packet is on air
constexpr uint32_t TX_DUTY_PERCENT = 1;

inline bool dutyWithinLimit(uint32_t air_ms, uint32_t elapsed_ms)
{
    return static_cast<uint64_t>(air_ms) * 100U <= static_cast<uint64_t>(elapsed_ms) * TX_DUTY_PERCENT;
}

// A packet may start only when the airtime including it stays within the duty cycle of the time
// that has already passed since the command started. The limit therefore holds at every moment.
inline bool mayStartPacket(uint32_t air_ms, uint32_t toa_ms, uint32_t elapsed_ms)
{
    return toa_ms > 0 && dutyWithinLimit(air_ms + toa_ms, elapsed_ms);
}

enum class Tx { ON_AIR, DONE, TIMED_OUT };

// `tx_done` is the DIO0 level. The timeout is 150 % of the time on air.
inline Tx txState(bool tx_done, uint32_t since_start_ms, uint32_t toa_ms)
{
    if (tx_done) return Tx::DONE;
    return (since_start_ms > toa_ms + toa_ms / 2U) ? Tx::TIMED_OUT : Tx::ON_AIR;
}

// True only inside the calculated time on air, so a missing DIO0 edge never adds readings.
inline bool packetOnAir(bool started, bool tx_done, uint32_t since_start_ms, uint32_t toa_ms)
{
    return started && !tx_done && since_start_ms < toa_ms;
}

struct I2cRun {
    bool aborted;
    int reads_in_scan;
    int errors;
    int scans_completed;
    int scans_failed;
};

inline bool i2cRunOk(const I2cRun &r)
{
    return !r.aborted && r.errors == 0 && r.reads_in_scan >= MIN_READS_IN_SCAN &&
           r.scans_completed > 0 && r.scans_failed == 0;
}

struct TxRun {
    int packets_done;
    int packets_failed;
    int reads_on_air;
    uint32_t air_ms;
    uint32_t elapsed_ms;
};

inline bool txRunOk(const TxRun &r)
{
    return r.packets_done > 0 && r.packets_failed == 0 && r.reads_on_air >= MIN_READS_ON_AIR &&
           dutyWithinLimit(r.air_ms, r.elapsed_ms);
}

} // namespace stress
