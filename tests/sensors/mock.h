// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef void *i2c_master_bus_handle_t, *i2c_master_dev_handle_t;
typedef int esp_err_t;
enum { ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE, ESP_ERR_NOT_FOUND,
       ESP_ERR_NOT_SUPPORTED, IO_FAILURE, I2C_ADDR_BIT_LEN_7 };
#define ESP_RETURN_ON_ERROR(expr, tag, ...) \
    do { (void)(tag); int rc = (expr); if (rc) return rc; } while (0)
#define ESP_RETURN_ON_FALSE(test, err, tag, ...) \
    do { (void)(tag); if (!(test)) return (err); } while (0)

static int bus;
static struct {
    unsigned calls, fail_at, stops;
    bool bad_id, bad_mode, fail_stop, fail_release;
    bool attached, detected, streaming;
#if defined(CONFIG_IDF_TARGET_ESP32S31)
    uint8_t page, regs[4][256];
    unsigned ticks;
#else
    bool queried;
    const void *mode;
#endif
} fake;

static bool inject_error(void)
{
    return ++fake.calls == fake.fail_at;
}

static int i2c_master_probe(void *handle, int address, int timeout)
{
    assert(handle == &bus && timeout > 0);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    assert(address == 0x30);
#else
    assert(address == 0x3c);
#endif
    return inject_error() ? IO_FAILURE : ESP_OK;
}

// A lost ACK can occur after the sensor has already accepted the command.
static int stream_write(bool enable)
{
    assert(!fake.bad_id);
    fake.streaming = enable;
    if (!enable) {
        ++fake.stops;
        if (fake.fail_stop) return IO_FAILURE;
    }
    return inject_error() ? IO_FAILURE : ESP_OK;
}

static int detach(void *handle)
{
    assert(handle == &fake && fake.attached && !fake.detected);
    if (fake.fail_release) return IO_FAILURE;
    fake.attached = false;
    return ESP_OK;
}

#if defined(CONFIG_IDF_TARGET_ESP32P4)

typedef void *esp_sccb_io_handle_t;
typedef int esp_cam_sensor_device_t;
enum { GPIO_NUM_NC = -1, SC2336_SCCB_ADDR = 0x30, ESP_CAM_SENSOR_MIPI_CSI = 1,
       ESP_CAM_SENSOR_PIXFORMAT_RAW8 = 10, ESP_CAM_SENSOR_PIXFORMAT_RAW10,
       ESP_CAM_SENSOR_BAYER_BGGR = 3, ESP_CAM_SENSOR_IOC_S_STREAM,
       SENSOR_ISP_INFO_VERSION_DEFAULT = 1 };
typedef struct {
    int dev_addr_length, device_address, scl_speed_hz, addr_bits_width, val_bits_width;
} sccb_i2c_config_t;
typedef struct {
    void *sccb_handle;
    int reset_pin, pwdn_pin, xclk_pin, sensor_port;
} esp_cam_sensor_config_t;
typedef struct { uint16_t reg; uint8_t val; } sc2336_reginfo_t;
typedef struct {
    struct {
        int version, pclk, vts, hts, tline_ns, gain_def, exp_def, bayer_type;
    } isp_v1_info;
} esp_cam_sensor_isp_info_t;
typedef struct {
    int port, format, width, height, fps, xclk;
    struct { int lane_num, line_sync_en, mipi_clk; } mipi_info;
    const esp_cam_sensor_isp_info_t *isp_info;
    const char *name;
    const void *regs;
    size_t regs_size;
} esp_cam_sensor_format_t;
typedef struct {
    uint32_t count;
    const esp_cam_sensor_format_t *format_array;
} esp_cam_sensor_format_array_t;

static int sc2336;
static const esp_cam_sensor_isp_info_t isp = {.isp_v1_info.bayer_type = ESP_CAM_SENSOR_BAYER_BGGR};
static const esp_cam_sensor_format_t modes[] = {
    // The first mode matches the dimensions but lacks the required ISP information.
    {ESP_CAM_SENSOR_MIPI_CSI, ESP_CAM_SENSOR_PIXFORMAT_RAW8, 1280, 720, 30, 24000000,
     {2, false, 336000000}, .isp_info = NULL},
    {ESP_CAM_SENSOR_MIPI_CSI, ESP_CAM_SENSOR_PIXFORMAT_RAW8, 1280, 720, 30, 24000000,
     {2, false, 336000000}, .isp_info = &isp},
};

