#pragma once
#include <cassert>
#include <Arduino.h>
#define ESP_OK 0
using esp_err_t = int;
using gpio_num_t = int;
inline bool resetOK = true;
inline int resets = 0;
inline int gpio_reset_pin(int gpio)
{
    assert(gpio == WT_SD_D3);
    ++resets;
    return resetOK ? ESP_OK : -1;
}
