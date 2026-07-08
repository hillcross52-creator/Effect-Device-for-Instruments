#pragma once

typedef struct {
    float threshold;
    float attack_coeff;
    float release_coeff;
    float envelope;
    float gain;
} effect_noise_gate_t;

void effect_noise_gate_init(effect_noise_gate_t *fx, float sample_rate);
void effect_noise_gate_set_threshold(effect_noise_gate_t *fx, float threshold);
float effect_noise_gate_process_sample(effect_noise_gate_t *fx, float x);
