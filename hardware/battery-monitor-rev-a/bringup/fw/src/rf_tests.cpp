#include "rf_tests.h"

#include <Arduino.h>
#include <BLEAdvertising.h>
#include <BLEDevice.h>
#include <BLEScan.h>
#include <WiFi.h>
#include <soc/rtc_cntl_reg.h>
#include <soc/soc.h>

#include <atomic>

#include "cli.h"
#include "i2c_adc_tests.h"
#include "json_out.h"
#include "lora_tests.h"

namespace {

bool bleInited = false;
char bleName[24] = "BM-REVA-TEST";

std::atomic<bool> bleScanDone{false};

void onBleScanDone(BLEScanResults)
{
    bleScanDone = true;
}

void ensureBleInit()
{
    if (!bleInited) {
        const uint64_t mac = ESP.getEfuseMac();
        snprintf(bleName, sizeof(bleName), "BM-REVA-%02x%02x%02x",
                 static_cast<uint8_t>(mac >> 24),
                 static_cast<uint8_t>(mac >> 32),
                 static_cast<uint8_t>(mac >> 40));
        BLEDevice::init(bleName);
        bleInited = true;
    }
}

void sanitizeJsonStr(const String &src, char *dst, size_t cap)
{
    size_t j = 0;
    for (size_t i = 0; i < src.length() && j + 1 < cap; ++i) {
        const char c = src[i];
        dst[j++] = (c == '"' || c == '\\' || c < 0x20 || c > 0x7E) ? '_' : c;
    }
    dst[j] = '\0';
}

} // namespace

bool rfRunWifiScan(bool emit_json, int *out_count, int *out_max_rssi)
{
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, true);
    delay(50);

    const uint32_t t0 = millis();
    // Started without blocking, so that `stop` still puts the outputs into the safe state at once.
    // The radio finishes the scan in any case.
    int n = WIFI_SCAN_FAILED;
    if (WiFi.scanNetworks(true, false, false, 150) == WIFI_SCAN_RUNNING) {
        while ((WiFiGenericClass::getStatusBits() & WIFI_SCAN_DONE_BIT) == 0 && (millis() - t0) < 10000UL) {
            cliCheckAbort();
            delay(10);
        }
        if ((WiFiGenericClass::getStatusBits() & WIFI_SCAN_DONE_BIT) != 0) n = WiFi.scanComplete();
    }
    const uint32_t elapsed = millis() - t0;

    int max_rssi = -127;
    char top_buf[384] = "";
    size_t pos = 0;

    if (n > 0) {
        const int limit = (n < 5) ? n : 5;
        for (int i = 0; i < n; ++i) {
            const int rssi = WiFi.RSSI(i);
            if (i == 0 || rssi > max_rssi) max_rssi = rssi;
            if (i < limit && pos < sizeof(top_buf) - 72) {
                char ssid[34];
                sanitizeJsonStr(WiFi.SSID(i), ssid, sizeof(ssid));
                pos += static_cast<size_t>(snprintf(
                    top_buf + pos, sizeof(top_buf) - pos,
                    "%s{\"ssid\":\"%s\",\"ch\":%d,\"rssi\":%d}",
                    i ? "," : "", ssid, WiFi.channel(i), rssi));
            }
        }
    }
    WiFi.scanDelete();

    if (out_count) *out_count = n;
    if (out_max_rssi) *out_max_rssi = max_rssi;

    // At least one access point must be heard; n < 0 is a failed scan
    const bool ok = (n >= 1) && (max_rssi < 0) && !cliCheckAbort();
    if (emit_json) {
        emitJsonFmt("RF-01", ok ? "PASS" : "FAIL",
                    "\"ap_count\":%d,\"best_rssi_dbm\":%d,\"elapsed_ms\":%lu,\"top_aps\":[%s]",
                    n, max_rssi, static_cast<unsigned long>(elapsed), top_buf);
    }
    return ok;
}

void rfScanLoadBegin(RfScanLoad *load)
{
    *load = RfScanLoad();
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, true);
    delay(50);
    load->next_start_ms = millis();
}

bool rfScanRunning()
{
    return WiFi.scanComplete() == WIFI_SCAN_RUNNING;
}

bool rfScanLoadPoll(RfScanLoad *load)
{
    if (load->running) {
        const int n = WiFi.scanComplete();
        if (n == WIFI_SCAN_RUNNING) return true;
        if (n >= 0) load->completed++;
        else load->failed++;
        WiFi.scanDelete();
        load->running = false;
    }
    if (static_cast<int32_t>(millis() - load->next_start_ms) < 0) return false;
    load->next_start_ms = millis() + 500UL; // spacing of retries after a failed start
    if (WiFi.scanNetworks(true, false, false, 150) == WIFI_SCAN_RUNNING) load->running = true;
    else load->failed++;
    return load->running;
}

void rfScanLoadEnd(RfScanLoad *load)
{
    if (load->running) {
        const uint32_t t0 = millis();
        while (rfScanRunning() && (millis() - t0) < 4000UL) {
            cliCheckAbort(); // `stop` must not wait for the end of the scan
            delay(20);
        }
        if (WiFi.scanComplete() >= 0) load->completed++;
        else load->failed++;
        load->running = false;
    }
    WiFi.scanDelete();
    WiFi.mode(WIFI_OFF);
}

