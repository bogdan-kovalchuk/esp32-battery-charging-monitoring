#include "i2c_adc_tests.h"

#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <Wire.h>
#include <math.h>
#include <string.h>

#include "board_pins.h"
#include "cli.h"
#include "guard_logic.h"
#include "io_tests.h"
#include "json_number.h"
#include "json_out.h"
#include "lora_tests.h"
#include "noise_logic.h"
#include "rf_tests.h"
#include "scan_logic.h"
#include "stress_logic.h"
#include "sys_tests.h"

namespace {

bool wireReady = false;
float cachedCal = 1.0f;
bool calLoaded = false;

constexpr uint8_t REG_CONV   = 0x00;
constexpr uint8_t REG_CONFIG = 0x01;
// OS=1, MUX=100b (AIN0-GND), PGA=010b (+/-2.048V), MODE=1 (single-shot), DR=100b (128 SPS), COMP_QUE=11b
constexpr uint16_t ADS_CFG_START = 0xC583;

void loadCalOnce()
{
    if (calLoaded) return;
    Preferences prefs;
    if (prefs.begin("bm_cal", true)) {
        cachedCal = prefs.getFloat("factor", 1.0f);
        prefs.end();
    }
    cachedCal = guard::calFactorOrUnity(cachedCal);
    calLoaded = true;
}

bool adsWriteReg(uint8_t reg, uint16_t val)
{
    Wire.beginTransmission(board::ADS1115_ADDR);
    Wire.write(reg);
    Wire.write(static_cast<uint8_t>(val >> 8));
    Wire.write(static_cast<uint8_t>(val & 0xFF));
    return (Wire.endTransmission() == 0);
}

bool adsReadReg(uint8_t reg, uint16_t *out)
{
    Wire.beginTransmission(board::ADS1115_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom(board::ADS1115_ADDR, static_cast<uint8_t>(2)) != 2) return false;
    const uint8_t hi = Wire.read();
    const uint8_t lo = Wire.read();
    *out = (static_cast<uint16_t>(hi) << 8) | lo;
    return true;
}

} // namespace

void i2cMarkDirty()
{
    if (wireReady) {
        Wire.end();
        wireReady = false;
    }
}

float adsGetCalFactor()
{
    loadCalOnce();
    return cachedCal;
}

bool i2cInitAndRecover()
{
    Wire.end();
    // F7: 9-clock bus recovery in case SDA was held low across reset
    pinMode(board::PIN_I2C_SDA, INPUT);
    pinMode(board::PIN_I2C_SCL, OUTPUT_OPEN_DRAIN);
    digitalWrite(board::PIN_I2C_SCL, HIGH);
    delayMicroseconds(10);
    for (int i = 0; i < 9; ++i) {
        if (digitalRead(board::PIN_I2C_SDA) == HIGH) break;
        digitalWrite(board::PIN_I2C_SCL, LOW);
        delayMicroseconds(10);
        digitalWrite(board::PIN_I2C_SCL, HIGH);
        delayMicroseconds(10);
    }
    // STOP condition
    pinMode(board::PIN_I2C_SDA, OUTPUT_OPEN_DRAIN);
    digitalWrite(board::PIN_I2C_SDA, LOW);
    delayMicroseconds(10);
    digitalWrite(board::PIN_I2C_SCL, HIGH);
    delayMicroseconds(10);
    digitalWrite(board::PIN_I2C_SDA, HIGH);
    delayMicroseconds(10);
    pinMode(board::PIN_I2C_SDA, INPUT);
    pinMode(board::PIN_I2C_SCL, INPUT);

    const bool ok = Wire.begin(board::PIN_I2C_SDA, board::PIN_I2C_SCL, board::I2C_FREQ_HZ);
    Wire.setTimeOut(50);
    wireReady = ok;
    return ok;
}

bool i2cRunIdle()
{
    Wire.end();
    wireReady = false;
    pinMode(board::PIN_I2C_SDA, INPUT);
    pinMode(board::PIN_I2C_SCL, INPUT);
    delayMicroseconds(200);
    const int sda = digitalRead(board::PIN_I2C_SDA);
    const int scl = digitalRead(board::PIN_I2C_SCL);
    const bool ok = (sda == HIGH && scl == HIGH);
    emitJsonFmt("I2C-01", ok ? "PASS" : "FAIL",
                "\"stage\":\"idle\",\"sda\":%d,\"scl\":%d,\"expected\":\"1,1\"", sda, scl);
    return ok;
}

