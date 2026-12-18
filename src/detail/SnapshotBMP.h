// SPDX-License-Identifier: Apache-2.0
// Private helper shared by the two snapshot sketches. Only one writer at a time.
#pragma once

#include <WirelessTagCamera.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace wt_tiny::snapshot {

constexpr unsigned Width = 1280, Height = 720;
constexpr unsigned RowBytes = Width * 3;
constexpr unsigned HeaderBytes = 54;
constexpr unsigned FileBytes = HeaderBytes + Height * RowBytes;
static_assert(RowBytes % 4 == 0, "BMP scan lines need four-byte alignment");

inline void put32(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) {
        p[i] = uint8_t(value >> (i * 8));
    }
}

// Both sensors deliver RGB565. The DVP sensor sends the high byte first.
// A positive BMP height puts the bottom row first, with blue first in each pixel.
inline void convertRow(const WirelessTagCamera::Frame &frame, unsigned y, uint8_t *out)
{
    const uint8_t *p = frame.data + (Height - 1 - y) * Width * 2;
    for (unsigned x = 0; x < Width; ++x, p += 2) {
        const uint16_t rgb = frame.bigEndian ? (p[0] << 8) | p[1] : (p[1] << 8) | p[0];
        const unsigned r = rgb >> 11, g = (rgb >> 5) & 63, b = rgb & 31;
        *out++ = (b << 3) | (b >> 2);
        *out++ = (g << 2) | (g >> 4);
        *out++ = (r << 3) | (r >> 2);
    }
}

inline bool transfer(int fd, const WirelessTagCamera::Frame &frame, bool verify)
{
    uint8_t header[HeaderBytes] = {'B', 'M'};
    put32(header + 2, FileBytes);
    put32(header + 10, HeaderBytes);
    put32(header + 14, 40);  // BITMAPINFOHEADER
    put32(header + 18, Width);
    put32(header + 22, Height);
    header[26] = 1;
    header[28] = 24;
    put32(header + 34, Height * RowBytes);

    // Keep the conversion off the task stack. Rebuild the expected pixels
    // during readback so we can compare every byte without a second image.
    static uint8_t pixels[2 * RowBytes], actual[sizeof(pixels)];
    auto block = [&](const uint8_t *data, size_t n) {
        if (!verify) {
            return ::write(fd, data, n) == ssize_t(n);
        }
        return ::read(fd, actual, n) == ssize_t(n) && memcmp(data, actual, n) == 0;
    };
    if (!block(header, sizeof(header))) {
        return false;
    }
    for (unsigned y = 0; y < Height; y += 2) {
        convertRow(frame, y, pixels);
        convertRow(frame, y + 1, pixels + RowBytes);
        if (!block(pixels, sizeof(pixels))) {
            return false;
        }
    }
    return !verify || ::read(fd, actual, 1) == 0;
}

// Tiny.beginSD() mounts FAT at /sdcard. Reserve a new temporary file with
// O_EXCL. Publish it only after reopening and checking the entire image.
// FAT rename rejects an existing destination. Never erase a previous shot.
inline const char *save(const WirelessTagCamera::Frame &frame, char (&path)[32],
                        const char *root = "/sdcard")
{
    if (!frame.data || frame.width != Width || frame.height != Height ||
        frame.size < Width * Height * 2) {
        return "Invalid RGB565 frame";
    }
    for (unsigned n = 1; n <= 9999; ++n) {
        const int len = snprintf(path, sizeof(path), "%s/IMG_%04u.BMP", root, n);
        if (len < 0 || size_t(len) >= sizeof(path)) {
            return "Invalid path";
        }
        struct stat st;
        if (::stat(path, &st) == 0) {
            continue;
        }
        if (errno != ENOENT) {
            return "Cannot check photo name";
        }
        char tmp[sizeof(path)];
        memcpy(tmp, path, len + 1);
        memcpy(tmp + len - 3, "TMP", 3);
        int fd = ::open(tmp, O_CREAT | O_EXCL | O_WRONLY, 0600);
        if (fd < 0) {
            if (errno == EEXIST) {
                continue;
            }
            return "Cannot create temporary file";
        }
        const bool written = transfer(fd, frame, false) && ::fsync(fd) == 0;
        if (::close(fd) != 0 || !written) {
            return "Write failed. Check free space and card";
        }
        fd = ::open(tmp, O_RDONLY);
        if (fd < 0) {
            return "Cannot reopen temporary file";
        }
        const bool verified = transfer(fd, frame, true);
        if (::close(fd) != 0 || !verified) {
            return "BMP readback failed";
        }
        return ::rename(tmp, path) == 0 ? nullptr : "Cannot rename temporary file";
    }
    return "No free photo name";
}

} // namespace wt_tiny::snapshot
