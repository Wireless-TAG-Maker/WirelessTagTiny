// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "WirelessTagDisplay.h"

#if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_IDF_TARGET_ESP32P4) && WT_HAS_DSI

#include <atomic>
#include <cstring>
#include "esp_lcd_panel_commands.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"

namespace {

// ESP-IDF resets the DSI peripheral on every new bus, even when it is in use.
std::atomic_flag dsiInUse = ATOMIC_FLAG_INIT;

// Only one DSI panel can be active. Keep the ISR independent of the display
// object's lifetime and of PSRAM, including during panel teardown.
static_assert(__atomic_always_lock_free(sizeof(uint32_t), nullptr));
DRAM_ATTR uint32_t completedFrames;
DRAM_ATTR int interruptCore = -1;

bool IRAM_ATTR onFrameComplete(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t *, void *) {
    __atomic_store_n(&interruptCore, xPortGetCoreID(), __ATOMIC_RELAXED);
    __atomic_add_fetch(&completedFrames, 1, __ATOMIC_RELEASE);
    return false;
}

uint32_t frameCount() {
    return __atomic_load_n(&completedFrames, __ATOMIC_ACQUIRE);
}

bool waitForFrames(uint32_t since, uint32_t count) {
    const uint32_t start = millis();
    while (uint32_t(frameCount() - since) < count) {
        if (uint32_t(millis() - start) >= 250) {
            return false;
        }
        delay(1);
    }
    return true;
}

struct Command {
    uint8_t reg;
    uint8_t length;
    uint8_t delayMs;
    uint8_t data[48];
};

constexpr Command initCommands[] = {
    // Software reset, page 1, RGB order and 24 bpp as in esp_lcd_st7102 1.0.4.
    {LCD_CMD_SWRESET, 0, 120, {}},
    {0xF0, 1, 0, {0x00}},
    {LCD_CMD_MADCTL, 1, 0, {0x00}},
    {LCD_CMD_COLMOD, 1, 0, {0x77}},

    // WT_BSP v2.0, wt_bsp_dsi.c, s_st7102_init for the 480 x 640 module.
    {0x28, 0, 0, {}},
    {0x10, 0, 0, {}},
    {0x99, 3, 0, {0x71, 0x02, 0xA2}},
    {0x99, 3, 0, {0x71, 0x02, 0xA3}},
    {0x99, 3, 0, {0x71, 0x02, 0xA4}},
    {0xA4, 1, 0, {0x31}},
    {0xB0, 7, 0, {0x22, 0x43, 0x1E, 0x43, 0x2F, 0x57, 0x57}},
    {0xB7, 2, 0, {0x7D, 0x7D}},
    {0xBF, 2, 0, {0x7A, 0x7A}},
    {0xC8, 37, 0, {
        0x00, 0x00, 0x13, 0x23, 0x3E, 0x00, 0x6A, 0x03, 0xB0, 0x06, 0x11, 0x0F,
        0x07, 0x85, 0x03, 0x21, 0xD5, 0x01, 0x18, 0x00, 0x22, 0x56, 0x0F, 0x98,
        0x0A, 0x32, 0xF8, 0x0D, 0x48, 0x0F, 0xF3, 0x80, 0x0F, 0xAC, 0xC1, 0x03,
        0xC4
    }},
    {0xC9, 37, 0, {
        0x00, 0x00, 0x13, 0x23, 0x3E, 0x00, 0x6A, 0x03, 0xB0, 0x06, 0x11, 0x0F,
        0x07, 0x85, 0x03, 0x21, 0xD5, 0x01, 0x18, 0x00, 0x22, 0x56, 0x0F, 0x98,
        0x0A, 0x32, 0xF8, 0x0D, 0x48, 0x0F, 0xF3, 0x80, 0x0F, 0xAC, 0xC1, 0x03,
        0xC4
    }},
    {0xD7, 6, 0, {0x10, 0x0C, 0x02, 0x19, 0x40, 0x40}},
    {0xA3, 32, 0, {
        0x40, 0x03, 0x80, 0xCF, 0x44, 0x00, 0x00, 0x00, 0x02, 0x05, 0x6F, 0x6F,
        0x00, 0x1A, 0x00, 0x45, 0x05, 0x00, 0x00, 0x00, 0x00, 0x46, 0x00, 0x00,
        0x02, 0x20, 0x52, 0x00, 0x05, 0x00, 0x00, 0xFF
    }},
    {0xA6, 44, 0, {
        0x02, 0x00, 0x24, 0x55, 0x35, 0x00, 0x38, 0x00, 0x97, 0x97, 0x00, 0x24,
        0x55, 0x36, 0x00, 0x37, 0x00, 0x97, 0x97, 0x02, 0xAC, 0x51, 0x3A, 0x00,
        0x00, 0x00, 0x97, 0x97, 0x00, 0xAC, 0x21, 0x00, 0x0B, 0x00, 0x00, 0x97,
        0x97, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00
    }},
    {0xA7, 48, 0, {
        0x19, 0x19, 0x00, 0x64, 0x40, 0x07, 0x16, 0x40, 0x00, 0x04, 0x03, 0x97,
        0x97, 0x00, 0x64, 0x40, 0x25, 0x34, 0x00, 0x00, 0x02, 0x01, 0x97, 0x97,
        0x00, 0x64, 0x40, 0x4B, 0x5A, 0x00, 0x00, 0x02, 0x01, 0x97, 0x97, 0x00,
        0x24, 0x40, 0x69, 0x78, 0x00, 0x00, 0x00, 0x00, 0x97, 0x97, 0x00, 0x44
    }},
    {0xAC, 37, 0, {
        0x11, 0x08, 0x13, 0x0A, 0x18, 0x1A, 0x1B, 0x00, 0x06, 0x03, 0x19, 0x1B,
        0x1B, 0x1B, 0x18, 0x1B, 0x10, 0x09, 0x12, 0x0B, 0x18, 0x1A, 0x1B, 0x02,
        0x06, 0x01, 0x19, 0x1B, 0x1B, 0x1B, 0x18, 0x1B, 0xFF, 0x67, 0xFF, 0x67,
        0x00
    }},
    {0xAD, 7, 0, {0xCC, 0x40, 0x46, 0x11, 0x04, 0x6F, 0x6F}},
    {0xE8, 14, 0, {
        0x30, 0x07, 0x00, 0xB3, 0xB3, 0x9C, 0x00, 0xE2, 0x04, 0x00, 0x00, 0x00,
        0x00, 0xEF
    }},
    {0x75, 2, 0, {0x03, 0x04}},
    {0xE7, 33, 0, {
        0x8B, 0x3C, 0x00, 0x0C, 0xF0, 0x5D, 0x00, 0x5D, 0x00, 0x5D, 0x00, 0x5D,
        0x00, 0xFF, 0x00, 0x08, 0x7B, 0x00, 0x00, 0xC8, 0x6A, 0x5A, 0x08, 0x1A,
        0x3C, 0x00, 0x71, 0x01, 0x8C, 0x01, 0x7F, 0xF0, 0x22
    }},
    {0xE9, 9, 0, {0x3C, 0x7F, 0x08, 0x0D, 0x1A, 0x7A, 0x22, 0x1A, 0x33}},
    {0x99, 3, 0, {0x71, 0x02, 0x00}},
    {0x11, 0, 120, {}},
    {0x29, 0, 20, {}},
    {0x35, 1, 0, {0x00}},
};

} // namespace

