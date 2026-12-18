#pragma once
#include "gpio.h"
#define SDMMC_HOST_SLOT_0 0
#define SDMMC_HOST_FLAG_4BIT 2
#define SDMMC_HOST_FLAG_DEINIT_ARG 16
#define SDMMC_HOST_DEFAULT() {1, 0, 0, 0, nullptr}
#define SDMMC_SLOT_CONFIG_DEFAULT() {0}
using sd_pwr_ctrl_handle_t = void *;
struct sdmmc_host_t {
    int slot, flags;
    uint32_t max_freq_khz;
    float io_voltage;
    sd_pwr_ctrl_handle_t pwr_ctrl_handle;
};
struct sdmmc_slot_config_t { int width; };
struct sdmmc_card_t { int log_bus_width; };
