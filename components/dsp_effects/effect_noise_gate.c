#include "effect_noise_gate.h"

#include <math.h>
#include "dsp_common.h"

static float coeff_from_ms(float sample_rate, float ms)
{
    return expf(-1.0f / (sample_rate * ms * 0.001f));
}

void effect_noise_gate_init(effect_noise_gate_t *fx, float sample_rate)
{
    fx->threshold = dsp_db_to_linear(-50.0f);
    fx->attack_coeff = coeff_from_ms(sample_rate, 2.0f);
    fx->release_coeff = coeff_from_ms(sample_rate, 80.0f);
    fx->envelope = 0.0f;
    fx->gain = 0.0f;
}

void effect_noise_gate_set_threshold(effect_noise_gate_t *fx, float threshold)
{
    fx->threshold = dsp_clipf(threshold, 0.0f, 1.0f);
}

float effect_noise_gate_process_sample(effect_noise_gate_t *fx, float x)
{
    float detector = fabsf(x);
    float env_coeff = (detector > fx->envelope) ? fx->attack_coeff : fx->release_coeff;
    fx->envelope = dsp_one_pole_smooth(fx->envelope, detector, env_coeff);

    float target_gain = (fx->envelope >= fx->threshold) ? 1.0f : 0.0f;
    float gain_coeff = (target_gain > fx->gain) ? fx->attack_coeff : fx->release_coeff;
    fx->gain = dsp_one_pole_smooth(fx->gain, target_gain, gain_coeff);
    return x * fx->gain;
}
