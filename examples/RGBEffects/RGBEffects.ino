// SPDX-License-Identifier: Apache-2.0
// All TINY boards. Watch the onboard LED and open Serial Monitor at 115200.
// Each effect lasts eight seconds. Press the board button to advance early.

#include <WirelessTagButton.h>
#include <WirelessTagTiny.h>

WirelessTagButton button;
constexpr uint8_t brightness = 32;
constexpr uint32_t effectMs = 8000;
const char *const effects[] = {"Breathe", "Fade", "Rainbow"};
unsigned effect = 0;
uint32_t startedAt = 0;

void showEffect(uint32_t elapsed)
{
    // One two-second ramp up and down, shared by the first two effects.
    const unsigned phase = elapsed % 2000;
    const unsigned level = (phase < 1000 ? phase : 2000 - phase) * brightness / 1000;
    if (effect == 0) {
        Tiny.setRGB(0, 0, level);  // Breathe in blue.
    } else if (effect == 1) {
        Tiny.setRGB(brightness - level, level, 0);  // Fade from red to green and back.
    } else {
        // Traverse the six sides of the color wheel in four seconds.
        const unsigned hue = (elapsed % 4000) * (6 * brightness) / 4000;
        const unsigned up = hue % brightness;
        const unsigned down = brightness - up;
        switch (hue / brightness) {
        case 0: Tiny.setRGB(brightness, up, 0); break;
        case 1: Tiny.setRGB(down, brightness, 0); break;
        case 2: Tiny.setRGB(0, brightness, up); break;
        case 3: Tiny.setRGB(0, down, brightness); break;
        case 4: Tiny.setRGB(up, 0, brightness); break;
        case 5: Tiny.setRGB(brightness, 0, down); break;
        }
    }
}

void setup()
{
    Serial.begin(115200);
    Tiny.begin();
    startedAt = millis();
    Serial.printf("RGB effect=%s trigger=start\n", effects[effect]);
}

void loop()
{
    static uint32_t lastFrame = 0;
    const uint32_t now = millis();
    const bool pressed = button.poll(Tiny.buttonPressed(), now).justPressed;
    if (pressed || now - startedAt >= effectMs) {
        effect = (effect + 1) % (sizeof(effects) / sizeof(effects[0]));
        startedAt = now;
        Serial.printf("RGB effect=%s trigger=%s\n", effects[effect], pressed ? "button" : "timer");
    }
    if (now - lastFrame >= 20) {
        lastFrame = now;
        showEffect(now - startedAt);
    }
    delay(5);
}
