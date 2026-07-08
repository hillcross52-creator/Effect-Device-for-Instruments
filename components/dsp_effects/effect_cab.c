#include "effect_cab.h"

void effect_cab_init(effect_cab_t *cab, float sample_rate)
{
    if (!cab) {
        return;
    }
    cab->enabled = true;
    effect_biquad_set_highpass(&cab->hpf, sample_rate, 80.0f, 0.707f);
    effect_biquad_set_peaking(&cab->low_mid, sample_rate, 250.0f, 0.8f, -2.0f);
    effect_biquad_set_peaking(&cab->mid, sample_rate, 1200.0f, 0.9f, 3.0f);
    effect_biquad_set_peaking(&cab->presence, sample_rate, 3200.0f, 0.8f, 2.0f);
    effect_biquad_set_lowpass(&cab->lpf, sample_rate, 5000.0f, 0.707f);
}

void effect_cab_set_enabled(effect_cab_t *cab, bool enabled)
{
    if (cab) {
        cab->enabled = enabled;
    }
}

float effect_cab_process(effect_cab_t *cab, float x)
{
    if (!cab || !cab->enabled) {
        return x;
    }
    x = effect_biquad_process(&cab->hpf, x);
    x = effect_biquad_process(&cab->low_mid, x);
    x = effect_biquad_process(&cab->mid, x);
    x = effect_biquad_process(&cab->presence, x);
    return effect_biquad_process(&cab->lpf, x);
}
