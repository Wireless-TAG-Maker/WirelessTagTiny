// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// Adapted from WT_BSP v2.0 wt_bsp_dvp.c for the WT9932S31-TINY GC2145.

#if defined(ARDUINO_ARCH_ESP32)
#include "sdkconfig.h"
#if CONFIG_IDF_TARGET_ESP32S31

#include "DvpClock.h"
#include "esp_cam_ctlr_dvp.h"
#include "esp_clk_tree.h"
#include "esp_idf_version.h"
#include "esp_pm.h"
#include "esp_private/esp_clk_tree_common.h"
#include "esp_private/gpio.h"
#include "esp_private/periph_ctrl.h"
#include "esp_rom_gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/cam_ll.h"
#include "hal/cam_periph.h"
#include "soc/hp_sys_clkrst_reg.h"
#include "soc/io_mux_reg.h"
#include "soc/lcd_cam_reg.h"

#define DVP_APLL_HZ UINT32_C(120000000)
#define DVP_XCLK_HZ UINT32_C(24000000)
#define DVP_DMA_BURST_BYTES 64U
#define DVP_XCLK_SETTLE_MS 10U
/* S31 LCDCAM source 1 selects PLL_F120M. Zero divider fields select divide-by-one. */
#define DVP_CORE_CLOCK_120M (1U << HP_SYS_CLKRST_REG_LCDCAM_CLK_SRC_SEL_S)
#define DVP_CORE_CLOCK_MASK (HP_SYS_CLKRST_REG_LCDCAM_CLK_SRC_SEL_M | \
                             HP_SYS_CLKRST_REG_LCDCAM_CLK_DIV_NUM_M | \
                             HP_SYS_CLKRST_REG_LCDCAM_CLK_DIV_NUMERATOR_M | \
                             HP_SYS_CLKRST_REG_LCDCAM_CLK_DIV_DENOMINATOR_M)

typedef struct {
    uint64_t routed_gpios;
    uint32_t saved_core_clock;
    bool owns_core_clock;
    bool owns_module;
    bool owns_pll_f120m;
    bool owns_apll;
    bool xclk_enabled;
#if CONFIG_PM_ENABLE
    bool pm_lock_held;
    esp_pm_lock_handle_t pm_lock;
#endif
} dvp_clock_t;

static dvp_clock_t clocks;

static esp_err_t change_core_clock(dvp_clock_t *dvp, bool restore)
{
    esp_err_t result = ESP_OK;
    PERIPH_RCC_ATOMIC() {
        const uint32_t core = REG_READ(HP_SYS_CLKRST_LCDCAM_LCDCAM_CTRL0_REG);
        bool idle = !(REG_READ(HP_SYS_CLKRST_LCDCAM_LCD_CTRL0_REG) & HP_SYS_CLKRST_REG_LCD_CLK_EN) &&
                    !(REG_READ(HP_SYS_CLKRST_LCDCAM_CAM_CTRL0_REG) & HP_SYS_CLKRST_REG_CAM_CLK_EN);
        /* Peripheral registers are accessible only while the APB gate is open. */
        if (idle && (REG_READ(HP_SYS_CLKRST_LCDCAM_CTRL0_REG) & HP_SYS_CLKRST_REG_LCDCAM_APB_CLK_EN)) {
            idle = !(REG_READ(LCDCAM_CAM_CTRL1_REG) & LCDCAM_CAM_START) &&
                   !(REG_READ(LCDCAM_LCD_USER_REG) & LCDCAM_LCD_START);
        }
        /* LCD and CAM share the source and divider. Only switch them while both are idle. */
        if (!idle) {
            result = ESP_ERR_INVALID_STATE;
        } else {
            if (!restore) {
                dvp->saved_core_clock = core & DVP_CORE_CLOCK_MASK;
                dvp->owns_core_clock = true;
            }
            const uint32_t target = restore ? dvp->saved_core_clock : DVP_CORE_CLOCK_120M;
            const uint32_t gated = core & ~HP_SYS_CLKRST_REG_LCDCAM_CLK_EN;
            REG_WRITE(HP_SYS_CLKRST_LCDCAM_LCDCAM_CTRL0_REG, gated);
            if (REG_READ(HP_SYS_CLKRST_LCDCAM_LCDCAM_CTRL0_REG) == gated) {
                REG_WRITE(HP_SYS_CLKRST_LCDCAM_LCDCAM_CTRL0_REG, (gated & ~DVP_CORE_CLOCK_MASK) | target);
            } else {
                result = ESP_FAIL;
            }
            const uint32_t current = REG_READ(HP_SYS_CLKRST_LCDCAM_LCDCAM_CTRL0_REG);
            const uint32_t restored_gate = (current & ~HP_SYS_CLKRST_REG_LCDCAM_CLK_EN) |
                                           (core & HP_SYS_CLKRST_REG_LCDCAM_CLK_EN);
            REG_WRITE(HP_SYS_CLKRST_LCDCAM_LCDCAM_CTRL0_REG, restored_gate);
            if (REG_READ(HP_SYS_CLKRST_LCDCAM_LCDCAM_CTRL0_REG) != ((core & ~DVP_CORE_CLOCK_MASK) | target)) {
                result = ESP_FAIL;
            }
            if (restore && result == ESP_OK) {
                dvp->owns_core_clock = false;
            }
        }
    }
    return result;
}

