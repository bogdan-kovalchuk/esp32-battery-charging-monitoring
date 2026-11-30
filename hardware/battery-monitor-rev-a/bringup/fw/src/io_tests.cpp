#include "io_tests.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_timer.h>
#include <string.h>

#include "board_pins.h"
#include "cli.h"
#include "gauge_window.h"
#include "guard_logic.h"
#include "i2c_adc_tests.h"
#include "json_out.h"
#include "lora_tests.h"

namespace {

guard::GaugeWindow gaugeWindow;
esp_timer_handle_t gaugeTimer = nullptr;
uint32_t gaugeNextCheckMs = 0;

// Runs in the esp_timer task, so it does not depend on the main loop.
void gaugeWindowExpired(void *)
{
    gpio_set_level(static_cast<gpio_num_t>(board::PIN_GAUGE_EN), 0);
    gaugeWindow.expire();
}

enum class PullType {
    EXT_PU,
    EXT_PD,
    NONE
};

struct GpioSpec {
    int pin;
    const char *name;
    PullType pull;
    bool strapping;   // Do NOT drive OUTPUT
    bool victim_only; // Do NOT drive OUTPUT
    bool is_nc;       // Unconnected pin
};

// Excludes USB (19, 20) and internal Octal PSRAM (35, 36, 37) completely.
// Covers ALL 31 remaining ESP32-S3-WROOM-1 GPIOs so adjacent castellation shorts
// (IO15<->IO16, IO8<->IO18, IO21<->IO47, IO38<->IO39, IO40<->IO39, IO41<->IO42, etc.) are caught.
// GAUGE_EN (38) is victim_only: the matrix never drives it. It is released to be sampled, so a short
// to a driven or pulled-up neighbour (IO39) still raises it and switches J503.1 on past the lockout
// and the on-window timer. gpioRunMatrix() therefore starts only through mayReleaseGaugeEn().
constexpr GpioSpec kBoardGpios[] = {
    {0,  "BOOT_IO0",   PullType::EXT_PU, true,  true,  false},
    {1,  "NC_IO1",     PullType::NONE,   false, false, true },
    {2,  "NC_IO2",     PullType::NONE,   false, false, true },
    {3,  "NC_IO3",     PullType::NONE,   true,  true,  true },
    {4,  "NC_IO4",     PullType::NONE,   false, false, true },
    {5,  "BTN_USER",   PullType::EXT_PD, false, false, false},
    {6,  "NC_IO6",     PullType::NONE,   false, false, true },
    {7,  "NC_IO7",     PullType::NONE,   false, false, true },
    {8,  "I2C_SDA",    PullType::EXT_PU, false, false, false},
    {9,  "I2C_SCL",    PullType::EXT_PU, false, false, false},
    {10, "LORA_NSS",   PullType::EXT_PU, false, false, false},
    {11, "LORA_MOSI",  PullType::NONE,   false, false, false},
    {12, "LORA_SCK",   PullType::NONE,   false, false, false},
    {13, "LORA_MISO",  PullType::NONE,   false, true,  false},
    {14, "LORA_DIO0",  PullType::NONE,   false, true,  false},
    {15, "LORA_RST",   PullType::NONE,   false, true,  false},
    {16, "NC_IO16",    PullType::NONE,   false, false, true },
    {17, "NC_IO17",    PullType::NONE,   false, false, true },
    {18, "NC_IO18",    PullType::NONE,   false, false, true },
    {21, "LORA_DIO1",  PullType::NONE,   false, true,  false},
    {38, "GAUGE_EN",   PullType::EXT_PD, false, true,  false},
    {39, "NC_IO39",    PullType::NONE,   false, false, true },
    {40, "LED_STATUS", PullType::EXT_PD, false, false, false},
    {41, "LED_ALERT",  PullType::EXT_PD, false, false, false},
    {42, "NC_IO42",    PullType::NONE,   false, false, true },
    {43, "NC_TXD0",    PullType::NONE,   false, false, true },
    {44, "NC_RXD0",    PullType::NONE,   false, false, true },
    {45, "NC_IO45",    PullType::NONE,   true,  true,  true },
    {46, "NC_IO46",    PullType::NONE,   true,  true,  true },
    {47, "NC_IO47",    PullType::NONE,   false, false, true },
    {48, "NC_IO48",    PullType::NONE,   false, false, true },
};

void restoreSafeOutputs()
{
    ioForceSafeState();
    for (const auto &g : kBoardGpios) {
        if (g.pin == board::PIN_GAUGE_EN || g.pin == board::PIN_LED_STATUS ||
            g.pin == board::PIN_LED_ALERT || g.pin == board::PIN_LORA_RST || g.strapping) {
            continue;
        }
        pinMode(g.pin, INPUT);
    }
}

} // namespace

