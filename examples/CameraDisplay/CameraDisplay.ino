// Copyright (c) 2026, Wireless-Tag. All rights reserved.
// SPDX-License-Identifier: Apache-2.0
// Connect the SC2336 and ST7102 + ST7123 with power off. Enable PSRAM.
// Turn the portrait panel clockwise for a centered 640 x 360 preview.

#include <esp_timer.h>
#include <WirelessTagCamera.h>
#include <WirelessTagDisplay.h>
#include <WirelessTagTouch.h>

#if WTT_CAMERA_SUPPORTED && WT_HAS_CSI && WT_HAS_DSI

WirelessTagCamera camera;
WirelessTagDisplay display;
WirelessTagTouch touch;
bool streaming = false;
bool touchReady = false;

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
    if (!camera.beginPreview(Wire, WirelessTagCamera::Power::External)) {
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
    static uint32_t lastTouch;
    if (touchReady && uint32_t(millis() - lastTouch) >= 50) {
        lastTouch = millis();
        WirelessTagTouch::Point p;
        size_t count;
        if (!touch.read(&p, 1, count)) {
            Serial.println("ST7123 read failed");
            touchReady = false;
        } else if (count) {
            Serial.printf("Touch x=%d y=%d\n", display.Height - 1 - p.y, int(p.x));
        }
    }

    static uint32_t frames = 0, lastFrames = 0;
    static uint32_t scans = display.refreshCount();
    static int64_t lastReport = esp_timer_get_time();
    const auto *frame = camera.acquire(1000);
    if (!frame) {
        Serial.printf("Capture failed (%s)\n", esp_err_to_name(camera.lastError()));
        return;
    }
    const bool staged = display.drawCameraFrame(*frame);
    // Return the camera frame before waiting for the display to switch pages.
    if (!camera.release() || !staged || !display.present()) {
        Serial.println("Frame release or preview failed");
        streaming = false;
        camera.end();
        display.end();
        return;
    }
    const auto now = esp_timer_get_time();
    ++frames;
    const auto elapsed = now - lastReport;
    if (elapsed >= 2000000) {
        const uint32_t eof = display.refreshCount();
        const double perSecond = 1000000.0 / elapsed;
        Serial.printf("Preview frames=%lu\n", (unsigned long)frames);
        Serial.printf("Preview %.2f fps, panel %.2f Hz\n",
                      (frames - lastFrames) * perSecond, (eof - scans) * perSecond);
        lastReport = now;
        lastFrames = frames;
        scans = eof;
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
