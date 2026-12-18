// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include <cassert>
#include <climits>

#include "drivers/Display/ST7102.h"
#include "drivers/Touch/ST7123.h"

namespace {

// Match the ST7123 repeated START, two-byte register index and 7-byte reports.
struct TouchBus {
    uint8_t registers[0x14 + 10 * 7] = {};
    size_t cursor = 0;
    size_t writes = 0;
    size_t transactions = 0;
    size_t reportLength = 0;
    bool shortRead = false;

    void beginTransmission(uint8_t address) {
        assert(address == 0x55);
        cursor = writes = 0;
    }

    size_t write(uint8_t value) {
        cursor = cursor * 256 + value;
        ++writes;
        return 1;
    }

    int endTransmission(bool stop) {
        assert(!stop && writes == 2);
        return 0;
    }

    size_t requestFrom(uint8_t address, size_t size) {
        ++transactions;
        assert(address == 0x55 && cursor + size <= sizeof(registers));
        if (cursor == 0x14) {
            reportLength = size;
            if (shortRead) {
                return size - 1;
            }
        }
        return size;
    }

    int read() {
        assert(cursor < sizeof(registers));
        return registers[cursor++];
    }
};

} // namespace

void testDisplayTouch() {
    using namespace wt_tiny;
    uint8_t pixel[3] = {};
    assert(st7102::validBitmap(479, 639, 1, 1, pixel, 3));
    assert(!st7102::validBitmap(479, 639, 1, 1, pixel, 2));
    assert(!st7102::validBitmap(479, 639, 2, 1, pixel, 6));
    assert(!st7102::validBitmap(-1, 0, 1, 1, pixel, 3));
    assert(!st7102::validBitmap(0, 0, 1, 1, nullptr, 3));
    assert(!st7102::validBitmap(INT_MAX, 0, INT_MAX, 1, pixel, SIZE_MAX));
    assert(!st7102::validBitmap(0, INT_MIN, 1, INT_MAX, pixel, SIZE_MAX));
    assert(st7102::backlightControl(0) == 0x20 && st7102::brightness(0) == 0);
    assert(st7102::backlightControl(50) == 0x24 && st7102::brightness(50) == 128);
    assert(st7102::brightness(100) == 255);

    TouchBus bus;
    st7123::Point points[2] = {};
    size_t count = 77;
    assert(!st7123::readPoints(bus, 0x55, points, 0, count) && count == 0);
    assert(st7123::readPoints(bus, 0x55, points, 2, count) && count == 0);
    assert(bus.transactions == 1); // No data ready, no further reads.

    bus.registers[0x10] = 8;
    bus.registers[0x09] = 255; // Bad slot count, use five.
    uint8_t *reports = bus.registers + 0x14;
    reports[0] = 0x81;
    reports[1] = 0xe0;  // Out of bounds, X = 480.
    reports[7] = 0x80;
    reports[9] = 2;
    reports[10] = 0x80; // Out of bounds, Y = 640.
    // Slot 2 lacks the valid bit. Slot 3 is the last pixel, with reserved bits set.
    reports[21] = 0xc1;
    reports[22] = 0xdf;
    reports[23] = 0xc2;
    reports[24] = 0x7f;
    reports[25] = 42;
    reports[28] = 0x80; // Slot 4 is (0, 0).
    assert(st7123::readPoints(bus, 0x55, points, 2, count));
    assert(bus.reportLength == 35 && count == 2);
    assert(points[0].x == 479 && points[0].y == 639 && points[0].strength == 42);
    assert(points[1].x == 0 && points[1].y == 0);

    bus.registers[0x09] = 10;
    points[1].x = 123;
    assert(st7123::readPoints(bus, 0x55, points, 1, count));
    assert(bus.reportLength == 70 && count == 1 && points[1].x == 123);
    bus.shortRead = true;
    assert(!st7123::readPoints(bus, 0x55, points, 2, count) && count == 0);
}