void ioForceSafeState()
{
    pinMode(board::PIN_GAUGE_EN, OUTPUT);
    ioGaugeOff();

    pinMode(board::PIN_LED_STATUS, OUTPUT);
    digitalWrite(board::PIN_LED_STATUS, LOW);

    pinMode(board::PIN_LED_ALERT, OUTPUT);
    digitalWrite(board::PIN_LED_ALERT, LOW);

    // F11: keep LORA_RST high-Z INPUT at idle, never drive HIGH
    pinMode(board::PIN_LORA_RST, INPUT);
}

void ioReleaseDeepSleepHold()
{
    gpio_hold_dis(static_cast<gpio_num_t>(board::PIN_GAUGE_EN));
    gpio_deep_sleep_hold_dis();
}

namespace {

guard::Reading freshReading()
{
    float v_ain0 = 0.0f;
    const bool ok = adsReadOnce(nullptr, &v_ain0, nullptr);
    return {ok, v_ain0 * board::DIVIDER_RATIO};
}

bool startGaugeTimer()
{
    if (gaugeTimer == nullptr) {
        esp_timer_create_args_t args = {};
        args.callback = gaugeWindowExpired;
        args.name = "gauge_off";
        if (esp_timer_create(&args, &gaugeTimer) != ESP_OK) {
            gaugeTimer = nullptr;
            return false;
        }
    }
    return esp_timer_start_once(gaugeTimer, static_cast<uint64_t>(board::GAUGE_MAX_ON_MS) * 1000ULL) == ESP_OK;
}

} // namespace

guard::Arm ioGaugeOn(float *out_v_uncal)
{
    pinMode(board::PIN_GAUGE_EN, OUTPUT);
    ioGaugeOff();
    return guard::armGauge(
        gaugeWindow, adsGetCalFactor(), board::GAUGE_LOCKOUT_V,
        [out_v_uncal] {
            const guard::Reading r = freshReading();
            if (out_v_uncal) *out_v_uncal = r.v_uncal;
            return r;
        },
        startGaugeTimer,
        [] {
            gaugeNextCheckMs = millis() + board::GAUGE_RECHECK_MS;
            digitalWrite(board::PIN_GAUGE_EN, HIGH);
        });
}

void ioGaugeOff()
{
    digitalWrite(board::PIN_GAUGE_EN, LOW);
    gaugeWindow.close();
    if (gaugeTimer != nullptr) esp_timer_stop(gaugeTimer); // an error only means it was not running
}

void ioGaugeOnReading(bool read_ok, float v_uncal, float cal_factor)
{
    if (gaugeWindow.onReading(read_ok, v_uncal, cal_factor, board::GAUGE_LOCKOUT_V)) ioGaugeOff();
}

