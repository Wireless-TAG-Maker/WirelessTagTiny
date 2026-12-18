// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "esp_cam_sensor.h"
#include "esp_ipa.h"

// esp_video 2.6.0 exports these entry points but Arduino-ESP32 4.0.0 does
// not ship its private_include/esp_video_{device_internal,pipeline_isp}.h.
// Register only the SC2336 already detected on the shared Wire bus.
extern "C" {
struct esp_video_csi_device_config {
    bool dont_init_ldo;
};
struct esp_video_isp_config {
    const char *isp_dev;
    const char *cam_dev;
    const esp_ipa_config_t *ipa_config;
};
esp_err_t esp_video_create_isp_video_device(void);
esp_err_t esp_video_destroy_isp_video_device(void);
esp_err_t esp_video_create_csi_video_device(esp_cam_sensor_device_t *, const esp_video_csi_device_config *);
esp_err_t esp_video_destroy_csi_video_device(void);
esp_err_t esp_video_isp_pipeline_init(const esp_video_isp_config *);
esp_err_t esp_video_isp_pipeline_deinit(void);
}
