#pragma once

// Assembles command lines from single characters and recognises `stop`. Free of <Arduino.h>, so
// the host tests in test/test_native build it with a plain compiler.

#include <stddef.h>
#include <string.h>

namespace cli {

enum class Input { NONE, LINE, STOP };

// First word of the line is `stop`, in upper or lower case.
inline bool isStopLine(const char *line)
{
    while (*line == ' ' || *line == '\t') ++line;
    for (const char *want = "stop"; *want != '\0'; ++want, ++line) {
        if ((*line | 0x20) != *want) return false;
    }
    return *line == '\0' || *line == ' ' || *line == '\t';
}

class LineReader {
public:
    // Ctrl-C stops at once; a `stop` line stops when its line end arrives.
    Input feed(char c)
    {
        if (c == 0x03) {
            len_ = 0;
            return Input::STOP;
        }
        if (c != '\r' && c != '\n') {
            if (len_ + 1 < sizeof(buf_)) buf_[len_++] = c;
            return Input::NONE;
        }
        if (len_ == 0) return Input::NONE;
        buf_[len_] = '\0';
        len_ = 0;
        return isStopLine(buf_) ? Input::STOP : Input::LINE;
    }

    const char *line() const { return buf_; } // valid after Input::LINE until the next feed()
    void reset() { len_ = 0; }

private:
    char buf_[192] = {0};
    size_t len_ = 0;
};

} // namespace cli
