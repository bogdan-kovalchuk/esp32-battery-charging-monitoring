#include "lora_tests.h"

#include <Arduino.h>
#include <RadioLib.h>
#include <SPI.h>
#include <string.h>

#include "board_pins.h"
#include "cli.h"
#include "json_out.h"
#include "rf_tests.h"
#include "stress_logic.h"

namespace {

constexpr const char *TX_PAYLOAD = "BM-REVA-PING";
// Read/write register without side effects in the FSK standby state after a reset (RegSyncValue1)
constexpr uint8_t REG_RESET_PROBE = 0x28;

SPIClass loraSpi(FSPI);
bool spiReady = false;
bool radioReady = false;
SX1278 *radio = nullptr;
bool radioAnswered = false; // result of the last presence probe in ensureRadioInit()

// F11: open-drain reset on GPIO15 (never drive HIGH)
void loraPulseResetF11()
{
    radioReady = false; // a reset discards the modem configuration
    digitalWrite(board::PIN_LORA_RST, LOW); // latch first, so the pin never drives HIGH
    pinMode(board::PIN_LORA_RST, OUTPUT);
    delayMicroseconds(200);
    pinMode(board::PIN_LORA_RST, INPUT); // release to high-Z
    delay(6);
}

uint8_t spiTransferRaw(uint8_t addr, uint8_t value)
{
    if (!spiReady) {
        pinMode(board::PIN_LORA_NSS, OUTPUT);
        digitalWrite(board::PIN_LORA_NSS, HIGH);
        loraSpi.begin(board::PIN_LORA_SCK, board::PIN_LORA_MISO, board::PIN_LORA_MOSI, board::PIN_LORA_NSS);
        spiReady = true;
    }
    loraSpi.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    digitalWrite(board::PIN_LORA_NSS, LOW);
    loraSpi.transfer(addr);
    const uint8_t val = loraSpi.transfer(value);
    digitalWrite(board::PIN_LORA_NSS, HIGH);
    loraSpi.endTransaction();
    return val;
}

uint8_t spiReadRegRaw(uint8_t reg)
{
    return spiTransferRaw(reg & 0x7F, 0x00);
}

void spiWriteRegRaw(uint8_t reg, uint8_t value)
{
    spiTransferRaw(reg | 0x80, value);
}

// loraIsPresent() resets the chip, so the presence probe runs only when a new begin() follows.
bool ensureRadioInit()
{
    if (radioReady && radio != nullptr) return true;
    radioAnswered = loraIsPresent();
    if (!radioAnswered) return false;
    if (radio == nullptr) {
        auto *mod = new Module(board::PIN_LORA_NSS, board::PIN_LORA_DIO0, RADIOLIB_NC, board::PIN_LORA_DIO1, loraSpi);
        radio = new SX1278(mod);
    }
    loraPulseResetF11();
    const int st = radio->begin(433.92f, 125.0f, 7, 5, 0x12, 2, 8, 0);
    if (st != RADIOLIB_ERR_NONE) {
        return false;
    }
    radio->standby();
    radioReady = true;
    return true;
}

// Every transmission of this kit uses the same frequency and the lowest PA_BOOST power.
int prepareTx()
{
    int st = radio->setFrequency(433.92f);
    if (st == RADIOLIB_ERR_NONE) st = radio->setOutputPower(2);
    if (st != RADIOLIB_ERR_NONE) radioReady = false;
    return st;
}

void emitTxNotPrepared(const char *test_id, int status)
{
    emitJsonFmt(test_id, "FAIL", "\"error\":\"not transmitted: frequency or power not set\",\"status\":%d", status);
}

// No answer is INFO (module may be unfitted); an answering module that cannot be set up is FAIL.
void emitNotReady(const char *test_id)
{
    if (radioAnswered) emitJson(test_id, "FAIL", "\"present\":true,\"error\":\"radio configuration failed\"");
    else emitJson(test_id, "INFO", "\"present\":false,\"note\":\"U401 not fitted\"");
}

} // namespace

void loraMarkSpiDirty()
{
    if (spiReady) {
        loraSpi.end();
        spiReady = false;
    }
    radioReady = false;
}

bool loraIsPresent()
{
    loraPulseResetF11();
    const uint8_t ver = spiReadRegRaw(0x42);
    return (ver == 0x12);
}

bool loraEnterSleep()
{
    if (!ensureRadioInit()) return false;
    const bool ok = (radio->sleep() == RADIOLIB_ERR_NONE);
    radioReady = false; // the next command starts from a reset
    return ok;
}

