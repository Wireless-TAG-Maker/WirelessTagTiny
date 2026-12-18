// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include <string.h>
#include "mock.h"
#include "Sensor.c"

static wtt_sensor_t sensor;

static void reset_bus(void)
{
    assert(!fake.attached && !fake.detected && !fake.streaming && !sensor.device);
#if defined(CONFIG_IDF_TARGET_ESP32P4)
    assert(!sensor.io);
#endif
    memset(&fake, 0, sizeof(fake));
}

static int start(void)
{
    int result = wtt_sensor_configure(&sensor, &bus);
    if (result != ESP_OK) return result;
    assert(!fake.streaming && fake.attached);
    return wtt_sensor_stream(&sensor, true);
}

#if defined(CONFIG_IDF_TARGET_ESP32S31)
static unsigned reg16(unsigned page, unsigned reg)
{
    return (fake.regs[page][reg] << 8) | fake.regs[page][reg + 1];
}

static void check_gc2145(void)
{
    assert(fake.page == 0 && fake.ticks >= 13);
    assert(fake.regs[0][0x84] == 6 && fake.regs[1][0x0b] == 0x21);
    assert(reg16(0, 0x97) == 1280 && reg16(0, 0x95) == 720);
    assert(reg16(0, 0x05) == 342 && reg16(0, 0x07) == 17);
    assert(reg16(1, 0x25) == 230);
    for (unsigned r = 0x27; r <= 0x2d; r += 2) assert(reg16(1, r) == 690);
}
#endif

int main(void)
{
    assert(wtt_sensor_close(&sensor) == ESP_OK);
    assert(wtt_sensor_configure(NULL, &bus) == ESP_ERR_INVALID_ARG);

    reset_bus();
    fake.bad_id = true;
    assert(start() == ESP_ERR_NOT_FOUND);
    assert(wtt_sensor_close(&sensor) == ESP_OK);
    assert(fake.stops == 0);

    reset_bus();
    fake.bad_mode = true;
    assert(start() != ESP_OK);
    assert(wtt_sensor_close(&sensor) == ESP_OK);

    reset_bus();
    assert(start() == ESP_OK && fake.streaming);
#if defined(CONFIG_IDF_TARGET_ESP32S31)
    const char *chip = "ESP32-S31";
    check_gc2145();
#else
    const char *chip = "ESP32-P4";
#endif
    unsigned calls = fake.calls;
    assert(wtt_sensor_configure(&sensor, &bus) == ESP_ERR_INVALID_STATE);
    assert(wtt_sensor_close(&sensor) == ESP_OK);
    assert(wtt_sensor_close(&sensor) == ESP_OK);

    // Fail each bus or vendor driver call in turn, including stream enable.
    for (unsigned i = 1; i <= calls; ++i) {
        reset_bus();
        fake.fail_at = i;
        assert(start() != ESP_OK);
        assert(wtt_sensor_close(&sensor) == ESP_OK);
    }

    reset_bus();
    assert(start() == ESP_OK);
    fake.fail_stop = true;
    assert(wtt_sensor_close(&sensor) == IO_FAILURE);
    assert(!fake.attached);

    reset_bus();
    assert(start() == ESP_OK);
    fake.fail_release = true;
    assert(wtt_sensor_close(&sensor) == IO_FAILURE && fake.attached);
    fake.fail_release = false;
    assert(wtt_sensor_close(&sensor) == ESP_OK);
    reset_bus();
    printf("%s sensor tests passed, including %u injected failures\n", chip, calls);
    return 0;
}
