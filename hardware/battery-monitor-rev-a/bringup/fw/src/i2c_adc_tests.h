#pragma once

#include <stdint.h>

void i2cMarkDirty();
bool i2cInitAndRecover();
bool i2cRunIdle();
bool i2cRunRecover();
bool i2cRunScan();
// Without a token: I2C-02 (I2C during Wi-Fi scans). With ANTENNA_FITTED: I2C-03, which also sends
// LoRa packets at a duty cycle of at most 1 % (B14).
bool i2cRunStress(int seconds, const char *tx_token = nullptr);

float adsGetCalFactor();
bool adsReadOnce(int16_t *out_raw, float *out_v_ain0, float *out_v_bat);
bool adsRunRead(int samples);
// With the token LOAD all samples are taken during Wi-Fi scans and with both cores busy (B9).
bool adsRunNoise(int samples, const char *load_token = nullptr);
bool adsRunCal(float v_dmm);
bool adsRunDiag();
bool adsRunWifiDelta();
bool adsRunGaugeCrossCheck(bool *out_skipped = nullptr);