static esp_err_t prepare_clocks(dvp_clock_t *dvp)
{
    esp_err_t result;
#if CONFIG_PM_ENABLE
    result = esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "wt_camera", &dvp->pm_lock);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_pm_lock_acquire(dvp->pm_lock);
    if (result != ESP_OK) {
        return result;
    }
    dvp->pm_lock_held = true;
#endif
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 1, 1)
    /* IDF 6.1.1 gates PLL_F120M at boot. pin_dont_init skips the SDK clock request. */
    result = esp_clk_tree_enable_src(SOC_MOD_CLK_PLL_F120M, true);
    if (result != ESP_OK) {
        return result;
    }
    dvp->owns_pll_f120m = true;
#endif
    result = change_core_clock(dvp, false);
    if (result != ESP_OK) {
        return result;
    }
    result = esp_clk_tree_enable_src(SOC_MOD_CLK_APLL, true);
    if (result != ESP_OK) {
        return result;
    }
    dvp->owns_apll = true;

    /* XCLK uses an integer APLL divider to avoid period jitter at the sensor. */
    uint32_t actual_hz = 0;
    result = esp_clk_tree_src_set_freq_hz(SOC_MOD_CLK_APLL, DVP_APLL_HZ, &actual_hz);
    if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) {
        return result;
    }
    if (actual_hz != DVP_APLL_HZ) {
        return ESP_ERR_INVALID_STATE;
    }
    PERIPH_RCC_ACQUIRE_ATOMIC(PERIPH_LCD_CAM_MODULE, references) {
        if (references == 0) {
            cam_ll_enable_bus_clock(0, true);
            cam_ll_reset_register(0);
        }
    }
    dvp->owns_module = true;
    return ESP_OK;
}

static esp_err_t route_input(dvp_clock_t *dvp, gpio_num_t gpio, uint32_t signal, bool invert, int function)
{
    const gpio_config_t input = {
        .pin_bit_mask = UINT64_C(1) << gpio,
        .mode = GPIO_MODE_INPUT,
    };
    esp_err_t result = gpio_config(&input);
    if (result != ESP_OK) {
        return result;
    }
    dvp->routed_gpios |= input.pin_bit_mask;
    if (function >= 0) {
        return gpio_iomux_input(gpio, function, signal);
    }
    esp_rom_gpio_connect_in_signal(gpio, signal, invert);
    return ESP_OK;
}

static esp_err_t start_xclk(dvp_clock_t *dvp, const wtt_dvp_pins_t *config)
{
    static const int native_data_functions[] = {
        FUNC_GPIO46_CAM_DATA0_IN_PAD, FUNC_GPIO47_CAM_DATA1_IN_PAD,
        FUNC_GPIO48_CAM_DATA2_IN_PAD, FUNC_GPIO49_CAM_DATA3_IN_PAD,
        FUNC_GPIO50_CAM_DATA4_IN_PAD, FUNC_GPIO51_CAM_DATA5_IN_PAD,
        FUNC_GPIO52_CAM_DATA6_IN_PAD, FUNC_GPIO53_CAM_DATA7_IN_PAD,
    };
    const cam_signal_conn_t *signals = &cam_periph_signals;

    /* Prefer the native IOMUX path for the high-speed data and pixel clock pads. */
    for (size_t i = 0; i < sizeof(native_data_functions) / sizeof(native_data_functions[0]); ++i) {
        const int function = config->data_gpio[i] == GPIO_NUM_46 + (int)i ? native_data_functions[i] : -1;
        esp_err_t result = route_input(dvp, config->data_gpio[i], signals->buses[0].data_sigs[i], false, function);
        if (result != ESP_OK) {
            return result;
        }
    }
    const int pclk_function = config->pclk_gpio == GPIO_NUM_54 ? FUNC_MTDO_CAM_PCLK_PAD : -1;
    esp_err_t result = route_input(dvp, config->pclk_gpio, signals->buses[0].pclk_sig, false, pclk_function);
    if (result != ESP_OK) {
        return result;
    }
    /* Use the matrix for VSYNC inversion and for HREF as data enable. */
    result = route_input(dvp, config->vsync_gpio, signals->buses[0].vsync_sig, true, -1);
    if (result != ESP_OK) {
        return result;
    }
    result = route_input(dvp, config->de_gpio, signals->buses[0].de_sig, false, -1);
    if (result != ESP_OK) {
        return result;
    }

    const gpio_config_t output = {
        .pin_bit_mask = UINT64_C(1) << config->xclk_gpio,
        .mode = GPIO_MODE_OUTPUT,
    };
    result = gpio_config(&output);
    if (result != ESP_OK) {
        return result;
    }
    dvp->routed_gpios |= output.pin_bit_mask;
    esp_rom_gpio_connect_out_signal(config->xclk_gpio, signals->buses[0].clk_sig, false, false);
    PERIPH_RCC_ATOMIC() {
        cam_ll_select_clk_src(0, CAM_CLK_SRC_APLL);
        cam_ll_set_group_clock_coeff(0, DVP_APLL_HZ / DVP_XCLK_HZ, 0, 0);
        cam_ll_enable_clk(0, true);
    }
    dvp->xclk_enabled = true;
    vTaskDelay(pdMS_TO_TICKS(DVP_XCLK_SETTLE_MS) + 1);
    return ESP_OK;
}