void ioTick()
{
    if (gaugeWindow.active() && static_cast<int32_t>(millis() - gaugeNextCheckMs) >= 0) {
        gaugeNextCheckMs = millis() + board::GAUGE_RECHECK_MS;
        adsReadOnce(nullptr, nullptr, nullptr); // applies ioGaugeOnReading()
    }
    switch (gaugeWindow.takeTrip()) {
        case guard::Trip::WINDOW:
            emitJson("GAUGE-02", "INFO", "\"state\":\"AUTO_OFF\",\"reason\":\"20s_window_expired\"");
            break;
        case guard::Trip::OVERVOLTAGE:
            emitJson("GAUGE-04", "INFO", "\"state\":\"AUTO_OFF\",\"reason\":\"voltage_outside_limits_while_on\"");
            break;
        case guard::Trip::ADC_FAIL:
            emitJson("GAUGE-04", "FAIL", "\"state\":\"AUTO_OFF\",\"reason\":\"adc_read_failed_while_on\"");
            break;
        default:
            break;
    }
}

bool ioRunLed(const char *target, const char *mode, bool interactive)
{
    pinMode(board::PIN_LED_STATUS, OUTPUT);
    pinMode(board::PIN_LED_ALERT, OUTPUT);

    const bool do_status = (target == nullptr || strcmp(target, "status") == 0 || strcmp(target, "both") == 0);
    const bool do_alert  = (target == nullptr || strcmp(target, "alert") == 0  || strcmp(target, "both") == 0);
    const char *test_id  = (do_status && !do_alert) ? "LED-01" : ((!do_status && do_alert) ? "LED-02" : "LED-BOTH");

    if (mode != nullptr && strcmp(mode, "on") == 0) {
        if (do_status) digitalWrite(board::PIN_LED_STATUS, HIGH);
        if (do_alert)  digitalWrite(board::PIN_LED_ALERT, HIGH);
        emitJsonFmt(test_id, "INFO", "\"target\":\"%s\",\"state\":\"ON\"", target ? target : "both");
        return true;
    }
    if (mode != nullptr && strcmp(mode, "off") == 0) {
        if (do_status) digitalWrite(board::PIN_LED_STATUS, LOW);
        if (do_alert)  digitalWrite(board::PIN_LED_ALERT, LOW);
        emitJsonFmt(test_id, "INFO", "\"target\":\"%s\",\"state\":\"OFF\"", target ? target : "both");
        return true;
    }

    const int cycles = interactive ? 5 : 2;
    const uint32_t half_ms = interactive ? 350UL : 150UL;
    for (int i = 0; i < cycles; ++i) {
        if (do_status && do_alert) {
            // Alternate green (D501) and red (D502) so both are unmistakable
            digitalWrite(board::PIN_LED_STATUS, HIGH);
            digitalWrite(board::PIN_LED_ALERT, LOW);
            if (!cliWait(half_ms)) break;
            digitalWrite(board::PIN_LED_STATUS, LOW);
            digitalWrite(board::PIN_LED_ALERT, HIGH);
            if (!cliWait(half_ms)) break;
        } else {
            if (do_status) digitalWrite(board::PIN_LED_STATUS, HIGH);
            if (do_alert)  digitalWrite(board::PIN_LED_ALERT, HIGH);
            if (!cliWait(half_ms)) break;
            if (do_status) digitalWrite(board::PIN_LED_STATUS, LOW);
            if (do_alert)  digitalWrite(board::PIN_LED_ALERT, LOW);
            if (!cliWait(half_ms)) break;
        }
    }
    digitalWrite(board::PIN_LED_STATUS, LOW);
    digitalWrite(board::PIN_LED_ALERT, LOW);

    emitJsonFmt(test_id, "INFO",
                "\"target\":\"%s\",\"action\":\"blink\",\"cycles\":%d,"
                "\"note\":\"confirm D501 (green STATUS, IO40) / D502 (red ALERT, IO41)\"",
                target ? target : "both", cycles);
    return true;
}

