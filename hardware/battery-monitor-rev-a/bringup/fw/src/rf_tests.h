#pragma once

bool rfRunWifiScan(bool emit_json = true, int *out_count = nullptr, int *out_max_rssi = nullptr);
// Repeated asynchronous Wi-Fi scans as background RF load for another test.
struct RfScanLoad {
    int completed = 0;
    int failed = 0;
    bool running = false;
    unsigned long next_start_ms = 0;
};
void rfScanLoadBegin(RfScanLoad *load);
bool rfScanLoadPoll(RfScanLoad *load); // starts and collects scans; true while one is running
void rfScanLoadEnd(RfScanLoad *load);  // waits for the last scan and turns Wi-Fi off
bool rfScanRunning();

bool rfRunBleScan(int seconds = 5, bool emit_json = true);
bool rfRunCoexist(int seconds = 30);
bool rfRunSoftApTest();
