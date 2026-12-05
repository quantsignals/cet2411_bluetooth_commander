#pragma once

#include "hardware/adc.h"

// Reuse the ADC channel mapping and POTENTIOMETER class from Week 11.
enum ADCChannel { ADC0 = 0, ADC1 = 1, ADC2 = 2 };

class POTENTIOMETER
{
private:
    ADCChannel channel;

public:
    POTENTIOMETER(ADCChannel ch) : channel(ch)
    {
        adc_init();
        // ADC0, ADC1, and ADC2 are wired to GP26, GP27, and GP28.
        adc_gpio_init(26 + channel);
    }

    unsigned int read()
    {
        // The ADC is shared. Select this object's channel before sampling.
        adc_select_input(channel);
        return adc_read();  // 0 to 4095
    }
};