bool ioRunGauge(const char *mode)
{
    if (mode == nullptr || strcmp(mode, "off") == 0) {
        pinMode(board::PIN_GAUGE_EN, OUTPUT);
        ioGaugeOff();
        emitJson("GAUGE-02", "INFO", "\"state\":\"OFF\",\"pin\":38");
        return true;
    }
    const bool pulse = strcmp(mode, "pulse") == 0;
    if (!pulse && strcmp(mode, "on") != 0) {
        emitJson("GAUGE-02", "FAIL", "\"error\":\"use gauge on|off|pulse\"");
        return false;
    }

    float v_uncal = 0.0f;
    const guard::Arm arm = ioGaugeOn(&v_uncal); // F6: reads the ADS1115 first and fails closed
    const float v_bat = v_uncal * adsGetCalFactor();
    switch (arm) {
        case guard::Arm::ON:
            break;
        case guard::Arm::ADC_FAILED:
            emitJson("GAUGE-04", "FAIL", "\"state\":\"REFUSED\",\"error\":\"adc read failed (F6 fail-closed)\"");
            return false;
        case guard::Arm::IMPLAUSIBLE:
            emitJsonFmt("GAUGE-04", "FAIL",
                        "\"state\":\"REFUSED\",\"v_bat\":%.3f,\"error\":\"reading below the board supply range\"", v_bat);
            return false;
        case guard::Arm::LOCKED_OUT:
            // Signal refused activation on D502 ALERT LED (F6)
            for (int i = 0; i < 3; ++i) {
                digitalWrite(board::PIN_LED_ALERT, HIGH);
                delay(120);
                digitalWrite(board::PIN_LED_ALERT, LOW);
                delay(120);
            }
            emitJsonFmt("GAUGE-04", "INFO",
                        "\"state\":\"LOCKED_OUT\",\"v_bat\":%.3f,\"limit_v\":%.1f,\"note\":\"F6 >30V lockout\"",
                        v_bat, board::GAUGE_LOCKOUT_V);
            return false;
        case guard::Arm::NO_TIMER:
            emitJson("GAUGE-02", "FAIL", "\"state\":\"REFUSED\",\"error\":\"cut-off timer not available\"");
            return false;
    }

    if (pulse) {
        const bool full_pulse = cliWait(2000);
        ioGaugeOff();
        emitJsonFmt("GAUGE-02", "INFO", "\"state\":\"%s\",\"adc_ok\":true,\"v_bat\":%.3f",
                    full_pulse ? "PULSE_2S_DONE" : "PULSE_STOPPED", v_bat);
        return true;
    }
    emitJsonFmt("GAUGE-02", "INFO",
                "\"state\":\"ON\",\"auto_off_ms\":%lu,\"adc_ok\":true,\"v_bat\":%.3f",
                static_cast<unsigned long>(board::GAUGE_MAX_ON_MS), v_bat);
    return true;
}

bool ioRunBtnRead()
{
    pinMode(board::PIN_BTN_USER, INPUT);
    delayMicroseconds(200);
    const int val = digitalRead(board::PIN_BTN_USER);
    const bool ok = (val == LOW); // idle must be LOW (R501 10k PD)
    emitJsonFmt("BTN-01", ok ? "PASS" : "FAIL",
                "\"pin\":%d,\"state\":%d,\"expected_idle\":0", board::PIN_BTN_USER, val);
    return ok;
}

