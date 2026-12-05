#pragma once

#include "rf_tests.h"

// Load shared by `load` and `ads_noise <n> LOAD`: one busy worker per core and repeated Wi-Fi
// scans. The caller polls `scan` with rfScanLoadPoll().
struct SysLoad {
    RfScanLoad scan;
    bool worker_started[2] = {false, false};
};
bool sysLoadBegin(SysLoad *load); // false = a worker did not start; sysLoadEnd() is still needed
bool sysLoadEnd(SysLoad *load);   // true = both workers ran until the end

const char *sysResetReasonName(int code);
const char *sysWakeupCauseName(int code);
void sysPrintBanner();
bool sysRunInfo();
bool sysRunStrappingAndResetCheck();
bool sysRunCores();
bool sysRunTemp();
bool sysRunWdtCheck();
bool sysRunBodInfo();
bool sysRunFlashTest();
bool sysRunCryptoHeapCheck();
void sysRunSwReset();
bool sysRunLoad(int seconds);
void sysRunSleep(int seconds, bool enable_btn_wake);
bool sysRunLong(int minutes);
