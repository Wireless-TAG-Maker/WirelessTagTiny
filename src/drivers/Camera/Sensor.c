// SPDX-License-Identifier: Apache-2.0
#include "Sensor.h"

#if defined(CONFIG_IDF_TARGET_ESP32P4) || defined(CONFIG_IDF_TARGET_ESP32S31)
#include <stddef.h>
#include "esp_check.h"

#define SCCB_TIMEOUT_MS 100
static const char *const TAG = "WTT.Sensor";

#if defined(CONFIG_IDF_TARGET_ESP32P4)

#include "esp_cam_sensor.h"
#include "esp_sccb_i2c.h"
#include "SC2336Preview.h"

// Use the SDK's SC2336 driver for both modes. Arduino-ESP32 4.0.0
// only lists the 30 fps mode, so preview supplies its own format.
static esp_err_t configure_mode(wtt_sensor_t *sensor, i2c_master_bus_handle_t bus)
{
    const sccb_i2c_config_t io_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = WTT_SENSOR_ADDRESS,
        .scl_speed_hz = 400000,
        .addr_bits_width = 16,
        .val_bits_width = 8,
    };
    ESP_RETURN_ON_ERROR(sccb_new_i2c_io(bus, &io_config, &sensor->io), TAG, "SCCB init");
    esp_cam_sensor_config_t config = {
        .sccb_handle = sensor->io,
        .reset_pin = GPIO_NUM_NC,
        .pwdn_pin = GPIO_NUM_NC,
        .xclk_pin = GPIO_NUM_NC,
        .sensor_port = ESP_CAM_SENSOR_MIPI_CSI,
    };
    sensor->device = sc2336_detect(&config);
    if (!sensor->device) {
        return ESP_ERR_NOT_FOUND;
    }

    if (sensor->preview) {
        sensor->stop_required = true;
        return esp_cam_sensor_set_format(sensor->device, &sc2336_720p60);
    }

    esp_cam_sensor_format_array_t modes = {0};
    ESP_RETURN_ON_ERROR(esp_cam_sensor_query_format(sensor->device, &modes), TAG, "SC2336 modes");
    for (uint32_t i = 0; i < modes.count; ++i) {
        const esp_cam_sensor_format_t *mode = &modes.format_array[i];
        if (mode->port == ESP_CAM_SENSOR_MIPI_CSI && mode->format == ESP_CAM_SENSOR_PIXFORMAT_RAW8 &&
            mode->width == 1280 && mode->height == 720 && mode->fps == 30 && mode->xclk == 24000000 &&
            mode->mipi_info.lane_num == 2 && !mode->mipi_info.line_sync_en &&
            mode->mipi_info.mipi_clk == WTT_CSI_LANE_MBPS * 1000000U && mode->isp_info &&
            mode->isp_info->isp_v1_info.bayer_type == ESP_CAM_SENSOR_BAYER_BGGR) {
            sensor->stop_required = true;
            return esp_cam_sensor_set_format(sensor->device, mode);
        }
    }
    return ESP_ERR_NOT_SUPPORTED;
}

static esp_err_t set_stream(wtt_sensor_t *sensor, bool enable)
{
    int value = enable;
    return esp_cam_sensor_ioctl(sensor->device, ESP_CAM_SENSOR_IOC_S_STREAM, &value);
}

#else

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "SensorGC2145.h"

static void delay_ms(uint32_t ms)
{
    // Allow a partial first tick so the sensor always sees the full delay.
    vTaskDelay((ms * configTICK_RATE_HZ + 999U) / 1000U + 1U);
}

static esp_err_t write_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t value)
{
    const uint8_t bytes[] = {reg, value};
    return i2c_master_transmit(dev, bytes, sizeof(bytes), SCCB_TIMEOUT_MS);
}

static esp_err_t check_reg(i2c_master_dev_handle_t dev, uint8_t reg, uint8_t expected,
                           esp_err_t mismatch)
{
    uint8_t value;
    ESP_RETURN_ON_ERROR(i2c_master_transmit_receive(dev, &reg, 1, &value, 1, SCCB_TIMEOUT_MS),
                        TAG, "GC2145 read 0x%02x", reg);
    ESP_RETURN_ON_FALSE(value == expected, mismatch, TAG,
                        "GC2145 reg 0x%02x: expected 0x%02x, got 0x%02x", reg, expected, value);
    return ESP_OK;
}

