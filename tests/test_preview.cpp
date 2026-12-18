// SPDX-License-Identifier: Apache-2.0
// Exercise the real display driver with controllable frame completion events.
#include <cassert>
#include <cstdint>
#include <cstring>

#define IRAM_ATTR
#define DRAM_ATTR
class TwoWire;
using esp_err_t = int;
constexpr int tskNO_AFFINITY = -1;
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

struct ppa_client_t {};
using ppa_client_handle_t = ppa_client_t *;
constexpr int PPA_OPERATION_SRM = 1, PPA_SRM_ROTATION_ANGLE_90 = 1, PPA_TRANS_MODE_BLOCKING = 1;
constexpr int PPA_SRM_COLOR_MODE_RGB565 = 1, PPA_SRM_COLOR_MODE_RGB888 = 2;
struct ppa_client_config_t { int oper_type; };
struct ppa_srm_oper_config_t {
    struct {
        const void *buffer;
        uint32_t pic_w, pic_h, block_w, block_h, block_offset_x, block_offset_y;
        int srm_cm;
    } in;
    struct {
        void *buffer;
        uint32_t buffer_size, pic_w, pic_h, block_offset_x, block_offset_y;
        int srm_cm;
    } out;
    int rotation_angle;
    float scale_x, scale_y;
    bool mirror_x, mirror_y, rgb_swap, byte_swap;
    int mode;
};

namespace {
uint8_t pages[3][640][480][3];
uint8_t cameraPixels[720][1280][2];
ppa_client_t scaler;
bool scalerActive, failRegisterScaler, failScale, failUnregisterScaler;
int registrations, conversions;
void *scaledPage;
int affinity = 0;
constexpr int dmaCore = 1;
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

int xPortGetCoreID() { return dmaCore; }
int xTaskGetCoreID(void *) { return affinity; }

int ppa_register_client(const ppa_client_config_t *config, ppa_client_handle_t *out) {
    assert(!scalerActive && config->oper_type == PPA_OPERATION_SRM);
    ++registrations;
    if (failRegisterScaler) return -1;
    *out = &scaler;
    scalerActive = true;
    return ESP_OK;
}
int ppa_do_scale_rotate_mirror(ppa_client_handle_t handle, const ppa_srm_oper_config_t *op) {
    assert(scalerActive && handle == &scaler);
    const auto &in = op->in;
    const auto &out = op->out;
    assert(in.buffer == cameraPixels && in.srm_cm == PPA_SRM_COLOR_MODE_RGB565);
    assert(in.pic_w == 2560 && in.pic_h == 360 && in.block_w == 1280 && in.block_h == 360);
    assert(in.pic_w * in.pic_h * 2 == sizeof(cameraPixels));
    assert(in.block_offset_x == 0 && in.block_offset_y == 0);
    assert(out.buffer_size == sizeof(pages[0]) && out.srm_cm == PPA_SRM_COLOR_MODE_RGB888);
    assert(out.pic_w == 480 && out.pic_h == 640 && out.block_offset_x == 60 && out.block_offset_y == 0);
    assert(op->rotation_angle == PPA_SRM_ROTATION_ANGLE_90 && op->scale_x == 0.5f && op->scale_y == 1.0f);
    assert(!op->mirror_x && !op->mirror_y && !op->rgb_swap && !op->byte_swap);
    assert(op->mode == PPA_TRANS_MODE_BLOCKING);
    ++conversions;
    scaledPage = out.buffer;
    return failScale ? -1 : ESP_OK;
}
int ppa_unregister_client(ppa_client_handle_t handle) {
    assert(scalerActive && handle == &scaler && resources == 4);
    if (failUnregisterScaler) return -1;
    scalerActive = false;
    return ESP_OK;
}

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

void testBitmapHandover() {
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

    // The previous submission was cross-core. Even a caller now pinned on the
    // DMA core must wait for two fresh events. A timeout preserves the page.
    autoRefresh = false;
    affinity = dmaCore;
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
    // Same-core submission needs exactly one new EOF, even if the caller changes.
    affinity = tskNO_AFFINITY;
    assert(display.drawBitmap(0, 0, 2, 1, pixels, sizeof(pixels)));
    assert(!display.present() && draws == 4);
    completeFrame();
    assert(display.present() && submitted == pages[0] && draws == 5);
    // An unpinned submitter gets the conservative two-event handover.
    assert(display.drawBitmap(0, 0, 2, 1, pixels, sizeof(pixels)));
    completeFrame();
    assert(!display.present() && draws == 5);
    completeFrame();
    assert(display.present() && submitted == pages[1] && draws == 6);
    autoRefresh = true;
    // Closing with a partial frame must discard it before the next session.
    assert(display.drawBitmap(0, 0, 2, 1, pixels, sizeof(pixels)));
    assert(display.end() && !display.present() && resources == 0);
    assert(display.beginPreview() && !display.present() && display.end());
    assert(display.begin() && buffers == 1 && display.end());
    assert(resources == 0 && registrations == 0);
}

void testCameraFrames() {
    WirelessTagDisplay display;
    using Frame = WirelessTagCamera::Frame;
    const Frame frame = {&cameraPixels[0][0][0], sizeof(cameraPixels), 1280, 720, false, 0};
    assert(!display.drawCameraFrame(frame));
    assert(display.begin() && !display.drawCameraFrame(frame) && display.end());
    affinity = dmaCore;
    assert(display.beginPreview());
    autoRefresh = false;
    Frame invalid = frame;
    invalid.data = nullptr;
    assert(!display.drawCameraFrame(invalid));
    invalid = frame;
    invalid.bigEndian = true;
    assert(!display.drawCameraFrame(invalid));
    invalid = frame;
    --invalid.size;
    assert(!display.drawCameraFrame(invalid));
    invalid = frame;
    --invalid.width;
    assert(!display.drawCameraFrame(invalid));
    invalid = frame;
    --invalid.height;
    assert(!display.drawCameraFrame(invalid));
    assert(!display.present() && registrations == 0);

    // Neither a failed client registration nor a failed conversion queues a
    // partial page. A retry should still target the first free page.
    failRegisterScaler = true;
    assert(!display.drawCameraFrame(frame) && !display.present());
    assert(registrations == 1 && !scalerActive && conversions == 0);
    failRegisterScaler = false;
    failScale = true;
    assert(!display.drawCameraFrame(frame) && !display.present());
    assert(scalerActive && conversions == 1 && scaledPage == pages[1]);
    failScale = false;

    const uint32_t initialCount = display.refreshCount();
    const int initialDraws = draws;
    for (unsigned i = 0; i < 4; ++i) {
        assert(display.drawCameraFrame(frame) && scaledPage == pages[(i + 1) % 3]);
        if (i) completeFrame();
        assert(display.refreshCount() - initialCount == i);
        assert(display.present() && submitted == scaledPage && !display.present());
    }
    assert(draws == initialDraws + 4 && registrations == 2 && conversions == 5);

    // Keep resources alive if PPA teardown fails so end() can be retried.
    failUnregisterScaler = true;
    assert(!display.end() && scalerActive && resources == 4 && !display.drawCameraFrame(frame));
    failUnregisterScaler = false;
    assert(display.end() && !scalerActive && resources == 0);
    autoRefresh = true;
    assert(display.beginPreview() && display.drawCameraFrame(frame));
    assert(registrations == 3 && scaledPage == pages[1]);
    assert(display.end() && display.end() && !scalerActive && resources == 0);
}

int main() {
    testBitmapHandover();
    testCameraFrames();
}
