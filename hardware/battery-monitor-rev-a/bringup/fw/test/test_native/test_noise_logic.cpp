// Host tests of the ADS1115 noise verdict; run by main() in test_guard_logic.cpp.

#include <unity.h>

#include "../../src/noise_logic.h"

static void test_statistics_of_a_known_batch(void)
{
    const int16_t buf[4] = {100, 102, 100, 102};
    const noise::Stats s = noise::statsOf(buf, 4);
    TEST_ASSERT_TRUE(s.mean == 101.0);
    TEST_ASSERT_TRUE(s.rms_lsb == 1.0);
    TEST_ASSERT_EQUAL_INT(2, s.p2p_lsb);
    TEST_ASSERT_TRUE(noise::statsOf(buf, 0).rms_lsb == 0.0);
}

static void test_under_load_only_samples_inside_a_scan_count(void)
{
    TEST_ASSERT_TRUE(noise::sampleCounts(false, false, false));
    TEST_ASSERT_TRUE(noise::sampleCounts(true, true, true));
    TEST_ASSERT_FALSE(noise::sampleCounts(true, false, true));
    TEST_ASSERT_FALSE(noise::sampleCounts(true, true, false));
}

static void test_noise_verdict(void)
{
    const noise::Run good = {100, 100, 0, 1.0, false, true};
    TEST_ASSERT_TRUE(noise::runOk(good));
    noise::Run r = good;
    r.rms_lsb = 1.01;
    TEST_ASSERT_FALSE(noise::runOk(r));
    r = good;
    r.good = 99; // time ran out before enough readings fell inside a Wi-Fi scan
    TEST_ASSERT_FALSE(noise::runOk(r));
    r = good;
    r.wanted = r.good = 9;
    TEST_ASSERT_FALSE(noise::runOk(r));
    r = good;
    r.errors = 1;
    TEST_ASSERT_FALSE(noise::runOk(r));
    r = good;
    r.aborted = true;
    TEST_ASSERT_FALSE(noise::runOk(r));
    r = good;
    r.load_ok = false;
    TEST_ASSERT_FALSE(noise::runOk(r));
}

static void test_wifi_comparison_verdict(void)
{
    const noise::WifiDelta good = {false, true, true, 0, -25.0, 1.5};
    TEST_ASSERT_TRUE(noise::wifiDeltaOk(good));
    noise::WifiDelta r = good;
    r.aborted = true; // `stop` after the last sample, everything else within the limits
    TEST_ASSERT_FALSE(noise::wifiDeltaOk(r));
    r = good;
    r.rf_ok = false;
    TEST_ASSERT_FALSE(noise::wifiDeltaOk(r));
    r = good;
    r.batches_ok = false;
    TEST_ASSERT_FALSE(noise::wifiDeltaOk(r));
    r = good;
    r.errors = 1;
    TEST_ASSERT_FALSE(noise::wifiDeltaOk(r));
    r = good;
    r.delta_mv = -25.1;
    TEST_ASSERT_FALSE(noise::wifiDeltaOk(r));
    r = good;
    r.rms_wifi_lsb = 1.51;
    TEST_ASSERT_FALSE(noise::wifiDeltaOk(r));
}

void runNoiseLogicTests(void)
{
    RUN_TEST(test_statistics_of_a_known_batch);
    RUN_TEST(test_under_load_only_samples_inside_a_scan_count);
    RUN_TEST(test_noise_verdict);
    RUN_TEST(test_wifi_comparison_verdict);
}
