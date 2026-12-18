// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include <string.h>
#include "mock.h"
#include "Sensor.c"

static wtt_sensor_t sensor;

static void reset_bus(void)
{
    assert(!fake.attached && !fake.detected && !fake.streaming && !sensor.device && !sensor.stop_required);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    assert(!sensor.io);
#endif
    memset(&fake, 0, sizeof(fake));
}

static int start(void)
{
    int result = wtt_sensor_configure(&sensor, &bus);
    if (result != ESP_OK) return result;
    assert(!fake.streaming && fake.attached);
    return wtt_sensor_stream(&sensor, true);
}

#if defined(CONFIG_IDF_TARGET_ESP32S31)
static unsigned reg16(unsigned page, unsigned reg)
{
    return (fake.regs[page][reg] << 8) | fake.regs[page][reg + 1];
}

static void check_gc2145(void)
{
    assert(fake.page == 0 && fake.ticks >= 13);
    assert(fake.regs[0][0x84] == 6 && fake.regs[1][0x0b] == 0x21);
    assert(reg16(0, 0x97) == 1280 && reg16(0, 0x95) == 720);
    assert(reg16(0, 0x05) == 342 && reg16(0, 0x07) == 17);
    assert(reg16(1, 0x25) == 230);
    for (unsigned r = 0x27; r <= 0x2d; r += 2) assert(reg16(1, r) == 690);
}
#else
static void check_sc2336(void)
{
    const esp_cam_sensor_format_t *mode = fake.mode;
    if (!sensor.preview) {
        assert(fake.queried && mode == &modes[1]);
        return;
    }

    // Arduino's format list contains only RAW8 at 30 fps. Preview supplies
    // its own RAW10 table directly to the detected SC2336.
    assert(!fake.queried && mode && mode->format == ESP_CAM_SENSOR_PIXFORMAT_RAW10);
    assert(mode->port == ESP_CAM_SENSOR_MIPI_CSI && mode->xclk == 24000000);
    assert(mode->mipi_info.lane_num == 2 && !mode->mipi_info.line_sync_en);
    assert(mode->mipi_info.mipi_clk == 405000000);
    assert(mode->width == 1280 && mode->height == 720 && mode->fps == 60);
    assert(mode->isp_info && mode->isp_info->isp_v1_info.bayer_type == ESP_CAM_SENSOR_BAYER_BGGR);
    const esp_cam_sensor_isp_info_t *info = mode->isp_info;
    assert(info->isp_v1_info.pclk == 81000000 && info->isp_v1_info.tline_ns == 22222);
    assert(info->isp_v1_info.hts * info->isp_v1_info.vts * mode->fps == info->isp_v1_info.pclk);

    // Check the effective sensor writes against the timing given to the ISP.
    const sc2336_reginfo_t *table = mode->regs;
    assert(table && mode->regs_size == sizeof(sc2336_720p60_regs) / sizeof(*table));
    assert(table[0].reg == 0x0103 && table[0].val == 1);
    assert(table[mode->regs_size - 1].reg == 0xffff);
    uint8_t reg[65536] = {0};
    for (size_t i = 0; i + 1 < mode->regs_size; ++i) {
        assert(table[i].reg != 0xffff);
        reg[table[i].reg] = table[i].val;
    }
    assert(reg[0x0100] == 0 && reg[0x301f] == 0x30);
    assert((reg[0x3208] << 8 | reg[0x3209]) == mode->width);
    assert((reg[0x320a] << 8 | reg[0x320b]) == mode->height);
    assert((reg[0x320c] << 8 | reg[0x320d]) == info->isp_v1_info.hts);
    assert((reg[0x320e] << 8 | reg[0x320f]) == info->isp_v1_info.vts);
    int lines = (reg[0x3e00] & 15) << 12 | reg[0x3e01] << 4 | reg[0x3e02] >> 4;
    assert(lines == 222 && lines == info->isp_v1_info.exp_def && lines <= info->isp_v1_info.vts - 6);
}
#endif

static void run_tests(const char *chip)
{
    reset_bus();
    fake.bad_id = true;
    assert(start() == ESP_ERR_NOT_FOUND);
    assert(wtt_sensor_close(&sensor) == ESP_OK);
    assert(fake.stops == 0);

    reset_bus();
    assert(start() == ESP_OK && fake.streaming);
#if defined(CONFIG_IDF_TARGET_ESP32S31)
    check_gc2145();
#else
    check_sc2336();
#endif
    unsigned calls = fake.calls;
    assert(wtt_sensor_configure(&sensor, &bus) == ESP_ERR_INVALID_STATE);
    assert(wtt_sensor_close(&sensor) == ESP_OK);
    assert(wtt_sensor_close(&sensor) == ESP_OK);

    // Fail each bus or vendor driver call in turn, including stream enable.
    for (unsigned i = 1; i <= calls; ++i) {
        reset_bus();
        fake.fail_at = i;
        assert(start() != ESP_OK);
        assert(wtt_sensor_close(&sensor) == ESP_OK);
    }

    reset_bus();
    assert(start() == ESP_OK);
    fake.fail_stop = true;
    assert(wtt_sensor_close(&sensor) == IO_FAILURE);
    assert(!fake.attached);

    reset_bus();
    assert(start() == ESP_OK);
    fake.fail_release = true;
    assert(wtt_sensor_close(&sensor) == IO_FAILURE && fake.attached);
    fake.fail_release = false;
    assert(wtt_sensor_close(&sensor) == ESP_OK);
    reset_bus();
    printf("%s sensor tests passed, including %u injected failures\n", chip, calls);
}

int main(void)
{
    assert(wtt_sensor_close(&sensor) == ESP_OK);
    assert(wtt_sensor_configure(NULL, &bus) == ESP_ERR_INVALID_ARG);
    reset_bus();
    fake.bad_mode = true;
    assert(start() != ESP_OK);
    assert(wtt_sensor_close(&sensor) == ESP_OK);

#if defined(CONFIG_IDF_TARGET_ESP32S31)
    run_tests("ESP32-S31");
#else
    run_tests("ESP32-P4 720p30");
    sensor.preview = true;
    run_tests("ESP32-P4 720p60");
#endif
    return 0;
}
