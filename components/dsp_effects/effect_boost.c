#include "effect_boost.h"

#include "dsp_common.h"

void effect_boost_init(effect_boost_t *fx, float gain)
{
    fx->gain = dsp_clipf(gain, 0.0f, 8.0f);
    fx->target_gain = fx->gain;
    fx->smooth_coeff = 0.995f;
}

void effect_boost_set_gain(effect_boost_t *fx, float gain)
{
    fx->target_gain = dsp_clipf(gain, 0.0f, 8.0f);
}

float effect_boost_process_sample(effect_boost_t *fx, float x)
{
    fx->gain = dsp_one_pole_smooth(fx->gain, fx->target_gain, fx->smooth_coeff);
    return dsp_clipf(x * fx->gain, -1.0f, 1.0f);
}
