// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026, Wireless-Tag. All rights reserved.

#include "WirelessTagCamera.h"
#if WTT_CAMERA_SUPPORTED && WT_HAS_CSI

#include "Sensor.h"
#include "compat/CsiCompat.h"
#include "compat/VideoDevice.h"
#include "esp32-hal-i2c.h"
#include "esp_video_device.h"
#include "esp_video_ioctl.h"
#include "esp_video_isp_pipeline.h"
#include "esp_timer.h"
#include "linux/videodev2.h"
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <cstring>

namespace {
constexpr unsigned kWidth = 1280, kHeight = 720;
constexpr unsigned kBytes = kWidth * kHeight * 2;
constexpr unsigned kBuffers = 3;

struct Capture {
    BaseType_t core;
    wtt_sensor_t sensor;
    bool powered, isp, csi, pipeline, buffers, started;
    int fd = -1;
    v4l2_buffer borrowed;
    uint8_t *data[kBuffers];
};
Capture capture = {};
bool claimed = false;

BaseType_t taskCore() {
    return xTaskGetCoreID(xTaskGetCurrentTaskHandle());
}

esp_err_t videoError() {
    switch (errno) {
    case ENOMEM: return ESP_ERR_NO_MEM;
    case EAGAIN:
    case ETIMEDOUT: return ESP_ERR_TIMEOUT;
    case EINVAL: return ESP_ERR_INVALID_ARG;
    case EBUSY: return ESP_ERR_INVALID_STATE;
    default: return ESP_FAIL;
    }
}

// Match the SC2336 ECO5 correction in WT_BSP v2.0. esp_cam_sensor 2.7.0
// ships bright-scene gamma knots whose intervals the P4 ISP cannot encode.
// Keep the SDK profile read-only and preserve every other sensor setting.
const esp_ipa_config_t *sc2336Profile(const esp_ipa_config_t *source) {
    if (!source || !source->aen || !source->aen->gamma) {
        return source;
    }
    const auto *curve = source->aen->gamma;
    if (!curve->gamma_table || curve->gamma_table_size != 3) {
        return source;
    }
    constexpr uint8_t original[]  = {2, 4, 8, 10, 12, 14, 22, 38, 42, 58, 60, 92, 93, 97, 129, 255};
    constexpr uint8_t corrected[] = {2, 4, 8, 10, 12, 14, 22, 38, 42, 58, 60, 92, 94, 96, 128, 255};
    const auto &rgb = curve->gamma_table[2].gamma;
    if (sizeof(rgb.red.x) != sizeof(original) ||
        memcmp(rgb.red.x, original, sizeof(original)) ||
        memcmp(rgb.green.x, original, sizeof(original)) ||
        memcmp(rgb.blue.x, original, sizeof(original))) {
        return source;
    }

    // Only one camera owns this pipeline. IPA retains pointers until deinit.
    static esp_ipa_config_t profile;
    static esp_ipa_aen_config_t enhancement;
    static esp_ipa_aen_gamma_config_t gamma;
    static esp_ipa_aen_gamma_unit_t table[3];
    memcpy(table, curve->gamma_table, sizeof(table));
    memcpy(table[2].gamma.red.x, corrected, sizeof(corrected));
    memcpy(table[2].gamma.green.x, corrected, sizeof(corrected));
    memcpy(table[2].gamma.blue.x, corrected, sizeof(corrected));
    gamma = *curve;
    gamma.gamma_table = table;
    enhancement = *source->aen;
    enhancement.gamma = &gamma;
    profile = *source;
    profile.aen = &enhancement;
    return &profile;
}

esp_err_t startCapture(Capture &s, i2c_master_bus_handle_t bus) {
    // Pull in the IDF 6.1 compatibility factory only when this object is linked.
    wtt_link_csi_controller();
    esp_err_t err = wtt_sensor_configure(&s.sensor, bus);
    if (err != ESP_OK) {
        return err;
    }
    const auto *profile = sc2336Profile(esp_ipa_pipeline_get_config(s.sensor.device->name));
    if (!profile) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    if ((err = esp_video_create_isp_video_device()) != ESP_OK) {
        return err;
    }
    s.isp = true;
    const esp_video_csi_device_config csi = {};
    if ((err = esp_video_create_csi_video_device(s.sensor.device, &csi)) != ESP_OK) {
        return err;
    }
    s.csi = true;
    const esp_video_isp_config pipeline = {
        ESP_VIDEO_ISP1_DEVICE_NAME, ESP_VIDEO_MIPI_CSI_DEVICE_NAME, profile,
    };
    if ((err = esp_video_isp_pipeline_init(&pipeline)) != ESP_OK) {
        return err;
    }
    s.pipeline = true;
    s.fd = open(ESP_VIDEO_MIPI_CSI_DEVICE_NAME, O_RDONLY);
    if (s.fd < 0) {
        return videoError();
    }
    v4l2_format fmt = {};
    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(s.fd, VIDIOC_G_FMT, &fmt) != 0) {
        return videoError();
    }
    if (fmt.fmt.pix.width != kWidth || fmt.fmt.pix.height != kHeight) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_RGB565;
    if (ioctl(s.fd, VIDIOC_S_FMT, &fmt) != 0) {
        return videoError();
    }
    v4l2_requestbuffers request = {};
    request.count = kBuffers;
    request.memory = V4L2_MEMORY_MMAP;
    request.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(s.fd, VIDIOC_REQBUFS, &request) != 0) {
        return videoError();
    }
    s.buffers = true;
    for (unsigned i = 0; i < kBuffers; ++i) {
        v4l2_buffer b = {};
        b.memory = V4L2_MEMORY_MMAP;
        b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        b.index = i;
        if (ioctl(s.fd, VIDIOC_QUERYBUF, &b) != 0) {
            return videoError();
        }
        if (b.length < kBytes) {
            return ESP_ERR_INVALID_SIZE;
        }
        s.data[i] = static_cast<uint8_t *>(mmap(nullptr, b.length, PROT_READ | PROT_WRITE,
                                               MAP_SHARED, s.fd, b.m.offset));
        if (!s.data[i] || s.data[i] == MAP_FAILED) {
            return ESP_ERR_NO_MEM;
        }
        if (ioctl(s.fd, VIDIOC_QBUF, &b) != 0) {
            return videoError();
        }
    }
    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(s.fd, VIDIOC_STREAMON, &type) != 0) {
        return videoError();
    }
    s.started = true;
    // Leave room for readout within the selected frame period.
    return esp_video_isp_pipeline_set_agc_max_exposure(s.sensor.preview ? 16000 : 30000);
}

