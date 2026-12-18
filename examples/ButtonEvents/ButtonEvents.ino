#include <WirelessTagTiny.h>
#include <WirelessTagButton.h>

WirelessTagButton button;

void setup()
{
    Serial.begin(115200);
    Tiny.begin();
}

void loop()
{
    const auto event = button.poll(Tiny.buttonPressed(), millis());
    if (event.justPressed) {
        Tiny.setRGB(0, 8, 0);
    }
    if (event.longPress) {
        Serial.println("Long press");
        Tiny.setRGB(0, 0, 8);
    }
    if (event.justReleased) {
        Tiny.clearRGB();
    }
    if (event.clicks) {
        Serial.print("Short clicks: ");
        Serial.println(event.clicks);
    }
    delay(5);
}
