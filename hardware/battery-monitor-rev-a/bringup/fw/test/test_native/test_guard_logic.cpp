// Host tests of the board-protection decisions:
//
//     pio test -e native

#include <unity.h>

#include "../../src/gauge_window.h"
#include "../../src/guard_logic.h"
#include "../../src/json_number.h"

using guard::Gauge;
using guard::Trip;

static constexpr float LIMIT_V = 30.0f;

void runStressLogicTests(void); // test_stress_logic.cpp
void runNoiseLogicTests(void);  // test_noise_logic.cpp
void runCliLineTests(void);     // test_cli_line.cpp
void runScanLogicTests(void);   // test_scan_logic.cpp

void setUp(void) {}
void tearDown(void) {}

void test_calibration_range(void)
{
    TEST_ASSERT_TRUE(guard::calFactorValid(1.0f));
    TEST_ASSERT_TRUE(guard::calFactorValid(0.99f));
    TEST_ASSERT_TRUE(guard::calFactorValid(0.985f));
    TEST_ASSERT_TRUE(guard::calFactorValid(1.015f));
    TEST_ASSERT_FALSE(guard::calFactorValid(0.984f));
    TEST_ASSERT_FALSE(guard::calFactorValid(1.016f));
    TEST_ASSERT_FALSE(guard::calFactorValid(NAN));
    TEST_ASSERT_FALSE(guard::calFactorValid(INFINITY));
}

void test_stored_factor_out_of_range_is_ignored_after_reboot(void)
{
    TEST_ASSERT_EQUAL_FLOAT(1.0f, guard::calFactorOrUnity(0.86f));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, guard::calFactorOrUnity(1.2f));
    TEST_ASSERT_EQUAL_FLOAT(1.01f, guard::calFactorOrUnity(1.01f));
}

void test_dmm_reading_must_be_a_number_in_range(void)
{
    TEST_ASSERT_TRUE(guard::dmmReadingValid(12.0f));
    TEST_ASSERT_FALSE(guard::dmmReadingValid(NAN));
    TEST_ASSERT_TRUE(guard::dmmReadingValid(4.5f));
    TEST_ASSERT_TRUE(guard::dmmReadingValid(35.0f));
    TEST_ASSERT_FALSE(guard::dmmReadingValid(4.4f));
    TEST_ASSERT_FALSE(guard::dmmReadingValid(35.1f));
}

void test_lockout_boundary(void)
{
    TEST_ASSERT_TRUE(guard::gaugeDecision(12.0f, 1.0f, LIMIT_V) == Gauge::ALLOW);
    TEST_ASSERT_TRUE(guard::gaugeDecision(30.0f, 1.0f, LIMIT_V) == Gauge::ALLOW);
    TEST_ASSERT_TRUE(guard::gaugeDecision(30.1f, 1.0f, LIMIT_V) == Gauge::LOCKED_OUT);
}

void test_calibration_cannot_raise_the_lockout(void)
{
    // A valid factor below 1 and a rejected one must both leave the limit where it is.
    TEST_ASSERT_TRUE(guard::gaugeDecision(30.2f, 0.985f, LIMIT_V) == Gauge::LOCKED_OUT);
    TEST_ASSERT_TRUE(guard::gaugeDecision(30.5f, 0.90f, LIMIT_V) == Gauge::LOCKED_OUT);
    // A factor above 1 makes the lockout act earlier.
    TEST_ASSERT_TRUE(guard::gaugeDecision(29.8f, 1.01f, LIMIT_V) == Gauge::LOCKED_OUT);
    // A rejected factor above 1 is not applied.
    TEST_ASSERT_TRUE(guard::gaugeDecision(26.0f, 1.2f, LIMIT_V) == Gauge::ALLOW);
}

