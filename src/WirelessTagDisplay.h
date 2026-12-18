// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <Arduino.h>

#if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_IDF_TARGET_ESP32P4) && WT_HAS_DSI

#include "drivers/Display/ST7102.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_ldo_regulator.h"

/**
 * @brief ST7102 on the WT9932P4, P4X and P4C61 TINY DSI connector.
 * Use one instance at a time. Serialize calls including shutdown.
 */
class WirelessTagDisplay {
public:
    static constexpr int Width = wt_tiny::st7102::Width;
    static constexpr int Height = wt_tiny::st7102::Height;

    WirelessTagDisplay() = default;
    WirelessTagDisplay(const WirelessTagDisplay &) = delete;
    WirelessTagDisplay &operator=(const WirelessTagDisplay &) = delete;
    ~WirelessTagDisplay() { end(); }

    /**
     * @brief Configure 60 Hz RGB888 with one PSRAM frame and backlight off.
     * Success means the host sent the configuration. DSI writes cannot detect an absent panel.
     */
    bool begin();

    /**
     * @brief Start triple-buffered video preview with the backlight off.
     * Draw a complete frame with drawBitmap(), then call present() once.
     * Call end() before switching between begin() and beginPreview().
     */
    bool beginPreview();

    /** @brief Set DCS brightness from 0 (off) to 100. */
    bool setBrightness(unsigned percent);

    /**
     * @brief Copy a tightly packed RGB888 rectangle in B, G, R byte order.
     * The rectangle must fit the screen. The source can be reused on return.
     * In preview mode this writes to a back buffer. Redraw all changing
     * regions each frame because the three buffers rotate independently.
     */
    bool drawBitmap(int x, int y, int width, int height, const uint8_t *pixels, size_t bytes);

    /**
     * @brief Queue the assembled preview frame for the next DMA handover.
     * Requires at least one successful draw. A timeout waiting for the
     * previous handover keeps the current frame available for retry.
     */
    bool present();

    /** @brief Turn off the backlight and release owned resources. Safe to repeat. */
    bool end();

private:
    bool start(bool preview);
    bool startPanel(bool preview);
    bool writeBrightness(unsigned percent);

    static constexpr unsigned PageCount = 3;
    struct Preview {
        void *pages[PageCount] = {};
        unsigned back = 1; // The panel starts scanning page 0.
        uint32_t lastSubmit = 0;
        bool submitted = false;
        bool dirty = false;
    } preview_;

    esp_ldo_channel_handle_t phy_ = nullptr;
    esp_lcd_dsi_bus_handle_t bus_ = nullptr;
    esp_lcd_panel_io_handle_t io_ = nullptr;
    esp_lcd_panel_handle_t panel_ = nullptr;
    bool ready_ = false;
};

#endif
