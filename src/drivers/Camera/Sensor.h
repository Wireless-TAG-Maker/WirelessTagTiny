// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "sdkconfig.h"

#if defined(CONFIG_IDF_TARGET_ESP32P4) || defined(CONFIG_IDF_TARGET_ESP32S31)
#include <stdbool.h>
#include "driver/i2c_master.h"
#include "esp_err.h"

#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "sc2336.h"
#define WTT_SENSOR_ADDRESS SC2336_SCCB_ADDR
#define WTT_CSI_LANE_MBPS 336  // Two lanes, RAW8 BGGR, 24 MHz input
#else
#define WTT_SENSOR_ADDRESS 0x3c  // GC2145, 7-bit SCCB address
#endif

typedef struct {
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    bool preview;
    esp_sccb_io_handle_t io;
    esp_cam_sensor_device_t *device;
#else
    i2c_master_dev_handle_t device;
#endif
    bool stop_required;
} wtt_sensor_t;

#ifdef __cplusplus
extern "C" {
#endif

// Start with a zeroed sensor. The caller owns the bus, power and clock.
// Close on every path (including partial setup) before releasing the bus.
esp_err_t wtt_sensor_configure(wtt_sensor_t *sensor, i2c_master_bus_handle_t bus);
esp_err_t wtt_sensor_stream(wtt_sensor_t *sensor, bool enable);
esp_err_t wtt_sensor_close(wtt_sensor_t *sensor);

#ifdef __cplusplus
}
#endif
#endif