bool i2cRunRecover()
{
    const bool ok = i2cInitAndRecover();
    emitJsonFmt("I2C-01", ok ? "PASS" : "FAIL", "\"stage\":\"recover\",\"freq_hz\":%lu",
                static_cast<unsigned long>(board::I2C_FREQ_HZ));
    return ok;
}

bool i2cRunScan()
{
    if (!wireReady) i2cInitAndRecover();
    char addrs[128] = "";
    size_t pos = 0;
    scan::I2cScan scan;
    constexpr uint8_t FIRST_ADDR = 0x08;
    constexpr uint8_t LAST_ADDR = 0x77;

    for (uint8_t addr = FIRST_ADDR; addr <= LAST_ADDR && !scan.busBlocked(); ++addr) {
        if (cliCheckAbort()) { scan.aborted = true; break; }
        Wire.beginTransmission(addr);
        const uint8_t err = Wire.endTransmission();
        scan.onProbe(err, addr == board::ADS1115_ADDR);
        if (err == scan::WIRE_ACK) {
            if (pos < sizeof(addrs) - 10) {
                pos += static_cast<size_t>(snprintf(addrs + pos, sizeof(addrs) - pos,
                                                    "%s\"0x%02x\"", pos ? "," : "", addr));
            }
        }
    }

    const bool ok = scan.ok(LAST_ADDR - FIRST_ADDR + 1);
    emitJsonFmt("I2C-01", ok ? "PASS" : "FAIL",
                "\"stage\":\"scan\",\"freq_hz\":%lu,\"count\":%d,\"ads1115_0x48\":%s,\"addrs\":[%s],"
                "\"bus_blocked\":%s,\"aborted\":%s",
                static_cast<unsigned long>(board::I2C_FREQ_HZ), scan.found, scan.expected_found ? "true" : "false",
                addrs, scan.busBlocked() ? "true" : "false", scan.aborted ? "true" : "false");
    return ok;
}

namespace {

bool adsConvertOnce(int16_t *out_raw)
{
    if (!wireReady) {
        if (!i2cInitAndRecover()) return false;
    }
    if (!adsWriteReg(REG_CONFIG, ADS_CFG_START)) return false;

    const uint32_t t0 = millis();
    uint16_t cfg = 0;
    bool done = false;
    while ((millis() - t0) < 25UL) {
        delay(2);
        if (!adsReadReg(REG_CONFIG, &cfg)) return false;
        if ((cfg & 0x8000U) != 0) {
            done = true;
            break;
        }
    }
    if (!done) return false;

    uint16_t raw_u = 0;
    if (!adsReadReg(REG_CONV, &raw_u)) return false;
    *out_raw = static_cast<int16_t>(raw_u);
    return true;
}

} // namespace

bool adsReadOnce(int16_t *out_raw, float *out_v_ain0, float *out_v_bat)
{
    int16_t raw = 0;
    const bool ok = adsConvertOnce(&raw);
    const float v_ain0 = static_cast<float>(raw) * board::ADS1115_LSB_V;
    const float v_bat = v_ain0 * board::DIVIDER_RATIO * adsGetCalFactor();

    ioGaugeOnReading(ok, v_ain0 * board::DIVIDER_RATIO, adsGetCalFactor());
    if (!ok) return false;

    if (out_raw) *out_raw = raw;
    if (out_v_ain0) *out_v_ain0 = v_ain0;
    if (out_v_bat) *out_v_bat = v_bat;
    return true;
}

