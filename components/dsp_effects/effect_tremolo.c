#include "effect_tremolo.h"

#include <math.h>
#include "dsp_common.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void effect_tremolo_init(effect_tremolo_t *fx, float sample_rate)
{
    fx->sample_rate = sample_rate;
    fx->rate_hz = 4.0f;
    fx->target_rate_hz = fx->rate_hz;
    fx->depth = 0.0f;
    fx->target_depth = fx->depth;
    fx->phase = 0.0f;
    fx->smooth_coeff = 0.995f;
}

void effect_tremolo_set_rate(effect_tremolo_t *fx, float rate_hz)
{
    fx->target_rate_hz = dsp_clipf(rate_hz, 0.05f, 20.0f);
}

void effect_tremolo_set_depth(effect_tremolo_t *fx, float depth)
{
    fx->target_depth = dsp_clipf(depth, 0.0f, 1.0f);
}

float effect_tremolo_process_sample(effect_tremolo_t *fx, float x)
{
    fx->rate_hz = dsp_one_pole_smooth(fx->rate_hz, fx->target_rate_hz, fx->smooth_coeff);
    fx->depth = dsp_one_pole_smooth(fx->depth, fx->target_depth, fx->smooth_coeff);

    float mod = 1.0f - fx->depth * 0.5f * (1.0f + sinf(fx->phase));
    fx->phase += 2.0f * (float)M_PI * fx->rate_hz / fx->sample_rate;
    if (fx->phase >= 2.0f * (float)M_PI) {
        fx->phase -= 2.0f * (float)M_PI;
    }
    return dsp_clipf(x * mod, -1.0f, 1.0f);
}
