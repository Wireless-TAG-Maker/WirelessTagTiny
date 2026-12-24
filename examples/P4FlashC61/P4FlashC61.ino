// SPDX-License-Identifier: Apache-2.0
// WT9932P4C61-TINY: use the default Hardware CDC and JTAG mode.
// Upload to the P4 via FUSB, then connect HUSB to access C61 UART0.
// The bridge never initiates a flash operation. Back up the C61 before
// using a host tool to replace its ESP-Hosted firmware.

#include <Arduino.h>

#if defined(ARDUINO_WT9932P4C61_TINY) && defined(CONFIG_IDF_TARGET_ESP32P4) && ARDUINO_USB_MODE
#include <USB.h>
#include <tusb.h>

constexpr int C61_EN = 52;
constexpr int C61_BOOT = 2;
constexpr int UART_RX = 53;
constexpr int UART_TX = 54;

USBCDC bridge;
bool ready = false;

// esptool can set DTR and RTS in separate requests. Keep EN low across
// the intermediate state, then present the BOOT level before releasing EN.
void updateReset(bool dtr, bool rts)
{
    static bool inReset = false;
    static uint32_t lastReset = 0;
    if (rts && !dtr) {
        digitalWrite(C61_EN, LOW);
        inReset = true;
        lastReset = millis();
        return;
    }
    if (inReset && dtr == rts && millis() - lastReset < 10) {
        return;
    }
    digitalWrite(C61_BOOT, dtr && !rts ? LOW : HIGH);
    digitalWrite(C61_EN, HIGH);
    inReset = false;
}

void setup()
{
    pinMode(C61_BOOT, OUTPUT);
    digitalWrite(C61_BOOT, HIGH);
    pinMode(C61_EN, OUTPUT);
    digitalWrite(C61_EN, HIGH);

    Serial1.setRxBufferSize(8192);
    Serial1.setTxBufferSize(2048);
    Serial1.begin(115200, SERIAL_8N1, UART_RX, UART_TX);
    // esptool sends complete flash blocks in bursts, much faster than UART.
    if (!Serial1 || !bridge.setRxBufferSize(32768)) {
        return;
    }
    bridge.enableReboot(false);
    bridge.begin();
    USB.productName("P4FlashC61");
    ready = USB.begin();
}

void loop()
{
    static uint32_t baud = 115200;
    static uint8_t reply[512];
    static size_t sent = 0, pending = 0;

    if (!ready || !tud_cdc_ready()) {
        updateReset(false, false);
        pending = 0;
        delay(10);
        return;
    }
    const uint8_t lines = tud_cdc_get_line_state();
    updateReset(lines & CDC_CONTROL_LINE_STATE_DTR, lines & CDC_CONTROL_LINE_STATE_RTS);
    const uint32_t requested = bridge.baudRate();
    if (requested && requested != baud) {
        Serial1.flush();
        Serial1.updateBaudRate(requested);
        baud = requested;
    }

    uint8_t data[512];
    const size_t space = Serial1.availableForWrite();
    if (space && bridge.available()) {
        const size_t count = bridge.read(data, min(space, sizeof(data)));
        Serial1.write(data, count);
    }

    // USBCDC::write requires DTR. esptool releases DTR before syncing,
    // so transmit directly through the core's TinyUSB CDC endpoint.
    if (!pending) {
        sent = 0;
        pending = Serial1.read(reply, sizeof(reply));
    }
    if (pending) {
        const size_t room = tud_cdc_write_available();
        if (room) {
            const size_t written = tud_cdc_write(reply + sent, min(room, pending));
            sent += written;
            pending -= written;
        }
        tud_cdc_write_flush();
    }
    delay(1);
}

#else
void setup()
{
    Serial.begin(115200);
    delay(1000);
    Serial.println("P4FlashC61 requires WT9932P4C61-TINY with Hardware CDC and JTAG.");
}

void loop()
{
    delay(1000);
}
#endif
