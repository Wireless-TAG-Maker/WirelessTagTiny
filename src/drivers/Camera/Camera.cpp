// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// Frame ownership adapted from WT_BSP v2.0 wt_bsp_dvp.c for DVP.

#include "WirelessTagCamera.h"
#if WTT_CAMERA_SUPPORTED && WT_HAS_DVP

#include "Sensor.h"
#include "esp32-hal-i2c.h"
#include "esp_cam_ctlr.h"
#include "esp_heap_caps.h"
#include "esp_private/esp_cache_private.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "DvpClock.h"

namespace {
constexpr uint16_t kWidth = 1280;
constexpr uint16_t kHeight = 720;
constexpr size_t kFrameBytes = size_t(kWidth) * kHeight * 2;
constexpr unsigned kBuffers = 2;

struct Completed {
    uint8_t *data;
    int64_t timestampUs;
};

// Internal RAM keeps the ISR's metadata accessible even with PSRAM disabled.
// Only one controller exists on either target.
struct Capture {
    BaseType_t core;
    wtt_sensor_t sensor;
    esp_cam_ctlr_handle_t controller;
    bool enabled;
    bool started;
    size_t bytes;
    uint8_t *buffers[kBuffers];
    unsigned discard;
    StaticQueue_t freeStorage, readyStorage;
    uint8_t freeData[kBuffers * sizeof(uint8_t *)];
    uint8_t readyData[kBuffers * sizeof(Completed)];
    QueueHandle_t available, ready;
};

Capture capture = {};
bool claimed = false;

BaseType_t taskCore() {
    return xTaskGetCoreID(xTaskGetCurrentTaskHandle());
}

// Called by start() in task context and subsequently from the DMA interrupt.
bool IRAM_ATTR nextBuffer(esp_cam_ctlr_handle_t, esp_cam_ctlr_trans_t *transfer, void *context) {
    auto &s = *static_cast<Capture *>(context);
    BaseType_t wake = pdFALSE;
    uint8_t *data;
    if (xPortInIsrContext()) {
        if (xQueueReceiveFromISR(s.available, &data, &wake) != pdTRUE) {
            Completed oldest;
            // A borrowed frame is in neither queue. If there are no queued
            // frames to recycle, the IDF controller uses its backup buffer.
            if (xQueueReceiveFromISR(s.ready, &oldest, &wake) != pdTRUE) {
                return false;
            }
            data = oldest.data;
        }
    } else if (xQueueReceive(s.available, &data, 0) != pdTRUE) {
        return false;
    }
    transfer->buffer = data;
    transfer->buflen = s.bytes;
    transfer->received_size = s.bytes;
    return wake == pdTRUE;
}

bool IRAM_ATTR frameDone(esp_cam_ctlr_handle_t, esp_cam_ctlr_trans_t *transfer, void *context) {
    auto &s = *static_cast<Capture *>(context);
    BaseType_t wake = pdFALSE;
    auto *data = static_cast<uint8_t *>(transfer->buffer);
    if (data != s.buffers[0] && data != s.buffers[1]) {
        return false;
    }
    if (transfer->received_size >= kFrameBytes) {
        if (s.discard) {
            --s.discard;
        } else {
            const Completed frame = {data, esp_timer_get_time()};
            if (xQueueSendFromISR(s.ready, &frame, &wake) == pdTRUE) {
                return wake == pdTRUE;
            }
        }
    }
    xQueueSendFromISR(s.available, &data, &wake);
    return wake == pdTRUE;
}

esp_err_t openController(Capture &s) {
    const wtt_dvp_pins_t pins = {
        {gpio_num_t(WT_DVP_D0_PIN), gpio_num_t(WT_DVP_D1_PIN),
         gpio_num_t(WT_DVP_D2_PIN), gpio_num_t(WT_DVP_D3_PIN),
         gpio_num_t(WT_DVP_D4_PIN), gpio_num_t(WT_DVP_D5_PIN),
         gpio_num_t(WT_DVP_D6_PIN), gpio_num_t(WT_DVP_D7_PIN)},
        gpio_num_t(WT_DVP_XCLK_PIN), gpio_num_t(WT_DVP_PCLK_PIN),
        gpio_num_t(WT_DVP_VSYNC_PIN), gpio_num_t(WT_DVP_HREF_PIN),
    };
    return wtt_dvp_open(&pins, kWidth, kHeight, &s.controller);
}

esp_err_t prepareBuffers(Capture &s) {
    esp_err_t err = esp_cam_ctlr_get_frame_buffer_len(s.controller, &s.bytes);
    if (err != ESP_OK || s.bytes < kFrameBytes) {
        return err == ESP_OK ? ESP_ERR_INVALID_SIZE : err;
    }
    constexpr uint32_t caps = MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA;
    size_t alignment;
    err = esp_cache_get_alignment(caps, &alignment);
    if (err != ESP_OK) {
        return err;
    }
    if (alignment < 64) {
        alignment = 64;  // S31 GDMA burst size.
    }
    s.available = xQueueCreateStatic(kBuffers, sizeof(uint8_t *), s.freeData, &s.freeStorage);
    s.ready = xQueueCreateStatic(kBuffers, sizeof(Completed), s.readyData, &s.readyStorage);
    for (auto &data : s.buffers) {
        data = static_cast<uint8_t *>(heap_caps_aligned_alloc(alignment, s.bytes, caps));
        if (!data) {
            return ESP_ERR_NO_MEM;
        }
        xQueueSend(s.available, &data, 0);
    }
    s.discard = 2;
    return ESP_OK;
}

esp_err_t startCapture(Capture &s, i2c_master_bus_handle_t bus) {
    esp_err_t err = openController(s);
    if (err != ESP_OK) {
        return err;
    }
    err = wtt_sensor_configure(&s.sensor, bus);
    if (err != ESP_OK) {
        return err;
    }
    err = prepareBuffers(s);
    if (err != ESP_OK) {
        return err;
    }
    esp_cam_ctlr_evt_cbs_t callbacks = {};
    callbacks.on_get_new_trans = nextBuffer;
    callbacks.on_trans_finished = frameDone;
    err = esp_cam_ctlr_register_event_callbacks(s.controller, &callbacks, &s);
    if (err != ESP_OK) {
        return err;
    }
    err = esp_cam_ctlr_enable(s.controller);
    if (err != ESP_OK) {
        return err;
    }
    s.enabled = true;
    // The controller can enter STARTED before its first DMA transfer fails.
    s.started = true;
    err = esp_cam_ctlr_start(s.controller);
    return err == ESP_OK ? wtt_sensor_stream(&s.sensor, true) : err;
}

// Keep resources reachable on failure so end() can retry. In particular,
// never free a buffer still owned by DMA.
esp_err_t stopCapture(Capture &s) {
    esp_err_t err;
    if (s.started) {
        err = esp_cam_ctlr_stop(s.controller);
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            return err;
        }
        s.started = false;
    }
    if (s.enabled) {
        if ((err = esp_cam_ctlr_disable(s.controller)) != ESP_OK) {
            return err;
        }
        s.enabled = false;
    }
    if (s.controller) {
        if ((err = esp_cam_ctlr_del(s.controller)) != ESP_OK) {
            return err;
        }
        s.controller = nullptr;
    }
    for (auto &data : s.buffers) {
        heap_caps_free(data);
        data = nullptr;
    }
    if (s.available) {
        vQueueDelete(s.available);
        vQueueDelete(s.ready);
        s.available = s.ready = nullptr;
    }
    if ((err = wtt_dvp_release_clock()) != ESP_OK) {
        return err;
    }
    return ESP_OK;
}
}  // namespace

