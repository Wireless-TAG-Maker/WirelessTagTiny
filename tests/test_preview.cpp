// SPDX-License-Identifier: Apache-2.0
// Exercise the real display driver with controllable frame completion events.
#include <cassert>
#include <cstdint>
#include <cstring>

#define IRAM_ATTR
#define DRAM_ATTR
constexpr int ESP_OK = 0, LCD_CMD_WRDISBV = 0x51;
constexpr int LCD_CMD_SWRESET = 0x01, LCD_CMD_MADCTL = 0x36, LCD_CMD_COLMOD = 0x3a;
constexpr int MIPI_DSI_DPI_CLK_SRC_PLL_F160M = 1, LCD_COLOR_FMT_RGB888 = 1;
using esp_ldo_channel_handle_t = void *;
using esp_lcd_dsi_bus_handle_t = void *;
using esp_lcd_panel_io_handle_t = void *;
using esp_lcd_panel_handle_t = void *;
struct esp_ldo_channel_config_t { int chan_id, voltage_mv; };
struct esp_lcd_dsi_bus_config_t { int bus_id, num_data_lanes, lane_bit_rate_mbps; };
struct esp_lcd_dbi_io_config_t { int lcd_cmd_bits, lcd_param_bits; };
struct esp_lcd_dpi_panel_config_t {
    int dpi_clk_src, in_color_format, out_color_format, num_fbs;
    float dpi_clock_freq_mhz;
    struct {
        int h_size, v_size, hsync_back_porch, hsync_pulse_width, hsync_front_porch;
        int vsync_back_porch, vsync_pulse_width, vsync_front_porch;
    } video_timing;
};
struct esp_lcd_dpi_panel_event_data_t {};
struct esp_lcd_dpi_panel_event_callbacks_t {
    bool (*on_frame_buf_complete)(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t *, void *);
};

namespace {
uint8_t pages[3][640][480][3];
esp_lcd_dpi_panel_event_callbacks_t callbacks;
bool autoRefresh = true, failRegistration = false, failDraw = false;
int resources, buffers, draws;
uint32_t ticks;
const void *submitted;

void completeFrame() {
    assert(callbacks.on_frame_buf_complete);
    callbacks.on_frame_buf_complete(&pages, nullptr, nullptr);
}
} // namespace

uint32_t millis() { return ticks; }
void delay(uint32_t ms) {
    ticks += ms;
    if (autoRefresh && callbacks.on_frame_buf_complete) completeFrame();
}

int acquire(void **out) { *out = &pages; ++resources; return ESP_OK; }
int esp_ldo_acquire_channel(const esp_ldo_channel_config_t *, void **out) { return acquire(out); }
int esp_lcd_new_dsi_bus(const esp_lcd_dsi_bus_config_t *, void **out) { return acquire(out); }
int esp_lcd_new_panel_io_dbi(void *, const esp_lcd_dbi_io_config_t *, void **out) { return acquire(out); }
int esp_lcd_new_panel_dpi(void *, const esp_lcd_dpi_panel_config_t *cfg, void **out) {
    buffers = cfg->num_fbs;
    return acquire(out);
}
int esp_lcd_panel_init(void *) { return ESP_OK; }
int esp_lcd_panel_io_tx_param(void *, int, const void *, size_t) { return ESP_OK; }
int esp_lcd_dpi_panel_get_frame_buffer(void *, unsigned count, void **a, void **b, void **c) {
    assert(buffers == 3 && count == 3);
    *a = pages[0];
    *b = pages[1];
    *c = pages[2];
    return ESP_OK;
}
int esp_lcd_dpi_panel_register_event_callbacks(void *, const esp_lcd_dpi_panel_event_callbacks_t *cb, void *ctx) {
    assert(!ctx);
    if (failRegistration) return -1;
    callbacks = *cb;
    return ESP_OK;
}
int esp_lcd_panel_draw_bitmap(void *, int x, int y, int right, int bottom, const void *data) {
    if (buffers == 3) assert(x == 0 && y == 0 && right == 480 && bottom == 640);
    ++draws;
    submitted = data;
    return failDraw ? -1 : ESP_OK;
}
int esp_lcd_panel_del(void *) { callbacks = {}; --resources; return ESP_OK; }
int esp_lcd_panel_io_del(void *) { --resources; return ESP_OK; }
int esp_lcd_del_dsi_bus(void *) { --resources; return ESP_OK; }
int esp_ldo_release_channel(void *) { --resources; return ESP_OK; }

#include "drivers/Display/Display.cpp"

int main() {
    WirelessTagDisplay display;
    uint8_t pixels[] = {1, 2, 3, 4, 5, 6};
    assert(display.begin() && display.begin() && !display.beginPreview());
    assert(buffers == 1 && !callbacks.on_frame_buf_complete);
    assert(display.drawBitmap(0, 0, 1, 2, pixels, sizeof(pixels)));
    assert(draws == 1 && submitted == pixels && !display.present());
    assert(display.end() && resources == 0);

    failRegistration = true;
    assert(!display.beginPreview() && resources == 0);
    failRegistration = false;
    autoRefresh = false;
    assert(!display.beginPreview() && resources == 0);
    autoRefresh = true;
    assert(display.beginPreview() && display.beginPreview() && !display.begin());
    assert(!display.drawBitmap(479, 639, 1, 2, pixels, sizeof(pixels)));
    assert(!display.present());

    // The first page in use by DMA is page zero. Copy both rows to page one.
    assert(display.drawBitmap(479, 638, 1, 2, pixels, sizeof(pixels)));
    assert(display.drawBitmap(0, 0, 2, 1, pixels, sizeof(pixels)));
    assert(!std::memcmp(pages[1][638][479], pixels, 3));
    assert(!std::memcmp(pages[1][639][479], pixels + 3, 3));
    assert(!std::memcmp(pages[1][0], pixels, sizeof(pixels)));
    assert(!pages[0][0][0][0] && !pages[2][0][0][0] && draws == 1);
    assert(display.present() && submitted == pages[1] && draws == 2);
    assert(!display.present());

    // One new EOF is insufficient. A timeout must leave the pending page intact.
    autoRefresh = false;
    assert(display.drawBitmap(0, 0, 2, 1, pixels, sizeof(pixels)));
    completeFrame();
    ticks = UINT32_MAX - 100;
    const uint32_t start = millis();
    assert(!display.present() && draws == 2 && millis() - start >= 250);
    completeFrame();
    failDraw = true;
    assert(!display.present() && submitted == pages[2] && draws == 3);
    failDraw = false;
    assert(display.present() && submitted == pages[2] && draws == 4);
    autoRefresh = true;
    assert(display.drawBitmap(0, 0, 2, 1, pixels, sizeof(pixels)));
    assert(display.present() && submitted == pages[0] && draws == 5);
    // Closing with a partial frame must discard it before the next session.
    assert(display.drawBitmap(0, 0, 2, 1, pixels, sizeof(pixels)));
    assert(display.end() && !display.present() && resources == 0);
    assert(display.beginPreview() && !display.present() && display.end());
    assert(display.begin() && buffers == 1 && display.end());
    assert(resources == 0);
}
