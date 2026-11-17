// Host-side unit tests. These include only voltage_math.h, which is free of
// <Arduino.h>, so they build with a plain host compiler:
//
//     pio test -d firmware -e native
//
// Requires gcc/clang/MSVC on PATH.

#include <unity.h>

#include "../../include/app_config.h"
#include "../../src/voltage_math.h"
#include "../../src/report_queue.h"
#include "../../src/report_scheduler.h"
#include "../../src/server_tls.h"

// Reproduces the divider maths independently of the implementation, so a typo
// in voltage_math.h cannot be mirrored by a typo in the expected value.
static float expectedVoltage(float raw) {
  float out = (raw / 4095.0f) * 3.3f;
  return 1.0468f * roundf(out * (1.0f + 30000.0f / 7500.0f) * 10.0f) / 10.0f;
}

void test_voltage_convert_zero(void) {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, voltageConvert(0.0f));
}

void test_voltage_convert_midscale(void) {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, expectedVoltage(2048.0f), voltageConvert(2048.0f));
}

void test_voltage_convert_full_scale(void) {
  TEST_ASSERT_FLOAT_WITHIN(0.01f, expectedVoltage(4095.0f), voltageConvert(4095.0f));
}

// A nominal 12 V battery must land near 12 V, or the divider constants are
// wrong. 12.0 V across the 30k/7.5k divider gives 2.4 V, i.e. raw 2979.
void test_voltage_convert_nominal_twelve_volts(void) {
  float raw = (12.0f / (1.0f + 30000.0f / 7500.0f)) / 3.3f * 4095.0f;
  TEST_ASSERT_FLOAT_WITHIN(0.3f, 12.0f * 1.0468f, voltageConvert(raw));
}

// The conversion must be monotonic: a higher ADC reading can never report a
// lower battery voltage, or the alert threshold could be crossed backwards.
void test_voltage_convert_is_monotonic(void) {
  float previous = voltageConvert(0.0f);
  for (float raw = 50.0f; raw <= 4095.0f; raw += 50.0f) {
    float current = voltageConvert(raw);
    TEST_ASSERT_TRUE(current >= previous);
    previous = current;
  }
}

void test_minutes_to_millis(void) {
  TEST_ASSERT_EQUAL_UINT32(0UL, minutesToMillis(0));
  TEST_ASSERT_EQUAL_UINT32(60000UL, minutesToMillis(1));
  TEST_ASSERT_EQUAL_UINT32(300000UL, minutesToMillis(5));
  TEST_ASSERT_EQUAL_UINT32(18000000UL, minutesToMillis(300));
}

// CFG_INTERVAL_MAX is one week. The product must not overflow 32 bits, which
// is what millis() returns and what the loop compares against.
void test_minutes_to_millis_at_maximum_interval(void) {
  unsigned long maxMinutes = 10080;
  TEST_ASSERT_EQUAL_UINT32(604800000UL, minutesToMillis(maxMinutes));
  TEST_ASSERT_TRUE(minutesToMillis(maxMinutes) < 0xFFFFFFFFUL);
}

void test_scheduler_reports_initial_state_once(void) {
  ReportScheduler scheduler(60000);
  TEST_ASSERT_TRUE(scheduler.sampleDue(0));
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::INFO,
                        (int)scheduler.recordSample(0, false));
  scheduler.recordSendResult(0, true, 300000, 60000);
  TEST_ASSERT_FALSE(scheduler.sampleDue(59999));
  TEST_ASSERT_TRUE(scheduler.sampleDue(60000));
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::NONE,
                        (int)scheduler.recordSample(60000, false));
}

void test_scheduler_reports_threshold_transitions_immediately(void) {
  ReportScheduler scheduler(60000);
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::INFO,
                        (int)scheduler.recordSample(0, false));
  scheduler.recordSendResult(0, true, 604800000, 60000);
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::ALERT,
                        (int)scheduler.recordSample(60000, true));
  scheduler.recordSendResult(60000, true, 604800000, 60000);
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::INFO,
                        (int)scheduler.recordSample(120000, false));
  scheduler.recordSendResult(120000, true, 604800000, 60000);
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::ALERT,
                        (int)scheduler.recordSample(180000, true));
}

void test_scheduler_retries_failed_send(void) {
  ReportScheduler scheduler(1000);
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::ALERT,
                        (int)scheduler.recordSample(0, true));
  scheduler.recordSendResult(0, false, 10000, 2000);
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::NONE,
                        (int)scheduler.recordSample(1000, true));
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::ALERT,
                        (int)scheduler.recordSample(2000, true));
}

void test_scheduler_invalid_sample_is_bounded(void) {
  ReportScheduler scheduler(60000);
  scheduler.recordInvalidSample(0, 5000);
  TEST_ASSERT_FALSE(scheduler.sampleDue(4999));
  TEST_ASSERT_TRUE(scheduler.sampleDue(5000));
}

void test_scheduler_deadlines_survive_millis_rollover(void) {
  ReportScheduler scheduler(32);
  uint32_t nearWrap = 0xFFFFFFF0u;
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::INFO,
                        (int)scheduler.recordSample(nearWrap, false));
  scheduler.recordSendResult(nearWrap, true, 64, 16);
  TEST_ASSERT_FALSE(scheduler.sampleDue(0x0000000Fu));
  TEST_ASSERT_TRUE(scheduler.sampleDue(0x00000010u));
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::NONE,
                        (int)scheduler.recordSample(0x00000010u, false));
  TEST_ASSERT_EQUAL_INT((int)ReportDecision::INFO,
                        (int)scheduler.recordSample(0x00000030u, false));
}

