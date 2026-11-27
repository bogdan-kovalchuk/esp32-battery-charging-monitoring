#pragma once

#include <stdint.h>

void cliInit();
void cliPoll();

// Reads the input during a running command. `stop` or Ctrl-C puts all outputs into the safe state
// inside this call, prints the STOP record and keeps the result true until the command returns.
bool cliCheckAbort();
bool cliWait(uint32_t ms); // delay that ends early on `stop`; false = stopped
