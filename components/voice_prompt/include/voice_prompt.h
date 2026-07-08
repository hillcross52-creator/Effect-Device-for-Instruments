#pragma once

#include "esp_err.h"
#include "app_state.h"
#include "fx_params.h"

typedef enum {
    VOICE_PROMPT_BOOT = 0,
    VOICE_PROMPT_MODE_TEST_TONE,
    VOICE_PROMPT_MODE_PASSTHROUGH,
    VOICE_PROMPT_MODE_EFFECT,
    VOICE_PROMPT_MODE_BYPASS,
    VOICE_PROMPT_PARAM_CHANGED,
    VOICE_PROMPT_ERROR_CODEC,
    VOICE_PROMPT_ERROR_I2S,
    VOICE_PROMPT_SAVE_PRESET
} voice_prompt_id_t;

esp_err_t voice_prompt_init(void);
esp_err_t voice_prompt_play(voice_prompt_id_t id);
esp_err_t voice_prompt_say_text(const char *text);
esp_err_t voice_prompt_say_mode(app_mode_t mode);
esp_err_t voice_prompt_say_param(fx_param_id_t param, float value);