bool loraRunId(bool quiet)
{
    loraPulseResetF11();
    const uint8_t ver = spiReadRegRaw(0x42);
    const bool present = (ver == 0x12);
    if (!quiet) {
        // When U401 is not fitted yet, report INFO instead of FAIL so auto suite stays clean
        emitJsonFmt("LORA-01", present ? "PASS" : "INFO",
                    "\"present\":%s,\"reg_version\":\"0x%02x\",\"expected\":\"0x12\","
                    "\"note\":\"%s\"",
                    present ? "true" : "false", ver,
                    present ? "SX1278 detected" : "U401 not fitted (or SPI/power open)");
    }
    return present;
}

bool loraRunResetTest()
{
    if (!loraIsPresent()) {
        emitJson("LORA-02", "INFO", "\"present\":false,\"note\":\"U401 not fitted\"");
        return false;
    }
    // The version register reads 0x12 with or without a reset, so change another register first:
    // only a real reset brings its default back.
    const uint8_t reg_default = spiReadRegRaw(REG_RESET_PROBE);
    const uint8_t changed = static_cast<uint8_t>(~reg_default);
    spiWriteRegRaw(REG_RESET_PROBE, changed);
    const bool written = (spiReadRegRaw(REG_RESET_PROBE) == changed);
    loraPulseResetF11();
    const bool restored = (spiReadRegRaw(REG_RESET_PROBE) == reg_default);
    const uint8_t ver = spiReadRegRaw(0x42);
    const bool ok = (ver == 0x12) && written && restored;
    emitJsonFmt("LORA-02", ok ? "PASS" : "FAIL",
                "\"reset_mode\":\"F11_open_drain_highZ\",\"reg_version\":\"0x%02x\",\"reg_written\":%s,\"reg_restored\":%s",
                ver, written ? "true" : "false", restored ? "true" : "false");
    return ok;
}

bool loraRunCad()
{
    if (!ensureRadioInit()) {
        emitNotReady("LORA-03");
        return false;
    }
    // scanChannel() waits for DIO0 without a limit, so an open DIO0 joint would hang the board.
    // CAD takes about two symbols (2 ms at SF7, 125 kHz).
    const int st = radio->startChannelScan();
    bool cad_done = false;
    bool detected = false;
    const uint32_t t0 = millis();
    while (st == RADIOLIB_ERR_NONE && !cad_done && (millis() - t0) < 100UL) {
        cad_done = (digitalRead(board::PIN_LORA_DIO0) == HIGH);
        detected = detected || (digitalRead(board::PIN_LORA_DIO1) == HIGH);
    }
    radio->standby();
    const bool ok = (st == RADIOLIB_ERR_NONE) && cad_done;
    emitJsonFmt("LORA-03", ok ? "PASS" : "FAIL",
                "\"status\":%d,\"cad_done_dio0\":%s,\"activity_dio1\":%s",
                st, cad_done ? "true" : "false", detected ? "true" : "false");
    return ok;
}

bool loraRunRssi(int seconds, float *out_avg, float *out_max, bool wifi_load)
{
    if (seconds < 1) seconds = 10;
    if (seconds > 60) seconds = 60;
    if (!ensureRadioInit()) {
        if (out_avg == nullptr) emitNotReady("LORA-04");
        return false;
    }
    const int rx = radio->startReceive();
    if (rx != RADIOLIB_ERR_NONE) {
        radioReady = false;
        if (out_avg == nullptr) {
            emitJsonFmt("LORA-04", "FAIL", "\"error\":\"receive not started\",\"status\":%d", rx);
        }
        return false;
    }
    RfScanLoad scan;
    if (wifi_load) rfScanLoadBegin(&scan);
    const uint32_t end_ms = millis() + static_cast<uint32_t>(seconds) * 1000UL;
    double sum = 0.0;
    float mx = -200.0f;
    int n = 0;
    bool aborted = false;
    while (static_cast<int32_t>(millis() - end_ms) < 0) {
        if (cliCheckAbort()) { aborted = true; break; }
        if (wifi_load && !rfScanLoadPoll(&scan)) {
            delay(5);
            continue;
        }
        const float r = radio->getRSSI(false);
        sum += r;
        if (n == 0 || r > mx) mx = r;
        n++;
        delay(20);
    }
    radio->standby();
    if (wifi_load) rfScanLoadEnd(&scan);
    aborted = aborted || cliCheckAbort(); // `stop` during the last scan
    const bool ok = !aborted && (n > 0) && (!wifi_load || (scan.completed > 0 && scan.failed == 0));
    const float avg = (n > 0) ? static_cast<float>(sum / n) : -200.0f;
    if (out_avg) *out_avg = avg;
    if (out_max) *out_max = mx;
    if (out_avg == nullptr) {
        emitJsonFmt("LORA-04", ok ? "PASS" : "FAIL",
                    "\"seconds\":%d,\"aborted\":%s,\"wifi_load\":%s,\"wifi_scans\":%d,\"wifi_scan_fails\":%d,"
                    "\"samples\":%d,\"avg_dbm\":%.2f,\"max_dbm\":%.2f",
                    seconds, aborted ? "true" : "false", wifi_load ? "true" : "false",
                    scan.completed, scan.failed, n, avg, mx);
    }
    return ok;
}