bool WirelessTagDisplay::begin() {
    return start(false);
}

bool WirelessTagDisplay::beginPreview() {
    return start(true);
}

bool WirelessTagDisplay::start(bool preview) {
    if (ready_) {
        return preview == (preview_.pages[0] != nullptr);
    }
    if (!end()) {
        return false;
    }
    if (!startPanel(preview) || !writeBrightness(0)) {
        end();
        return false;
    }
    ready_ = true;
    return true;
}

bool WirelessTagDisplay::startPanel(bool preview) {
    if (dsiInUse.test_and_set()) {
        return false;
    }

    // The DSI and CSI PHYs share fixed-voltage LDO3. Retain our own reference.
    esp_ldo_channel_config_t phy = {};
    phy.chan_id = 3;
    phy.voltage_mv = 2500;
    if (esp_ldo_acquire_channel(&phy, &phy_) != ESP_OK) {
        dsiInUse.clear();
        return false;
    }

    esp_lcd_dsi_bus_config_t bus = {};
    bus.bus_id = 0;
    bus.num_data_lanes = 2;
    bus.lane_bit_rate_mbps = 1000;
    if (esp_lcd_new_dsi_bus(&bus, &bus_) != ESP_OK) {
        return false;
    }

    esp_lcd_dbi_io_config_t io = {};
    io.lcd_cmd_bits = 8;
    io.lcd_param_bits = 8;
    if (esp_lcd_new_panel_io_dbi(bus_, &io, &io_) != ESP_OK) {
        return false;
    }

    // WT_BSP v2.0 ST7102 60 Hz preset, 562 pixel clocks on each of 791 lines.
    esp_lcd_dpi_panel_config_t dpi = {};
    dpi.dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_PLL_F160M;
    dpi.dpi_clock_freq_mhz = 160.0f / 6.0f;
    dpi.in_color_format = LCD_COLOR_FMT_RGB888;
    dpi.out_color_format = LCD_COLOR_FMT_RGB888;
    dpi.num_fbs = preview ? PageCount : 1;
    dpi.video_timing.h_size = Width;
    dpi.video_timing.v_size = Height;
    dpi.video_timing.hsync_back_porch = 40;
    dpi.video_timing.hsync_pulse_width = 2;
    dpi.video_timing.hsync_front_porch = 40;
    dpi.video_timing.vsync_back_porch = 10;
    dpi.video_timing.vsync_pulse_width = 2;
    dpi.video_timing.vsync_front_porch = 139;
    if (esp_lcd_new_panel_dpi(bus_, &dpi, &panel_) != ESP_OK) {
        return false;
    }

    // Avoid the optional DCS ID read. The P4 HAL waits for a reply indefinitely.
    for (const Command &cmd : initCommands) {
        if (esp_lcd_panel_io_tx_param(io_, cmd.reg, cmd.length ? cmd.data : nullptr, cmd.length) != ESP_OK) {
            return false;
        }
        if (cmd.delayMs) {
            delay(cmd.delayMs);
        }
    }
    if (esp_lcd_panel_init(panel_) != ESP_OK) {
        return false;
    }
    if (!preview) {
        return true;
    }

    auto &pages = preview_.pages;
    if (esp_lcd_dpi_panel_get_frame_buffer(panel_, PageCount, &pages[0], &pages[1], &pages[2]) != ESP_OK) {
        return false;
    }
    esp_lcd_dpi_panel_event_callbacks_t callbacks = {};
    callbacks.on_frame_buf_complete = onFrameComplete;
    return esp_lcd_dpi_panel_register_event_callbacks(panel_, &callbacks, nullptr) == ESP_OK &&
           waitForFrames(frameCount(), 1);
}

