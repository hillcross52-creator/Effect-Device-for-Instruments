#pragma once

typedef struct {
    float gain;
    float target_gain;
    float smooth_coeff;
} effect_boost_t;

void effect_boost_init(effect_boost_t *fx, float gain);
void effect_boost_set_gain(effect_boost_t *fx, float gain);
float effect_boost_process_sample(effect_boost_t *fx, float x);
