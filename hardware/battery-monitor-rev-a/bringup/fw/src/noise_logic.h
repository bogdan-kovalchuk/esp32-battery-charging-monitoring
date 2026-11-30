#pragma once

// Statistics and verdict of the ADS1115 noise tests. Free of <Arduino.h>, so the host tests in
// test/test_native build it with a plain compiler.

#include <math.h>
#include <stdint.h>

namespace noise {

constexpr double LIMIT_RMS_LSB = 1.0; // B9: at 128 SPS and FSR +/-2.048 V, idle and under load
constexpr int MIN_SAMPLES = 10;

struct Stats {
    double mean;
    double rms_lsb;
    int p2p_lsb;
};

inline Stats statsOf(const int16_t *buf, int n)
{
    Stats s = {0.0, 0.0, 0};
    if (n <= 0) return s;
    double sum = 0.0;
    int mn = buf[0], mx = buf[0];
    for (int i = 0; i < n; ++i) {
        sum += buf[i];
        if (buf[i] < mn) mn = buf[i];
        if (buf[i] > mx) mx = buf[i];
    }
    s.mean = sum / n;
    double sq = 0.0;
    for (int i = 0; i < n; ++i) {
        const double d = buf[i] - s.mean;
        sq += d * d;
    }
    s.rms_lsb = sqrt(sq / n);
    s.p2p_lsb = mx - mn;
    return s;
}

// Under load only a reading that one Wi-Fi scan covers from start to end belongs to the batch.
inline bool sampleCounts(bool with_load, bool scan_before, bool scan_after)
{
    return !with_load || (scan_before && scan_after);
}

struct Run {
    int wanted;
    int good;
    int errors;
    double rms_lsb;
    bool aborted;
    bool load_ok; // true for an idle run; under load: workers ran and every scan completed
};

inline bool runOk(const Run &r)
{
    return !r.aborted && r.load_ok && r.errors == 0 && r.good >= MIN_SAMPLES && r.good == r.wanted &&
           r.rms_lsb <= LIMIT_RMS_LSB;
}

constexpr double LIMIT_DELTA_MV = 25.0;     // ADC-05: shift of the mean, Wi-Fi off against on
constexpr double LIMIT_WIFI_RMS_LSB = 1.5;  // ADC-05: noise with access point and scan

struct WifiDelta {
    bool aborted;
    bool rf_ok;      // access point started, one scan covered the samples and completed
    bool batches_ok; // both batches have enough readings
    int errors;
    double delta_mv;
    double rms_wifi_lsb;
};

inline bool wifiDeltaOk(const WifiDelta &r)
{
    return !r.aborted && r.rf_ok && r.batches_ok && r.errors == 0 && fabs(r.delta_mv) <= LIMIT_DELTA_MV &&
           r.rms_wifi_lsb <= LIMIT_WIFI_RMS_LSB;
}

} // namespace noise
