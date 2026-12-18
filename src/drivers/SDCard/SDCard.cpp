// SPDX-License-Identifier: Apache-2.0
#include "WirelessTagTiny.h"
#include "core/BoardConfig.h"

#if defined(WTT_USE_SDSPI)
#include <SD.h>
#include <SPI.h>
static SPIClass sdSPI(FSPI);
#elif defined(WTT_USE_SDMMC)
#include <SD_MMC.h>
#endif

bool WirelessTagTinyClass::beginSD()
{
    if (!initialized_) {
        return false;
    }
    if (sdMounted_) {
        return true;
    }

#if defined(WTT_USE_SDSPI)
    if (!sdSPI.begin(WT_SD_CLK, WT_SD_D0, WT_SD_CMD, WT_SD_D3)) {
        sdSPI.end();
        return false;
    }
    if (!SD.begin(WT_SD_D3, sdSPI, 20000000, "/sdcard", 5, false)) {
        SD.end();
        sdSPI.end();
        return false;
    }
    sdFilesystem_ = &SD;
#elif defined(WTT_USE_SDMMC)
    if (!SD_MMC.setPins(WT_SD_CLK, WT_SD_CMD, WT_SD_D0, WT_SD_D1, WT_SD_D2, WT_SD_D3)) {
        return false;
    }
#if SOC_SDMMC_IO_POWER_EXTERNAL
    if (!SD_MMC.setPowerChannel(WT_SD_LDO_CHANNEL)) {
        return false;
    }
#elif WT_SD_LDO_CHANNEL >= 0
    return false;
#endif
    // Four data lines at the default 20 MHz. Never format on mount failure.
    if (!SD_MMC.begin("/sdcard", false, false, SDMMC_FREQ_DEFAULT)) {
        return false;
    }
    sdFilesystem_ = &SD_MMC;
#else
    return false;
#endif
    sdMounted_ = true;
    return true;
}

fs::FS *WirelessTagTinyClass::sd() const
{
    return sdFilesystem_;
}

void WirelessTagTinyClass::endSD()
{
    if (!sdMounted_) {
        return;
    }
#if defined(WTT_USE_SDSPI)
    SD.end();
    sdSPI.end();
#elif defined(WTT_USE_SDMMC)
    SD_MMC.end();
#endif
    sdMounted_ = false;
    sdFilesystem_ = nullptr;
}
