// SPDX-License-Identifier: Apache-2.0
// Build with -std=c++17 and empty Arduino.h, USB.h and tusb.h on the include path.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <vector>

#define ARDUINO_WT9932P4C61_TINY 1
#define CONFIG_IDF_TARGET_ESP32P4 1
#define ARDUINO_USB_MODE 1
using std::min;
using Bytes = std::vector<uint8_t>;

constexpr int LOW = 0, HIGH = 1, OUTPUT = 2, SERIAL_8N1 = 3;
constexpr uint8_t CDC_CONTROL_LINE_STATE_DTR = 1, CDC_CONTROL_LINE_STATE_RTS = 2;
uint32_t now = 0;
int pins[55] = {}, bootAtRelease = -1;
uint32_t millis() { return now; }
void delay(uint32_t ms) { now += ms; }
void pinMode(int pin, int mode) { assert((pin == 52 || pin == 2) && mode == OUTPUT); }
void digitalWrite(int pin, int level)
{
    if (pin == 52 && !pins[52] && level) {
        bootAtRelease = pins[2];
    }
    pins[pin] = level;
}

struct Port {
    Bytes rx, tx;
    size_t setRxBufferSize(size_t n) { return n; }
    size_t read(uint8_t *buf, size_t n)
    {
        n = min(n, rx.size());
        std::copy_n(rx.begin(), n, buf);
        rx.erase(rx.begin(), rx.begin() + n);
        return n;
    }
};

struct UART : Port {
    uint32_t rate = 0;
    size_t room = 0;
    void setTxBufferSize(size_t) {}
    void begin(uint32_t baud, int config, int rxPin, int txPin)
    {
        assert(config == SERIAL_8N1 && rxPin == 53 && txPin == 54);
        rate = baud;
    }
    explicit operator bool() const { return rate != 0; }
    void flush() {}
    void updateBaudRate(uint32_t baud) { rate = baud; }
    size_t availableForWrite() const { return room; }
    void write(const uint8_t *data, size_t n)
    {
        assert(n <= room);
        tx.insert(tx.end(), data, data + n);
    }
} Serial1;

struct USBCDC : Port {
    bool reboot = true;
    uint32_t rate = 0;
    void enableReboot(bool enabled) { reboot = enabled; }
    void begin() { assert(!reboot); }
    uint32_t baudRate() const { return rate; }
    size_t available() const { return rx.size(); }
};

struct {
    void productName(const char *) {}
    bool begin() { return true; }
} USB;
uint8_t lines = 0;
bool mounted = true;
size_t usbRoom = 0;
Bytes replies;
bool tud_cdc_ready() { return mounted; }
uint8_t tud_cdc_get_line_state() { return lines; }
size_t tud_cdc_write_available() { return usbRoom; }
size_t tud_cdc_write(const uint8_t *data, size_t n)
{
    assert(n <= usbRoom);
    n = min(n, size_t(7)); // Return a short write even when the FIFO reports space.
    replies.insert(replies.end(), data, data + n);
    return n;
}
void tud_cdc_write_flush() {}

#include "../examples/P4FlashC61/P4FlashC61.ino"

void drive(uint8_t value, unsigned ms)
{
    lines = value;
    while (ms--) {
        loop();
    }
}

int main()
{
    setup();
    assert(ready && Serial1.rate == 115200 && Serial1.tx.empty());
    drive(3, 50); // A monitor opening both signals does not hold the C61 in reset.
    assert(pins[52] == HIGH && pins[2] == HIGH);
    for (unsigned intermediate : {0, 1}) { // Unix atomic and classic reset sequences.
        drive(2, 100);
        drive(3, intermediate);
        assert(pins[52] == LOW);
        drive(1, 50);
        assert(pins[52] == HIGH && bootAtRelease == LOW);
        drive(0, 10);
        assert(pins[2] == HIGH);
    }
    drive(2, 100);
    drive(0, 20);
    assert(pins[52] == HIGH && bootAtRelease == HIGH);
    assert(Serial1.tx.empty() && replies.empty());

    bridge.rate = 921600;
    Bytes block(1031);
    for (size_t i = 0; i < block.size(); ++i) {
        block[i] = uint8_t(i);
    }
    bridge.rx = Serial1.rx = block;
    drive(0, 5);
    assert(Serial1.rate == bridge.rate && Serial1.tx.empty() && replies.empty());
    Serial1.room = 37;
    usbRoom = 32;
    drive(0, 200);
    assert(Serial1.tx == block && replies == block);

    drive(2, 100);
    mounted = false;
    drive(2, 3);
    assert(pins[52] == HIGH && pins[2] == HIGH);
}
