#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "esp_codec_dev.h"
#include "lvgl.h"

typedef struct {
    bool enable_lcd;
    bool enable_touch;
    bool enable_audio;
} board_support_config_t;

esp_err_t board_support_init(const board_support_config_t *config);

esp_err_t board_support_init_display(void);
esp_err_t board_support_init_touch(void);
esp_err_t board_support_init_audio(void);

bool board_support_display_ready(void);
bool board_support_touch_ready(void);
bool board_support_audio_ready(void);

lv_display_t *board_support_get_lvgl_display(void);
void *board_support_get_touch_handle(void);

esp_codec_dev_handle_t board_support_get_speaker_codec(void);
esp_codec_dev_handle_t board_support_get_mic_codec(void);

bool board_support_lvgl_lock(void);
void board_support_lvgl_unlock(void);
