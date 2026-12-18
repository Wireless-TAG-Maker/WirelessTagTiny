// SPDX-License-Identifier: Apache-2.0
// run_host_tests.py supplies an isolated working directory for each camera.
#include <cassert>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>

class TwoWire;
using esp_err_t = int;
constexpr int ESP_OK = 0;
#include "detail/SnapshotBMP.h"

constexpr unsigned width = 1280, height = 720;
static uint8_t rgb565[width * height * 2];

static void pixel(unsigned x, unsigned y, uint16_t color) {
    uint8_t *p = rgb565 + (y * width + x) * 2;
    p[WT_HAS_DVP ? 0 : 1] = color >> 8;
    p[WT_HAS_DVP ? 1 : 0] = color & 0xff;
}

static uint32_t little32(const uint8_t *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24;
}

int main() {
    using wt_tiny::snapshot::save;
    const WirelessTagCamera::Frame frame{rgb565, sizeof(rgb565), width, height, bool(WT_HAS_DVP), 0};
    char path[32] = {};
    auto invalid = frame;
    invalid.data = nullptr;
    assert(save(invalid, path, "."));
    invalid = frame;
    --invalid.size;
    assert(save(invalid, path, "."));
    invalid = frame;
    --invalid.width;
    assert(save(invalid, path, "."));
    invalid = frame;
    --invalid.height;
    assert(save(invalid, path, "."));
    assert(save(frame, path, "./missing"));
    assert(!std::filesystem::exists("IMG_0001.TMP") && !std::filesystem::exists("IMG_0001.BMP"));

    pixel(0, 0, 0xf800);
    pixel(width - 1, 0, 0x07e0);
    pixel(0, height - 1, 0x001f);
    assert(!save(frame, path, ".") && !std::strcmp(path, "./IMG_0001.BMP"));
    assert(!std::filesystem::exists("IMG_0001.TMP"));

    // Both an existing photo and an interrupted capture must survive a new shot.
    assert(!std::filesystem::exists("IMG_0002.TMP"));
    std::ofstream("IMG_0002.TMP") << "keep";
    std::memset(rgb565, 0, sizeof(rgb565));
    assert(!save(frame, path, ".") && !std::strcmp(path, "./IMG_0003.BMP"));
    assert(!std::filesystem::exists("IMG_0002.BMP") && !std::filesystem::exists("IMG_0003.TMP"));
    char marker[4];
    assert(std::filesystem::file_size("IMG_0002.TMP") == sizeof(marker));
    assert(std::ifstream("IMG_0002.TMP").read(marker, sizeof(marker)));
    assert(!std::memcmp(marker, "keep", sizeof(marker)));

    // A positive BMP height puts the bottom row first. Each pixel is B, G, R.
    static uint8_t bmp[54 + width * height * 3];
    assert(std::filesystem::file_size("IMG_0003.BMP") == sizeof(bmp));
    assert(std::filesystem::file_size("IMG_0001.BMP") == sizeof(bmp));
    std::ifstream photo("IMG_0001.BMP", std::ios::binary);
    assert(photo.read(reinterpret_cast<char *>(bmp), sizeof(bmp)));
    assert(!std::memcmp(bmp, "BM", 2) && little32(bmp + 2) == sizeof(bmp));
    assert(little32(bmp + 10) == 54 && little32(bmp + 14) == 40);
    assert(little32(bmp + 18) == width && little32(bmp + 22) == height);
    assert(!std::memcmp(bmp + 26, "\x01\x00\x18\x00", 4) && little32(bmp + 30) == 0);
    assert(!std::memcmp(bmp + 54, "\xff\x00\x00", 3));
    assert(!std::memcmp(bmp + 54 + (height - 1) * width * 3, "\x00\x00\xff", 3));
    assert(!std::memcmp(bmp + sizeof(bmp) - 3, "\x00\xff\x00", 3));
}
