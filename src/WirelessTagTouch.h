// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <Arduino.h>

#if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_IDF_TARGET_ESP32P4) && WT_HAS_DSI

#include <Wire.h>
#include "drivers/Touch/ST7123.h"

/** @brief Poll the ST7123 on the WT ST7102 module. Serialize calls using the shared bus. */
class WirelessTagTouch {
public:
    using Point = wt_tiny::st7123::Point;

    /** @brief Probe the controller on a caller-owned TwoWire bus already started at 100 kHz. */
    bool begin(TwoWire &wire);

    /**
     * @brief Return at most capacity points in native 480 x 640 coordinates.
     * A successful poll with no touches sets count to zero. Errors return false and clear count.
     */
    bool read(Point *points, size_t capacity, size_t &count);

    /** @brief Detach without stopping the shared I2C bus. Call before Wire.end(). */
    void end() { wire_ = nullptr; }

private:
    TwoWire *wire_ = nullptr;
};

#endif
