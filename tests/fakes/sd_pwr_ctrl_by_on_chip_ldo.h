#pragma once
#include <driver/sdmmc_host.h>
#include <esp32-hal-ldo.h>
extern int acquireCalls, releaseCalls;
extern bool acquireOK, releaseOK;
struct sd_pwr_ctrl_ldo_config_t { int ldo_chan_id; };
inline int sd_pwr_ctrl_new_on_chip_ldo(const sd_pwr_ctrl_ldo_config_t *cfg, sd_pwr_ctrl_handle_t *out)
{
    assert(cfg->ldo_chan_id == expectedChannel && preparing);
    ++acquireCalls;
    if (!acquireOK) return -1;
    *out = &attached;
    return ESP_OK;
}
inline int sd_pwr_ctrl_del_on_chip_ldo(sd_pwr_ctrl_handle_t handle)
{
    assert(attached && handle == &attached);
    ++releaseCalls;
    return releaseOK ? ESP_OK : -1;
}