bool ioRunBtnWatch(int seconds)
{
    if (seconds < 1) seconds = 15;
    if (seconds > 60) seconds = 60;
    pinMode(board::PIN_BTN_USER, INPUT);
    int prev = digitalRead(board::PIN_BTN_USER);
    int presses = 0;
    int releases = 0;
    bool aborted = false;
    uint32_t last_edge_ms = 0;
    const uint32_t end_ms = millis() + static_cast<uint32_t>(seconds) * 1000UL;

    emitJsonFmt("BTN-01", "INFO", "\"watching_s\":%d,\"initial_state\":%d,\"note\":\"short J504.1-J504.2\"",
                seconds, prev);

    while (static_cast<int32_t>(millis() - end_ms) < 0) {
        if (cliCheckAbort()) { aborted = true; break; }
        const int cur = digitalRead(board::PIN_BTN_USER);
        const uint32_t now = millis();
        if (cur != prev && (now - last_edge_ms) >= 30UL) {
            last_edge_ms = now;
            if (cur == HIGH) {
                presses++;
                emitJsonFmt("BTN-01", "INFO", "\"event\":\"PRESS\",\"count\":%d,\"uptime_ms\":%lu",
                            presses, static_cast<unsigned long>(now));
            } else {
                releases++;
            }
            prev = cur;
        }
        delay(2);
    }

    emitJsonFmt("BTN-01", aborted ? "FAIL" : (presses > 0 ? "PASS" : "INFO"),
                "\"presses\":%d,\"releases\":%d,\"end_state\":%d,\"aborted\":%s", presses, releases, prev,
                aborted ? "true" : "false");
    return presses > 0 && !aborted;
}

bool gpioRunIdle()
{
    ioForceSafeState();
    delay(2); // let LEDs discharge cleanly before switching to INPUT
    i2cMarkDirty();
    loraMarkSpiDirty();
    char fail_buf[384] = "";
    size_t fail_pos = 0;
    int checked = 0;
    int failures = 0;

    for (const auto &g : kBoardGpios) {
        if (g.pull == PullType::NONE) continue;
        // Includes LORA_NSS: R401 belongs to the board, so a board without it fails here
        checked++;
        pinMode(g.pin, INPUT);
        delayMicroseconds(200);
        const int idle_val = digitalRead(g.pin);
        const int exp_val = (g.pull == PullType::EXT_PU) ? HIGH : LOW;

        bool pull_ok = true;
        int opp_val = idle_val;
        // Skip opposite-pull fight on LED+1k, GAUGE_EN (100k+100k weak PD), and strapping GPIO0
        if (g.pin != board::PIN_LED_STATUS && g.pin != board::PIN_LED_ALERT &&
            g.pin != board::PIN_GAUGE_EN && !g.strapping) {
            pinMode(g.pin, (g.pull == PullType::EXT_PU) ? INPUT_PULLDOWN : INPUT_PULLUP);
            delayMicroseconds(200);
            opp_val = digitalRead(g.pin);
            pull_ok = (opp_val == exp_val);
            pinMode(g.pin, INPUT);
        }

        if (idle_val != exp_val || !pull_ok) {
            failures++;
            if (fail_pos < sizeof(fail_buf) - 56) {
                fail_pos += static_cast<size_t>(snprintf(
                    fail_buf + fail_pos, sizeof(fail_buf) - fail_pos,
                    "%s{\"pin\":%d,\"name\":\"%s\",\"exp\":%d,\"idle\":%d,\"opp\":%d}",
                    (failures > 1) ? "," : "", g.pin, g.name, exp_val, idle_val, opp_val));
            }
        }
    }

    restoreSafeOutputs();
    const bool ok = (failures == 0);
    emitJsonFmt("GPIO-01", ok ? "PASS" : "FAIL",
                "\"checked\":%d,\"failures\":%d,\"details\":[%s]", checked, failures, fail_buf);
    return ok;
}

namespace {

// Fresh supply check for the tests that release GAUGE_EN while a pin is pulled or driven: the matrix
// and `pinprobe 38`. `gpio_idle` releases it without pulling or driving any pin at that time, and the
// other pin tests hold it LOW as an output.
bool gaugeEnMayBeReleased(bool j503_open_confirmed, const char **out_error)
{
    ioForceSafeState();
    const guard::Arm verdict = guard::supplyVerdict(freshReading(), adsGetCalFactor(), board::GAUGE_LOCKOUT_V);
    *out_error = (verdict == guard::Arm::LOCKED_OUT)
                     ? "refused: supply above the gauge lockout"
                     : "refused: no valid supply reading, disconnect J503 and add J503_OPEN";
    return guard::mayReleaseGaugeEn(verdict, j503_open_confirmed);
}

} // namespace