void test_implausible_reading_is_refused(void)
{
    TEST_ASSERT_TRUE(guard::gaugeDecision(0.0f, 1.0f, LIMIT_V) == Gauge::IMPLAUSIBLE);
    TEST_ASSERT_TRUE(guard::gaugeDecision(-1.0f, 1.0f, LIMIT_V) == Gauge::IMPLAUSIBLE);
    TEST_ASSERT_TRUE(guard::gaugeDecision(NAN, 1.0f, LIMIT_V) == Gauge::IMPLAUSIBLE);
    TEST_ASSERT_TRUE(guard::gaugeDecision(4.4f, 1.0f, LIMIT_V) == Gauge::IMPLAUSIBLE);
    TEST_ASSERT_TRUE(guard::gaugeDecision(4.5f, 1.0f, LIMIT_V) == Gauge::ALLOW);
}

void test_gauge_window_expires_once(void)
{
    guard::GaugeWindow w;
    w.expire(); // timer without an open window
    TEST_ASSERT_TRUE(w.takeTrip() == Trip::NONE);
    w.open();
    TEST_ASSERT_TRUE(w.active());
    w.expire();
    TEST_ASSERT_FALSE(w.active());
    TEST_ASSERT_TRUE(w.takeTrip() == Trip::WINDOW);
    TEST_ASSERT_TRUE(w.takeTrip() == Trip::NONE);
}

void test_gauge_window_closed_by_command_reports_no_trip(void)
{
    guard::GaugeWindow w;
    w.open();
    w.close();
    w.expire();
    TEST_ASSERT_FALSE(w.active());
    TEST_ASSERT_TRUE(w.takeTrip() == Trip::NONE);
}

void test_new_gauge_window_forgets_the_last_trip(void)
{
    guard::GaugeWindow w;
    w.open();
    w.expire(); // the reason is not collected before the next `gauge on`
    w.open();
    w.close();
    TEST_ASSERT_TRUE(w.takeTrip() == Trip::NONE);
}

void test_reading_ends_an_open_gauge_window(void)
{
    guard::GaugeWindow w;
    TEST_ASSERT_FALSE(w.onReading(false, 0.0f, 1.0f, LIMIT_V)); // gauge is off
    w.open();
    TEST_ASSERT_FALSE(w.onReading(true, 12.0f, 1.0f, LIMIT_V));
    TEST_ASSERT_TRUE(w.active());
    TEST_ASSERT_TRUE(w.onReading(true, 30.1f, 1.0f, LIMIT_V));
    TEST_ASSERT_FALSE(w.active());
    TEST_ASSERT_TRUE(w.takeTrip() == Trip::OVERVOLTAGE);
    w.open();
    TEST_ASSERT_TRUE(w.onReading(false, 12.0f, 1.0f, LIMIT_V));
    TEST_ASSERT_FALSE(w.active());
    TEST_ASSERT_TRUE(w.takeTrip() == Trip::ADC_FAIL);
}

// ----- switching the gauge on -----

struct ArmRig {
    guard::GaugeWindow window;
    bool timer_ok = true;
    bool timer_started = false;
    bool pin_on = false;

    guard::Arm arm(bool read_ok, float v_uncal, float cal = 1.0f)
    {
        return guard::armGauge(
            window, cal, LIMIT_V, [&] { return guard::Reading{read_ok, v_uncal}; },
            [&] { return timer_started = timer_ok; }, [&] { pin_on = true; });
    }
};

void test_gauge_is_armed_only_by_a_good_new_reading(void)
{
    ArmRig good;
    TEST_ASSERT_TRUE(good.arm(true, 12.0f) == guard::Arm::ON);
    TEST_ASSERT_TRUE(good.pin_on && good.timer_started && good.window.active());

    ArmRig failed, low, high;
    TEST_ASSERT_TRUE(failed.arm(false, 12.0f) == guard::Arm::ADC_FAILED);
    TEST_ASSERT_TRUE(low.arm(true, 1.0f) == guard::Arm::IMPLAUSIBLE);
    TEST_ASSERT_TRUE(high.arm(true, 29.8f, 1.01f) == guard::Arm::LOCKED_OUT);
    TEST_ASSERT_FALSE(failed.pin_on || low.pin_on || high.pin_on);
    TEST_ASSERT_FALSE(failed.window.active() || low.window.active() || high.window.active());
}

