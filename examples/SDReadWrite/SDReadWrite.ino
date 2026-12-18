// SPDX-License-Identifier: Apache-2.0
// Insert a writable FAT card before boot. Watch Serial at 115200 baud.
// The sketch removes its new temporary file only after a full readback.
#include <WirelessTagTiny.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#if WT_HAS_SDMMC
static bool writeText(fs::FS &card, const char *path, const char *mode, const char *text)
{
    File file = card.open(path, mode);
    if (!file || file.isDirectory()) {
        return false;
    }
    const size_t written = file.print(text);
    file.close();
    return written == strlen(text);
}

static bool checkFile(fs::FS &card, const char *path)
{
    const char first[] = "Hello from WirelessTagTiny!\n";
    const char second[] = "Append from WirelessTagTiny.\n";

    // The new file is empty. Write once, close, then reopen at the end.
    if (!writeText(card, path, "r+", first)) {
        Serial.println("Write failed");
        return false;
    }
    if (!writeText(card, path, FILE_APPEND, second)) {
        Serial.println("Append failed");
        return false;
    }

    File file = card.open(path, FILE_READ);
    if (!file || file.isDirectory()) {
        Serial.println("Reopen failed");
        return false;
    }
    // Exclude the two terminating nulls. Reject extra or missing bytes.
    uint8_t data[sizeof(first) - 1 + sizeof(second) - 1];
    const bool match = file.size() == sizeof(data) &&
                       file.read(data, sizeof(data)) == sizeof(data) &&
                       memcmp(data, first, sizeof(first) - 1) == 0 &&
                       memcmp(data + sizeof(first) - 1, second, sizeof(second) - 1) == 0;
    file.close();
    if (!match) {
        Serial.println("Readback failed");
        return false;
    }
    Serial.printf("Verified %u bytes after write and append\n", unsigned(sizeof(data)));
    if (!card.remove(path)) {
        Serial.println("Removal failed");
        return false;
    }
    Serial.printf("Removed %s\n", path);
    return true;
}

static bool runTest(fs::FS &card)
{
    // Tiny mounts at /sdcard. O_EXCL creates a file only if the name is free.
    // Arduino File uses paths relative to the mounted card.
    char fullPath[] = "/sdcard/WTT0000.TMP";
    for (unsigned n = 1; n <= 9999; ++n) {
        snprintf(fullPath, sizeof(fullPath), "/sdcard/WTT%04u.TMP", n);
        const int fd = ::open(fullPath, O_CREAT | O_EXCL | O_WRONLY, 0600);
        if (fd < 0) {
            if (errno == EEXIST) {
                continue;
            }
            Serial.printf("Create failed (errno %d)\n", errno);
            return false;
        }
        const char *path = strrchr(fullPath, '/');
        Serial.printf("Created %s\n", path);
        if (::close(fd) != 0) {
            Serial.println("Close failed");
            return false;
        }
        return checkFile(card, path);
    }
    Serial.println("No free test filename");
    return false;
}
#endif

void setup()
{
    Serial.begin(115200);
    delay(1000);
#if WT_HAS_SDMMC
    bool ok = false;
    if (!Tiny.begin() || !Tiny.beginSD() || !Tiny.sd()) {
        Serial.println("SD mount failed. Check the card and FAT filesystem.");
    } else {
        ok = runTest(*Tiny.sd());
    }
    Tiny.endSD();
    Serial.println(ok ? "PASS SDReadWrite" : "FAIL SDReadWrite");
#else
    Serial.println("SKIP SDReadWrite (no onboard SD socket)");
#endif
}

void loop()
{
    delay(1000);
}
