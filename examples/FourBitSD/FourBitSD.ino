// SPDX-License-Identifier: Apache-2.0
// Use a FAT card. Only the root directory is opened, without creating files.
#include <WirelessTagTiny.h>

static bool checkRoot(uint32_t limitKHz)
{
    if (!Tiny.beginSDMMC(limitKHz)) {
        return false;
    }
    File root = Tiny.sd()->open("/");
    const bool ok = root && root.isDirectory();
    root.close();
    Tiny.endSD();
    return ok;
}

void setup()
{
    Serial.begin(115200);
    delay(1000);
    if (!Tiny.begin() || !WT_HAS_SDMMC) {
        Serial.println("SDMMC unavailable");
        return;
    }
    // Requested limits only. The card may negotiate a lower clock.
    const uint32_t limits[] = {20000, 40000, 20000};
    for (uint32_t limit : limits) {
        const bool ok = checkRoot(limit);
        Serial.printf("%s SDMMC max %lu kHz root %s\n", Tiny.boardName(),
                      (unsigned long)limit, ok ? "PASS" : "FAIL");
    }
}

void loop()
{
    delay(1000);
}