bool adsRunRead(int samples)
{
    if (samples < 1) samples = 10;
    if (samples > 200) samples = 200;

    double sum_raw = 0.0;
    int16_t min_raw = 32767;
    int16_t max_raw = -32768;
    int errs = 0;

    for (int i = 0; i < samples; ++i) {
        if (cliCheckAbort()) {
            emitJsonFmt("ADC-01", "FAIL", "\"aborted\":true,\"samples\":%d", i);
            return false;
        }
        int16_t raw = 0;
        if (!adsReadOnce(&raw, nullptr, nullptr)) {
            errs++;
            continue;
        }
        sum_raw += raw;
        if (raw < min_raw) min_raw = raw;
        if (raw > max_raw) max_raw = raw;
    }

    const int good = samples - errs;
    if (good <= 0) {
        emitJsonFmt("ADC-01", "FAIL", "\"samples\":%d,\"errors\":%d,\"error\":\"no valid reads\"", samples, errs);
        return false;
    }

    const double mean_raw = sum_raw / static_cast<double>(good);
    const double v_ain0 = mean_raw * board::ADS1115_LSB_V;
    const double v_bat_uncal = v_ain0 * board::DIVIDER_RATIO;
    const double cal = adsGetCalFactor();
    const double v_bat = v_bat_uncal * cal;
    // Plausible operating range: 4.5 V to 35 V (non-saturated, divider intact)
    const bool ok = (errs == 0) && (mean_raw > 1000.0) && (mean_raw < 32000.0) && (v_bat > 4.5) && (v_bat < 35.0);

    emitJsonFmt("ADC-01", ok ? "PASS" : "FAIL",
                "\"samples\":%d,\"errors\":%d,\"mean_raw\":%.2f,\"min_raw\":%d,\"max_raw\":%d,"
                "\"v_ain0\":%.5f,\"v_bat_uncal\":%.4f,\"cal_factor\":%.5f,\"v_bat\":%.4f",
                samples, errs, mean_raw, static_cast<int>(min_raw), static_cast<int>(max_raw),
                v_ain0, v_bat_uncal, cal, v_bat);
    return ok;
}

bool adsRunNoise(int samples, const char *load_token)
{
    const bool with_load = (load_token != nullptr);
    if (with_load && strcmp(load_token, "LOAD") != 0) {
        emitJson("ADC-02", "FAIL", "\"error\":\"use ads_noise <n> or ads_noise <n> LOAD\"");
        return false;
    }
    if (samples < noise::MIN_SAMPLES) samples = 100;
    if (samples > 300) samples = 300;

    SysLoad load;
    noise::Run run = {samples, 0, 0, 0.0, false, true};
    if (with_load) run.load_ok = sysLoadBegin(&load);

    static int16_t buf[300];
    const uint32_t t0 = millis();
    while (run.load_ok && run.good + run.errors < samples && (millis() - t0) < 30000UL) {
        if (cliCheckAbort()) { run.aborted = true; break; }
        const bool scanning_before = with_load && rfScanLoadPoll(&load.scan);
        int16_t raw = 0;
        if (!adsReadOnce(&raw, nullptr, nullptr)) {
            run.errors++;
        } else if (noise::sampleCounts(with_load, scanning_before, with_load && rfScanRunning())) {
            buf[run.good++] = raw;
        }
    }
    if (with_load) run.load_ok = sysLoadEnd(&load) && load.scan.completed > 0 && load.scan.failed == 0;
    run.aborted = run.aborted || cliCheckAbort(); // `stop` during the last scan

    const noise::Stats stats = noise::statsOf(buf, run.good);
    run.rms_lsb = stats.rms_lsb;
    const double rms_mv_bat = stats.rms_lsb * board::ADS1115_LSB_V * board::DIVIDER_RATIO * 1000.0;
    const bool ok = noise::runOk(run);

    emitJsonFmt("ADC-02", ok ? "PASS" : "FAIL",
                "\"load\":%s,\"load_ok\":%s,\"aborted\":%s,\"samples\":%d,\"errors\":%d,\"mean_raw\":%.2f,"
                "\"rms_lsb\":%.3f,\"p2p_lsb\":%d,\"rms_mv_bat\":%.3f,\"limit_rms_lsb\":%.1f",
                with_load ? "true" : "false", run.load_ok ? "true" : "false", run.aborted ? "true" : "false",
                run.good, run.errors, stats.mean, stats.rms_lsb, stats.p2p_lsb, rms_mv_bat, noise::LIMIT_RMS_LSB);
    return ok;
}

