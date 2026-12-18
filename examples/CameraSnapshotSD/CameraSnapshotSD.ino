// SPDX-License-Identifier: Apache-2.0
// P4 family with SC2336 or S31 with GC2145. Insert a writable FAT card,
// enable PSRAM and connect the camera with power off. Open Serial at 115200.
// Press the board button once or send 's' to save one 1280 x 720 BMP.
// Orange means writing, green means verified, red means an error.

#include <WirelessTagTiny.h>
#include <WirelessTagButton.h>
#include <WirelessTagCamera.h>

#if WTT_CAMERA_SUPPORTED && WT_HAS_SDMMC
#include <detail/SnapshotBMP.h>

WirelessTagCamera camera;
WirelessTagButton button;
bool ready = false;

void setup()
{
    Serial.begin(115200);
    delay(1000);
    if (!Tiny.begin() || !Tiny.beginSD()) {
        Serial.println("SD mount failed. Insert a writable FAT card and reset.");
        return;
    }
#if WT_HAS_CSI
    const int sda = WT_CAMERA_SDA, scl = WT_CAMERA_SCL;
#else
    const int sda = WT_DVP_SDA_PIN, scl = WT_DVP_SCL_PIN;
#endif
    if (!Wire.begin(sda, scl, 100000) || !camera.begin(Wire)) {
        Serial.printf("Wire or camera setup failed (%s)\n", esp_err_to_name(camera.lastError()));
        Tiny.endSD();
        return;
    }
    ready = true;
    Serial.println("CameraSnapshotSD ready. Press the board button or send s.");
}

void loop()
{
    if (!ready) {
        delay(1000);
        return;
    }
    // Drain both DMA queues continuously so the next shot is current.
    const auto *frame = camera.acquire(1000);
    if (!frame) {
        Serial.printf("Capture failed (%s)\n", esp_err_to_name(camera.lastError()));
        delay(100);
        return;
    }
    const bool key = button.poll(Tiny.buttonPressed(), millis()).justPressed;
    const bool serial = Serial.read() == 's';
    if (key || serial) {
        Tiny.setRGB(16, 6, 0);
        char path[32];
        Serial.printf("Snapshot trigger=%s\n", key ? "button" : "serial");
        // The borrowed frame remains stable until release(). This simple
        // sketch waits for the write and readback before polling again.
        const char *error = wt_tiny::snapshot::save(*frame, path);
        if (error) {
            Tiny.setRGB(16, 0, 0);
            Serial.printf("Snapshot failed: %s\n", error);
        } else {
            Tiny.setRGB(0, 16, 0);
            Serial.printf("Saved %s (%u bytes, verified)\n", path, wt_tiny::snapshot::FileBytes);
        }
    }
    if (!camera.release()) {
        Serial.println("Frame release failed. Reset the board.");
        Tiny.endSD();
        ready = false;
    }
}

#else
void setup()
{
    Serial.begin(115200);
    delay(1000);
    Serial.println("CameraSnapshotSD requires WT9932P4, P4X, P4C61 or S31 TINY.");
}

void loop()
{
    delay(1000);
}
#endif
