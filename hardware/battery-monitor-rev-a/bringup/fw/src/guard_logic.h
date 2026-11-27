#pragma once

// Decision logic that protects the board. Free of <Arduino.h>, so the host tests in
// test/test_native build it with a plain compiler.

#include <math.h>

namespace guard {

// A one-point calibration outside this range means a wrong DMM value or a wrong divider part.
constexpr float CAL_MIN = 0.985f;
constexpr float CAL_MAX = 1.015f;
// J101 is the only supply of the board, so a lower reading while it runs means a broken divider or ADC.
constexpr float V_BAT_MIN = 4.5f;
constexpr float V_DMM_MAX = 35.0f;

inline bool calFactorValid(float factor)
{
    return isfinite(factor) && factor >= CAL_MIN && factor <= CAL_MAX;
}

// Factor to use for a value read from NVS: anything outside the accepted range is ignored.
inline float calFactorOrUnity(float stored)
{
    return calFactorValid(stored) ? stored : 1.0f;
}

inline bool dmmReadingValid(float v_dmm)
{
    return isfinite(v_dmm) && v_dmm >= V_BAT_MIN && v_dmm <= V_DMM_MAX;
}

// The lockout never trusts a calibration that lowers the reading.
inline float lockoutVoltage(float v_uncal, float cal_factor)
{
    const float v_cal = v_uncal * calFactorOrUnity(cal_factor);
    return (v_cal > v_uncal) ? v_cal : v_uncal;
}

enum class Gauge { ALLOW, LOCKED_OUT, IMPLAUSIBLE };

inline Gauge gaugeDecision(float v_uncal, float cal_factor, float lockout_v)
{
    if (!isfinite(v_uncal) || v_uncal < V_BAT_MIN) return Gauge::IMPLAUSIBLE;
    return (lockoutVoltage(v_uncal, cal_factor) > lockout_v) ? Gauge::LOCKED_OUT : Gauge::ALLOW;
}

// A fitted module with an open joint also gives no answer, so silence alone never allows driving
// its outputs or its reset line: that needs the operator's confirmation that U401 is absent.
inline bool mayDriveLoraPins(bool lora_answers, bool absent_confirmed)
{
    return !lora_answers && absent_confirmed;
}

} // namespace guard
