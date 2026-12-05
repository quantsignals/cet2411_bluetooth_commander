#pragma once

#include "hardware/pwm.h"
#include "pico/stdlib.h"

class LED
{
private:
    unsigned int pin;

public:
    LED(unsigned int p) : pin(p)
    {
        gpio_init(pin);
        gpio_set_dir(pin, GPIO_OUT);
        setState(false);
    }

    void setState(bool on)
    {
        gpio_put(pin, on);
    }
};

class DIMMABLE_LED
{
private:
    unsigned int pin;

public:
    DIMMABLE_LED(unsigned int p) : pin(p)
    {
        gpio_set_function(pin, GPIO_FUNC_PWM);
        unsigned int slice = pwm_gpio_to_slice_num(pin);
        // A cycle has 100 counts, so the level is a percentage.
        pwm_set_wrap(slice, 99);
        setBrightness(0);
        pwm_set_enabled(slice, true);
    }

    void setBrightness(unsigned int percent)
    {
        if (percent > 100)
            percent = 100;
        pwm_set_gpio_level(pin, percent);
    }
};
