#pragma once

typedef struct {
    float sample_rate;
    float rate_hz;
    float target_rate_hz;
    float depth;
    float target_depth;
    float phase;
    float smooth_coeff;
} effect_tremolo_t;

void effect_tremolo_init(effect_tremolo_t *fx, float sample_rate);
void effect_tremolo_set_rate(effect_tremolo_t *fx, float rate_hz);
void effect_tremolo_set_depth(effect_tremolo_t *fx, float depth);
float effect_tremolo_process_sample(effect_tremolo_t *fx, float x);
