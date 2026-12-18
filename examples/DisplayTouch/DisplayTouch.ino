// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

// Connect the WT 480 x 640 ST7102 + ST7123 module with power disconnected.
// Use opposite-side contacts on P4/P4X and same-side contacts on P4C61.
// Expect six vertical bars. Touch the screen to leave white marks.

#include <Arduino.h>
#include <WirelessTagDisplay.h>
#include <WirelessTagTouch.h>

#if defined(CONFIG_IDF_TARGET_ESP32P4) && WT_HAS_DSI

WirelessTagDisplay display;
WirelessTagTouch touch;
bool polling = false;

bool drawBars() {
    // RGB888 frame buffer byte order is blue, green, red.
    const uint8_t colors[][3] = {
        {0, 0, 255}, {0, 255, 0}, {255, 0, 0}, {0, 255, 255}, {255, 255, 0}, {255, 0, 255}
    };
    static uint8_t row[WirelessTagDisplay::Width][3];
    for (int x = 0; x < display.Width; ++x) {
        memcpy(row[x], colors[x * 6 / display.Width], 3);
    }
    for (int y = 0; y < display.Height; ++y) {
        if (!display.drawBitmap(0, y, display.Width, 1, &row[0][0], sizeof(row))) {
            return false;
        }
    }
    return true;
}

void setup() {
    Serial.begin(115200);
    // Both connectors share I2C. Keep the optional camera control line
    // driven and let the module settle before starting Wire (at least 100 ms).
    pinMode(WT_CAMERA_POWER_PIN, OUTPUT);
    digitalWrite(WT_CAMERA_POWER_PIN, HIGH);
    delay(1000);
    if (!display.begin() || !drawBars() || !display.setBrightness(50)) {
        Serial.println("Display setup failed. Check PSRAM and DSI resources.");
        display.end();
        return;
    }
    Serial.println("DSI configured. Check red, green, blue, yellow, cyan and magenta bars.");
    // Start the shared bus once. Touch borrows it and never stops it.
    polling = Wire.begin(SDA, SCL, 100000) && touch.begin(Wire);
    if (polling) {
        Serial.println("ST7123 responded. Touch the screen to draw white dots.");
    } else {
        Serial.println("ST7123 probe failed. Check the cable with power disconnected.");
    }
}

void loop() {
    delay(20);
    if (!polling) {
        return;
    }
    WirelessTagTouch::Point points[5];
    size_t count;
    static unsigned failures = 0;
    if (!touch.read(points, 5, count)) {
        if (++failures < 3) {
            Serial.println("Touch read interrupted, retrying.");
            return;
        }
        Serial.println("Touch read failed.");
        polling = false;
        return;
    }
    failures = 0;
    static bool pressed = false;
    if (count && !pressed) {
        Serial.printf("Touch x=%u y=%u\n", unsigned(points[0].x), unsigned(points[0].y));
    }
    pressed = count != 0;
    uint8_t white[5 * 5 * 3];
    memset(white, 255, sizeof(white));
    for (size_t i = 0; i < count; ++i) {
        int x = constrain(int(points[i].x) - 2, 0, display.Width - 5);
        int y = constrain(int(points[i].y) - 2, 0, display.Height - 5);
        if (!display.drawBitmap(x, y, 5, 5, white, sizeof(white))) {
            Serial.println("Draw failed.");
            polling = false;
            return;
        }
    }
}

#else

void setup() {
    Serial.begin(115200);
    Serial.println("DisplayTouch requires WT9932P4, P4X or P4C61 TINY.");
}

void loop() {
    delay(1000);
}

#endif