void setUp(void) {}
void tearDown(void) {}

struct FakeBackend {
  bool accepts;
  PendingReport received[16];
  size_t count;

  bool operator()(const PendingReport &report) {
    received[count++] = report;
    return accepts;
  }
};

void test_rejected_alert_is_delivered_after_the_recovery(void) {
  ReportScheduler scheduler(60000);
  ReportQueue queue;
  FakeBackend backend = {};

  queue.add(scheduler.recordSample(0, true), 10.8f);
  TEST_ASSERT_FALSE(queue.deliver([&](const PendingReport &r) { return backend(r); }));
  scheduler.recordSendResult(0, false, 1000, 60000);

  // The battery recovers before the backend accepts anything
  queue.add(scheduler.recordSample(60000, false), 12.4f);
  backend = {};
  backend.accepts = true;
  TEST_ASSERT_TRUE(queue.deliver([&](const PendingReport &r) { return backend(r); }));

  TEST_ASSERT_EQUAL(2, backend.count);
  TEST_ASSERT_TRUE(backend.received[0].type == ReportDecision::ALERT);
  TEST_ASSERT_EQUAL_FLOAT(10.8f, backend.received[0].voltage);
  TEST_ASSERT_EQUAL_UINT32(1, backend.received[0].sequence);
  TEST_ASSERT_TRUE(backend.received[1].type == ReportDecision::INFO);
  TEST_ASSERT_EQUAL_FLOAT(12.4f, backend.received[1].voltage);
  TEST_ASSERT_EQUAL_UINT32(2, backend.received[1].sequence);
  TEST_ASSERT_EQUAL(0, queue.size());
}

void test_retry_keeps_the_report_and_its_sequence(void) {
  ReportQueue queue;
  FakeBackend backend = {};
  queue.add(ReportDecision::NONE, 12.0f);
  TEST_ASSERT_EQUAL(0, queue.size());

  queue.add(ReportDecision::ALERT, 10.8f);
  queue.deliver([&](const PendingReport &r) { return backend(r); });
  queue.add(ReportDecision::ALERT, 10.5f);  // retry deadline, same state
  backend.accepts = true;
  TEST_ASSERT_TRUE(queue.deliver([&](const PendingReport &r) { return backend(r); }));
  TEST_ASSERT_EQUAL(2, backend.count);
  TEST_ASSERT_EQUAL_UINT32(backend.received[0].sequence, backend.received[1].sequence);
  TEST_ASSERT_EQUAL_FLOAT(10.8f, backend.received[1].voltage);

  queue.add(ReportDecision::ALERT, 10.4f);  // reminder after the acceptance
  TEST_ASSERT_TRUE(queue.deliver([&](const PendingReport &r) { return backend(r); }));
  TEST_ASSERT_EQUAL_UINT32(2, backend.received[2].sequence);
}

void test_full_queue_keeps_alerts_and_the_newest_state(void) {
  ReportQueue queue;
  // ALERT 1, INFO 2, ALERT 3 ... INFO 10: two more than fit
  for (int i = 1; i <= 10; i++) {
    queue.add(i % 2 ? ReportDecision::ALERT : ReportDecision::INFO, (float)i);
  }
  TEST_ASSERT_EQUAL(ReportQueue::CAPACITY, queue.size());

  FakeBackend backend = {};
  backend.accepts = true;
  TEST_ASSERT_TRUE(queue.deliver([&](const PendingReport &r) { return backend(r); }));
  const uint32_t expected[] = {1, 3, 5, 6, 7, 8, 9, 10};
  for (size_t i = 0; i < ReportQueue::CAPACITY; i++) {
    TEST_ASSERT_EQUAL_UINT32(expected[i], backend.received[i].sequence);
  }
}

void test_server_tls_needs_a_compiled_root_ca(void) {
  TEST_ASSERT_TRUE(serverTlsAllowed(false, sizeof("")));
  TEST_ASSERT_FALSE(serverTlsAllowed(true, sizeof("")));
  TEST_ASSERT_FALSE(serverTlsAllowed(true, 256));
  TEST_ASSERT_TRUE(serverTlsAllowed(true, 257));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_voltage_convert_zero);
  RUN_TEST(test_voltage_convert_midscale);
  RUN_TEST(test_voltage_convert_full_scale);
  RUN_TEST(test_voltage_convert_nominal_twelve_volts);
  RUN_TEST(test_voltage_convert_is_monotonic);
  RUN_TEST(test_minutes_to_millis);
  RUN_TEST(test_minutes_to_millis_at_maximum_interval);
  RUN_TEST(test_scheduler_reports_initial_state_once);
  RUN_TEST(test_scheduler_reports_threshold_transitions_immediately);
  RUN_TEST(test_scheduler_retries_failed_send);
  RUN_TEST(test_scheduler_invalid_sample_is_bounded);
  RUN_TEST(test_scheduler_deadlines_survive_millis_rollover);
  RUN_TEST(test_rejected_alert_is_delivered_after_the_recovery);
  RUN_TEST(test_retry_keeps_the_report_and_its_sequence);
  RUN_TEST(test_full_queue_keeps_alerts_and_the_newest_state);
  RUN_TEST(test_server_tls_needs_a_compiled_root_ca);
  return UNITY_END();
}
