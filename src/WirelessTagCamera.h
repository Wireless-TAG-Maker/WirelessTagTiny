// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <Arduino.h>

#if defined(ARDUINO_ARCH_ESP32) && \
    ((defined(CONFIG_IDF_TARGET_ESP32P4) && WT_HAS_CSI) || \
     (defined(CONFIG_IDF_TARGET_ESP32S31) && WT_HAS_DVP))
#define WTT_CAMERA_SUPPORTED 1

#include <Wire.h>
#include "esp_err.h"

/**
 * Single-camera capture for the TINY SC2336 (P4 CSI) and GC2145 (S31 DVP).
 * Serialize calls on one pinned task, such as the Arduino loop task.
 * Keep the caller's Wire bus initialized until end() succeeds. The camera
 * needs several MiB of DMA-capable PSRAM. Enable PSRAM in board options.
 */
class WirelessTagCamera {
public:
    struct Frame {
        const uint8_t *data;
        size_t size;
        uint16_t width;
        uint16_t height;
        bool bigEndian;       ///< RGB565, MSB first on S31, LSB first on P4.
        int64_t timestampUs;  ///< Microseconds since boot at dequeue (P4) or EOF (S31).
    };

    WirelessTagCamera() = default;
    ~WirelessTagCamera();
    WirelessTagCamera(const WirelessTagCamera &) = delete;
    WirelessTagCamera &operator=(const WirelessTagCamera &) = delete;

    enum class Power {
        Managed,  ///< The driver controls the camera pins.
        External  ///< P4 only. The sketch keeps GPIO0 HIGH for the shared I2C bus.
    };

    /** Initialize 1280x720 capture. For external power allow 100 ms before Wire.begin(). */
    bool begin(TwoWire &wire, Power power = Power::Managed);

#if WT_HAS_CSI
    /** Start 720p60 SC2336 capture for the P4 display preview. */
    bool beginPreview(TwoWire &wire, Power power = Power::Managed);
#endif

    /**
     * Borrow one complete RGB565 buffer until release(). A second borrow
     * is rejected. Returns nullptr on failure. Set timeoutMs to 0 to poll.
     */
    const Frame *acquire(uint32_t timeoutMs = 1000);

    /** Return the borrowed buffer to DMA. Both the Frame and data expire. */
    bool release();

    /** Stop capture after release(). May be retried if cleanup fails. */
    bool end();

    esp_err_t lastError() const { return error_; }

private:
#if WT_HAS_CSI
    bool start(TwoWire &wire, Power power, bool preview);
#endif
    esp_err_t error_ = ESP_OK;
    bool owns_ = false;
    bool running_ = false;
    Frame frame_ = {};
};

#else
#define WTT_CAMERA_SUPPORTED 0
#endif