bool gpioRunMatrix(bool u401_absent_confirmed, bool j503_open_confirmed)
{
    const char *refusal = nullptr;
    if (!gaugeEnMayBeReleased(j503_open_confirmed, &refusal)) {
        emitJsonFmt("GPIO-02", "FAIL", "\"error\":\"%s\"", refusal);
        emitJsonFmt("GPIO-03", "FAIL", "\"error\":\"%s\"", refusal);
        return false;
    }
    i2cMarkDirty();
    loraMarkSpiDirty();
    constexpr size_t kCount = sizeof(kBoardGpios) / sizeof(kBoardGpios[0]);
    const bool lora_here = loraIsPresent();
    // Release SPI immediately after presence check so pinMode() never leaves spiReady stale
    loraMarkSpiDirty();
    const bool lora_drive = guard::mayDriveLoraPins(lora_here, u401_absent_confirmed);
    const bool lora_unknown = !lora_here && !u401_absent_confirmed;
    const auto isLoraSig = [](int pin) {
        return pin == board::PIN_LORA_MISO || pin == board::PIN_LORA_DIO0 ||
               pin == board::PIN_LORA_RST  || pin == board::PIN_LORA_DIO1;
    };
    if (lora_here) {
        digitalWrite(board::PIN_LORA_RST, LOW); // latch first, so the pin never drives HIGH (F11)
        pinMode(board::PIN_LORA_RST, OUTPUT);
    }

    auto setVictimMode = [&](const GpioSpec &g, int drive_level) {
        if (lora_unknown && isLoraSig(g.pin)) {
            pinMode(g.pin, INPUT);
            return;
        }
        if (lora_here && g.pin == board::PIN_LORA_RST) {
            return; // Keep SX1278 held in reset LOW; never pull LORA_RST HIGH (F11)
        }
        if (lora_here && (g.pin == board::PIN_LORA_DIO0 || g.pin == board::PIN_LORA_DIO1)) {
            pinMode(g.pin, INPUT); // SX1278 actively drives DIO0/DIO1 LOW in reset
        } else if (g.pull == PullType::NONE) {
            pinMode(g.pin, (drive_level == HIGH) ? INPUT_PULLDOWN : INPUT_PULLUP);
        } else {
            pinMode(g.pin, INPUT);
        }
    };

    static char bridge_buf[2048];
    bridge_buf[0] = '\0';
    size_t bridge_pos = 0;
    int bridges = 0;
    int aggressors = 0;

    for (size_t a = 0; a < kCount; ++a) {
        const auto &agg = kBoardGpios[a];
        if (agg.strapping) continue;
        // GAUGE_EN is always victim_only; LORA_MISO/DIO0/RST/DIO1 are driven only when U401 is confirmed absent
        if (agg.victim_only && !(isLoraSig(agg.pin) && lora_drive)) continue;
        aggressors++;

        const int levels[2] = {
            (agg.pull == PullType::EXT_PU) ? LOW : HIGH,
            (agg.pull == PullType::NONE) ? LOW : -1
        };

        for (int li = 0; li < 2; ++li) {
            const int drv = levels[li];
            if (drv < 0) continue;

            for (size_t v = 0; v < kCount; ++v) {
                if (v == a) continue;
                setVictimMode(kBoardGpios[v], drv);
            }
            delayMicroseconds(200);

            pinMode(agg.pin, OUTPUT);
            digitalWrite(agg.pin, drv);
            delayMicroseconds(250);

            for (size_t v = 0; v < kCount; ++v) {
                if (v == a) continue;
                if (lora_here && kBoardGpios[v].pin == board::PIN_LORA_RST) continue;
                // State of an unconfirmed module is unknown: its pins give no verdict
                if (lora_unknown && isLoraSig(kBoardGpios[v].pin)) continue;
                if (lora_here && agg.pin == board::PIN_LORA_NSS && drv == LOW &&
                    kBoardGpios[v].pin == board::PIN_LORA_MISO) {
                    continue;
                }
                const int now_val = digitalRead(kBoardGpios[v].pin);
                bool coupled = false;
                if (lora_here && (kBoardGpios[v].pin == board::PIN_LORA_DIO0 ||
                                  kBoardGpios[v].pin == board::PIN_LORA_DIO1)) {
                    coupled = (now_val != LOW);
                } else if (kBoardGpios[v].pull == PullType::EXT_PU) {
                    coupled = (now_val != HIGH);
                } else if (kBoardGpios[v].pull == PullType::EXT_PD) {
                    coupled = (now_val != LOW);
                } else {
                    const int exp_v = (drv == HIGH) ? LOW : HIGH;
                    coupled = (now_val != exp_v);
                }

                if (coupled) {
                    bridges++;
                    if (bridge_pos < sizeof(bridge_buf) - 56) {
                        bridge_pos += static_cast<size_t>(snprintf(
                            bridge_buf + bridge_pos, sizeof(bridge_buf) - bridge_pos,
                            "%s{\"agg\":%d,\"vic\":%d,\"drv\":%d,\"read\":%d}",
                            (bridges > 1) ? "," : "", agg.pin, kBoardGpios[v].pin, drv, now_val));
                    }
                }
            }

            if (agg.pin == board::PIN_LED_STATUS || agg.pin == board::PIN_LED_ALERT) {
                digitalWrite(agg.pin, LOW);
            } else {
                pinMode(agg.pin, INPUT);
            }
        }
    }

    digitalWrite(board::PIN_GAUGE_EN, LOW); // held LOW again before the NC pins are pulled up
    pinMode(board::PIN_GAUGE_EN, OUTPUT);

    int nc_checked = 0;
    int nc_failures = 0;
    for (const auto &g : kBoardGpios) {
        if (!g.is_nc) continue;
        nc_checked++;
        pinMode(g.pin, INPUT_PULLUP);
        delayMicroseconds(200);
        const int r_pu = digitalRead(g.pin);
        pinMode(g.pin, INPUT_PULLDOWN);
        delayMicroseconds(200);
        const int r_pd = digitalRead(g.pin);
        pinMode(g.pin, INPUT);
        if (r_pu != HIGH || r_pd != LOW) nc_failures++;
    }

    restoreSafeOutputs();

    const bool ok_matrix = (bridges == 0);
    const bool ok_nc = (nc_failures == 0);
    emitJsonFmt("GPIO-02", ok_matrix ? "PASS" : "FAIL",
                "\"aggressors\":%d,\"victims\":%u,\"lora_present\":%s,\"u401\":\"%s\",\"bridges\":%d,\"pairs\":[%s]",
                aggressors, static_cast<unsigned>(kCount - (lora_unknown ? 4U : 0U)), lora_here ? "true" : "false",
                lora_here ? "present" : (lora_drive ? "absent_confirmed" : "unconfirmed"), bridges, bridge_buf);
    emitJsonFmt("GPIO-03", ok_nc ? "PASS" : "FAIL",
                "\"nc_pins_checked\":%d,\"nc_pull_failures\":%d,\"matrix_bridges\":%d",
                nc_checked, nc_failures, bridges);
    return ok_matrix && ok_nc;
}

