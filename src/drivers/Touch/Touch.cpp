// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "WirelessTagTouch.h"

#if defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_IDF_TARGET_ESP32P4) && WT_HAS_DSI

bool WirelessTagTouch::begin(TwoWire &wire) {
    uint8_t slots;
    if (!wt_tiny::st7123::readRegister(wire, WT_TOUCH_ADDRESS, wt_tiny::st7123::MaxTouches, &slots, 1)) {
        wire_ = nullptr;
        return false;
    }
    wire_ = &wire;
    return true;
}

bool WirelessTagTouch::read(Point *points, size_t capacity, size_t &count) {
    count = 0;
    return wire_ && wt_tiny::st7123::readPoints(*wire_, WT_TOUCH_ADDRESS, points, capacity, count);
}

#endif
