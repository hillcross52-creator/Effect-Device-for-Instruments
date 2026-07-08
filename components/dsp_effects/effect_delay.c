#include "effect_delay.h"

#include "dsp_common.h"

esp_err_t effect_delay_init(effect_delay_t *fx, float sample_rate, float max_delay_seconds)
{
    if (!fx) {
        return ESP_ERR_INVALID_ARG;
    }

    fx->sample_rate = sample_rate;
    esp_err_t err = fractional_delay_init(&fx->line, sample_rate, max_delay_seconds);
    if (err != ESP_OK) {
        return err;
    }

    fx->delay_ms = 250.0f;
    fx->target_delay_ms = fx->delay_ms;
    fx->feedback = 0.25f;
    fx->target_feedback = fx->feedback;
    fx->mix = 0.0f;
    fx->target_mix = fx->mix;
    fx->tempo_sync = false;
    fx->bpm = 120.0f;
    fx->note_division = 1.0f;
    fx->smooth_coeff = 0.999f;
    return ESP_OK;
}

void effect_delay_deinit(effect_delay_t *fx)
{
    if (!fx) {
        return;
    }
    fractional_delay_deinit(&fx->line);
}

void effect_delay_set_time_ms(effect_delay_t *fx, float delay_ms)
{
    if (!fx || fx->sample_rate <= 0.0f || fx->line.size < 2) {
        return;
    }
    float max_ms = (float)(fx->line.size - 2) * 1000.0f / fx->sample_rate;
    fx->target_delay_ms = dsp_clipf(delay_ms, 1.0f, max_ms);
}

void effect_delay_set_feedback(effect_delay_t *fx, float feedback)
{
    if (!fx) {
        return;
    }
    fx->target_feedback = dsp_clipf(feedback, -0.95f, 0.95f);
}

void effect_delay_set_mix(effect_delay_t *fx, float mix)
{
    if (!fx) {
        return;
    }
    fx->target_mix = dsp_clipf(mix, 0.0f, 1.0f);
}


void effect_delay_set_bpm(effect_delay_t *fx, float bpm)
{
    if (!fx) {
        return;
    }
    fx->bpm = dsp_clipf(bpm, 30.0f, 240.0f);
}

void effect_delay_set_tempo_sync(effect_delay_t *fx, bool tempo_sync)
{
    if (!fx) {
        return;
    }
    fx->tempo_sync = tempo_sync;
}

void effect_delay_set_note_division(effect_delay_t *fx, float note_division)
{
    if (!fx) {
        return;
    }
    fx->note_division = dsp_clipf(note_division, 0.25f, 1.0f);
}
static float effect_delay_get_effective_ms(const effect_delay_t *fx)
{
    if (fx->tempo_sync && fx->bpm > 1.0f) {
        return 60000.0f / fx->bpm * fx->note_division;
    }
    return fx->delay_ms;
}

float effect_delay_process_sample(effect_delay_t *fx, float x)
{
    if (!fx || !fx->line.buffer || fx->line.size == 0) {
        return x;
    }

    fx->delay_ms = dsp_one_pole_smooth(fx->delay_ms, fx->target_delay_ms, fx->smooth_coeff);
    fx->feedback = dsp_one_pole_smooth(fx->feedback, fx->target_feedback, fx->smooth_coeff);
    fx->mix = dsp_one_pole_smooth(fx->mix, fx->target_mix, fx->smooth_coeff);

    float delay_ms = effect_delay_get_effective_ms(fx);
    float delay_samples = delay_ms * fx->sample_rate / 1000.0f;
    float max_delay_samples = (float)(fx->line.size - 2);
    delay_samples = dsp_clipf(delay_samples, 0.0f, max_delay_samples);

    float delayed = fractional_delay_read(&fx->line, delay_samples);
    fractional_delay_write(&fx->line, dsp_clipf(x + delayed * fx->feedback, -1.0f, 1.0f));

    float y = x * (1.0f - fx->mix) + delayed * fx->mix;
    return dsp_clipf(y, -1.0f, 1.0f);
}


