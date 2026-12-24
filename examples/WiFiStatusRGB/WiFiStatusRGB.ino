// SPDX-License-Identifier: Apache-2.0
// WT9932C3/C5/S31/P4C61-TINY. Set both credentials in a private copy.
// Blue means connecting, green means online, red means waiting to retry.
// Press the board button to reconnect. Open Serial Monitor at 115200.

#include <WirelessTagTiny.h>

#if defined(ARDUINO_WT9932C3_TINY) || defined(ARDUINO_WT9932C5_TINY) || \
    defined(ARDUINO_WT9932S31_TINY) || defined(ARDUINO_WT9932P4C61_TINY)
#if defined(ARDUINO_WT9932P4C61_TINY)
#include <WirelessTagWiFi.h>
#endif
#include <WiFi.h>
#include <WirelessTagButton.h>

constexpr char ssid[] = "";
constexpr char password[] = "";
constexpr uint32_t timeoutMs = 15000;
constexpr uint32_t firstRetryMs = 1000;
constexpr uint32_t maxRetryMs = 32000;

WirelessTagButton button;
enum class LinkState { Disabled, Connecting, Online, Waiting };
LinkState state = LinkState::Disabled;
uint32_t startedAt = 0;
uint32_t retryMs = firstRetryMs;

void startConnection()
{
    Tiny.setRGB(0, 0, 16);
    Serial.println("Wi-Fi connecting");
    WiFi.begin(ssid, password);
    startedAt = millis();
    state = LinkState::Connecting;
}

void setup()
{
    Serial.begin(115200);
    delay(1000);
    Tiny.begin();
    if (!ssid[0] || !password[0]) {
        Tiny.setRGB(16, 6, 0);
        Serial.println("Set ssid and password in WiFiStatusRGB before uploading.");
        return;
    }
#if defined(ARDUINO_WT9932P4C61_TINY)
    if (!TinyWiFi::prepare()) {
        Serial.println("Check P4C61 ESP-Hosted support and SDIO pins.");
        return;
    }
#endif
    WiFi.persistent(false);  // Keep the credentials out of flash-backed Wi-Fi settings.
    WiFi.setAutoReconnect(false);
    startConnection();
}

void loop()
{
    if (state == LinkState::Disabled) {
        delay(1000);
        return;
    }

    const uint32_t now = millis();
    if (button.poll(Tiny.buttonPressed(), now).justPressed) {
        Serial.println("Button requested reconnect");
        WiFi.disconnect();
        retryMs = firstRetryMs;
        startConnection();
    } else if (WiFi.status() == WL_CONNECTED) {
        if (state != LinkState::Online) {
            state = LinkState::Online;
            retryMs = firstRetryMs;
            Tiny.setRGB(0, 16, 0);
            Serial.print("Wi-Fi connected, IP ");
            Serial.println(WiFi.localIP());
        }
    } else if (state == LinkState::Online ||
               (state == LinkState::Connecting && now - startedAt >= timeoutMs)) {
        Serial.println(state == LinkState::Online ? "Wi-Fi disconnected" : "Connection timed out");
        WiFi.disconnect();
        Tiny.setRGB(16, 0, 0);
        state = LinkState::Waiting;
        startedAt = millis();
        Serial.printf("Retry in %lu ms\n", (unsigned long)retryMs);
    } else if (state == LinkState::Waiting && now - startedAt >= retryMs) {
        if (retryMs < maxRetryMs) {
            retryMs *= 2;
        }
        startConnection();
    }
    delay(5);
}

#else
void setup()
{
    Serial.begin(115200);
    delay(1000);
    Serial.println("WiFiStatusRGB requires WT9932C3, C5, S31 or P4C61-TINY.");
}

void loop()
{
    delay(1000);
}
#endif
