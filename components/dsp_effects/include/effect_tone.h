#pragma once

typedef struct {
    float sample_rate;
    float cutoff;
    float target_cutoff;
    float alpha;
    float z1;
    float smooth_coeff;
} effect_tone_t;

void effect_tone_init(effect_tone_t *fx, float sample_rate, float cutoff);
void effect_tone_set_cutoff(effect_tone_t *fx, float cutoff);
float effect_tone_process_sample(effect_tone_t *fx, float x);