static esp_err_t configure_mode(wtt_sensor_t *sensor, i2c_master_bus_handle_t bus)
{
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = WTT_SENSOR_ADDRESS,
        .scl_speed_hz = 100000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &config, &sensor->device), TAG, "SCCB init");
    i2c_master_dev_handle_t dev = sensor->device;

    // Other sensors may ACK at 0x3c. Never apply the table until both ID bytes match.
    ESP_RETURN_ON_ERROR(write_reg(dev, 0xfe, 0), TAG, "GC2145 page 0");
    ESP_RETURN_ON_ERROR(check_reg(dev, 0xf0, 0x21, ESP_ERR_NOT_FOUND), TAG, "GC2145 ID high");
    ESP_RETURN_ON_ERROR(check_reg(dev, 0xf1, 0x45, ESP_ERR_NOT_FOUND), TAG, "GC2145 ID low");

    sensor->stop_required = true;
    for (size_t i = 0; i < sizeof(gc2145_720p) / sizeof(gc2145_720p[0]); ++i) {
        const gc2145_setting_t entry = gc2145_720p[i];
        if (entry.reg == 0xff) {
            delay_ms(entry.value);
        } else {
            ESP_RETURN_ON_ERROR(write_reg(dev, entry.reg, entry.value), TAG, "GC2145 entry %u", (unsigned)i);
        }
    }
    return ESP_OK;
}

static esp_err_t set_stream(wtt_sensor_t *sensor, bool enable)
{
    ESP_RETURN_ON_ERROR(write_reg(sensor->device, 0xfe, 0), TAG, "GC2145 page 0");
    return write_reg(sensor->device, 0xf2, enable ? 0x0f : 0);
}

static esp_err_t verify_mode(i2c_master_dev_handle_t dev)
{
    // Read stable registers after the shadow timing registers have settled.
    delay_ms(120);
    const gc2145_setting_t expected[] = {
        {0x84, 0x06}, {0x86, 0x02}, {0x90, 0x01},  // RGB565 BE, sync, crop
        {0x95, 0x02}, {0x96, 0xd0}, {0x97, 0x05}, {0x98, 0x00},  // 720 x 1280
        {0xf2, 0x00}, {0xf8, 0x83}, {0xfa, 0x00},  // output off, PLL, DVP divider
    };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i) {
        ESP_RETURN_ON_ERROR(check_reg(dev, expected[i].reg, expected[i].value, ESP_ERR_INVALID_STATE),
                            TAG, "GC2145 mode");
    }
    ESP_RETURN_ON_ERROR(write_reg(dev, 0xfe, 1), TAG, "GC2145 AEC page");
    esp_err_t result = check_reg(dev, 0x0b, 0x21, ESP_ERR_INVALID_STATE);
    esp_err_t restore = write_reg(dev, 0xfe, 0);
    return result == ESP_OK ? restore : result;
}

#endif

esp_err_t wtt_sensor_configure(wtt_sensor_t *sensor, i2c_master_bus_handle_t bus)
{
    if (!sensor || !bus) {
        return ESP_ERR_INVALID_ARG;
    }
    if (sensor->device) {
        return ESP_ERR_INVALID_STATE;
    }
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    if (sensor->io) {
        return ESP_ERR_INVALID_STATE;
    }
#endif
    ESP_RETURN_ON_ERROR(i2c_master_probe(bus, WTT_SENSOR_ADDRESS, SCCB_TIMEOUT_MS), TAG, "SCCB probe");
    ESP_RETURN_ON_ERROR(configure_mode(sensor, bus), TAG, "720p mode");
    ESP_RETURN_ON_ERROR(wtt_sensor_stream(sensor, false), TAG, "sensor standby");
#if defined(CONFIG_IDF_TARGET_ESP32S31)
    return verify_mode(sensor->device);
#else
    return ESP_OK;
#endif
}

esp_err_t wtt_sensor_stream(wtt_sensor_t *sensor, bool enable)
{
    if (!sensor || !sensor->device) {
        return ESP_ERR_INVALID_STATE;
    }
    // A failed ACK does not guarantee that the sensor ignored the start command.
    sensor->stop_required = true;
    esp_err_t result = set_stream(sensor, enable);
    if (result == ESP_OK && !enable) {
        sensor->stop_required = false;
    }
    return result;
}

esp_err_t wtt_sensor_close(wtt_sensor_t *sensor)
{
    if (!sensor) {
        return ESP_OK;
    }
    esp_err_t result = ESP_OK;
    if (sensor->device) {
        if (sensor->stop_required) {
            result = wtt_sensor_stream(sensor, false);
        }
        // A disconnected camera must not prevent release of the bus.
#if defined(CONFIG_IDF_TARGET_ESP32P4)
        esp_err_t released = esp_cam_sensor_del_dev(sensor->device);
#else
        esp_err_t released = i2c_master_bus_rm_device(sensor->device);
#endif
        if (released != ESP_OK) {
            return released;
        }
        sensor->device = NULL;
        sensor->stop_required = false;
    }
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    if (sensor->io) {
        ESP_RETURN_ON_ERROR(esp_sccb_del_i2c_io(sensor->io), TAG, "SCCB release");
        sensor->io = NULL;
    }
#endif
    return result;
}
#endif
