// SPDX-License-Identifier: Apache-2.0
#include "WirelessTagTiny.h"
#include "core/BoardConfig.h"

#if defined(WTT_USE_SDSPI)
#include <SD.h>
#include <SPI.h>
static SPIClass sdSPI(FSPI);
#endif

#if defined(WTT_USE_SLOT0)
#include "Slot0.h"
#elif defined(WTT_USE_SDMMC)
#include <SD_MMC.h>
#endif

#if defined(WTT_USE_SDSPI)
static void stopSPI()
{
    sdSPI.end();
#if defined(WTT_USE_SLOT0)
    if (!wireless_tag::releaseIdleSlot0()) {
        log_e("SPI pad cleanup pending");
    }
#endif
}
#endif

bool WirelessTagTinyClass::beginSD()
{
    if (!initialized_) {
        return false;
    }
    if (sdFilesystem_) {
        return true;
    }

#if defined(WTT_USE_SDSPI)
#if defined(WTT_USE_SLOT0)
    if (!wireless_tag::acquireSpiPads()) {
        return false;
    }
#endif
    if (!sdSPI.begin(WT_SD_CLK, WT_SD_D0, WT_SD_CMD, WT_SD_D3)) {
        stopSPI();
        return false;
    }
    if (!SD.begin(WT_SD_D3, sdSPI, 20000000, "/sdcard", 5, false)) {
        SD.end();
        stopSPI();
        return false;
    }
    sdFilesystem_ = &SD;
    return true;
#else
    return beginSDMMC();
#endif
}

bool WirelessTagTinyClass::beginSDMMC(uint32_t frequencyKHz)
{
    if (!initialized_ || (frequencyKHz != 20000 && frequencyKHz != 40000)) {
        return false;
    }
    if (sdFilesystem_) {
        return sdmmcKHz_ == frequencyKHz;
    }
#if defined(WTT_USE_SLOT0)
    sdFilesystem_ = wireless_tag::mountSlot0(frequencyKHz);
    if (!sdFilesystem_) {
        return false;
    }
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
    if (!SD_MMC.begin("/sdcard", false, false, frequencyKHz)) {
        return false;
    }
    sdFilesystem_ = &SD_MMC;
#else
    return false;
#endif
    sdmmcKHz_ = frequencyKHz;
    return true;
}

fs::FS *WirelessTagTinyClass::sd() const
{
    return sdFilesystem_;
}

void WirelessTagTinyClass::endSD()
{
    if (!sdFilesystem_) {
#if defined(WTT_USE_SLOT0)
        // Retry pending GPIO or LDO cleanup after a failed mount/unmount.
        wireless_tag::releaseIdleSlot0();
#endif
        return;
    }
#if defined(WTT_USE_SDSPI)
    if (sdFilesystem_ == &SD) {
        SD.end();
        stopSPI();
        sdFilesystem_ = nullptr;
        return;
    }
#endif
#if defined(WTT_USE_SLOT0)
    wireless_tag::unmountSlot0();
#elif defined(WTT_USE_SDMMC)
    SD_MMC.end();
#endif
    sdmmcKHz_ = 0;
    sdFilesystem_ = nullptr;
}