esp_err_t stopCapture(Capture &s) {
    if (s.started) {
        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (ioctl(s.fd, VIDIOC_STREAMOFF, &type) != 0) {
            return videoError();
        }
        s.started = false;
    }
    if (s.buffers) {
        // ESP Video owns the MMAP buffers. A zero count frees all mappings.
        v4l2_requestbuffers request = {};
        request.memory = V4L2_MEMORY_MMAP;
        request.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (ioctl(s.fd, VIDIOC_REQBUFS, &request) != 0) {
            return videoError();
        }
        s.buffers = false;
    }
    if (s.fd >= 0) {
        if (close(s.fd) != 0) {
            return videoError();
        }
        s.fd = -1;
    }
    esp_err_t err;
    if (s.pipeline) {
        if ((err = esp_video_isp_pipeline_deinit()) != ESP_OK) {
            return err;
        }
        s.pipeline = false;
    }
    if (s.csi) {
        if ((err = esp_video_destroy_csi_video_device()) != ESP_OK) {
            return err;
        }
        s.csi = false;
    }
    if (s.isp) {
        if ((err = esp_video_destroy_isp_video_device()) != ESP_OK) {
            return err;
        }
        s.isp = false;
    }
    return wtt_sensor_close(&s.sensor);
}
} // namespace

WirelessTagCamera::~WirelessTagCamera() {
    if (frame_.data) {
        release();
    }
    end();
}