bool loraRunSweep()
{
    if (!ensureRadioInit()) {
        emitNotReady("LORA-04");
        return false;
    }
    char pts[512] = "";
    size_t pos = 0;
    int idx = 0;
    for (float f = 433.1f; f <= 434.75f; f += 0.2f) {
        int st = radio->setFrequency(f);
        if (st == RADIOLIB_ERR_NONE) st = radio->startReceive();
        if (st != RADIOLIB_ERR_NONE) {
            radioReady = false;
            emitJsonFmt("LORA-04", "FAIL", "\"error\":\"sweep step failed\",\"f\":%.1f,\"status\":%d", f, st);
            return false;
        }
        delay(30);
        float sum = 0.0f;
        for (int i = 0; i < 10; ++i) {
            sum += radio->getRSSI(false);
            delay(5);
        }
        radio->standby();
        if (pos < sizeof(pts) - 32) {
            pos += static_cast<size_t>(snprintf(pts + pos, sizeof(pts) - pos,
                                                "%s{\"f\":%.1f,\"dbm\":%.1f}", idx ? "," : "", f, sum / 10.0f));
        }
        idx++;
    }
    radio->setFrequency(433.92f);
    emitJsonFmt("LORA-04", "INFO", "\"sweep\":[%s]", pts);
    return true;
}

bool loraRunTxLow(const char *token)
{
    if (token == nullptr || strcmp(token, "ANTENNA_FITTED") != 0) {
        emitJson("LORA-05", "FAIL", "\"error\":\"refused: pass ANTENNA_FITTED token\"");
        return false;
    }
    if (!ensureRadioInit()) {
        emitNotReady("LORA-05");
        return false;
    }
    const int cfg = prepareTx();
    if (cfg != RADIOLIB_ERR_NONE) {
        emitTxNotPrepared("LORA-05", cfg);
        return false;
    }
    const uint32_t t0 = millis();
    const int st = radio->transmit(TX_PAYLOAD);
    const uint32_t toa = millis() - t0;
    radio->standby();
    const bool ok = (st == RADIOLIB_ERR_NONE);
    emitJsonFmt("LORA-05", ok ? "PASS" : "FAIL",
                "\"freq_mhz\":433.92,\"power_dbm\":2,\"toa_ms\":%lu,\"status\":%d",
                static_cast<unsigned long>(toa), st);
    return ok;
}

bool loraTxLoadBegin(LoraTxLoad *load, const char *test_id)
{
    *load = LoraTxLoad();
    if (!ensureRadioInit()) {
        emitNotReady(test_id);
        return false;
    }
    const int cfg = prepareTx();
    if (cfg != RADIOLIB_ERR_NONE) {
        emitTxNotPrepared(test_id, cfg);
        return false;
    }
    load->toa_ms = static_cast<uint32_t>((radio->getTimeOnAir(strlen(TX_PAYLOAD)) + 999UL) / 1000UL);
    load->begin_ms = millis();
    return true;
}

bool loraTxLoadOnAir(const LoraTxLoad &load)
{
    return stress::packetOnAir(load.started, digitalRead(board::PIN_LORA_DIO0) == HIGH,
                               millis() - load.packet_start_ms, load.toa_ms);
}

namespace {

// Collects a sent or timed-out packet; true while it is still being sent.
bool txStillRunning(LoraTxLoad *load)
{
    if (!load->started) return false;
    const stress::Tx state = stress::txState(digitalRead(board::PIN_LORA_DIO0) == HIGH,
                                             millis() - load->packet_start_ms, load->toa_ms);
    if (state == stress::Tx::ON_AIR) return true;
    load->started = false;
    const int st = radio->finishTransmit(); // clears the flags and returns to standby
    if (state == stress::Tx::DONE && st == RADIOLIB_ERR_NONE) load->packets++;
    else load->failed++;
    return false;
}

} // namespace

bool loraTxLoadPoll(LoraTxLoad *load)
{
    if (txStillRunning(load)) return loraTxLoadOnAir(*load);
    if (load->failed > 0) return false;
    if (!stress::mayStartPacket(load->air_ms, load->toa_ms, millis() - load->begin_ms)) return false;
    load->air_ms += load->toa_ms; // counted even when the start reports an error
    if (radio->startTransmit(TX_PAYLOAD) != RADIOLIB_ERR_NONE) {
        load->failed++;
        radio->standby();
        return false;
    }
    load->packet_start_ms = millis();
    load->started = true;
    return true;
}

void loraTxLoadEnd(LoraTxLoad *load)
{
    while (txStillRunning(load)) delay(1);
    load->elapsed_ms = millis() - load->begin_ms;
    if (load->failed > 0) radioReady = false; // the next command starts from a reset
}