esp_err_t wtt_dvp_release_clock(void)
{
    dvp_clock_t *dvp = &clocks;
    if (dvp->xclk_enabled) {
        PERIPH_RCC_ATOMIC() {
            cam_ll_enable_clk(0, false);
        }
        dvp->xclk_enabled = false;
    }

    while (dvp->routed_gpios != 0) {
        const gpio_num_t pin = (gpio_num_t)__builtin_ctzll(dvp->routed_gpios);
        esp_err_t result = gpio_reset_pin(pin);
        if (result != ESP_OK) {
            return result;
        }
        dvp->routed_gpios &= ~(UINT64_C(1) << pin);
    }

    if (dvp->owns_core_clock) {
        esp_err_t result = change_core_clock(dvp, true);
        if (result != ESP_OK) {
            return result;
        }
    }
    if (dvp->owns_module) {
        PERIPH_RCC_RELEASE_ATOMIC(PERIPH_LCD_CAM_MODULE, references) {
            if (references == 0) {
                cam_ll_enable_bus_clock(0, false);
            }
        }
        dvp->owns_module = false;
    }
    if (dvp->owns_apll) {
        esp_err_t result = esp_clk_tree_enable_src(SOC_MOD_CLK_APLL, false);
        if (result != ESP_OK) {
            return result;
        }
        dvp->owns_apll = false;
    }
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(6, 1, 1)
    if (dvp->owns_pll_f120m) {
        esp_err_t result = esp_clk_tree_enable_src(SOC_MOD_CLK_PLL_F120M, false);
        if (result != ESP_OK) {
            return result;
        }
        dvp->owns_pll_f120m = false;
    }
#endif
#if CONFIG_PM_ENABLE
    if (dvp->pm_lock_held) {
        esp_err_t result = esp_pm_lock_release(dvp->pm_lock);
        if (result != ESP_OK) {
            return result;
        }
        dvp->pm_lock_held = false;
    }
    if (dvp->pm_lock) {
        esp_err_t result = esp_pm_lock_delete(dvp->pm_lock);
        if (result != ESP_OK) {
            return result;
        }
        dvp->pm_lock = NULL;
    }
#endif
    return ESP_OK;
}

esp_err_t wtt_dvp_open(const wtt_dvp_pins_t *pins, uint16_t width, uint16_t height,
                       esp_cam_ctlr_handle_t *camera)
{
    esp_err_t result = prepare_clocks(&clocks);
    if (result != ESP_OK) {
        return result;
    }
    /* The CAM functional clock must run before the SDK initializes its HAL. */
    result = start_xclk(&clocks, pins);
    if (result != ESP_OK) {
        return result;
    }
    const esp_cam_ctlr_dvp_config_t config = {
        .ctlr_id = 0,
        .clk_src = CAM_CLK_SRC_APLL,
        .h_res = width,
        .v_res = height,
        .input_data_color_type = CAM_CTLR_COLOR_RGB565,
        .output_data_color_type = CAM_CTLR_COLOR_RGB565,
        .cam_data_width = 8,
        .dma_burst_size = DVP_DMA_BURST_BYTES,
        .pin_dont_init = true,
        .external_xtal = true,
    };
    result = esp_cam_new_dvp_ctlr(&config, camera);
    if (result == ESP_OK) {
        /* cam_hal_init resets CAM_CLK_INV during controller creation. */
        cam_ll_enable_invert_pclk(CAM_LL_GET_HW(0), true);
        REG_WRITE(LCDCAM_LC_DMA_INT_CLR_REG, LCDCAM_CAM_OVERFLOW_INT_CLR);
    }
    return result;
}

#endif
#endif
