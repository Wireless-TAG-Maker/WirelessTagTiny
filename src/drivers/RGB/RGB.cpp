// SPDX-License-Identifier: Apache-2.0
#include "WirelessTagTiny.h"
#include "soc/soc_caps.h"
#include "esp32-hal-rgb-led.h"

#if !SOC_RMT_SUPPORTED
#error "WirelessTagTiny RGB helpers require an Arduino target with RMT support."
#endif

void WirelessTagTinyClass::setRGB(uint8_t red, uint8_t green, uint8_t blue)
{
    if (initialized_) {
        rgbLedWriteOrdered(WT_RGB_PIN, LED_COLOR_ORDER_GRB, red, green, blue);
    }
}

void WirelessTagTinyClass::clearRGB()
{
    setRGB(0, 0, 0);
}