bool gpioRunProbe(int pin, bool j503_open_confirmed)
{
    const bool forbidden = (pin == 19 || pin == 20 || (pin >= 35 && pin <= 37) || pin < 0 || pin > 48 ||
                            (pin >= 22 && pin <= 34));
    if (forbidden) {
        emitJsonFmt("GPIO-PROBE", "FAIL", "\"pin\":%d,\"error\":\"pin not allowed\"", pin);
        return false;
    }
    const char *refusal = nullptr;
    if (pin == board::PIN_GAUGE_EN && !gaugeEnMayBeReleased(j503_open_confirmed, &refusal)) {
        emitJsonFmt("GPIO-PROBE", "FAIL", "\"pin\":%d,\"error\":\"%s\"", pin, refusal);
        return false;
    }
    if (pin == board::PIN_I2C_SDA || pin == board::PIN_I2C_SCL) i2cMarkDirty();
    if ((pin >= board::PIN_LORA_NSS && pin <= board::PIN_LORA_RST) || pin == board::PIN_LORA_DIO1) loraMarkSpiDirty();
    const bool no_drive = (pin == 0 || pin == 3 || pin == 45 || pin == 46 || pin == board::PIN_GAUGE_EN ||
                           pin == board::PIN_LORA_MISO || pin == board::PIN_LORA_DIO0 || pin == board::PIN_LORA_DIO1);
    pinMode(pin, INPUT);
    delayMicroseconds(200);
    const int r_none = digitalRead(pin);
    pinMode(pin, INPUT_PULLUP);
    delayMicroseconds(200);
    const int r_pu = digitalRead(pin);
    pinMode(pin, INPUT_PULLDOWN);
    delayMicroseconds(200);
    const int r_pd = digitalRead(pin);
    pinMode(pin, INPUT);

    long rise_us = -1;
    if (!no_drive) {
        digitalWrite(pin, LOW);
        pinMode(pin, OUTPUT);
        delayMicroseconds(50);
        const int64_t t0 = esp_timer_get_time();
        pinMode(pin, INPUT);
        while (digitalRead(pin) == LOW && (esp_timer_get_time() - t0) < 5000) {}
        rise_us = (digitalRead(pin) == HIGH) ? static_cast<long>(esp_timer_get_time() - t0) : 99999;
    }

    restoreSafeOutputs();
    emitJsonFmt("GPIO-PROBE", "INFO",
                "\"pin\":%d,\"read_nopull\":%d,\"read_pullup\":%d,\"read_pulldown\":%d,\"rise_us\":%ld",
                pin, r_none, r_pu, r_pd, rise_us);
    return true;
}

