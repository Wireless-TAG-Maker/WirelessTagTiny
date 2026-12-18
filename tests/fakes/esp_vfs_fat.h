#pragma once
#include <cstring>
#include <driver/sdmmc_host.h>
#include <esp32-hal-ldo.h>
struct esp_vfs_fat_sdmmc_mount_config_t { int max_files; bool format_if_mount_failed; };
inline sdmmc_card_t mockCard{2};
inline bool mountOK = true, mounted = false;
inline uint32_t lastKHz = 0;
inline int esp_vfs_fat_sdmmc_mount(const char *path, const sdmmc_host_t *host, const sdmmc_slot_config_t *slot,
                                   const esp_vfs_fat_sdmmc_mount_config_t *cfg, sdmmc_card_t **out)
{
    assert(!mounted && attached && host->pwr_ctrl_handle == &attached);
    assert(!std::strcmp(path, "/sdcard") && !cfg->format_if_mount_failed && cfg->max_files == 5);
    assert(host->slot == 0 && slot->width == 4 && host->io_voltage == WT_SD_LDO_MV / 1000.0f);
    assert(host->flags == (SDMMC_HOST_FLAG_4BIT | SDMMC_HOST_FLAG_DEINIT_ARG));
    lastKHz = host->max_freq_khz;
    if (!mountOK) return -1;
    mounted = true;
    *out = &mockCard;
    return ESP_OK;
}
inline int esp_vfs_fat_sdcard_unmount(const char *path, sdmmc_card_t *card)
{
    assert(mounted && attached && card == &mockCard && !std::strcmp(path, "/sdcard"));
    mounted = false;
    return ESP_OK;
}
