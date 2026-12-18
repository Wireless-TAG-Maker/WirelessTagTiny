// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// SPDX-License-Identifier: Apache-2.0
// Connect the SC2336 and ST7102 + ST7123 with power off. Enable PSRAM.
// Turn the portrait panel clockwise for a centered 640 x 360 preview.

#include <WirelessTagCamera.h>
#include <WirelessTagDisplay.h>
#include <WirelessTagTouch.h>

#if WTT_CAMERA_SUPPORTED && WT_HAS_CSI && WT_HAS_DSI

WirelessTagCamera camera;
WirelessTagDisplay display;
WirelessTagTouch touch;
bool streaming = false;
bool touchReady = false;

bool stagePreview(const WirelessTagCamera::Frame &frame) {
    // Halve each dimension and rotate into the native 480 x 640 framebuffer.
    // Work in strips to keep the temporary buffer below 17 KiB.
    constexpr int width = WirelessTagDisplay::Height;
    constexpr int height = width * 9 / 16;
    constexpr int margin = (WirelessTagDisplay::Width - height) / 2;
    constexpr int rows = 16;
    static_assert(width % rows == 0);
    static uint8_t strip[rows][height][3];
    if (frame.width != 2 * width || frame.height != 2 * height ||
        frame.size < size_t(frame.width) * frame.height * 2 || frame.bigEndian) {
        return false;
    }

    for (int top = 0; top < width; top += rows) {
        for (int y = 0; y < height; ++y) {
            const uint8_t *line = frame.data + 2 * y * frame.width * 2;
            for (int r = 0; r < rows; ++r) {
                const int x = width - 1 - top - r;
                const uint8_t *p = line + 2 * x * 2;
                const uint16_t rgb = p[0] | (p[1] << 8);  // P4 RGB565 little-endian
                uint8_t *bgr = strip[r][y];
                bgr[0] = (rgb & 31) * 255 / 31;
                bgr[1] = ((rgb >> 5) & 63) * 255 / 63;
                bgr[2] = (rgb >> 11) * 255 / 31;
            }
        }
        if (!display.drawBitmap(margin, top, height, rows, strip[0][0], sizeof(strip))) {
            return false;
        }
    }
    return true;
}

void setup() {
    Serial.begin(115200);
    // Both modules use I2C0. Keep GPIO0 HIGH even when capture stops.
    pinMode(WT_CAMERA_POWER_PIN, OUTPUT);
    digitalWrite(WT_CAMERA_POWER_PIN, HIGH);
    delay(1000);
    if (!Wire.begin(WT_CAMERA_SDA, WT_CAMERA_SCL, 100000) || !display.beginPreview()) {
        Serial.println("Wire or ST7102 setup failed");
        return;
    }
    touchReady = touch.begin(Wire);
    if (!touchReady) {
        Serial.println("ST7123 unavailable, continuing without touch");
    }
    if (!camera.begin(Wire, WirelessTagCamera::Power::External)) {
        Serial.printf("SC2336 setup failed (%s)\n", esp_err_to_name(camera.lastError()));
        display.end();
        return;
    }
    streaming = display.setBrightness(50);
    if (!streaming) {
        Serial.println("Backlight failed");
        camera.end();
        display.end();
    }
}

void loop() {
    if (!streaming) {
        delay(1000);
        return;
    }
    if (touchReady) {
        WirelessTagTouch::Point p;
        size_t count;
        if (!touch.read(&p, 1, count)) {
            Serial.println("ST7123 read failed");
            touchReady = false;
        } else if (count) {
            Serial.printf("Touch x=%d y=%d\n", display.Height - 1 - p.y, int(p.x));
        }
    }

    // Poll touch between frames. Limit preview updates to 10 per second.
    static uint32_t lastDraw = 0, lastReport = 0, frames = 0;
    delay(20);
    const uint32_t now = millis();
    if (now - lastDraw < 100) {
        return;
    }
    lastDraw = now;
    const auto *frame = camera.acquire(1000);
    if (!frame) {
        Serial.printf("Capture failed (%s)\n", esp_err_to_name(camera.lastError()));
        return;
    }
    const bool staged = stagePreview(*frame);
    // Return the camera frame before waiting for the display to switch pages.
    if (!camera.release() || !staged || !display.present()) {
        Serial.println("Frame release or preview failed");
        streaming = false;
        camera.end();
        display.end();
        return;
    }
    ++frames;
    if (now - lastReport >= 1000) {
        Serial.printf("Preview frames=%lu\n", static_cast<unsigned long>(frames));
        lastReport = now;
    }
}

#else
void setup() {
    Serial.begin(115200);
    Serial.println("CameraDisplay requires WT9932P4, P4X or P4C61 TINY.");
}

void loop() {
    delay(1000);
}
#endif
