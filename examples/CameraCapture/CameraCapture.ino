// SPDX-License-Identifier: Apache-2.0
// P4/P4X/P4C61: SC2336 CSI module. S31: GC2145 DVP module.
// Connect the module with power off. Enable PSRAM in the board settings.
#include <WirelessTagCamera.h>

#if WTT_CAMERA_SUPPORTED
WirelessTagCamera camera;
bool streaming = false;

void setup() {
    Serial.begin(115200);
    delay(1000);
#if WT_HAS_CSI
    const int sda = WT_CAMERA_SDA, scl = WT_CAMERA_SCL;
#else
    const int sda = WT_DVP_SDA_PIN, scl = WT_DVP_SCL_PIN;
#endif
    // Wire remains owned by the sketch. P4 touch can share the same bus.
    if (!Wire.begin(sda, scl, 100000)) {
        Serial.println("Wire.begin failed");
        return;
    }
    streaming = camera.begin(Wire);
    if (!streaming) {
        Serial.printf("Camera init failed (%s)\n", esp_err_to_name(camera.lastError()));
    }
}

void loop() {
    if (!streaming) {
        delay(1000);
        return;
    }
    const auto *frame = camera.acquire(1500);
    if (!frame) {
        Serial.printf("Capture failed (%s)\n", esp_err_to_name(camera.lastError()));
        delay(100);
        return;
    }

    // Read pixels, copy the frame or save it before returning its DMA buffer.
    const size_t center = (size_t(frame->height / 2) * frame->width + frame->width / 2) * 2;
    const uint8_t *pixel = frame->data + center;
    const uint16_t rgb565 = frame->bigEndian ? (pixel[0] << 8) | pixel[1]
                                              : (pixel[1] << 8) | pixel[0];
    Serial.printf("%ux%u RGB565, %u bytes, t=%lld us, center=0x%04X\n",
                  frame->width, frame->height, unsigned(frame->size),
                  static_cast<long long>(frame->timestampUs), rgb565);
    if (!camera.release()) {
        Serial.printf("Release failed (%s)\n", esp_err_to_name(camera.lastError()));
        streaming = false;
    }
    delay(500);
    // When finished, call camera.end() after release() and before Wire.end().
}
#else
void setup() {
    Serial.begin(115200);
    Serial.println("CameraCapture requires a WT9932 P4, P4X, P4C61 or S31 TINY.");
}

void loop() {
    delay(1000);
}
#endif
