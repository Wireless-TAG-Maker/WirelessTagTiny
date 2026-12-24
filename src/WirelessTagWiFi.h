// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <Arduino.h>

#if defined(ARDUINO_WT9932P4C61_TINY)
#include <WiFi.h>

#if defined(CONFIG_ESP_HOSTED_CP_TARGET_ESP32C6)
extern "C" bool wirelessTagC61Transport(void);
#endif

namespace TinyWiFi {
/** Call once before the first WiFi operation on WT9932P4C61-TINY. */
inline bool prepare()
{
#if defined(CONFIG_ESP_HOSTED_CP_TARGET_ESP32C6)
    if (!wirelessTagC61Transport()) {
        return false;
    }
#elif !defined(CONFIG_ESP_HOSTED_CP_TARGET_ESP32C61)
    return false;
#endif
#if CONFIG_ESP_HOSTED_ENABLED && (CONFIG_ESP_HOSTED_SDIO_HOST_INTERFACE || CONFIG_ESP_HOSTED_HOST_TRANSPORT_BUS_SDIO)
    return WiFi.setPins(WT_HOSTED_CLK, WT_HOSTED_CMD, WT_HOSTED_D0, WT_HOSTED_D1,
                        WT_HOSTED_D2, WT_HOSTED_D3, WT_HOSTED_RESET);
#else
    return false;
#endif
}
} // namespace TinyWiFi
#endif
