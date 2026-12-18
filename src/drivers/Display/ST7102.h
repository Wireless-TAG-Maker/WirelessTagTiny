// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace wt_tiny::st7102 {

constexpr int Width = 480;
constexpr int Height = 640;

inline bool validBitmap(int x, int y, int width, int height, const uint8_t *pixels, size_t bytes) {
    // Limit both dimensions before multiplying or adding untrusted arguments.
    return pixels && x >= 0 && y >= 0 && width > 0 && height > 0 &&
           width <= Width - x && height <= Height - y &&
           bytes >= static_cast<size_t>(width) * height * 3;
}

inline uint8_t brightness(unsigned percent) {
    return static_cast<uint8_t>((percent * 255U + 50U) / 100U);
}

// ST7102 WRCTRLD, bits BCTRL and BL. A zero DBV by itself is only minimum light.
inline uint8_t backlightControl(unsigned percent) {
    return percent ? 0x24 : 0x20;
}

} // namespace wt_tiny::st7102
