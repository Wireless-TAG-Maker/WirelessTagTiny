// SPDX-License-Identifier: Apache-2.0
#include "WirelessTagButton.h"

// Match the timing of WT_BSP v2.0's polled button driver.
namespace {
constexpr uint32_t debounceMs = 20;
constexpr uint32_t clickGapMs = 300;
constexpr uint32_t longPressMs = 1000;
}

WirelessTagButton::Event WirelessTagButton::poll(bool rawPressed, uint32_t nowMs)
{
    Event event;
    if (sample_ != rawPressed) {
        sample_ = rawPressed;
        changedAt_ = nowMs;
    }

    // Measure to the first release sample, excluding release debounce.
    // Unsigned elapsed times also work across millis() rollover.
    const uint32_t heldUntil = sample_ ? nowMs : changedAt_;
    if (pressed_ && !longReported_ && heldUntil - pressedAt_ >= longPressMs) {
        longReported_ = true;
        event.longPress = true;
        event.clicks = clicks_;
        clicks_ = 0;
    }

    if (sample_ != pressed_ && nowMs - changedAt_ >= debounceMs) {
        pressed_ = sample_;
        if (pressed_) {
            event.justPressed = true;
            pressedAt_ = changedAt_;
            longReported_ = false;
        } else {
            event.justReleased = true;
            releasedAt_ = changedAt_;
            if (!longReported_ && clicks_ < UINT8_MAX) {
                ++clicks_;
            }
        }
    }

    // A new press inside the gap belongs to the preceding click group,
    // even when its debounce finishes after the gap.
    if (clicks_ && ((!pressed_ && !sample_ && nowMs - releasedAt_ >= clickGapMs)
                    || (event.justPressed && pressedAt_ - releasedAt_ >= clickGapMs))) {
        event.clicks = clicks_;
        clicks_ = 0;
    }
    event.pressed = pressed_;
    return event;
}
