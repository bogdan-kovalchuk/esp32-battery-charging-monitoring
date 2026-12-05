#include "sys_tests.h"

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <driver/gpio.h>
#include <esp_mac.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <soc/rtc_cntl_reg.h>
#include <soc/soc.h>

#include <atomic>

#include "board_pins.h"
#include "cli.h"
#include "i2c_adc_tests.h"
#include "io_tests.h"
#include "json_out.h"
#include "lora_tests.h"
#include "rf_tests.h"

namespace {

void formatMac(char *buf, size_t cap)
{
    uint8_t mac[6] = {0};
    esp_efuse_mac_get_default(mac);
    snprintf(buf, cap, "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

float readTempAvg()
{
    float sum = 0.0f;
    for (int i = 0; i < 8; ++i) {
        sum += temperatureRead();
        delay(2);
    }
    return sum / 8.0f;
}

// Static storage: a worker that misses its deadline may still touch its context later, so the
// contexts and semaphores are never freed. `outstanding` blocks reuse until the worker reports.
struct CoreJobCtx {
    std::atomic<int> actual_core{-1};
    std::atomic<uint32_t> checksum{0};
    std::atomic<bool> busy_stop{false};
    SemaphoreHandle_t done_sem = nullptr;
    bool outstanding = false;
};

CoreJobCtx coreJobs[2];

bool joinJob(CoreJobCtx &ctx, uint32_t timeout_ms)
{
    if (!ctx.outstanding) return false;
    const uint32_t t0 = millis();
    while (xSemaphoreTake(ctx.done_sem, pdMS_TO_TICKS(20)) != pdTRUE) {
        cliCheckAbort(); // `stop` acts at once; the worker is still awaited
        if (millis() - t0 >= timeout_ms) return false;
    }
    ctx.outstanding = false;
    return true;
}

bool startJob(CoreJobCtx &ctx, TaskFunction_t fn, const char *name, uint32_t stack, UBaseType_t prio, int core)
{
    if (ctx.outstanding && !joinJob(ctx, 0)) return false; // an earlier worker never finished
    if (ctx.done_sem == nullptr) ctx.done_sem = xSemaphoreCreateBinary();
    if (ctx.done_sem == nullptr) return false;
    ctx.actual_core = -1;
    ctx.checksum = 0;
    ctx.busy_stop = false;
    if (xTaskCreatePinnedToCore(fn, name, stack, &ctx, prio, nullptr, core) != pdPASS) return false;
    ctx.outstanding = true;
    return true;
}

void coreTestTask(void *arg)
{
    auto *ctx = static_cast<CoreJobCtx *>(arg);
    ctx->actual_core = xPortGetCoreID();
    uint32_t acc = 0x12345678UL;
    for (uint32_t i = 1; i <= 100000UL; ++i) {
        acc = (acc * 1664525UL) + 1013904223UL + i;
    }
    ctx->checksum = acc;
    xSemaphoreGive(ctx->done_sem);
    vTaskDelete(nullptr);
}

void coreLoadTask(void *arg)
{
    auto *ctx = static_cast<CoreJobCtx *>(arg);
    volatile uint32_t acc = 0x5A5A5A5AUL;
    while (!ctx->busy_stop) {
        for (int i = 0; i < 10000; ++i) {
            acc = (acc * 1664525UL) + 1013904223UL;
        }
        vTaskDelay(1);
    }
    ctx->checksum = acc;
    xSemaphoreGive(ctx->done_sem);
    vTaskDelete(nullptr);
}

} // namespace

const char *sysResetReasonName(int code)
{
    switch (static_cast<esp_reset_reason_t>(code)) {
        case ESP_RST_POWERON:   return "POWERON";
        case ESP_RST_EXT:       return "EXT";
        case ESP_RST_SW:        return "SW";
        case ESP_RST_PANIC:     return "PANIC";
        case ESP_RST_INT_WDT:   return "INT_WDT";
        case ESP_RST_TASK_WDT:  return "TASK_WDT";
        case ESP_RST_WDT:       return "WDT";
        case ESP_RST_DEEPSLEEP: return "DEEPSLEEP";
        case ESP_RST_BROWNOUT:  return "BROWNOUT";
        case ESP_RST_SDIO:      return "SDIO";
        default:                return "UNKNOWN";
    }
}

const char *sysWakeupCauseName(int code)
{
    switch (static_cast<esp_sleep_wakeup_cause_t>(code)) {
        case ESP_SLEEP_WAKEUP_EXT0:  return "EXT0";
        case ESP_SLEEP_WAKEUP_EXT1:  return "EXT1";
        case ESP_SLEEP_WAKEUP_TIMER: return "TIMER";
        case ESP_SLEEP_WAKEUP_GPIO:  return "GPIO";
        default:                     return "NONE";
    }
}

void sysPrintBanner()
{
    char mac[24];
    formatMac(mac, sizeof(mac));
    const int rst = static_cast<int>(esp_reset_reason());
    const int wake = static_cast<int>(esp_sleep_get_wakeup_cause());
    emitJsonFmt("BOOT", "INFO",
                "\"board\":\"battery-monitor-rev-a\",\"model\":\"%s\",\"rev\":%d,\"mac\":\"%s\","
                "\"flash_bytes\":%lu,\"psram_init\":%s,\"reset_reason\":\"%s\",\"wakeup_cause\":\"%s\","
                "\"cpu_mhz\":%lu,\"build_date\":\"%s %s\"",
                ESP.getChipModel(), ESP.getChipRevision(), mac,
                static_cast<unsigned long>(ESP.getFlashChipSize()),
                ESP.getPsramSize() > 0 ? "true" : "false",
                sysResetReasonName(rst), sysWakeupCauseName(wake),
                static_cast<unsigned long>(ESP.getCpuFreqMHz()), __DATE__, __TIME__);
}

bool sysRunInfo()
{
    char mac[24];
    formatMac(mac, sizeof(mac));
    const int rst = static_cast<int>(esp_reset_reason());
    const int wake = static_cast<int>(esp_sleep_get_wakeup_cause());
    const float temp_c = readTempAvg();
    emitJsonFmt("INFO", "INFO",
                "\"board\":\"battery-monitor-rev-a\",\"model\":\"%s\",\"rev\":%d,\"cores\":%d,"
                "\"mac\":\"%s\",\"flash_bytes\":%lu,\"psram_init\":%s,\"free_heap\":%lu,"
                "\"reset_reason\":\"%s\",\"wakeup_cause\":\"%s\",\"cpu_mhz\":%lu,"
                "\"uptime_ms\":%lu,\"temp_c\":%.2f,\"cal_factor\":%.5f,\"build_date\":\"%s %s\"",
                ESP.getChipModel(), ESP.getChipRevision(), ESP.getChipCores(), mac,
                static_cast<unsigned long>(ESP.getFlashChipSize()),
                ESP.getPsramSize() > 0 ? "true" : "false",
                static_cast<unsigned long>(ESP.getFreeHeap()),
                sysResetReasonName(rst), sysWakeupCauseName(wake),
                static_cast<unsigned long>(ESP.getCpuFreqMHz()),
                static_cast<unsigned long>(millis()), temp_c, adsGetCalFactor(), __DATE__, __TIME__);
    return true;
}

bool sysRunStrappingAndResetCheck()
{
    const int rst = static_cast<int>(esp_reset_reason());
    const bool rst_bad = (rst == ESP_RST_BROWNOUT || rst == ESP_RST_PANIC || rst == ESP_RST_INT_WDT ||
                          rst == ESP_RST_TASK_WDT || rst == ESP_RST_WDT);
    emitJsonFmt("RST-01", rst_bad ? "FAIL" : (rst == ESP_RST_UNKNOWN ? "INFO" : "PASS"),
                "\"reset_reason\":\"%s\",\"wakeup_cause\":\"%s\",\"note\":\"UNKNOWN = USB-JTAG reset\"",
                sysResetReasonName(rst), sysWakeupCauseName(static_cast<int>(esp_sleep_get_wakeup_cause())));

    // Check GPIO0 with internal pull-down (must stay 1 via R202 10k PU)
    pinMode(board::PIN_BOOT, INPUT_PULLDOWN);
    delayMicroseconds(200);
    const int g0_pd = digitalRead(board::PIN_BOOT);
    pinMode(board::PIN_BOOT, INPUT);
    pinMode(3, INPUT);
    // Not connected on the board: without a pull their level is undefined. They are charged first, so
    // that they read 0 only when the pull-down works.
    pinMode(45, INPUT_PULLUP);
    pinMode(46, INPUT_PULLUP);
    delayMicroseconds(200);
    pinMode(45, INPUT_PULLDOWN);
    pinMode(46, INPUT_PULLDOWN);
    delayMicroseconds(200);
    const int g0  = digitalRead(0);
    const int g3  = digitalRead(3);
    const int g45 = digitalRead(45);
    const int g46 = digitalRead(46);
    pinMode(45, INPUT);
    pinMode(46, INPUT);

    const bool strap_ok = (g0 == HIGH) && (g0_pd == HIGH) && (g45 == LOW) && (g46 == LOW);
    emitJsonFmt("RST-04", strap_ok ? "PASS" : "FAIL",
                "\"gpio0\":%d,\"gpio0_with_pd\":%d,\"gpio3\":%d,\"gpio45\":%d,\"gpio46\":%d",
                g0, g0_pd, g3, g45, g46);
    return (!rst_bad) && strap_ok;
}

bool sysRunCores()
{
    CoreJobCtx &c0 = coreJobs[0];
    CoreJobCtx &c1 = coreJobs[1];
    const bool s0 = startJob(c0, coreTestTask, "core0_job", 3072, 2, 0);
    const bool s1 = startJob(c1, coreTestTask, "core1_job", 3072, 2, 1);
    const bool g0 = s0 && joinJob(c0, 5000);
    const bool g1 = s1 && joinJob(c1, 5000);
    if (!g0 || !g1) {
        emitJsonFmt("MCU-02", "FAIL", "\"error\":\"worker not started or not finished\",\"core0\":%s,\"core1\":%s",
                    g0 ? "true" : "false", g1 ? "true" : "false");
        return false;
    }

    const bool match = (c0.checksum.load() == c1.checksum.load());
    const bool ok = (c0.actual_core == 0) && (c1.actual_core == 1) && match && (ESP.getCpuFreqMHz() == 240);
    emitJsonFmt("MCU-02", ok ? "PASS" : "FAIL",
                "\"core0\":%d,\"core1\":%d,\"match\":%s,\"cpu_mhz\":%lu",
                c0.actual_core.load(), c1.actual_core.load(), match ? "true" : "false",
                static_cast<unsigned long>(ESP.getCpuFreqMHz()));
    return ok;
}

bool sysRunTemp()
{
    const float t = readTempAvg();
    const bool ok = (t > 10.0f && t < 75.0f);
    emitJsonFmt("MCU-03", ok ? "PASS" : "FAIL", "\"temp_c\":%.2f", t);
    return ok;
}

bool sysRunWdtCheck()
{
    esp_err_t err = esp_task_wdt_init(30, false);
    const bool init_ok = (err == ESP_OK || err == ESP_ERR_INVALID_STATE);
    esp_task_wdt_add(nullptr);
    const esp_err_t feed = esp_task_wdt_reset();
    esp_task_wdt_delete(nullptr);
    const bool ok = init_ok && (feed == ESP_OK);
    emitJsonFmt("MCU-04", ok ? "PASS" : "FAIL", "\"stage\":\"wdt\",\"feed_ok\":%s", (feed == ESP_OK) ? "true" : "false");
    return ok;
}

bool sysRunBodInfo()
{
    const uint32_t reg = REG_READ(RTC_CNTL_BROWN_OUT_REG);
    const bool en = (reg & RTC_CNTL_BROWN_OUT_ENA) != 0;
    emitJsonFmt("MCU-04", en ? "PASS" : "FAIL",
                "\"stage\":\"bod\",\"enabled\":%s,\"reg\":\"0x%08lx\"",
                en ? "true" : "false", static_cast<unsigned long>(reg));
    return en;
}

bool sysRunFlashTest()
{
    Preferences prefs;
    const uint32_t pat = 0xB1A7C0DEUL ^ static_cast<uint32_t>(millis());
    bool ok = false;
    uint32_t rb = 0;
    if (prefs.begin("bm_test", false)) {
        const bool w = (prefs.putULong("pat", pat) > 0);
        rb = prefs.getULong("pat", 0);
        prefs.remove("pat");
        prefs.end();
        ok = w && (rb == pat);
    }
    emitJsonFmt("MEM-01", ok ? "PASS" : "FAIL",
                "\"flash_bytes\":%lu,\"nvs_rw_ok\":%s",
                static_cast<unsigned long>(ESP.getFlashChipSize()), ok ? "true" : "false");
    emitJsonFmt("MEM-02", "INFO",
                "\"psram_init\":%s,\"note\":\"F1: PSRAM intentionally not initialised\"",
                ESP.getPsramSize() > 0 ? "true" : "false");
    return ok;
}

// MCU-05: Hardware RNG entropy (product bootNonceA/B) & TLS heap headroom check
bool sysRunCryptoHeapCheck()
{
    uint32_t vals[32];
    int zero_cnt = 0;
    int dup_cnt = 0;
    for (int i = 0; i < 32; ++i) {
        vals[i] = esp_random();
        if (vals[i] == 0) zero_cnt++;
        for (int j = 0; j < i; ++j) {
            if (vals[i] == vals[j]) dup_cnt++;
        }
    }
    const uint32_t free_heap = ESP.getFreeHeap();
    const uint32_t max_alloc = ESP.getMaxAllocHeap();
    // Note: once BLE (Bluedroid) is initialized on a non-PSRAM build, ~100 KB DRAM is reserved;
    // >= 90 KB free / >= 45 KB contiguous still leaves ample margin (product fw does not enable BLE).
    const bool ok = (zero_cnt == 0) && (dup_cnt == 0) && (free_heap >= 90000UL) && (max_alloc >= 45000UL);
    emitJsonFmt("MCU-05", ok ? "PASS" : "FAIL",
                "\"rng_samples\":32,\"rng_zeros\":%d,\"rng_dups\":%d,"
                "\"free_heap\":%lu,\"max_alloc_heap\":%lu,\"tls_ready\":%s",
                zero_cnt, dup_cnt,
                static_cast<unsigned long>(free_heap), static_cast<unsigned long>(max_alloc),
                ok ? "true" : "false");
    return ok;
}

void sysRunSwReset()
{
    emitJson("RST-01", "INFO", "\"action\":\"sw_reset_in_200ms\"");
    Serial.flush();
    delay(200);
    ESP.restart();
}

bool sysLoadBegin(SysLoad *load)
{
    load->worker_started[0] = startJob(coreJobs[0], coreLoadTask, "load0", 2048, 1, 0);
    load->worker_started[1] = startJob(coreJobs[1], coreLoadTask, "load1", 2048, 1, 1);
    rfScanLoadBegin(&load->scan);
    return load->worker_started[0] && load->worker_started[1];
}

bool sysLoadEnd(SysLoad *load)
{
    coreJobs[0].busy_stop = true;
    coreJobs[1].busy_stop = true;
    const bool ended0 = load->worker_started[0] && joinJob(coreJobs[0], 2000);
    const bool ended1 = load->worker_started[1] && joinJob(coreJobs[1], 2000);
    rfScanLoadEnd(&load->scan);
    return ended0 && ended1;
}

bool sysRunLoad(int seconds)
{
    if (seconds < 5) seconds = 30;
    if (seconds > 300) seconds = 300;

    const float t_start = readTempAvg();
    SysLoad load;
    const RfScanLoad &scan = load.scan;
    const bool started = sysLoadBegin(&load);
    const uint32_t end_ms = millis() + static_cast<uint32_t>(seconds) * 1000UL;
    int adc_reads = 0;
    int adc_errs = 0;
    bool aborted = false;

    while (started && static_cast<int32_t>(millis() - end_ms) < 0) {
        if (cliCheckAbort()) { aborted = true; break; }
        rfScanLoadPoll(&load.scan);
        int16_t raw = 0;
        if (adsReadOnce(&raw, nullptr, nullptr)) adc_reads++;
        else adc_errs++;
        delay(20);
    }

    const float t_end = readTempAvg(); // while the load still runs
    const bool workers_ok = sysLoadEnd(&load);
    aborted = aborted || cliCheckAbort(); // `stop` during the last scan
    const bool ok = workers_ok && !aborted && (adc_reads > 0) && (adc_errs == 0) &&
                    (scan.completed > 0) && (scan.failed == 0) && ((t_end - t_start) < 20.0f);
    emitJsonFmt("THM-01", ok ? "PASS" : "FAIL",
                "\"seconds\":%d,\"temp_start_c\":%.2f,\"temp_end_c\":%.2f,\"delta_c\":%.2f,"
                "\"max_delta_c\":20,\"workers_ok\":%s,\"aborted\":%s,"
                "\"wifi_scans\":%d,\"wifi_scan_fails\":%d,\"adc_reads\":%d,\"adc_errs\":%d",
                seconds, t_start, t_end, t_end - t_start, workers_ok ? "true" : "false",
                aborted ? "true" : "false", scan.completed, scan.failed, adc_reads, adc_errs);
    return ok;
}

void sysRunSleep(int seconds, bool enable_btn_wake)
{
    if (seconds < 5) seconds = 60;
    if (seconds > 600) seconds = 600;

    ioForceSafeState();
    WiFi.mode(WIFI_OFF);
    const bool lora_asleep = loraEnterSleep(); // F8: standby current would hide the board's sleep current

    // Hold GAUGE_EN LOW during deep sleep
    gpio_hold_en(static_cast<gpio_num_t>(board::PIN_GAUGE_EN));
    gpio_deep_sleep_hold_en();

    esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(seconds) * 1000000ULL);
    if (enable_btn_wake) {
        esp_sleep_enable_ext0_wakeup(static_cast<gpio_num_t>(board::PIN_BTN_USER), 1);
    }

    emitJsonFmt(enable_btn_wake ? "BTN-02" : "SLP-01", "INFO",
                "\"action\":\"entering_deep_sleep\",\"seconds\":%d,\"btn_ext0_wake\":%s,\"lora_asleep\":%s",
                seconds, enable_btn_wake ? "true" : "false", lora_asleep ? "true" : "false");
    Serial.flush();
    delay(250);
    esp_deep_sleep_start();
}

namespace {

bool longStopped(int minute)
{
    emitJsonFmt("LNG-01", "FAIL", "\"aborted\":true,\"aborted_at_min\":%d", minute);
    return false;
}

} // namespace

bool sysRunLong(int minutes)
{
    if (minutes < 1) minutes = 10;
    if (minutes > 120) minutes = 120;

    int total_adc_errs = 0;
    int wifi_fails = 0;
    int completed = 0;
    const uint32_t heap_start = ESP.getFreeHeap();

    for (int m = 1; m <= minutes; ++m) {
        const uint32_t step_end = millis() + 60000UL;
        int16_t raw = 0;
        float v_ain0 = 0.0f, v_bat = 0.0f;
        const bool adc_ok = adsReadOnce(&raw, &v_ain0, &v_bat);
        if (!adc_ok) total_adc_errs++;

        int aps = 0, best = -127;
        rfRunWifiScan(false, &aps, &best);
        WiFi.mode(WIFI_OFF);
        if (cliCheckAbort()) return longStopped(m);
        if (aps < 0) wifi_fails++;

        const float temp_c = readTempAvg();
        completed = m;
        emitJsonFmt("LNG-01", "INFO",
                    "\"min\":%d,\"of\":%d,\"v_bat\":%.4f,\"adc_ok\":%s,\"aps\":%d,"
                    "\"temp_c\":%.2f,\"free_heap\":%lu,\"uptime_ms\":%lu",
                    m, minutes, v_bat, adc_ok ? "true" : "false", aps,
                    temp_c, static_cast<unsigned long>(ESP.getFreeHeap()),
                    static_cast<unsigned long>(millis()));

        while (static_cast<int32_t>(millis() - step_end) < 0) {
            if (cliCheckAbort()) return longStopped(m);
            delay(50);
        }
    }

    // Heap trend and voltage stability have no automatic limit: the per-minute lines need a review
    const bool ok = (completed == minutes && total_adc_errs == 0 && wifi_fails == 0);
    emitJsonFmt("LNG-01", ok ? "PASS" : "FAIL",
                "\"minutes\":%d,\"completed\":%d,\"adc_errs\":%d,\"wifi_scan_fails\":%d,\"heap_start\":%lu,\"heap_end\":%lu,"
                "\"review\":\"heap and v_bat trend\"",
                minutes, completed, total_adc_errs, wifi_fails,
                static_cast<unsigned long>(heap_start), static_cast<unsigned long>(ESP.getFreeHeap()));
    return ok;
}