bool WirelessTagDisplay::writeBrightness(unsigned percent) {
    const uint8_t control = wt_tiny::st7102::backlightControl(percent);
    const uint8_t brightness = wt_tiny::st7102::brightness(percent);
    return esp_lcd_panel_io_tx_param(io_, 0x53, &control, 1) == ESP_OK &&
           esp_lcd_panel_io_tx_param(io_, LCD_CMD_WRDISBV, &brightness, 1) == ESP_OK;
}

bool WirelessTagDisplay::setBrightness(unsigned percent) {
    return ready_ && percent <= 100 && writeBrightness(percent);
}

bool WirelessTagDisplay::drawBitmap(int x, int y, int width, int height, const uint8_t *pixels, size_t bytes) {
    if (!ready_ || !wt_tiny::st7102::validBitmap(x, y, width, height, pixels, bytes)) {
        return false;
    }
    if (!preview_.pages[0]) {
        return esp_lcd_panel_draw_bitmap(panel_, x, y, x + width, y + height, pixels) == ESP_OK;
    }

    auto *page = static_cast<uint8_t *>(preview_.pages[preview_.back]);
    for (int row = 0; row < height; ++row) {
        std::memcpy(page + ((y + row) * Width + x) * 3, pixels + row * width * 3, width * 3);
    }
    preview_.dirty = true;
    return true;
}