bool adsRunCal(float v_dmm)
{
    if (!guard::dmmReadingValid(v_dmm)) {
        emitJsonFmt("ADC-03", "FAIL", "\"error\":\"v_dmm out of 4.5..35 V\",\"v_dmm\":%s", JsonNumber(v_dmm, 4).text);
        return false;
    }
    double sum_raw = 0.0;
    int good = 0;
    for (int i = 0; i < 20; ++i) {
        int16_t raw = 0;
        if (adsReadOnce(&raw, nullptr, nullptr)) {
            sum_raw += raw;
            good++;
        }
    }
    if (good < 10 || sum_raw <= 0.0) {
        emitJson("ADC-03", "FAIL", "\"error\":\"ads read failed during calibration\"");
        return false;
    }
    const double mean_raw = sum_raw / good;
    const double v_uncal = mean_raw * board::ADS1115_LSB_V * board::DIVIDER_RATIO;
    const float factor = static_cast<float>(v_dmm / v_uncal);
    const bool plausible = guard::calFactorValid(factor);

    // A rejected factor is neither stored nor used: the previous calibration stays active.
    Preferences prefs;
    bool saved = false;
    if (plausible && prefs.begin("bm_cal", false)) {
        saved = (prefs.putFloat("factor", factor) > 0);
        prefs.end();
    }
    if (saved) {
        cachedCal = factor;
        calLoaded = true;
    }

    emitJsonFmt("ADC-03", (plausible && saved) ? "PASS" : "FAIL",
                "\"v_dmm\":%.4f,\"v_uncal\":%.4f,\"cal_factor\":%.5f,\"saved\":%s,\"active_factor\":%.5f,"
                "\"expected_range\":\"0.985..1.015\"",
                v_dmm, v_uncal, factor, saved ? "true" : "false", adsGetCalFactor());
    return plausible && saved;
}

bool i2cRunStress(int seconds, const char *tx_token)
{
    const bool with_tx = (tx_token != nullptr);
    if (with_tx && strcmp(tx_token, "ANTENNA_FITTED") != 0) {
        emitJson("I2C-03", "FAIL", "\"error\":\"refused: pass ANTENNA_FITTED token\"");
        return false;
    }
    // At 1 % duty cycle a shorter run gives too few readings during a packet
    if (with_tx) seconds = (seconds <= 0) ? 120 : ((seconds < 60) ? 60 : seconds);
    else if (seconds < 5) seconds = 15;
    if (seconds > 120) seconds = 120;

    LoraTxLoad tx;
    if (with_tx && !loraTxLoadBegin(&tx, "I2C-03")) return false; // record already printed

    RfScanLoad scan;
    rfScanLoadBegin(&scan);
    const uint32_t end_ms = millis() + static_cast<uint32_t>(seconds) * 1000UL;
    stress::I2cRun run = {};
    int reads = 0;
    int reads_on_air = 0;

    while (static_cast<int32_t>(millis() - end_ms) < 0) {
        if (cliCheckAbort()) { run.aborted = true; break; }
        const bool scanning_before = rfScanLoadPoll(&scan);
        const bool on_air_before = with_tx && loraTxLoadPoll(&tx);
        if (adsReadOnce(nullptr, nullptr, nullptr)) {
            reads++;
            // Counts only when the same scan, and the same packet, covered the whole conversion
            const bool on_air = on_air_before && loraTxLoadOnAir(tx);
            if (scanning_before && rfScanRunning()) {
                run.reads_in_scan++;
                if (on_air) reads_on_air++;
            }
        } else {
            run.errors++;
        }
    }

    if (with_tx) loraTxLoadEnd(&tx);
    rfScanLoadEnd(&scan);
    run.aborted = run.aborted || cliCheckAbort(); // `stop` during the last scan
    run.scans_completed = scan.completed;
    run.scans_failed = scan.failed;
    bool ok = stress::i2cRunOk(run);

    char tx_buf[256] = "";
    if (with_tx) {
        const stress::TxRun tx_run = {tx.packets, tx.failed, reads_on_air, tx.air_ms, tx.elapsed_ms};
        ok = ok && stress::txRunOk(tx_run);
        snprintf(tx_buf, sizeof(tx_buf),
                 ",\"reads_on_air\":%d,\"min_reads_on_air\":%d,\"lora_packets\":%d,\"lora_tx_fails\":%d,"
                 "\"lora_toa_ms\":%lu,\"lora_duty_pct\":%.2f",
                 reads_on_air, stress::MIN_READS_ON_AIR, tx.packets, tx.failed,
                 static_cast<unsigned long>(tx.toa_ms),
                 tx.elapsed_ms > 0 ? 100.0 * tx.air_ms / tx.elapsed_ms : 0.0);
    }
    emitJsonFmt(with_tx ? "I2C-03" : "I2C-02", ok ? "PASS" : "FAIL",
                "\"seconds\":%d,\"aborted\":%s,\"reads\":%d,\"reads_in_scan\":%d,\"min_reads_in_scan\":%d,"
                "\"errors\":%d,\"wifi_scans\":%d,\"wifi_scan_fails\":%d%s",
                seconds, run.aborted ? "true" : "false", reads, run.reads_in_scan, stress::MIN_READS_IN_SCAN,
                run.errors, scan.completed, scan.failed, tx_buf);
    return ok;
}

