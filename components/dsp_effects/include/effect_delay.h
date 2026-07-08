#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "fractional_delay.h"

#define DELAY_MAX_SECONDS 1.0f

typedef struct {
    float sample_rate;
    fractional_delay_t line;
    float delay_ms;
    float target_delay_ms;
    float feedback;
    float target_feedback;
    float mix;
    float target_mix;
    bool tempo_sync;
    float bpm;
    float note_division;
    float smooth_coeff;
} effect_delay_t;

esp_err_t effect_delay_init(effect_delay_t *fx, float sample_rate, float max_delay_seconds);
void effect_delay_deinit(effect_delay_t *fx);
void effect_delay_set_time_ms(effect_delay_t *fx, float delay_ms);
void effect_delay_set_feedback(effect_delay_t *fx, float feedback);
void effect_delay_set_mix(effect_delay_t *fx, float mix);
void effect_delay_set_bpm(effect_delay_t *fx, float bpm);
void effect_delay_set_tempo_sync(effect_delay_t *fx, bool tempo_sync);
void effect_delay_set_note_division(effect_delay_t *fx, float note_division);
float effect_delay_process_sample(effect_delay_t *fx, float x);


