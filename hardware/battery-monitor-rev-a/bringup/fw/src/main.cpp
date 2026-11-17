#include <Arduino.h>

#include "cli.h"
#include "i2c_adc_tests.h"
#include "io_tests.h"
#include "sys_tests.h"

void setup()
{
    // Safety first: GAUGE_EN LOW, LEDs OFF, LORA_RST high-Z INPUT (F11), release deep-sleep hold
    ioForceSafeState();
    ioReleaseDeepSleepHold();

    Serial.begin(115200);
    // Allow USB-Serial/JTAG CDC enumeration before emitting boot banner
    delay(1500);

    // F7: run I2C bus recovery at init
    i2cInitAndRecover();

    cliInit();
    sysPrintBanner();
}

void loop()
{
    cliPoll();
    ioTick();
    delay(1);
}
