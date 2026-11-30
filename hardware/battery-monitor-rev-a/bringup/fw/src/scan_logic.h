#pragma once

// Bookkeeping and verdict of the I2C address scan. Free of <Arduino.h>, so the host tests in
// test/test_native build it with a plain compiler.

#include <stdint.h>

namespace scan {

// Every probe of a blocked bus waits for the driver timeout (50 ms), so 112 addresses would take
// several seconds. After this many bus errors in a row the remaining addresses are not probed.
constexpr int MAX_BUS_ERRORS = 3;

// Results of Wire.endTransmission(); every other value is a timeout or another bus error.
constexpr uint8_t WIRE_ACK = 0;
constexpr uint8_t WIRE_NACK = 2;

struct I2cScan {
    int probed = 0;
    int found = 0;
    int errors_in_row = 0;
    bool expected_found = false;
    bool aborted = false;

    bool busBlocked() const { return errors_in_row >= MAX_BUS_ERRORS; }

    void onProbe(uint8_t wire_result, bool expected_addr)
    {
        probed++;
        errors_in_row = (wire_result == WIRE_ACK || wire_result == WIRE_NACK) ? 0 : errors_in_row + 1;
        if (wire_result != WIRE_ACK) return;
        found++;
        if (expected_addr) expected_found = true;
    }

    // Exactly one device, at the expected address, and every address probed.
    bool ok(int addresses) const { return !aborted && probed == addresses && expected_found && found == 1; }
};

} // namespace scan
