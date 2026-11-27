#pragma once

// JSON has no token for NaN or infinity. Free of <Arduino.h>, so the host tests in
// test/test_native build it with a plain compiler.

#include <math.h>
#include <stdio.h>

struct JsonNumber {
    char text[24];

    JsonNumber(double value, int decimals)
    {
        const int n = isfinite(value) ? snprintf(text, sizeof(text), "%.*f", decimals, value) : -1;
        if (n < 0 || n >= static_cast<int>(sizeof(text))) snprintf(text, sizeof(text), "null");
    }
};
