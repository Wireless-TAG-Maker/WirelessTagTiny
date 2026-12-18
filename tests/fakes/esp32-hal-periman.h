#pragma once
#define ESP32_BUS_TYPE_INIT 0
#define ESP32_BUS_TYPE_GPIO 1
inline int busyPin = -1;
inline int perimanGetPinBusType(int pin) { return pin == busyPin ? 1 : ESP32_BUS_TYPE_INIT; }
inline bool perimanClearPinBus(int pin)
{
    if (busyPin != pin) return false;
    busyPin = -1;
    return true;
}
