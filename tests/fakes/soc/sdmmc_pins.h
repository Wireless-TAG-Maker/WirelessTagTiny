#pragma once
// The hardware builds check the SDK IOMUX constants. The host runner checks
// the variant pin numbers separately against the WT_BSP board manifests.
#define SDMMC_SLOT0_IOMUX_PIN_NUM_CLK WT_SD_CLK
#define SDMMC_SLOT0_IOMUX_PIN_NUM_CMD WT_SD_CMD
#define SDMMC_SLOT0_IOMUX_PIN_NUM_D0 WT_SD_D0
#define SDMMC_SLOT0_IOMUX_PIN_NUM_D1 WT_SD_D1
#define SDMMC_SLOT0_IOMUX_PIN_NUM_D2 WT_SD_D2
#define SDMMC_SLOT0_IOMUX_PIN_NUM_D3 WT_SD_D3
