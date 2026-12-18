// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "../Display/ST7102.h"

namespace wt_tiny::st7123 {

struct Point {
    uint16_t x;
    uint16_t y;
    uint8_t strength;
};

constexpr uint16_t MaxTouches = 0x0009;
constexpr uint16_t AdvancedInfo = 0x0010;
constexpr uint16_t FirstCoordinate = 0x0014;
constexpr size_t MaxReports = 10;
constexpr size_t ReportBytes = 7;

template<class Bus>
bool readRegister(Bus &bus, uint8_t address, uint16_t reg, uint8_t *out, size_t size) {
    bus.beginTransmission(address);
    if (bus.write(static_cast<uint8_t>(reg >> 8)) != 1 || bus.write(static_cast<uint8_t>(reg)) != 1) {
        bus.endTransmission(true);
        return false;
    }
    if (bus.endTransmission(false) != 0 || bus.requestFrom(address, size) != size) {
        return false;
    }
    for (size_t i = 0; i < size; ++i) {
        const int value = bus.read();
        if (value < 0) {
            return false;
        }
        out[i] = static_cast<uint8_t>(value);
    }
    return true;
}

// Same seven-byte reports and slot fallback as WT_BSP v2.0 wt_bsp_touch.c.
template<class Bus>
bool readPoints(Bus &bus, uint8_t address, Point *points, size_t capacity, size_t &count) {
    count = 0;
    uint8_t status;
    if (!points || !capacity || !readRegister(bus, address, AdvancedInfo, &status, 1)) {
        return false;
    }
    if (!(status & 0x08)) {
        return true;
    }

    uint8_t slots;
    if (!readRegister(bus, address, MaxTouches, &slots, 1)) {
        return false;
    }
    if (slots == 0 || slots > MaxReports) {
        slots = 5;
    }
    uint8_t reports[MaxReports * ReportBytes];
    if (!readRegister(bus, address, FirstCoordinate, reports, slots * ReportBytes)) {
        return false;
    }

    for (size_t i = 0; i < slots && count < capacity; ++i) {
        const uint8_t *report = reports + i * ReportBytes;
        if (!(report[0] & 0x80)) {
            continue;
        }
        const uint16_t x = ((report[0] & 0x3f) << 8) | report[1];
        const uint16_t y = ((report[2] & 0x3f) << 8) | report[3];
        if (x < st7102::Width && y < st7102::Height) {
            points[count++] = {x, y, report[4]};
        }
    }
    return true;
}

} // namespace wt_tiny::st7123