uint32_t WirelessTagDisplay::refreshCount() const {
    return ready_ && preview_.pages[0] ? frameCount() : 0;
}

bool WirelessTagDisplay::drawCameraFrame(const WirelessTagCamera::Frame &frame) {
    if (!ready_ || !preview_.pages[0] || !frame.data || frame.bigEndian ||
        frame.width != 1280 || frame.height != 720 || frame.size < 1280U * 720 * 2) {
        return false;
    }
    if (!preview_.scaler) {
        ppa_client_config_t config = {};
        config.oper_type = PPA_OPERATION_SRM;
        if (ppa_register_client(&config, &preview_.scaler) != ESP_OK) {
            return false;
        }
    }

    ppa_srm_oper_config_t op = {};
    op.in.buffer = frame.data;
    // Two sensor rows per DMA stride select the same even lines as the
    // original preview. PPA only needs to read and rotate half the pixels.
    op.in.pic_w = frame.width * 2;
    op.in.block_w = frame.width;
    op.in.pic_h = op.in.block_h = frame.height / 2;
    op.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    op.out.buffer = preview_.pages[preview_.back];
    op.out.buffer_size = Width * Height * 3;
    op.out.pic_w = Width;
    op.out.pic_h = Height;
    op.out.block_offset_x = (Width - frame.height / 2) / 2;
    op.out.srm_cm = PPA_SRM_COLOR_MODE_RGB888;
    op.rotation_angle = PPA_SRM_ROTATION_ANGLE_90;
    op.scale_x = 0.5f;
    op.scale_y = 1.0f;
    op.mode = PPA_TRANS_MODE_BLOCKING;
    if (ppa_do_scale_rotate_mirror(preview_.scaler, &op) != ESP_OK) {
        return false;
    }
    preview_.dirty = true;
    return true;
}

bool WirelessTagDisplay::present() {
    if (!ready_ || !preview_.dirty) {
        return false;
    }
    // At most two pages are in use by DMA (scanning and queued). An EOF
    // already in flight on the other core can still refer to the old page.
    if (preview_.pending && !waitForFrames(preview_.lastSubmit, preview_.pending)) {
        return false;
    }
    // Passing the panel's own full page makes IDF flush it and switch pages
    // at a frame boundary. An external pointer would copy into the live page.
    if (esp_lcd_panel_draw_bitmap(panel_, 0, 0, Width, Height, preview_.pages[preview_.back]) != ESP_OK) {
        return false;
    }
    preview_.lastSubmit = frameCount();
    // An ISR on the submitting task's own core cannot still be in flight.
    // Otherwise allow one extra EOF before reusing the oldest page.
    const int taskCore = xTaskGetCoreID(nullptr);
    const int eofCore = __atomic_load_n(&interruptCore, __ATOMIC_RELAXED);
    preview_.pending = (taskCore != tskNO_AFFINITY && taskCore == eofCore) ? 1U : 2U;
    preview_.dirty = false;
    preview_.back = (preview_.back + 1) % PageCount;
    return true;
}

bool WirelessTagDisplay::end() {
    // Continue on backlight failure. On a resource failure, keep its parents
    // and handles so the caller can retry without touching freed memory.
    ready_ = false;
    if (preview_.scaler) {
        if (ppa_unregister_client(preview_.scaler) != ESP_OK) {
            return false;
        }
        preview_.scaler = nullptr;
    }
    bool dark = true;
    if (panel_) {
        dark = writeBrightness(0);
        if (esp_lcd_panel_del(panel_) != ESP_OK) {
            return false;
        }
        panel_ = nullptr;
        preview_ = {};
    }
    if (io_) {
        if (esp_lcd_panel_io_del(io_) != ESP_OK) {
            return false;
        }
        io_ = nullptr;
    }
    if (bus_) {
        if (esp_lcd_del_dsi_bus(bus_) != ESP_OK) {
            return false;
        }
        bus_ = nullptr;
    }
    if (phy_) {
        if (esp_ldo_release_channel(phy_) != ESP_OK) {
            return false;
        }
        phy_ = nullptr;
        dsiInUse.clear();
    }
    return dark;
}

#endif
