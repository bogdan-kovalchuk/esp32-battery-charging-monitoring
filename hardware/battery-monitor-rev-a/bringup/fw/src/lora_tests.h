#pragma once

#include <stdint.h>

// Repeated non-blocking LoRa packets (+2 dBm, 433.92 MHz, duty cycle <= 1 %) as a load for another
// test. Callers must have the operator's ANTENNA_FITTED token. The first failed packet stops it.
struct LoraTxLoad {
    int packets = 0;
    int failed = 0;
    bool started = false; // a packet was started and its end is not collected yet
    uint32_t toa_ms = 0;
    uint32_t air_ms = 0;
    uint32_t begin_ms = 0;
    uint32_t packet_start_ms = 0;
    uint32_t elapsed_ms = 0; // set by loraTxLoadEnd()
};
bool loraTxLoadBegin(LoraTxLoad *load, const char *test_id); // false: record printed, nothing sent
bool loraTxLoadPoll(LoraTxLoad *load);                       // starts and collects packets; true while on air
bool loraTxLoadOnAir(const LoraTxLoad &load);
void loraTxLoadEnd(LoraTxLoad *load);

void loraMarkSpiDirty();
bool loraIsPresent();
bool loraEnterSleep(); // F8: SX1278 sleep mode; false when no module answered or it refused
bool loraRunId(bool quiet = false);
bool loraRunResetTest();
bool loraRunCad();
// wifi_load: samples are taken only while a Wi-Fi scan runs (B8 comparison)
bool loraRunRssi(int seconds, float *out_avg = nullptr, float *out_max = nullptr, bool wifi_load = false);
bool loraRunSweep();
bool loraRunTxLow(const char *token);
