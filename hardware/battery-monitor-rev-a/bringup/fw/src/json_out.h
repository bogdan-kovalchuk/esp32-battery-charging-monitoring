#pragma once

#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>

inline void emitJson(const char *test_id, const char *result, const char *data_json_obj)
{
    if (data_json_obj != nullptr && data_json_obj[0] == '{') {
        Serial.printf("{\"test\":\"%s\",\"result\":\"%s\",\"data\":%s}\n", test_id, result, data_json_obj);
    } else {
        Serial.printf("{\"test\":\"%s\",\"result\":\"%s\",\"data\":{%s}}\n", test_id, result,
                      data_json_obj != nullptr ? data_json_obj : "");
    }
}

inline void emitJsonFmt(const char *test_id, const char *result, const char *fmt, ...)
{
    static char buf[4096];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    Serial.printf("{\"test\":\"%s\",\"result\":\"%s\",\"data\":{%s}}\n", test_id, result, buf);
}
