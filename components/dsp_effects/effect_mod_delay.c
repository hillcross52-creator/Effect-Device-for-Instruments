#include "effect_mod_delay.h"

#include <math.h>
#include <string.h>
#include "dsp_common.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define MOD_DELAY_MIN_MS 0.1f
#define MOD_DELAY_SMOOTH_COEFF 0.995f

static float effect_mod_delay_max_ms(const effect_mod_delay_t *fx)
{
    if (!fx || fx->delay.size < 2 || fx->sample_rate <= 0.0f) {
        return MOD_DELAY_MIN_MS;
    }
    return ((float)fx->delay.size - 2.0f) * 1000.0f / fx->sample_rate;
}

static void effect_mod_delay_apply_defaults(effect_mod_delay_t *fx)
{
    if (!fx) {
        return;
    }

    switch (fx->type) {
    case MOD_DELAY_CHORUS:
        fx->rate_hz = 0.8f;
        fx->depth_ms = 4.0f;
        fx->base_delay_ms = 20.0f;
        fx->feedback = 0.0f;
        fx->mix = 0.35f;
        break;
    case MOD_DELAY_FLANGER:
        fx->rate_hz = 0.25f;
        fx->depth_ms = 1.5f;
        fx->base_delay_ms = 2.5f;
        fx->feedback = 0.4f;
        fx->mix = 0.5f;
        break;
    case MOD_DELAY_VIBRATO:
    default:
        fx->rate_hz = 5.0f;
        fx->depth_ms = 2.0f;
        fx->base_delay_ms = 7.0f;
        fx->feedback = 0.0f;
        fx->mix = 1.0f;
        break;
    }

    fx->target_rate_hz = fx->rate_hz;
    fx->target_depth_ms = fx->depth_ms;
    fx->target_base_delay_ms = fx->base_delay_ms;
    fx->target_feedback = fx->feedback;
    fx->target_mix = fx->mix;
}

esp_err_t effect_mod_delay_init(effect_mod_delay_t *fx, float sample_rate, float max_delay_ms)
{
    if (!fx || sample_rate <= 0.0f || max_delay_ms <= 0.0f) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(fx, 0, sizeof(*fx));
    esp_err_t err = fractional_delay_init(&fx->delay, sample_rate, max_delay_ms / 1000.0f);
    if (err != ESP_OK) {
        return err;
    }

    fx->sample_rate = sample_rate;
    fx->type = MOD_DELAY_CHORUS;
    fx->enabled = false;
    effect_mod_delay_apply_defaults(fx);
    return ESP_OK;
}

void effect_mod_delay_deinit(effect_mod_delay_t *fx)
{
    if (!fx) {
        return;
    }
    fractional_delay_deinit(&fx->delay);
    memset(fx, 0, sizeof(*fx));
}

void effect_mod_delay_reset(effect_mod_delay_t *fx)
{
    if (!fx) {
        return;
    }
    fractional_delay_clear(&fx->delay);
    fx->lfo_phase = 0.0f;
    fx->last_delayed = 0.0f;
}

void effect_mod_delay_set_type(effect_mod_delay_t *fx, mod_delay_type_t type)
{
    if (!fx) {
        return;
    }
    if (type < MOD_DELAY_CHORUS || type > MOD_DELAY_VIBRATO) {
        type = MOD_DELAY_CHORUS;
    }
    fx->type = type;
    effect_mod_delay_apply_defaults(fx);
    effect_mod_delay_reset(fx);
}

void effect_mod_delay_set_enabled(effect_mod_delay_t *fx, bool enabled)
{
    if (!fx) {
        return;
    }
    fx->enabled = enabled;
    if (!enabled) {
        effect_mod_delay_reset(fx);
    }
}

void effect_mod_delay_set_param(effect_mod_delay_t *fx, fx_param_id_t param, float value)
{
    if (!fx) {
        return;
    }

    float max_ms = effect_mod_delay_max_ms(fx);
    switch (param) {
    case PARAM_CHORUS_ENABLE:
    case PARAM_FLANGER_ENABLE:
    case PARAM_VIBRATO_ENABLE:
        effect_mod_delay_set_enabled(fx, value >= 0.5f);
        break;
    case PARAM_CHORUS_RATE:
    case PARAM_FLANGER_RATE:
    case PARAM_VIBRATO_RATE:
        fx->target_rate_hz = dsp_clipf(value, 0.01f, 20.0f);
        break;
    case PARAM_CHORUS_DEPTH:
    case PARAM_FLANGER_DEPTH:
    case PARAM_VIBRATO_DEPTH:
        fx->target_depth_ms = dsp_clipf(value, 0.0f, max_ms);
        break;
    case PARAM_FLANGER_FEEDBACK:
        fx->target_feedback = dsp_clipf(value, -0.85f, 0.85f);
        break;
    case PARAM_CHORUS_MIX:
    case PARAM_FLANGER_MIX:
        fx->target_mix = dsp_clipf(value, 0.0f, 1.0f);
        break;
    default:
        break;
    }
}

float effect_mod_delay_process_sample(effect_mod_delay_t *fx, float x)
{
    if (!fx || !fx->enabled) {
        return x;
    }

    fx->rate_hz = dsp_one_pole_smooth(fx->rate_hz, fx->target_rate_hz, MOD_DELAY_SMOOTH_COEFF);
    fx->depth_ms = dsp_one_pole_smooth(fx->depth_ms, fx->target_depth_ms, MOD_DELAY_SMOOTH_COEFF);
    fx->base_delay_ms = dsp_one_pole_smooth(fx->base_delay_ms, fx->target_base_delay_ms, MOD_DELAY_SMOOTH_COEFF);
    fx->feedback = dsp_one_pole_smooth(fx->feedback, fx->target_feedback, MOD_DELAY_SMOOTH_COEFF);
    fx->mix = dsp_one_pole_smooth(fx->mix, fx->target_mix, MOD_DELAY_SMOOTH_COEFF);

    float lfo = sinf(2.0f * (float)M_PI * fx->lfo_phase);
    fx->lfo_phase += fx->rate_hz / fx->sample_rate;
    while (fx->lfo_phase >= 1.0f) {
        fx->lfo_phase -= 1.0f;
    }

    float delay_ms = fx->base_delay_ms + fx->depth_ms * lfo;
    delay_ms = dsp_clipf(delay_ms, MOD_DELAY_MIN_MS, effect_mod_delay_max_ms(fx));
    float delay_samples = delay_ms * fx->sample_rate / 1000.0f;
    float delayed = fractional_delay_read(&fx->delay, delay_samples);

    float feedback = fx->type == MOD_DELAY_FLANGER ? dsp_clipf(fx->feedback, -0.85f, 0.85f) : 0.0f;
    float write_value = dsp_clipf(x + delayed * feedback, -1.0f, 1.0f);
    fractional_delay_write(&fx->delay, write_value);
    fx->last_delayed = delayed;

    if (fx->type == MOD_DELAY_VIBRATO) {
        return dsp_clipf(delayed, -1.0f, 1.0f);
    }

    float mix = dsp_clipf(fx->mix, 0.0f, 1.0f);
    return dsp_clipf(x * (1.0f - mix) + delayed * mix, -1.0f, 1.0f);
}
