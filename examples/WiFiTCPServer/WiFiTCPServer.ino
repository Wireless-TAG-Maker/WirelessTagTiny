// SPDX-License-Identifier: Apache-2.0
// WT9932C3/C5/S31/P4C61-TINY. Use a private copy on a trusted LAN.
// Open Serial Monitor at 115200. The protocol is plain TCP with LF endings.

#include <Arduino.h>

#if defined(ARDUINO_WT9932C3_TINY) || defined(ARDUINO_WT9932C5_TINY) || \
    defined(ARDUINO_WT9932S31_TINY) || defined(ARDUINO_WT9932P4C61_TINY)
#include <WiFi.h>
#if defined(ARDUINO_WT9932P4C61_TINY)
#include <WirelessTagWiFi.h>
#endif

constexpr char ssid[] = "";
constexpr char password[] = "";
constexpr uint16_t port = 3333;
WiFiServer server(port);
bool ready = false;

void setup()
{
    Serial.begin(115200);
    delay(1000);
    if (!ssid[0] || !password[0]) {
        Serial.println("Set ssid and password in a private copy first.");
        return;
    }
#if defined(ARDUINO_WT9932P4C61_TINY)
    if (!TinyWiFi::prepare()) {
        Serial.println("Check P4C61 ESP-Hosted support and SDIO pins.");
        return;
    }
#endif
    WiFi.persistent(false);
    WiFi.begin(ssid, password);
    Serial.println("Connecting to Wi-Fi");
    const uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start >= 20000) {
            Serial.println("Wi-Fi timeout. Check credentials and reset.");
            return;
        }
        delay(100);
    }
    Serial.print("Wi-Fi connected, IP ");
    Serial.println(WiFi.localIP());
    server.begin();
    if (!server) {
        Serial.println("Cannot start TCP server.");
        return;
    }
    Serial.printf("TCP listening on port %u\n", port);
    ready = true;
}

void loop()
{
    if (!ready || WiFi.status() != WL_CONNECTED) {
        delay(500);
        return;
    }
    WiFiClient client = server.accept();
    if (!client) {
        delay(10);
        return;
    }
    client.setTimeout(2000);
    char request[5];
    if (client.readBytes(request, sizeof(request)) == sizeof(request) &&
        memcmp(request, "PING\n", sizeof(request)) == 0) {
        if (client.print("PONG\n") == 5) {
            Serial.println("Received PING, sent PONG");
        }
    } else {
        Serial.println("Expected PING followed by LF");
    }
    client.stop();
}
#else
void setup()
{
    Serial.begin(115200);
    delay(1000);
    Serial.println("Select WT9932C3, C5, S31 or P4C61-TINY for Wi-Fi.");
}

void loop()
{
    delay(1000);
}
#endif
