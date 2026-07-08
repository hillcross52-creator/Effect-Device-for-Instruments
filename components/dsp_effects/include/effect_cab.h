#pragma once

#include <stdbool.h>
#include "effect_biquad.h"

typedef struct {
    bool enabled;
    effect_biquad_t hpf;
    effect_biquad_t low_mid;
    effect_biquad_t mid;
    effect_biquad_t presence;
    effect_biquad_t lpf;
} effect_cab_t;

void effect_cab_init(effect_cab_t *cab, float sample_rate);
void effect_cab_set_enabled(effect_cab_t *cab, bool enabled);
float effect_cab_process(effect_cab_t *cab, float x);
