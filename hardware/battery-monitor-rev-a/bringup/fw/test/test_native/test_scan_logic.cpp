// Host tests of the I2C scan bookkeeping; run by main() in test_guard_logic.cpp.

#include <unity.h>

#include "../../src/scan_logic.h"

static void test_scan_accepts_one_device_at_the_expected_address(void)
{
    scan::I2cScan s;
    s.onProbe(scan::WIRE_NACK, false);
    s.onProbe(scan::WIRE_ACK, true);
    s.onProbe(scan::WIRE_NACK, false);
    TEST_ASSERT_TRUE(s.ok(3));
    TEST_ASSERT_FALSE(s.ok(4)); // not every address probed
    s.aborted = true;
    TEST_ASSERT_FALSE(s.ok(3));
    s.aborted = false;
    s.onProbe(scan::WIRE_ACK, false); // a second device
    TEST_ASSERT_FALSE(s.ok(4));
}

static void test_scan_rejects_another_address(void)
{
    scan::I2cScan s;
    s.onProbe(scan::WIRE_ACK, false);
    TEST_ASSERT_EQUAL_INT(1, s.found);
    TEST_ASSERT_FALSE(s.ok(1));
}

static void test_scan_stops_on_a_blocked_bus(void)
{
    scan::I2cScan s;
    s.onProbe(5, false); // timeout
    s.onProbe(5, false);
    TEST_ASSERT_FALSE(s.busBlocked());
    s.onProbe(scan::WIRE_NACK, false); // the bus answers again
    s.onProbe(4, false);
    s.onProbe(5, false);
    TEST_ASSERT_FALSE(s.busBlocked());
    s.onProbe(5, false);
    TEST_ASSERT_TRUE(s.busBlocked());
}

void runScanLogicTests(void)
{
    RUN_TEST(test_scan_accepts_one_device_at_the_expected_address);
    RUN_TEST(test_scan_rejects_another_address);
    RUN_TEST(test_scan_stops_on_a_blocked_bus);
}