bool gpioRunOdTest(int pin)
{
    const bool allowed = (pin == board::PIN_I2C_SDA || pin == board::PIN_I2C_SCL || pin == board::PIN_LORA_NSS);
    if (!allowed) {
        emitJsonFmt("GPIO-OD", "FAIL", "\"pin\":%d,\"error\":\"allowed: 8 9 10\"", pin);
        return false;
    }
    if (pin == board::PIN_I2C_SDA || pin == board::PIN_I2C_SCL) i2cMarkDirty();
    if (pin == board::PIN_LORA_NSS) loraMarkSpiDirty();
    const int waits_us[4] = {1, 2, 4, 8};
    int low_after[4] = {0, 0, 0, 0};
    int not_low = 0;
    constexpr int kCycles = 500;
    for (int w = 0; w < 4; ++w) {
        for (int i = 0; i < kCycles; ++i) {
            digitalWrite(pin, LOW);
            pinMode(pin, OUTPUT_OPEN_DRAIN);
            delayMicroseconds(5);
            if (digitalRead(pin) != LOW) not_low++;
            digitalWrite(pin, HIGH);
            delayMicroseconds(waits_us[w]);
            if (digitalRead(pin) == LOW) low_after[w]++;
        }
    }
    pinMode(pin, INPUT);
    restoreSafeOutputs();
    const bool ok = (not_low == 0 && low_after[3] == 0);
    emitJsonFmt("GPIO-OD", ok ? "PASS" : "FAIL",
                "\"pin\":%d,\"cycles\":%d,\"still_low_1us\":%d,\"2us\":%d,\"4us\":%d,\"8us\":%d,\"not_low_when_driven\":%d",
                pin, kCycles, low_after[0], low_after[1], low_after[2], low_after[3], not_low);
    return ok;
}
