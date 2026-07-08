#pragma once

#include <stdbool.h>
#include "esp_err.h"
#include "fractional_delay.h"
#include "fx_params.h"

typedef enum {
    MOD_DELAY_CHORUS = 0,
    MOD_DELAY_FLANGER,
    MOD_DELAY_VIBRATO,
} mod_delay_type_t;

typedef struct {
    fractional_delay_t delay;
    float sample_rate;

    mod_delay_type_t type;
    bool enabled;

    float rate_hz;
    float depth_ms;
    float base_delay_ms;
    float feedback;
    float mix;

    float lfo_phase;
    float last_delayed;

    float target_rate_hz;
    float target_depth_ms;
    float target_base_delay_ms;
    float target_feedback;
    float target_mix;
} effect_mod_delay_t;

esp_err_t effect_mod_delay_init(effect_mod_delay_t *fx, float sample_rate, float max_delay_ms);
void effect_mod_delay_deinit(effect_mod_delay_t *fx);
void effect_mod_delay_reset(effect_mod_delay_t *fx);
void effect_mod_delay_set_type(effect_mod_delay_t *fx, mod_delay_type_t type);
void effect_mod_delay_set_enabled(effect_mod_delay_t *fx, bool enabled);
void effect_mod_delay_set_param(effect_mod_delay_t *fx, fx_param_id_t param, float value);
float effect_mod_delay_process_sample(effect_mod_delay_t *fx, float x);
