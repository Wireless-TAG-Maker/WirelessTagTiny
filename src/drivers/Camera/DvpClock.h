// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// Adapted from WT_BSP v2.0 wt_bsp_dvp.c for the WT9932S31-TINY GC2145.

#pragma once

#include "driver/gpio.h"
#include "esp_cam_ctlr.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    gpio_num_t data_gpio[8];
    gpio_num_t xclk_gpio, pclk_gpio, vsync_gpio, de_gpio;
} wtt_dvp_pins_t;

/* Release the controller via esp_cam_ctlr_del before releasing its clock. */
esp_err_t wtt_dvp_open(const wtt_dvp_pins_t *pins, uint16_t width, uint16_t height,
                       esp_cam_ctlr_handle_t *camera);
esp_err_t wtt_dvp_release_clock(void);

#ifdef __cplusplus
}
#endif
