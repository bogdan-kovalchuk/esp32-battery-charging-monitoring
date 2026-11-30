// Host tests of the I2C stress decisions; run by main() in test_guard_logic.cpp.

#include <unity.h>

#include "../../src/stress_logic.h"

using stress::Tx;

static constexpr uint32_t TOA_MS = 42;

static void test_first_packet_waits_for_its_airtime_budget(void)
{
    TEST_ASSERT_FALSE(stress::mayStartPacket(0, TOA_MS, 0));
    TEST_ASSERT_FALSE(stress::mayStartPacket(0, TOA_MS, 4199));
    TEST_ASSERT_TRUE(stress::mayStartPacket(0, TOA_MS, 4200));
    TEST_ASSERT_FALSE(stress::mayStartPacket(TOA_MS, TOA_MS, 4242));
    TEST_ASSERT_FALSE(stress::mayStartPacket(0, 0, 100000)); // unknown time on air
}

static void test_duty_cycle_never_exceeds_one_percent(void)
{
    // Main loop with one poll every 10 ms for the longest run of 120 s
    uint32_t air = 0;
    int packets = 0;
    for (uint32_t t = 0; t <= 120000U; t += 10U) {
        if (stress::mayStartPacket(air, TOA_MS, t)) {
            air += TOA_MS;
            packets++;
        }
        TEST_ASSERT_TRUE(air * 100U <= t);
    }
    TEST_ASSERT_EQUAL_INT(28, packets);
}

static void test_transmit_state(void)
{
    TEST_ASSERT_TRUE(stress::txState(false, 0, TOA_MS) == Tx::ON_AIR);
    TEST_ASSERT_TRUE(stress::txState(false, 63, TOA_MS) == Tx::ON_AIR);
    TEST_ASSERT_TRUE(stress::txState(false, 64, TOA_MS) == Tx::TIMED_OUT);
    // A late poll that finds DIO0 high is a sent packet, not a timeout
    TEST_ASSERT_TRUE(stress::txState(true, 500, TOA_MS) == Tx::DONE);
}

static void test_reading_counts_only_while_the_packet_is_on_air(void)
{
    TEST_ASSERT_TRUE(stress::packetOnAir(true, false, 41, TOA_MS));
    TEST_ASSERT_FALSE(stress::packetOnAir(true, false, 42, TOA_MS));
    TEST_ASSERT_FALSE(stress::packetOnAir(true, true, 20, TOA_MS));
    TEST_ASSERT_FALSE(stress::packetOnAir(false, false, 20, TOA_MS));
}

static void test_i2c_verdict(void)
{
    const stress::I2cRun good = {false, 300, 0, 1, 0};
    TEST_ASSERT_TRUE(stress::i2cRunOk(good));
    stress::I2cRun r = good;
    r.aborted = true;
    TEST_ASSERT_FALSE(stress::i2cRunOk(r));
    r = good;
    r.reads_in_scan = 299;
    TEST_ASSERT_FALSE(stress::i2cRunOk(r));
    r = good;
    r.errors = 1;
    TEST_ASSERT_FALSE(stress::i2cRunOk(r));
    r = good;
    r.scans_completed = 0;
    TEST_ASSERT_FALSE(stress::i2cRunOk(r));
    r = good;
    r.scans_failed = 1;
    TEST_ASSERT_FALSE(stress::i2cRunOk(r));
}

static void test_transmit_verdict(void)
{
    const stress::TxRun good = {28, 0, 30, 28 * TOA_MS, 120000};
    TEST_ASSERT_TRUE(stress::txRunOk(good));
    stress::TxRun r = good;
    r.packets_done = 0;
    TEST_ASSERT_FALSE(stress::txRunOk(r));
    r = good;
    r.packets_failed = 1;
    TEST_ASSERT_FALSE(stress::txRunOk(r));
    r = good;
    r.reads_on_air = 29;
    TEST_ASSERT_FALSE(stress::txRunOk(r));
    r = good;
    r.air_ms = 1201;
    TEST_ASSERT_FALSE(stress::txRunOk(r));
}

void runStressLogicTests(void)
{
    RUN_TEST(test_first_packet_waits_for_its_airtime_budget);
    RUN_TEST(test_duty_cycle_never_exceeds_one_percent);
    RUN_TEST(test_transmit_state);
    RUN_TEST(test_reading_counts_only_while_the_packet_is_on_air);
    RUN_TEST(test_i2c_verdict);
    RUN_TEST(test_transmit_verdict);
}