namespace {

bool adsConvertWithConfig(uint16_t cfg_word, uint32_t timeout_ms, int16_t *out_raw)
{
    if (!wireReady && !i2cInitAndRecover()) return false;
    if (!adsWriteReg(REG_CONFIG, cfg_word)) return false;
    const uint32_t t0 = millis();
    uint16_t cfg = 0;
    while ((millis() - t0) < timeout_ms) {
        delay(2);
        if (!adsReadReg(REG_CONFIG, &cfg)) return false;
        if ((cfg & 0x8000U) != 0) {
            uint16_t raw_u = 0;
            if (!adsReadReg(REG_CONV, &raw_u)) return false;
            *out_raw = static_cast<int16_t>(raw_u);
            return true;
        }
    }
    return false;
}

// One conversion with another range or data rate; like every reading it rechecks an active gauge.
bool adsReadWithConfig(uint16_t cfg_word, uint32_t timeout_ms, float lsb_v, int16_t *out_raw)
{
    const bool ok = adsConvertWithConfig(cfg_word, timeout_ms, out_raw);
    ioGaugeOnReading(ok, static_cast<float>(*out_raw) * lsb_v * board::DIVIDER_RATIO, adsGetCalFactor());
    return ok;
}

const char *classifyBatteryNominal(float v_bat)
{
    if (v_bat >= 4.5f && v_bat < 8.5f) return "6V";
    if (v_bat >= 8.5f && v_bat < 17.5f) return "12V";
    if (v_bat >= 17.5f && v_bat <= 32.0f) return "24V";
    if (v_bat > 32.0f) return "OVER_32V";
    return "UNDER_4.5V";
}

bool sampleBatchStats(int n, double *out_mean_v, double *out_rms_lsb, int *out_errs)
{
    static int16_t buf[100];
    if (n > 100) n = 100;
    int good = 0, errs = 0;
    for (int i = 0; i < n && !cliCheckAbort(); ++i) {
        int16_t raw = 0;
        if (adsReadOnce(&raw, nullptr, nullptr)) buf[good++] = raw;
        else errs++;
    }
    if (out_errs) *out_errs = errs;
    if (good < 5 || cliCheckAbort()) return false;
    const noise::Stats stats = noise::statsOf(buf, good);
    *out_rms_lsb = stats.rms_lsb;
    *out_mean_v = stats.mean * board::ADS1115_LSB_V * board::DIVIDER_RATIO * adsGetCalFactor();
    return true;
}

} // namespace

