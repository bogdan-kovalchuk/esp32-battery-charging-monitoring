#pragma once

// State of the bounded GAUGE_EN on-window. Free of <Arduino.h>, so the host tests in
// test/test_native build it with a plain compiler. io_tests.cpp drives the pin.

#include <atomic>

#include "guard_logic.h"

namespace guard {

enum class Trip { NONE, WINDOW, OVERVOLTAGE, ADC_FAIL };

class GaugeWindow {
public:
    bool active() const { return active_; }

    void open()
    {
        trip_ = Trip::NONE;
        active_ = true;
    }

    void close() { active_ = false; }

    // Called by the cut-off timer.
    void expire() { end(Trip::WINDOW); }

    // Called for every ADS1115 reading; true means that the output must go off now.
    bool onReading(bool read_ok, float v_uncal, float cal_factor, float lockout_v)
    {
        if (!active_) return false;
        if (!read_ok) {
            end(Trip::ADC_FAIL);
            return true;
        }
        if (gaugeDecision(v_uncal, cal_factor, lockout_v) == Gauge::ALLOW) return false;
        end(Trip::OVERVOLTAGE);
        return true;
    }

    // Reason of an automatic cut-off, returned once.
    Trip takeTrip() { return trip_.exchange(Trip::NONE); }

private:
    void end(Trip reason)
    {
        if (active_.exchange(false)) trip_ = reason;
    }

    std::atomic<bool> active_{false};
    std::atomic<Trip> trip_{Trip::NONE};
};

// One ADS1115 reading, converted to the battery voltage without the calibration factor.
struct Reading {
    bool ok;
    float v_uncal;
};

enum class Arm { ON, ADC_FAILED, IMPLAUSIBLE, LOCKED_OUT, NO_TIMER };

inline Arm supplyVerdict(const Reading &r, float cal_factor, float lockout_v)
{
    if (!r.ok) return Arm::ADC_FAILED;
    switch (gaugeDecision(r.v_uncal, cal_factor, lockout_v)) {
        case Gauge::ALLOW: return Arm::ON;
        case Gauge::LOCKED_OUT: return Arm::LOCKED_OUT;
        default: return Arm::IMPLAUSIBLE;
    }
}

// The only way to switch the output on. `read` takes the reading here, so an older value or a mean
// never decides. Without a running cut-off timer the output stays off.
template <typename Read, typename StartTimer, typename SwitchOn>
Arm armGauge(GaugeWindow &window, float cal_factor, float lockout_v, Read read, StartTimer startTimer,
             SwitchOn switchOn)
{
    const Arm verdict = supplyVerdict(read(), cal_factor, lockout_v);
    if (verdict != Arm::ON) return verdict;
    if (!startTimer()) return Arm::NO_TIMER;
    window.open();
    switchOn();
    return Arm::ON;
}

// A pin test that releases GAUGE_EN can raise it through a short to the pin under test. It needs the
// same reading as the gauge. When the ADC gives no usable reading, the operator's confirmation that
// nothing is connected to J503 replaces it; above the lockout nothing does.
inline bool mayReleaseGaugeEn(Arm verdict, bool j503_open_confirmed)
{
    if (verdict == Arm::ON) return true;
    return j503_open_confirmed && (verdict == Arm::ADC_FAILED || verdict == Arm::IMPLAUSIBLE);
}

} // namespace guard
