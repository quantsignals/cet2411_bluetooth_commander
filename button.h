#pragma once
#include "timer.h"

// Week11 active-low wiring and edge API, with time-based debounce.
class BUTTON {
public:
    explicit BUTTON(unsigned int p) : pin(p) {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_IN);
        gpio_pull_up(pin);
    }

    void update() {
        just_pressed = just_released = false;
        const bool sample = !gpio_get(pin);
        if (sample != candidate) {
            candidate = sample;
            debounce.start();
        }
        if (candidate != pressed && debounce.expired(25)) {
            pressed = candidate;
            just_pressed = pressed;
            just_released = !pressed;
        }
    }

    bool justPressed() const { return just_pressed; }
    bool justReleased() const { return just_released; }
    bool isPressed() const { return pressed; }

private:
    unsigned int pin;
    TIMER debounce;
    bool pressed = false;
    bool candidate = false;
    bool just_pressed = false;
    bool just_released = false;
};
