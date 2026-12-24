// SPDX-License-Identifier: Apache-2.0
// Arduino-ESP32 4.0.0 ships a P4 ESP-Hosted transport built for the C6.
// Rebuild just that translation unit for the C61, keeping its chip check.
// Only sketches that call TinyWiFi::prepare() pull this archive member in.
#if defined(ARDUINO_WT9932P4C61_TINY)
#include "sdkconfig.h"
#if defined(CONFIG_ESP_HOSTED_CP_TARGET_ESP32C6)
#include <stdbool.h>
#include "esp_hosted_host_fw_ver.h"

#if ESP_HOSTED_VERSION_MAJOR_1 == 2 && ESP_HOSTED_VERSION_MINOR_1 == 13 && \
    ESP_HOSTED_VERSION_PATCH_1 == 1 && CONFIG_ESP_HOSTED_SDIO_HOST_INTERFACE
#undef CONFIG_ESP_HOSTED_CP_TARGET_ESP32C6
#define CONFIG_ESP_HOSTED_CP_TARGET_ESP32C61 1
#include "hosted/transport_drv.inc"

bool wirelessTagC61Transport(void)
{
    return H_SLAVE_TARGET_ESP32C61;
}
#else
bool wirelessTagC61Transport(void)
{
    return false;
}
#endif
#endif
#endif
