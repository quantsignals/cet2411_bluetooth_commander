#pragma once
#include "pico/stdlib.h"

// From the Week11 sequencer. Unsigned subtraction also handles timer wrap.
class TIMER {
public:
    TIMER() { start(); }
    void start() { start_time_ms = to_ms_since_boot(get_absolute_time()); }
    unsigned int elapsed() const { return to_ms_since_boot(get_absolute_time()) - start_time_ms; }
    bool expired(unsigned int interval_ms) const { return elapsed() >= interval_ms; }

private:
    unsigned int start_time_ms;
};