void test_gauge_ignores_an_earlier_mean_below_the_lockout(void)
{
    float supply[20];
    float sum = 0.0f;
    for (int i = 0; i < 20; ++i) sum += supply[i] = (i < 19) ? 29.0f : 30.5f;
    TEST_ASSERT_TRUE(sum / 20.0f < LIMIT_V);
    ArmRig rig;
    TEST_ASSERT_TRUE(rig.arm(true, supply[19]) == guard::Arm::LOCKED_OUT);
    TEST_ASSERT_FALSE(rig.pin_on);
}

void test_gauge_stays_off_without_the_cutoff_timer(void)
{
    ArmRig rig;
    rig.timer_ok = false;
    TEST_ASSERT_TRUE(rig.arm(true, 12.0f) == guard::Arm::NO_TIMER);
    TEST_ASSERT_FALSE(rig.pin_on || rig.window.active());
}

void test_gauge_enable_is_released_only_on_a_safe_supply(void)
{
    TEST_ASSERT_TRUE(guard::mayReleaseGaugeEn(guard::Arm::ON, false));
    TEST_ASSERT_FALSE(guard::mayReleaseGaugeEn(guard::Arm::ADC_FAILED, false));
    TEST_ASSERT_FALSE(guard::mayReleaseGaugeEn(guard::Arm::IMPLAUSIBLE, false));
    TEST_ASSERT_TRUE(guard::mayReleaseGaugeEn(guard::Arm::ADC_FAILED, true));
    TEST_ASSERT_TRUE(guard::mayReleaseGaugeEn(guard::Arm::IMPLAUSIBLE, true));
    // An empty connector does not lift the limit for a supply that reads above it
    TEST_ASSERT_FALSE(guard::mayReleaseGaugeEn(guard::Arm::LOCKED_OUT, true));
}

void test_non_finite_numbers_become_null(void)
{
    TEST_ASSERT_EQUAL_STRING("null", JsonNumber(NAN, 4).text);
    TEST_ASSERT_EQUAL_STRING("null", JsonNumber(-INFINITY, 4).text);
    TEST_ASSERT_EQUAL_STRING("null", JsonNumber(1e30, 4).text); // does not fit
    TEST_ASSERT_EQUAL_STRING("12.3400", JsonNumber(12.34, 4).text);
}

void test_lora_pins_are_driven_only_after_confirmation(void)
{
    TEST_ASSERT_TRUE(guard::mayDriveLoraPins(false, true));
    TEST_ASSERT_FALSE(guard::mayDriveLoraPins(false, false));
    TEST_ASSERT_FALSE(guard::mayDriveLoraPins(true, true)); // a module that answers is there
    TEST_ASSERT_FALSE(guard::mayDriveLoraPins(true, false));
}

int main(int, char **)
{
    UNITY_BEGIN();
    RUN_TEST(test_calibration_range);
    RUN_TEST(test_stored_factor_out_of_range_is_ignored_after_reboot);
    RUN_TEST(test_dmm_reading_must_be_a_number_in_range);
    RUN_TEST(test_lockout_boundary);
    RUN_TEST(test_calibration_cannot_raise_the_lockout);
    RUN_TEST(test_implausible_reading_is_refused);
    RUN_TEST(test_gauge_window_expires_once);
    RUN_TEST(test_gauge_window_closed_by_command_reports_no_trip);
    RUN_TEST(test_new_gauge_window_forgets_the_last_trip);
    RUN_TEST(test_reading_ends_an_open_gauge_window);
    RUN_TEST(test_gauge_is_armed_only_by_a_good_new_reading);
    RUN_TEST(test_gauge_ignores_an_earlier_mean_below_the_lockout);
    RUN_TEST(test_gauge_stays_off_without_the_cutoff_timer);
    RUN_TEST(test_gauge_enable_is_released_only_on_a_safe_supply);
    RUN_TEST(test_non_finite_numbers_become_null);
    RUN_TEST(test_lora_pins_are_driven_only_after_confirmation);
    runStressLogicTests();
    runNoiseLogicTests();
    runCliLineTests();
    runScanLogicTests();
    return UNITY_END();
}
