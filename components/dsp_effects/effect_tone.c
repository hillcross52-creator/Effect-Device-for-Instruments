#include "effect_tone.h"

#include <math.h>
#include "dsp_common.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static void effect_tone_update_alpha(effect_tone_t *fx)
{
    float cutoff = dsp_clipf(fx->cutoff, 50.0f, fx->sample_rate * 0.45f);
    float rc = 1.0f / (2.0f * (float)M_PI * cutoff);
    float dt = 1.0f / fx->sample_rate;
    fx->alpha = dt / (rc + dt);
}

void effect_tone_init(effect_tone_t *fx, float sample_rate, float cutoff)
{
    fx->sample_rate = sample_rate;
    fx->cutoff = cutoff;
    fx->target_cutoff = cutoff;
    fx->z1 = 0.0f;
    fx->smooth_coeff = 0.999f;
    effect_tone_update_alpha(fx);
}

void effect_tone_set_cutoff(effect_tone_t *fx, float cutoff)
{
    fx->target_cutoff = dsp_clipf(cutoff, 50.0f, fx->sample_rate * 0.45f);
}

float effect_tone_process_sample(effect_tone_t *fx, float x)
{
    fx->cutoff = dsp_one_pole_smooth(fx->cutoff, fx->target_cutoff, fx->smooth_coeff);
    effect_tone_update_alpha(fx);
    fx->z1 += fx->alpha * (x - fx->z1);
    return dsp_clipf(fx->z1, -1.0f, 1.0f);
}
