#pragma once

#include "gauge_window.h"

void ioForceSafeState();
void ioReleaseDeepSleepHold();
void ioTick(); // reports a gauge cut-off and rechecks the voltage while the gauge is on

// GAUGE_EN is driven HIGH only by ioGaugeOn(), which takes its own ADS1115 reading and refuses above
// the lockout. A one-shot esp_timer ends the on-window after GAUGE_MAX_ON_MS even while a command
// blocks the main loop.
guard::Arm ioGaugeOn(float *out_v_uncal = nullptr);
void ioGaugeOff();
// Called for every ADS1115 reading: turns an active gauge off above the lockout or on a failed read.
void ioGaugeOnReading(bool read_ok, float v_uncal, float cal_factor);

bool ioRunLed(const char *target, const char *mode, bool interactive = true);
bool ioRunGauge(const char *mode);
bool ioRunBtnRead();
bool ioRunBtnWatch(int seconds);

bool gpioRunIdle();
// Both release GAUGE_EN (the probe only for pin 38), so they check the supply first. The second flag
// is the operator's confirmation that nothing is connected to J503.
bool gpioRunMatrix(bool u401_absent_confirmed, bool j503_open_confirmed);
bool gpioRunProbe(int pin, bool j503_open_confirmed);
bool gpioRunOdTest(int pin);