static int sccb_new_i2c_io(void *handle, const sccb_i2c_config_t *cfg, void **io)
{
    assert(handle == &bus && cfg->device_address == 0x30 && cfg->dev_addr_length == I2C_ADDR_BIT_LEN_7);
    assert(cfg->scl_speed_hz == 400000 && cfg->addr_bits_width == 16 && cfg->val_bits_width == 8);
    if (inject_error()) return IO_FAILURE;
    *io = &fake;
    fake.attached = true;
    return ESP_OK;
}

static int *sc2336_detect(esp_cam_sensor_config_t *cfg)
{
    assert(cfg->xclk_pin == -1 && cfg->reset_pin == -1 && cfg->pwdn_pin == -1);
    assert(cfg->sccb_handle == &fake && cfg->sensor_port == ESP_CAM_SENSOR_MIPI_CSI);
    if (inject_error() || fake.bad_id) return NULL;
    fake.detected = true;
    return &sc2336;
}

static int esp_cam_sensor_query_format(int *dev, esp_cam_sensor_format_array_t *formats)
{
    assert(dev == &sc2336);
    fake.queried = true;
    if (inject_error()) return IO_FAILURE;
    formats->count = fake.bad_mode ? 1 : 2;
    formats->format_array = modes;
    return ESP_OK;
}

static int esp_cam_sensor_set_format(int *dev, const esp_cam_sensor_format_t *mode)
{
    assert(dev == &sc2336 && fake.detected && mode && !fake.mode);
    fake.mode = mode;
    return inject_error() ? IO_FAILURE : ESP_OK;
}

static int esp_cam_sensor_ioctl(int *dev, int cmd, int *enable)
{
    assert(dev == &sc2336 && cmd == ESP_CAM_SENSOR_IOC_S_STREAM);
    return stream_write(*enable);
}

static int esp_cam_sensor_del_dev(int *dev)
{
    assert(dev == &sc2336 && fake.detected);
    // A partially applied register table also requires a stop before release.
    assert(!fake.mode || fake.stops > 0);
    fake.detected = false;
    return ESP_OK;
}

#define esp_sccb_del_i2c_io detach

#else

typedef struct { int dev_addr_length, device_address, scl_speed_hz; } i2c_device_config_t;
enum { configTICK_RATE_HZ = 100 };
static void vTaskDelay(unsigned ticks) { fake.ticks += ticks; }

static int i2c_master_bus_add_device(void *handle, const i2c_device_config_t *cfg, void **dev)
{
    assert(handle == &bus && cfg->device_address == 0x3c && cfg->dev_addr_length == I2C_ADDR_BIT_LEN_7);
    assert(cfg->scl_speed_hz == 100000);
    if (inject_error()) return IO_FAILURE;
    *dev = &fake;
    fake.attached = true;
    fake.regs[0][0xf0] = 0x21;
    fake.regs[0][0xf1] = fake.bad_id ? 0x46 : 0x45;
    return ESP_OK;
}

static int i2c_master_transmit(void *dev, const uint8_t *tx, size_t size, int timeout)
{
    assert(dev == &fake && size == 2 && timeout > 0);
    uint8_t reg = tx[0], value = tx[1];
    if (reg == 0xfe) {
        fake.page = value & 3;
    } else {
        assert(!fake.bad_id);
        fake.regs[fake.page][reg] = value;
        if (reg == 0xf2) {
            assert(fake.page == 0 && (value == 0 || value == 0x0f));
            return stream_write(value != 0);
        }
    }
    return inject_error() ? IO_FAILURE : ESP_OK;
}

static int i2c_master_transmit_receive(void *dev, const uint8_t *tx, size_t n,
                                       uint8_t *rx, size_t m, int timeout)
{
    assert(dev == &fake && n == 1 && m == 1 && timeout > 0);
    *rx = fake.regs[fake.page][*tx];
    if (fake.bad_mode && fake.page == 1 && *tx == 0x0b) *rx = 0x20;
    return inject_error() ? IO_FAILURE : ESP_OK;
}

#define i2c_master_bus_rm_device detach
#endif
