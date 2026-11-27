#include "cli.h"

#include <Arduino.h>
#include <stdlib.h>
#include <string.h>

#include <functional>

#include "cli_line.h"
#include "i2c_adc_tests.h"
#include "io_tests.h"
#include "json_out.h"
#include "lora_tests.h"
#include "rf_tests.h"
#include "sys_tests.h"

namespace {

cli::LineReader input;
bool stopSeen = false; // `stop` arrived during the running command

void stopNow()
{
    ioForceSafeState();
    emitJson("STOP", "INFO", "\"ok\":true");
}

void printHelp()
{
    emitJson("HELP", "INFO",
             "\"commands\":[\"help\",\"info\",\"all_auto [U401_ABSENT] [J503_OPEN]\",\"all_ext\",\"stop\","
             "\"led [status|alert|both] [on|off|blink]\","
             "\"gauge <on|off|pulse>\",\"btn_read\",\"btn_watch [s]\","
             "\"i2c_idle\",\"i2c_recover\",\"i2c_scan\",\"i2c_stress [s]\",\"i2c_stress <s> ANTENNA_FITTED\","
             "\"ads_read [n]\",\"ads_noise [n]\",\"ads_noise <n> LOAD\",\"ads_cal <v_dmm>\",\"ads_diag\",\"ads_wifi_delta\",\"ads_gauge_check\","
             "\"gpio_idle\",\"gpio_matrix [U401_ABSENT] [J503_OPEN]\",\"odtest <pin>\",\"pinprobe <pin>\",\"pinprobe 38 J503_OPEN\","
             "\"cores\",\"temp\",\"wdt_check\",\"bod_info\",\"flash_test\",\"sys_crypto\",\"sw_reset\","
             "\"wifi_scan\",\"ble_scan [s]\",\"ap_test\",\"coexist [s]\","
             "\"load [s]\",\"sleep [s]\",\"sleep_btn [s]\",\"long [min]\","
             "\"lora_id\",\"lora_reset_test\",\"lora_cad\",\"lora_rssi [s]\",\"lora_rssi <s> WIFI_LOAD\",\"lora_sweep\",\"lora_tx_low ANTENNA_FITTED\"]");
}

// Confirmation tokens may follow the command in any order.
bool hasToken(char *const *tokens, int ntok, const char *wanted)
{
    for (int i = 1; i < ntok; ++i) {
        if (strcmp(tokens[i], wanted) == 0) return true;
    }
    return false;
}

// Runs the checks of a suite in order; after `stop` the remaining ones are not started.
struct SuiteRun {
    int pass = 0;
    int fail = 0;