// ADC-06: ADS1115 full self-consistency diagnostic (threshold regs, PGA +/-4.096V vs +/-2.048V linearity,
// DR 8/128/860 SPS, nominal 6/12/24V bin classification per F3)
bool adsRunDiag()
{
    if (!wireReady && !i2cInitAndRecover()) {
        emitJson("ADC-06", "FAIL", "\"error\":\"i2c init failed\"");
        return false;
    }
    uint16_t lo_th = 0, hi_th = 0;
    const bool reg_ok = adsReadReg(0x02, &lo_th) && adsReadReg(0x03, &hi_th) &&
                        (lo_th == 0x8000U) && (hi_th == 0x7FFFU);

    // PGA +/-2.048V (010b, 62.5 uV/LSB) @ 128 SPS
    int16_t r_2v = 0, r_4v = 0, r_8sps = 0, r_860sps = 0;
    const bool ok_2v     = adsReadWithConfig(0xC583, 30, 62.5e-6f, &r_2v);
    // PGA +/-4.096V (001b, 125.0 uV/LSB) @ 128 SPS
    const bool ok_4v     = adsReadWithConfig(0xC383, 30, 125.0e-6f, &r_4v);
    // PGA +/-2.048V @ 8 SPS (DR=000b) -> ~125 ms conversion
    const bool ok_8sps   = adsReadWithConfig(0xC503, 200, 62.5e-6f, &r_8sps);
    // PGA +/-2.048V @ 860 SPS (DR=111b) -> average 16 samples so PSU ripple doesn't flake
    int32_t sum_860 = 0;
    int good_860 = 0;
    for (int i = 0; i < 16; ++i) {
        int16_t s = 0;
        if (adsReadWithConfig(0xC5E3, 25, 62.5e-6f, &s)) { sum_860 += s; good_860++; }
    }
    const bool ok_860sps = (good_860 == 16);
    r_860sps = ok_860sps ? static_cast<int16_t>(sum_860 / 16) : 0;

    const float v_2v     = static_cast<float>(r_2v) * 62.5e-6f * board::DIVIDER_RATIO * adsGetCalFactor();
    const float v_4v     = static_cast<float>(r_4v) * 125.0e-6f * board::DIVIDER_RATIO * adsGetCalFactor();
    const float v_8sps   = static_cast<float>(r_8sps) * 62.5e-6f * board::DIVIDER_RATIO * adsGetCalFactor();
    const float v_860sps = static_cast<float>(r_860sps) * 62.5e-6f * board::DIVIDER_RATIO * adsGetCalFactor();
    const float pga_diff_pct = (v_2v > 1.0f) ? (fabsf(v_4v - v_2v) / v_2v * 100.0f) : 99.0f;
    const float dr_diff_pct  = (v_2v > 1.0f) ? (fabsf(v_860sps - v_8sps) / v_2v * 100.0f) : 99.0f;

    const bool ok = reg_ok && ok_2v && ok_4v && ok_8sps && ok_860sps &&
                    (pga_diff_pct <= 0.30f) && (dr_diff_pct <= 0.30f);

    emitJsonFmt("ADC-06", ok ? "PASS" : "FAIL",
                "\"thresh_ok\":%s,\"lo_th\":\"0x%04x\",\"hi_th\":\"0x%04x\","
                "\"v_pga2v\":%.4f,\"v_pga4v\":%.4f,\"pga_diff_pct\":%.3f,"
                "\"v_8sps\":%.4f,\"v_860sps\":%.4f,\"dr_diff_pct\":%.3f,"
                "\"nominal_bin\":\"%s\",\"gauge_lockout\":%s",
                reg_ok ? "true" : "false", lo_th, hi_th,
                v_2v, v_4v, pga_diff_pct,
                v_8sps, v_860sps, dr_diff_pct,
                classifyBatteryNominal(v_2v),
                (v_2v > board::GAUGE_LOCKOUT_V) ? "true" : "false");
    return ok;
}

