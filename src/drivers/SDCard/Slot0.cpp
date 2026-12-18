// SPDX-License-Identifier: Apache-2.0
// The Arduino variants for P4C61 and S31 leave BOARD_SDMMC_SLOT unset.
// Configure the fixed slot directly, keeping the Arduino FS interface.
#include "core/BoardConfig.h"
#if defined(WTT_USE_SLOT0)
#include "Slot0.h"
#include <driver/gpio.h>
#include <driver/sdmmc_host.h>
#include <esp32-hal-ldo.h>
#include <esp32-hal-periman.h>
#include <esp_vfs_fat.h>
#include <sd_pwr_ctrl_by_on_chip_ldo.h>
#include <soc/sdmmc_pins.h>
#include <vfs_api.h>

namespace wireless_tag {
namespace {
constexpr char mountPath[] = "/sdcard";
constexpr uint8_t pins[] = {WT_SD_CLK, WT_SD_CMD, WT_SD_D0, WT_SD_D1, WT_SD_D2, WT_SD_D3};
static_assert(WT_SD_CLK == SDMMC_SLOT0_IOMUX_PIN_NUM_CLK && WT_SD_CMD == SDMMC_SLOT0_IOMUX_PIN_NUM_CMD &&
              WT_SD_D0 == SDMMC_SLOT0_IOMUX_PIN_NUM_D0 && WT_SD_D1 == SDMMC_SLOT0_IOMUX_PIN_NUM_D1 &&
              WT_SD_D2 == SDMMC_SLOT0_IOMUX_PIN_NUM_D2 && WT_SD_D3 == SDMMC_SLOT0_IOMUX_PIN_NUM_D3,
              "Unexpected TINY slot 0 wiring");
#if defined(CONFIG_IDF_TARGET_ESP32S31)
constexpr int channel = WT_SD_LDO_CHANNEL;
static_assert(channel == 1 && WT_SD_LDO_MV == 1800, "S31 requires LDO1 at 1.8 V");
#else
// P4C61's SPI variant describes the socket supply. The host I/O rail is VO4.
constexpr int channel = 4;
static_assert(WT_SD_LDO_MV == 3300, "P4C61 requires 3.3 V I/O");
#endif

sdmmc_card_t *card = nullptr;
sd_pwr_ctrl_handle_t power = nullptr;
#if defined(WTT_USE_SDSPI)
ldo_channel_handle_t spiPads = nullptr;
#endif
bool resetD3 = false;

// Keep the borrowed filesystem alive across a mount/unmount cycle.
class SlotFS : public fs::FS {
public:
    SlotFS() : fs::FS(std::make_shared<VFSImpl>()) {}
    void setPath(const char *path) { _impl->mountpoint(path); }
};

SlotFS &filesystem()
{
    static SlotFS instance;
    return instance;
}

bool releaseResources()
{
#if defined(WTT_USE_SDSPI)
    if (spiPads) {
        // SD.end() leaves its software chip-select attached as a GPIO.
        if (perimanGetPinBusType(WT_SD_D3) == ESP32_BUS_TYPE_GPIO) {
            if (!perimanClearPinBus(WT_SD_D3)) {
                return false;
            }
            resetD3 = true;
        }
    }
#endif
    // IDF leaves the D3 GPIO reservation behind on fixed IOMUX slots.
    if (resetD3) {
        if (gpio_reset_pin(static_cast<gpio_num_t>(WT_SD_D3)) != ESP_OK) {
            return false;
        }
        resetD3 = false;
    }
#if defined(WTT_USE_SDSPI)
    if (spiPads) {
        if (ldoReleaseChannel(spiPads) != ESP_OK) {
            return false;
        }
        spiPads = nullptr;
    }
#endif
    if (power) {
        if (sd_pwr_ctrl_del_on_chip_ldo(power) != ESP_OK) {
            return false;
        }
        power = nullptr;
        ldoSdmmcDriverDetached(channel);
    }
    return true;
}
} // namespace

bool releaseIdleSlot0()
{
    return !card && releaseResources();
}

#if defined(WTT_USE_SDSPI)
bool acquireSpiPads()
{
    if (!releaseIdleSlot0()) {
        return false;
    }
    // P4C61 needs VO4 even when the slot-0 pads are routed to FSPI.
    constexpr uint8_t spiPins[] = {WT_SD_CLK, WT_SD_CMD, WT_SD_D0, WT_SD_D3};
    for (uint8_t pin : spiPins) {
        if (perimanGetPinBusType(pin) != ESP32_BUS_TYPE_INIT) {
            return false;
        }
    }
    return ldoAcquireChannel(channel, WT_SD_LDO_MV, false, &spiPads) == ESP_OK;
}
#endif

fs::FS *mountSlot0(uint32_t frequencyKHz)
{
    if (!releaseIdleSlot0()) {
        return nullptr;
    }
    for (uint8_t pin : pins) {
        if (perimanGetPinBusType(pin) != ESP32_BUS_TYPE_INIT) {
            log_e("SDMMC GPIO %u is in use", static_cast<unsigned>(pin));
            return nullptr;
        }
    }
    sd_pwr_ctrl_ldo_config_t ldo = {};
    ldo.ldo_chan_id = channel;
    ldoSdmmcPrepareAcquire(channel);
    if (sd_pwr_ctrl_new_on_chip_ldo(&ldo, &power) != ESP_OK) {
        ldoSdmmcDriverCreateFailed(channel);
        return nullptr;
    }
    ldoSdmmcDriverAttached(channel);

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.slot = SDMMC_HOST_SLOT_0;
    host.flags = SDMMC_HOST_FLAG_4BIT | SDMMC_HOST_FLAG_DEINIT_ARG;
    host.max_freq_khz = frequencyKHz;
    host.io_voltage = WT_SD_LDO_MV / 1000.0f;
    host.pwr_ctrl_handle = power;
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.width = 4;
    esp_vfs_fat_sdmmc_mount_config_t mount = {};
    mount.max_files = 5;
    mount.format_if_mount_failed = false;

    resetD3 = true;
    sdmmc_card_t *mounted = nullptr;
    const esp_err_t error = esp_vfs_fat_sdmmc_mount(mountPath, &host, &slot, &mount, &mounted);
    if (error != ESP_OK) {
        log_e("SDMMC slot 0 mount failed: %s", esp_err_to_name(error));
        if (!releaseResources()) {
            log_e("SDMMC cleanup pending");
        }
        return nullptr;
    }
    card = mounted;
    if (card->log_bus_width != 2) {
        log_e("SDMMC did not negotiate four data lines");
        unmountSlot0();
        return nullptr;
    }
    filesystem().setPath(mountPath);
    return &filesystem();
}

void unmountSlot0()
{
    if (card) {
        filesystem().setPath(nullptr);
        const esp_err_t error = esp_vfs_fat_sdcard_unmount(mountPath, card);
        card = nullptr; // IDF can free the card even when VFS removal reports an error.
        if (error != ESP_OK) {
            log_e("SDMMC unmount failed: %s", esp_err_to_name(error));
        }
    }
    if (!releaseResources()) {
        log_e("SDMMC cleanup pending");
    }
}
} // namespace wireless_tag
#endif
