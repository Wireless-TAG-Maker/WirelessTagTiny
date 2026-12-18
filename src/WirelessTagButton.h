// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdint.h>

/** Optional button events. Keep one instance per input and poll every 5–10 ms. */
class WirelessTagButton {
public:
    struct Event {
        bool pressed = false;      ///< Current debounced state.
        bool justPressed = false;  ///< Rising edge of the pressed state.
        bool justReleased = false;
        bool longPress = false;    ///< Once per hold, after 1 second.
        uint8_t clicks = 0;        ///< Completed group of short clicks, up to 255.
    };

    /**
     * Pass Tiny.buttonPressed() and millis() on each loop iteration.
     * A poll can report a completed click group alongside another event.
     */
    Event poll(bool rawPressed, uint32_t nowMs);

private:
    uint32_t changedAt_ = 0;
    uint32_t pressedAt_ = 0;
    uint32_t releasedAt_ = 0;
    uint8_t clicks_ = 0;
    bool sample_ = false;
    bool pressed_ = false;
    bool longReported_ = false;
};