bool WirelessTagCamera::begin(TwoWire &wire, Power power) {
    return start(wire, power, false);
}

bool WirelessTagCamera::beginPreview(TwoWire &wire, Power power) {
    return start(wire, power, true);
}

bool WirelessTagCamera::start(TwoWire &wire, Power power, bool preview) {
    auto bus = static_cast<i2c_master_bus_handle_t>(i2cBusHandle(wire.getBusNum()));
    const BaseType_t core = taskCore();
    if (!bus || core == tskNO_AFFINITY || __atomic_test_and_set(&claimed, __ATOMIC_ACQUIRE)) {
        error_ = ESP_ERR_INVALID_STATE;
        return false;
    }
    owns_ = true;
    capture.core = core;
    capture.sensor.preview = preview;
    if (power == Power::Managed) {
        pinMode(WT_CAMERA_POWER_PIN, OUTPUT);
        digitalWrite(WT_CAMERA_POWER_PIN, HIGH);
        capture.powered = true;
        delay(120);
    }
    esp_err_t result = startCapture(capture, bus);
    if (result == ESP_OK) {
        // The first frames can be nearly black before automatic exposure
        // and white balance settle. Drain half a second.
        running_ = true;
        for (unsigned i = 0; i < (preview ? 30U : 15U); ++i) {
            if (!acquire(1000) || !release()) {
                result = error_;
                break;
            }
        }
    }
    if (result != ESP_OK) {
        if (frame_.data) {
            release();
        }
        end();
        error_ = result;
        return false;
    }
    error_ = ESP_OK;
    return true;
}

const WirelessTagCamera::Frame *WirelessTagCamera::acquire(uint32_t timeoutMs) {
    if (!running_ || frame_.data || taskCore() != capture.core) {
        error_ = ESP_ERR_INVALID_STATE;
        return nullptr;
    }
    if (timeoutMs > INT32_MAX) {
        error_ = ESP_ERR_INVALID_ARG;
        return nullptr;
    }
    timeval timeout = {};
    timeout.tv_sec = timeoutMs / 1000;
    timeout.tv_usec = (timeoutMs % 1000) * 1000;
    auto &b = capture.borrowed;
    b = {};
    b.memory = V4L2_MEMORY_MMAP;
    b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(capture.fd, VIDIOC_S_DQBUF_TIMEOUT, &timeout) != 0 ||
        ioctl(capture.fd, VIDIOC_DQBUF, &b) != 0) {
        error_ = videoError();
        return nullptr;
    }
    if (b.index >= kBuffers || b.bytesused < kBytes || (b.flags & V4L2_BUF_FLAG_ERROR)) {
        if (ioctl(capture.fd, VIDIOC_QBUF, &b) != 0) {
            running_ = false;
        }
        error_ = ESP_ERR_INVALID_SIZE;
        return nullptr;
    }
    frame_ = {capture.data[b.index], kBytes, kWidth, kHeight, false, esp_timer_get_time()};
    error_ = ESP_OK;
    return &frame_;
}

bool WirelessTagCamera::release() {
    if (!frame_.data || taskCore() != capture.core) {
        error_ = ESP_ERR_INVALID_STATE;
        return false;
    }
    if (ioctl(capture.fd, VIDIOC_QBUF, &capture.borrowed) != 0) {
        error_ = videoError();
        return false;
    }
    frame_ = {};
    error_ = ESP_OK;
    return true;
}

bool WirelessTagCamera::end() {
    if (!owns_) {
        error_ = ESP_OK;
        return true;
    }
    if (frame_.data || taskCore() != capture.core) {
        error_ = ESP_ERR_INVALID_STATE;
        return false;
    }
    running_ = false;
    error_ = stopCapture(capture);
    if (error_ != ESP_OK) {
        return false;
    }
    if (capture.powered) {
        digitalWrite(WT_CAMERA_POWER_PIN, LOW);
        capture.powered = false;
    }
    owns_ = false;
    __atomic_clear(&claimed, __ATOMIC_RELEASE);
    return true;
}
#endif
