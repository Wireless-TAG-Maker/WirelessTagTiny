// SPDX-License-Identifier: Apache-2.0
// P4/P4X/P4C61 with SC2336 and ST7102 + ST7123. Connect with power off.
// Enable PSRAM, insert a writable FAT card and turn the panel clockwise.
// Tap anywhere or send 's' at 115200 baud. Each shot is a full 720p BMP.
// The LED starts off. Orange means writing, green means verified, red means a save error.

#include <WirelessTagTiny.h>
#include <WirelessTagCamera.h>
#include <WirelessTagDisplay.h>
#include <WirelessTagTouch.h>

#if WTT_CAMERA_SUPPORTED && WT_HAS_CSI && WT_HAS_DSI && WT_HAS_SDMMC
#include <atomic>
#include <detail/SnapshotBMP.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

WirelessTagCamera camera;
WirelessTagDisplay display;
WirelessTagTouch touch;
bool streaming = false;
bool touchReady = false;

// Only loop() touches the camera, panel and shared Wire bus. A single
// private copy lets the card writer run after we return the DMA frame.
constexpr size_t photoBytes = 1280 * 720 * 2;
uint8_t *pixels = nullptr;
TaskHandle_t writer = nullptr;
std::atomic<bool> saving{false};

void saveTask(void *)
{
    const WirelessTagCamera::Frame photo = {pixels, photoBytes, 1280, 720, false, 0};
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        Tiny.setRGB(16, 6, 0);
        char path[32];
        const char *error = wt_tiny::snapshot::save(photo, path);
        if (error) {
            Tiny.setRGB(16, 0, 0);
            Serial.printf("Snapshot failed: %s\n", error);
        } else {
            Tiny.setRGB(0, 16, 0);
            Serial.printf("Saved %s (%u bytes, verified)\n", path, wt_tiny::snapshot::FileBytes);
        }
        saving = false;
    }
}

bool startPreview()
{
    if (!Tiny.begin() || !Tiny.beginSD()) {
        Serial.println("SD mount failed. Insert a writable FAT card and reset.");
        return false;
    }
    Tiny.clearRGB();  // A soft reset can leave the previous sketch's color on the LED.
    // Both modules use I2C0. Hold camera power HIGH for the life of the bus.
    pinMode(WT_CAMERA_POWER_PIN, OUTPUT);
    digitalWrite(WT_CAMERA_POWER_PIN, HIGH);
    delay(100);
    if (!Wire.begin(WT_CAMERA_SDA, WT_CAMERA_SCL, 100000) || !display.beginPreview()) {
        Serial.println("Wire or ST7102 setup failed");
        return false;
    }
    touchReady = touch.begin(Wire);
    if (!touchReady) {
        Serial.println("ST7123 unavailable. Send s over Serial instead.");
    }
    if (!camera.beginPreview(Wire, WirelessTagCamera::Power::External)) {
        Serial.printf("SC2336 setup failed (%s)\n", esp_err_to_name(camera.lastError()));
        return false;
    }
    pixels = static_cast<uint8_t *>(heap_caps_malloc(photoBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!pixels || !display.setBrightness(50) ||
        xTaskCreate(saveTask, "saveBMP", 6144, nullptr, 1, &writer) != pdPASS) {
        Serial.println("Snapshot setup failed. Check PSRAM and panel.");
        return false;
    }
    return true;
}

void setup()
{
    Serial.begin(115200);
    delay(1000);
    streaming = startPreview();
    if (!streaming) {
        camera.end();
        touch.end();
        display.end();
        Tiny.endSD();
        heap_caps_free(pixels);
        return;
    }
    Serial.println("CameraDisplaySnapshot ready. Tap once or send s.");
}

bool shotRequested()
{
    static bool held = false;
    static uint32_t lastPoll = 0;
    bool tap = false;
    // Check for a new touch every frame. While held, read the longer
    // coordinate report less often and require release before another shot.
    if (touchReady && (!held || uint32_t(millis() - lastPoll) >= 50)) {
        lastPoll = millis();
        WirelessTagTouch::Point p;
        size_t count;
        if (touch.read(&p, 1, count)) {
            tap = count > 0 && !held;
            held = count > 0;
        } else {
            Serial.println("ST7123 read failed. Retrying.");
        }
    }
    const bool serial = Serial.read() == 's';
    if (!tap && !serial) {
        return false;
    }
    if (saving) {
        Serial.println("Busy. Wait for the previous photo.");
        return false;
    }
    Serial.printf("Snapshot trigger=%s\n", tap ? "touch" : "serial");
    return true;
}

void loop()
{
    if (!streaming) {
        delay(1000);
        return;
    }
    static uint32_t frames = 0, lastFrames = 0, lastReport = millis();
    const bool shot = shotRequested();
    const auto *frame = camera.acquire(1000);
    if (!frame) {
        Serial.printf("Capture failed (%s)\n", esp_err_to_name(camera.lastError()));
        delay(100);
        return;
    }
    const bool staged = display.drawCameraFrame(*frame);
    if (shot && staged) {
        memcpy(pixels, frame->data, photoBytes);
    }
    if (!camera.release() || !staged || !display.present()) {
        Serial.println("Frame release or preview failed. Reset the board.");
        streaming = false;
        return;
    }
    if (shot) {
        saving = true;
        xTaskNotifyGive(writer);
    }

    ++frames;
    const uint32_t now = millis();
    if (now - lastReport >= 2000) {
        Serial.printf("Preview frames=%lu\n", (unsigned long)frames);
        Serial.printf("Preview %.2f fps\n", (frames - lastFrames) * 1000.0 / (now - lastReport));
        lastReport = now;
        lastFrames = frames;
    }
}

#else
void setup()
{
    Serial.begin(115200);
    delay(1000);
    Serial.println("CameraDisplaySnapshot requires WT9932P4, P4X or P4C61 TINY.");
}

void loop()
{
    delay(1000);
}
#endif