    void check(const std::function<bool()> &fn)
    {
        if (cliCheckAbort()) return;
        if (fn()) pass++;
        else fail++;
    }
};

void runAllAuto(bool u401_absent_confirmed, bool j503_open_confirmed)
{
    SuiteRun run;
    int info = 0;

    sysRunInfo();
    run.check(sysRunStrappingAndResetCheck);
    run.check(sysRunCores);
    run.check(sysRunTemp);
    run.check(sysRunWdtCheck);
    run.check(sysRunBodInfo);
    run.check(sysRunFlashTest); info++; // MEM-02 INFO
    run.check(sysRunCryptoHeapCheck);

    if (!cliCheckAbort()) ioRunLed("both", "blink", false);
    info++; // LED visual INFO
    run.check(ioRunBtnRead);
    run.check(gpioRunIdle);
    run.check([&] { return gpioRunMatrix(u401_absent_confirmed, j503_open_confirmed); });
    run.check([] { return gpioRunOdTest(8); });
    run.check([] { return gpioRunOdTest(9); });

    run.check(i2cRunIdle);
    run.check(i2cRunRecover);
    run.check(i2cRunScan);
    run.check([] { return adsRunRead(10); });
    run.check([] { return adsRunNoise(100); });
    run.check(adsRunDiag);

    // LoRa: PASS if U401 present, INFO if U401 not fitted yet
    if (!cliCheckAbort() && loraRunId(false)) {
        run.pass++;
        run.check(loraRunResetTest);
        run.check(loraRunCad);
    } else {
        info++;
    }

    run.check([] { return rfRunWifiScan(true); });
    run.check([] { return rfRunBleScan(3, true); });

    ioForceSafeState();
    const bool aborted = cliCheckAbort();
    emitJsonFmt("SUMMARY", (run.fail == 0 && !aborted) ? "PASS" : "FAIL",
                "\"pass\":%d,\"fail\":%d,\"info\":%d,\"aborted\":%s", run.pass, run.fail, info,
                aborted ? "true" : "false");
}

void runAllExt()
{
    SuiteRun run;
    int skip = 0;

    run.check(adsRunDiag);
    run.check(adsRunWifiDelta);
    if (!cliCheckAbort()) {
        bool gauge_skipped = false;
        const bool gauge_ok = adsRunGaugeCrossCheck(&gauge_skipped);
        if (gauge_skipped) skip++;
        else if (gauge_ok) run.pass++;
        else run.fail++;
    }
    run.check(rfRunSoftApTest);
    run.check(sysRunCryptoHeapCheck);
    run.check([] { return i2cRunStress(15); });
    run.check([] { return sysRunLoad(20); });

    ioForceSafeState();
    const bool aborted = cliCheckAbort();
    // A skipped check is not a pass: the suite is then incomplete (INFO)
    emitJsonFmt("EXT_SUMMARY", (run.fail > 0 || aborted) ? "FAIL" : ((skip > 0) ? "INFO" : "PASS"),
                "\"pass\":%d,\"fail\":%d,\"skip\":%d,\"aborted\":%s", run.pass, run.fail, skip,
                aborted ? "true" : "false");
}

void dispatchLine(char *line)
{
    char *tokens[6] = {nullptr};
    int ntok = 0;
    char *p = strtok(line, " \t\r\n");
    while (p && ntok < 6) {
        tokens[ntok++] = p;
        p = strtok(nullptr, " \t\r\n");
    }
    if (ntok == 0) return;

    const char *cmd = tokens[0];
    const bool u401_absent = hasToken(tokens, ntok, "U401_ABSENT");
    const bool j503_open = hasToken(tokens, ntok, "J503_OPEN");
    if (strcmp(cmd, "help") == 0)            { printHelp(); return; }
    if (strcmp(cmd, "info") == 0)            { sysRunInfo(); return; }
    if (strcmp(cmd, "all_auto") == 0)        { runAllAuto(u401_absent, j503_open); return; }
    if (strcmp(cmd, "all_ext") == 0)         { runAllExt(); return; }

    if (strcmp(cmd, "led") == 0) {
        if (ntok == 1) { ioRunLed("both", "blink", true); return; }
        if (ntok == 2) {
            // Shorthand: "led blink", "led on", "led off"
            if (strcmp(tokens[1], "on") == 0 || strcmp(tokens[1], "off") == 0 || strcmp(tokens[1], "blink") == 0) {
                ioRunLed("both", tokens[1], true);
            } else {
                ioRunLed(tokens[1], "blink", true);
            }
            return;
        }
        ioRunLed(tokens[1], tokens[2], true);
        return;
    }

    if (strcmp(cmd, "gauge") == 0)           { ioRunGauge(ntok >= 2 ? tokens[1] : "off"); return; }
    if (strcmp(cmd, "btn_read") == 0)        { ioRunBtnRead(); return; }
    if (strcmp(cmd, "btn_watch") == 0)       { ioRunBtnWatch(ntok >= 2 ? atoi(tokens[1]) : 15); return; }

    if (strcmp(cmd, "gpio_idle") == 0)       { gpioRunIdle(); return; }
    if (strcmp(cmd, "gpio_matrix") == 0)     { gpioRunMatrix(u401_absent, j503_open); return; }
    if (strcmp(cmd, "pinprobe") == 0)        { gpioRunProbe(ntok >= 2 ? atoi(tokens[1]) : -1, j503_open); return; }
    if (strcmp(cmd, "odtest") == 0)          { gpioRunOdTest(ntok >= 2 ? atoi(tokens[1]) : -1); return; }

    if (strcmp(cmd, "i2c_idle") == 0)        { i2cRunIdle(); return; }
    if (strcmp(cmd, "i2c_recover") == 0)     { i2cRunRecover(); return; }
    if (strcmp(cmd, "i2c_scan") == 0)        { i2cRunScan(); return; }
    if (strcmp(cmd, "i2c_stress") == 0)      { i2cRunStress(ntok >= 2 ? atoi(tokens[1]) : 0, tokens[2]); return; }

    if (strcmp(cmd, "ads_read") == 0)        { adsRunRead(ntok >= 2 ? atoi(tokens[1]) : 10); return; }
    if (strcmp(cmd, "ads_noise") == 0)       { adsRunNoise(ntok >= 2 ? atoi(tokens[1]) : 100, tokens[2]); return; }
    if (strcmp(cmd, "ads_cal") == 0)         { adsRunCal(ntok >= 2 ? static_cast<float>(atof(tokens[1])) : 0.0f); return; }
    if (strcmp(cmd, "ads_diag") == 0)        { adsRunDiag(); return; }
    if (strcmp(cmd, "ads_wifi_delta") == 0)  { adsRunWifiDelta(); return; }
    if (strcmp(cmd, "ads_gauge_check") == 0) { adsRunGaugeCrossCheck(); return; }

    if (strcmp(cmd, "cores") == 0)           { sysRunCores(); return; }
    if (strcmp(cmd, "temp") == 0)            { sysRunTemp(); return; }
    if (strcmp(cmd, "wdt_check") == 0)       { sysRunWdtCheck(); return; }
    if (strcmp(cmd, "bod_info") == 0)        { sysRunBodInfo(); return; }
    if (strcmp(cmd, "flash_test") == 0)      { sysRunFlashTest(); return; }
    if (strcmp(cmd, "sys_crypto") == 0)      { sysRunCryptoHeapCheck(); return; }
    if (strcmp(cmd, "sw_reset") == 0)        { sysRunSwReset(); return; }

    if (strcmp(cmd, "wifi_scan") == 0)       { rfRunWifiScan(true); return; }
    if (strcmp(cmd, "ble_scan") == 0)        { rfRunBleScan(ntok >= 2 ? atoi(tokens[1]) : 5, true); return; }
    if (strcmp(cmd, "ap_test") == 0)         { rfRunSoftApTest(); return; }
    if (strcmp(cmd, "coexist") == 0)         { rfRunCoexist(ntok >= 2 ? atoi(tokens[1]) : 30); return; }

    if (strcmp(cmd, "load") == 0)            { sysRunLoad(ntok >= 2 ? atoi(tokens[1]) : 30); return; }
    if (strcmp(cmd, "sleep") == 0)           { sysRunSleep(ntok >= 2 ? atoi(tokens[1]) : 60, false); return; }
    if (strcmp(cmd, "sleep_btn") == 0)       { sysRunSleep(ntok >= 2 ? atoi(tokens[1]) : 60, true); return; }
    if (strcmp(cmd, "long") == 0)            { sysRunLong(ntok >= 2 ? atoi(tokens[1]) : 10); return; }

    if (strcmp(cmd, "lora_id") == 0)         { loraRunId(false); return; }
    if (strcmp(cmd, "lora_reset_test") == 0) { loraRunResetTest(); return; }
    if (strcmp(cmd, "lora_cad") == 0)        { loraRunCad(); return; }
    if (strcmp(cmd, "lora_rssi") == 0) {
        const bool wifi_load = tokens[2] != nullptr && strcmp(tokens[2], "WIFI_LOAD") == 0;
        loraRunRssi(ntok >= 2 ? atoi(tokens[1]) : 10, nullptr, nullptr, wifi_load);
        return;
    }
    if (strcmp(cmd, "lora_sweep") == 0)      { loraRunSweep(); return; }
    if (strcmp(cmd, "lora_tx_low") == 0)     { loraRunTxLow(ntok >= 2 ? tokens[1] : nullptr); return; }

    // Keep the echoed command a valid JSON string
    for (char *c = tokens[0]; *c != '\0'; ++c) {
        if (*c == '"' || *c == '\\' || *c < 0x20 || *c > 0x7E) *c = '_';
    }
    emitJsonFmt("CLI", "FAIL", "\"error\":\"unknown command\",\"cmd\":\"%s\"", cmd);
}

} // namespace

void cliInit()
{
    input.reset();
}

void cliPoll()
{
    while (Serial.available() > 0) {
        const int ch = Serial.read();
        if (ch < 0) break;
        switch (input.feed(static_cast<char>(ch))) {
            case cli::Input::STOP:
                stopNow();
                break;
            case cli::Input::LINE: {
                static char line[192];
                strlcpy(line, input.line(), sizeof(line)); // the reader is used again by cliCheckAbort()
                stopSeen = false;
                dispatchLine(line);
                stopSeen = false;
                break;
            }
            default:
                break;
        }
    }
}

bool cliCheckAbort()
{
    while (!stopSeen && Serial.available() > 0) {
        const int ch = Serial.read();
        if (ch < 0) break;
        // Any other line that arrives during a running command is discarded
        if (input.feed(static_cast<char>(ch)) == cli::Input::STOP) {
            stopSeen = true;
            stopNow();
        }
    }
    return stopSeen;
}

bool cliWait(uint32_t ms)
{
    const uint32_t t0 = millis();
    while (!cliCheckAbort()) {
        if (millis() - t0 >= ms) return true;
        delay(1);
    }
    return false;
}