// ADC-05: Compare ADS1115 mean & noise with Wi-Fi OFF vs Wi-Fi AP+STA active (product firmware load)
bool adsRunWifiDelta()
{
    WiFi.mode(WIFI_OFF);
    cliWait(150);
    double v_idle = 0.0, rms_idle = 0.0;
    int err_idle = 0;
    const bool ok_idle = sampleBatchStats(50, &v_idle, &rms_idle, &err_idle);
    if (cliCheckAbort()) {
        emitJson("ADC-05", "FAIL", "\"aborted\":true");
        return false;
    }

    WiFi.mode(WIFI_AP_STA);
    const bool ap_ok = WiFi.softAP("BM-REVA-TEST", nullptr, 6, 1); // hidden test AP
    // Start async STA scan so ADS1115 samples DURING active SoftAP + STA scanning
    const bool scan_started = cliWait(200) && (WiFi.scanNetworks(true, false, false, 150) == WIFI_SCAN_RUNNING);

    double v_wifi = 0.0, rms_wifi = 0.0;
    int err_wifi = 0;
    const bool ok_wifi = sampleBatchStats(50, &v_wifi, &rms_wifi, &err_wifi);

    const bool scan_covered = scan_started && rfScanRunning(); // still running after the last sample

    // Wait briefly if scan still running, then clean up
    const uint32_t w0 = millis();
    while (!cliCheckAbort() && WiFi.scanComplete() == WIFI_SCAN_RUNNING && (millis() - w0) < 3000UL) {
        delay(20);
    }
    const bool rf_ok = ap_ok && scan_covered && (WiFi.scanComplete() >= 0);
    WiFi.scanDelete();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_OFF);

    const double delta_mv = (v_wifi - v_idle) * 1000.0;
    const noise::WifiDelta run = {cliCheckAbort(), rf_ok, ok_idle && ok_wifi, err_idle + err_wifi, delta_mv, rms_wifi};
    const bool ok = noise::wifiDeltaOk(run);
    emitJsonFmt("ADC-05", ok ? "PASS" : "FAIL",
                "\"v_idle\":%.4f,\"rms_idle_lsb\":%.3f,\"v_wifi\":%.4f,\"rms_wifi_lsb\":%.3f,"
                "\"delta_mv\":%.2f,\"err_idle\":%d,\"err_wifi\":%d,\"ap_and_scan_active\":%s,\"aborted\":%s",
                v_idle, rms_idle, v_wifi, rms_wifi, delta_mv, err_idle, err_wifi, rf_ok ? "true" : "false",
                run.aborted ? "true" : "false");
    return ok;
}

// GAUGE-05: Unattended check that asserting GAUGE_EN (Q503/Q501) does not disturb ADS1115 or I2C (F6 safe)
bool adsRunGaugeCrossCheck(bool *out_skipped)
{
    if (out_skipped) *out_skipped = false;
    double v_before = 0.0, rms_before = 0.0;
    int err_before = 0;
    if (!sampleBatchStats(20, &v_before, &rms_before, &err_before) || err_before > 0) {
        emitJson("GAUGE-05", "FAIL", "\"error\":\"pre-read failed\"");
        return false;
    }
    // The mean above does not decide: ioGaugeOn() takes a new reading and applies the lockout to it
    float v_uncal = 0.0f;
    const guard::Arm arm = ioGaugeOn(&v_uncal);
    if (arm == guard::Arm::LOCKED_OUT) {
        if (out_skipped) *out_skipped = true;
        emitJsonFmt("GAUGE-05", "INFO", "\"skipped\":true,\"v_bat\":%.3f,\"reason\":\"F6 >30V lockout\"",
                    v_uncal * adsGetCalFactor());
        return true;
    }
    if (arm != guard::Arm::ON) {
        emitJsonFmt("GAUGE-05", "FAIL", "\"v_bat\":%.3f,\"error\":\"%s\"", v_uncal * adsGetCalFactor(),
                    arm == guard::Arm::NO_TIMER ? "cut-off timer not available" : "no valid supply reading");
        return false;
    }
    cliWait(100);

    double v_on = 0.0, rms_on = 0.0;
    int err_on = 0;
    const bool ok_on = sampleBatchStats(20, &v_on, &rms_on, &err_on);

    const bool stayed_on = (digitalRead(board::PIN_GAUGE_EN) == HIGH);
    ioGaugeOff();
    delay(50);

    double v_after = 0.0, rms_after = 0.0;
    int err_after = 0;
    const bool ok_after = sampleBatchStats(20, &v_after, &rms_after, &err_after);

    const double delta_on_mv = (v_on - v_before) * 1000.0;
    const double delta_after_mv = (v_after - v_before) * 1000.0;
    const bool ok = stayed_on && ok_on && ok_after && (err_on == 0) && (err_after == 0) &&
                    (fabs(delta_on_mv) <= 20.0) && (fabs(delta_after_mv) <= 20.0);

    emitJsonFmt("GAUGE-05", ok ? "PASS" : "FAIL",
                "\"v_before\":%.4f,\"v_on\":%.4f,\"v_after\":%.4f,"
                "\"delta_on_mv\":%.2f,\"delta_after_mv\":%.2f,\"rms_on_lsb\":%.3f",
                v_before, v_on, v_after, delta_on_mv, delta_after_mv, rms_on);
    return ok;
}
