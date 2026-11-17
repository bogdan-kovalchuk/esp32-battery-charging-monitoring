#pragma once

#include <stdint.h>

namespace board {

// Pin numbers follow hardware/battery-monitor-rev-a/battery-monitor-rev-a.kicad_pcb
constexpr int PIN_BOOT       = 0;   // R202 10k PU to +3V3 (strapping, never drive)
constexpr int PIN_BTN_USER   = 5;   // J504.2 external wake button, R501 10k PD, active HIGH
constexpr int PIN_I2C_SDA    = 8;   // U301 pin 9, R504 4.7k PU to +3V3
constexpr int PIN_I2C_SCL    = 9;   // U301 pin 10, R505 4.7k PU to +3V3

// U401 Ra-02 (SX1278 433 MHz) - may be unpopulated during initial bring-up
constexpr int PIN_LORA_NSS   = 10;  // U401 pad 15, R401 10k PU to +3V3
constexpr int PIN_LORA_MOSI  = 11;  // U401 pad 14
constexpr int PIN_LORA_SCK   = 12;  // U401 pad 12
constexpr int PIN_LORA_MISO  = 13;  // U401 pad 13
constexpr int PIN_LORA_DIO0  = 14;  // U401 pad 5
constexpr int PIN_LORA_RST   = 15;  // U401 pad 4 (F11: high-Z INPUT idle, drive LOW >=100us to reset)
constexpr int PIN_LORA_DIO1  = 21;  // U401 pad 6

// Outputs (safe LOW at boot)
constexpr int PIN_GAUGE_EN   = 38;  // Q503/Q501 high-side switch -> J503.1, R508/R509 PD, active HIGH
constexpr int PIN_LED_STATUS = 40;  // D501 yellow-green via R502 1k, active HIGH
constexpr int PIN_LED_ALERT  = 41;  // D502 red via R503 1k, active HIGH

// Forbidden pins (never configure):
// - GPIO19 (USB_D-), GPIO20 (USB_D+)
// - GPIO35, GPIO36, GPIO37 (internal Octal SPI PSRAM on WROOM-1-N16R8)

// ADS1115 & voltage sensing constants (ASSEMBLY-NOTES.md F3, F4, F6)
constexpr uint8_t  ADS1115_ADDR     = 0x48;    // ADDR tied to GND
constexpr uint32_t I2C_FREQ_HZ      = 400000;  // F7: 400 kHz
constexpr float    ADS1115_LSB_V    = 62.5e-6f; // PGA +/-2.048 V -> 62.5 uV/LSB
constexpr float    DIVIDER_RATIO    = 23.0f;   // (R304 220k + R305 10k) / 10k
constexpr float    GAUGE_LOCKOUT_V  = 30.0f;   // F6: never assert GAUGE_EN above 30.0 V
constexpr uint32_t GAUGE_MAX_ON_MS  = 20000UL; // F6: bounded 20 s on-window
constexpr uint32_t GAUGE_RECHECK_MS = 500UL;   // F6: voltage recheck while the window is open

} // namespace board
