// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "sdkconfig.h"
#include "esp_idf_version.h"

#if defined(CONFIG_IDF_TARGET_ESP32P4)
#include "esp_cam_ctlr_csi.h"

// Arduino-ESP32 4.0.0 ships IDF 6.1 with the DW-GDMA ISR checking
// internal memory but CSI using MALLOC_CAP_DEFAULT for its callback context.
#if ESP_IDF_VERSION_MAJOR == 6 && ESP_IDF_VERSION_MINOR == 1 && \
    CONFIG_DW_GDMA_ISR_IRAM_SAFE && !CONFIG_CAM_CTLR_MIPI_CSI_ISR_CACHE_SAFE
#define WTT_CSI_INTERNAL_CONTEXT 1
#ifdef __cplusplus
extern "C" {
#endif
void wtt_link_csi_controller(void);
#ifdef __cplusplus
}
#endif
#else
static inline void wtt_link_csi_controller(void) {}
#endif
#endif
