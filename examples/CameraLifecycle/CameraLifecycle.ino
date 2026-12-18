// SPDX-License-Identifier: Apache-2.0
// On-device regression test. Connect the matching camera and enable PSRAM.
// Look for PASS on the serial console at 115200 baud after two captures.
#include <WirelessTagCamera.h>

#if WTT_CAMERA_SUPPORTED
#include "esp32-hal-i2c.h"
#include "esp_rom_crc.h"

#define CHECK_CAMERA(condition)                                              \
    do {                                                                     \
        if (!(condition)) {                                                  \
            Serial.printf("FAIL line %d, %s (%s)\n", __LINE__, #condition,   \
                          esp_err_to_name(camera.lastError()));              \
            return;                                                          \
        }                                                                    \
    } while (false)

void setup() {
    Serial.begin(115200);
    delay(1500);
    WirelessTagCamera camera, other;
    CHECK_CAMERA(!camera.begin(Wire));
    CHECK_CAMERA(camera.lastError() == ESP_ERR_INVALID_STATE);
#if WT_HAS_CSI
    CHECK_CAMERA(Wire.begin(WT_CAMERA_SDA, WT_CAMERA_SCL, 100000));
#else
    CHECK_CAMERA(Wire.begin(WT_DVP_SDA_PIN, WT_DVP_SCL_PIN, 100000));
#endif
    void *bus = i2cBusHandle(Wire.getBusNum());
    CHECK_CAMERA(bus != nullptr);
    for (unsigned pass = 0; pass < 2; ++pass) {
        CHECK_CAMERA(camera.begin(Wire));
        CHECK_CAMERA(!other.begin(Wire));
        CHECK_CAMERA(other.lastError() == ESP_ERR_INVALID_STATE);
        const auto *frame = camera.acquire(3000);
        CHECK_CAMERA(frame && frame->data && frame->timestampUs > 0);
        CHECK_CAMERA(frame->width == 1280 && frame->height == 720);
        CHECK_CAMERA(frame->size == 1280U * 720U * 2U && frame->bigEndian == bool(WT_HAS_DVP));
        const int64_t firstTime = frame->timestampUs;
        const uint32_t crc = esp_rom_crc32_le(0, frame->data, frame->size);
        CHECK_CAMERA(!camera.acquire(0));
        CHECK_CAMERA(camera.lastError() == ESP_ERR_INVALID_STATE);
        CHECK_CAMERA(!camera.end());
        CHECK_CAMERA(camera.lastError() == ESP_ERR_INVALID_STATE);
        delay(400);  // Keep the frame borrowed across several DMA transfers.
        CHECK_CAMERA(esp_rom_crc32_le(0, frame->data, frame->size) == crc);
        CHECK_CAMERA(camera.release());
        CHECK_CAMERA(!camera.release());
        CHECK_CAMERA(camera.lastError() == ESP_ERR_INVALID_STATE);
        frame = camera.acquire(3000);
        CHECK_CAMERA(frame && frame->timestampUs > firstTime);
        CHECK_CAMERA(camera.release());
        CHECK_CAMERA(camera.end());
        CHECK_CAMERA(camera.end());
        CHECK_CAMERA(i2cBusHandle(Wire.getBusNum()) == bus);
        Serial.printf("Run %u CRC32 %08lX\n", pass + 1, static_cast<unsigned long>(crc));
    }
    Serial.println("PASS CameraLifecycle");
}
#else
void setup() {
    Serial.begin(115200);
    Serial.println("SKIP CameraLifecycle (no supported camera)");
}
#endif

void loop() {
    delay(1000);
}