WirelessTagCamera::~WirelessTagCamera() {
    if (frame_.data) {
        release();
    }
    end();
}

bool WirelessTagCamera::begin(TwoWire &wire, Power power) {
    if (power != Power::Managed) {
        error_ = ESP_ERR_NOT_SUPPORTED;
        return false;
    }
    auto bus = static_cast<i2c_master_bus_handle_t>(i2cBusHandle(wire.getBusNum()));
    const BaseType_t core = taskCore();
    if (!bus || core == tskNO_AFFINITY || __atomic_test_and_set(&claimed, __ATOMIC_ACQUIRE)) {
        error_ = ESP_ERR_INVALID_STATE;
        return false;
    }
    owns_ = true;
    capture.core = core;
    const esp_err_t result = startCapture(capture, bus);
    if (result != ESP_OK) {
        end();
        error_ = result;
        return false;
    }
    running_ = true;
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
    Completed frame;
    const TickType_t wait = (uint64_t(timeoutMs) * configTICK_RATE_HZ + 999) / 1000;
    if (xQueueReceive(capture.ready, &frame, wait) != pdTRUE) {
        error_ = ESP_ERR_TIMEOUT;
        return nullptr;
    }
    frame_ = {frame.data, kFrameBytes, kWidth, kHeight, bool(WT_HAS_DVP), frame.timestampUs};
    error_ = ESP_OK;
    return &frame_;
}

bool WirelessTagCamera::release() {
    if (!frame_.data || taskCore() != capture.core ||
        xQueueSend(capture.available, &frame_.data, 0) != pdTRUE) {
        error_ = ESP_ERR_INVALID_STATE;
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
    // Stop the source first. A disconnected sensor can fail its final
    // write while still releasing all of its I2C resources.
    const esp_err_t sensorStatus = wtt_sensor_close(&capture.sensor);
    error_ = stopCapture(capture);
    if (error_ != ESP_OK) {
        return false;
    }
    error_ = sensorStatus;
    if (capture.sensor.device) {
        return false;
    }
    owns_ = false;
    __atomic_clear(&claimed, __ATOMIC_RELEASE);
    return error_ == ESP_OK;
}
#endif