bool rfRunBleScan(int seconds, bool emit_json)
{
    if (seconds < 1) seconds = 3;
    if (seconds > 30) seconds = 30;

    ensureBleInit();
    BLEScan *scan = BLEDevice::getScan();
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);

    // The blocking start() returns a result set even when the scan did not start, so the
    // asynchronous form is used and both the start and the completion are checked.
    bleScanDone = false;
    const bool started = scan->start(static_cast<uint32_t>(seconds), onBleScanDone, false);
    const uint32_t t0 = millis();
    while (started && !bleScanDone && !cliCheckAbort() && (millis() - t0) < static_cast<uint32_t>(seconds) * 1000UL + 3000UL) {
        delay(10);
    }
    const bool completed = started && bleScanDone && !cliCheckAbort();
    if (started && !bleScanDone) scan->stop();

    BLEScanResults results = scan->getResults();
    const int count = results.getCount();
    int best_rssi = -127;
    for (int i = 0; i < count; ++i) {
        const int r = results.getDevice(i).getRSSI();
        if (i == 0 || r > best_rssi) best_rssi = r;
    }
    scan->clearResults();

    if (emit_json) {
        emitJsonFmt("RF-02", completed ? "PASS" : "FAIL",
                    "\"mode\":\"scan\",\"seconds\":%d,\"started\":%s,\"completed\":%s,\"devices\":%d,\"best_rssi_dbm\":%d",
                    seconds, started ? "true" : "false", completed ? "true" : "false", count, best_rssi);
    }
    return completed;
}

bool rfRunCoexist(int seconds)
{
    if (seconds < 3) seconds = 15;
    if (seconds > 120) seconds = 120;

    const bool bod_en = REG_GET_BIT(RTC_CNTL_BROWN_OUT_REG, RTC_CNTL_BROWN_OUT_ENA) != 0;
    const bool lora_here = loraIsPresent();
    ensureBleInit();
    BLEAdvertising *adv = BLEDevice::getAdvertising();
    BLEDevice::startAdvertising();
    WiFi.mode(WIFI_STA);

    int wifi_cycles = 0;
    int wifi_fails = 0;
    int total_aps = 0;
    int adc_reads = 0;
    int adc_errs = 0;
    int lora_runs = 0;
    int lora_fails = 0;
    bool aborted = false;

    const uint32_t end_ms = millis() + static_cast<uint32_t>(seconds) * 1000UL;
    while (static_cast<int32_t>(millis() - end_ms) < 0) {
        if (cliCheckAbort()) { aborted = true; break; }
        int aps = 0, best = -127;
        rfRunWifiScan(false, &aps, &best);
        if (aps >= 0) total_aps += aps;
        else wifi_fails++;
        wifi_cycles++;

        int16_t raw = 0;
        if (adsReadOnce(&raw, nullptr, nullptr)) adc_reads++;
        else adc_errs++;

        if (lora_here) {
            float avg = -200.0f, mx = -200.0f;
            if (loraRunRssi(1, &avg, &mx)) lora_runs++;
            else if (!cliCheckAbort()) lora_fails++;
        }
    }
    aborted = aborted || cliCheckAbort(); // `stop` during the last scan or RSSI measurement

    adv->stop();
    WiFi.mode(WIFI_OFF);

    const bool ok = !aborted && (adc_reads > 0) && (adc_errs == 0) && (wifi_fails == 0) && (!lora_here || lora_fails == 0);
    emitJsonFmt("RF-03", ok ? "PASS" : "FAIL",
                "\"seconds\":%d,\"aborted\":%s,\"bod_enabled\":%s,\"wifi_scans\":%d,\"wifi_scan_fails\":%d,\"total_aps\":%d,"
                "\"adc_reads\":%d,\"adc_errs\":%d,\"lora_present\":%s,\"lora_runs\":%d,\"lora_fails\":%d",
                seconds, aborted ? "true" : "false", bod_en ? "true" : "false", wifi_cycles, wifi_fails, total_aps,
                adc_reads, adc_errs, lora_here ? "true" : "false", lora_runs, lora_fails);
    return ok;
}

// RF-04: SoftAP + STA simultaneous mode (matches product config_portal.cpp fallback AP)
bool rfRunSoftApTest()
{
    WiFi.mode(WIFI_AP_STA);
    const bool ap_ok = WiFi.softAP("BM-REVA-PORTAL-TEST", nullptr, 6, 1);
    cliWait(250);
    const IPAddress ip = WiFi.softAPIP();
    int16_t raw = 0;
    float v_ain0 = 0.0f, v_bat = 0.0f;
    const bool adc_ok = adsReadOnce(&raw, &v_ain0, &v_bat);
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);

    const bool ip_ok = (ip[0] != 0);
    const bool ok = ap_ok && ip_ok && adc_ok && !cliCheckAbort();
    emitJsonFmt("RF-04", ok ? "PASS" : "FAIL",
                "\"ap_ok\":%s,\"ap_ip\":\"%u.%u.%u.%u\",\"adc_ok\":%s,\"v_bat\":%.4f",
                ap_ok ? "true" : "false", ip[0], ip[1], ip[2], ip[3],
                adc_ok ? "true" : "false", v_bat);
    return ok;
}
