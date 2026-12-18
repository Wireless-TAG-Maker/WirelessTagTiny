// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <Arduino.h>
#include "soc/soc_caps.h"

// Keep the GPIO numbers in the Arduino variant. Raw button reads retain
// the original pull-up and active-low defaults for existing sketches.
namespace wireless_tag {
constexpr int buttonMode = INPUT_PULLUP;
#ifdef WT_BUTTON_ACTIVE_LEVEL
constexpr int buttonActiveLevel = WT_BUTTON_ACTIVE_LEVEL;
#else
constexpr int buttonActiveLevel = LOW;
#endif
} // namespace wireless_tag

// A fitted socket does not imply a supported Arduino mount path.
// In particular, leave S31 slot 0 and its 1.8 V pad rail untouched.
#if WT_HAS_SDMMC && !defined(CONFIG_IDF_TARGET_ESP32S31)
#if WT_SD_USE_SPI
#define WTT_USE_SDSPI 1
#elif SOC_SDMMC_HOST_SUPPORTED && (WT_SD_LDO_CHANNEL < 0 || WT_SD_LDO_MV == 3300)
#define WTT_USE_SDMMC 1
#endif
#endif
